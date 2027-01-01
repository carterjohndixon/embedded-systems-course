// bme280.cpp: register reads/writes plus Bosch's compensation formulas
// (BME280 datasheet, section 8.1, floating-point versions).
#include "bme280/bme280.h"

#include <initializer_list>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
// ---- Register map (datasheet section 5.3, table 18) ------------------------
namespace reg {
constexpr uint8_t CALIB_00   = 0x88;  // 0x88..0xA1: 26 bytes T1..T3, P1..P9, (0xA0 unused), H1
constexpr uint8_t CHIP_ID    = 0xD0;  // always 0x60 on a BME280
constexpr uint8_t RESET      = 0xE0;  // write 0xB6 to soft-reset
constexpr uint8_t CALIB_26   = 0xE1;  // 0xE1..0xE7: 7 bytes H2..H6
constexpr uint8_t CTRL_HUM   = 0xF2;  // humidity oversampling
constexpr uint8_t STATUS     = 0xF3;  // measuring / im_update flags
constexpr uint8_t CTRL_MEAS  = 0xF4;  // temp + pressure oversampling, mode
constexpr uint8_t CONFIG     = 0xF5;  // standby time, IIR filter, 3-wire SPI
constexpr uint8_t PRESS_MSB  = 0xF7;  // 0xF7..0xF9 pressure (20-bit)
constexpr uint8_t TEMP_MSB   = 0xFA;  // 0xFA..0xFC temperature (20-bit)
constexpr uint8_t HUM_MSB    = 0xFD;  // 0xFD..0xFE humidity (16-bit)
}  // namespace reg

// ---- Fixed values -------------------------------------------------------------
constexpr uint8_t CHIP_ID_BME280   = 0x60;
constexpr uint8_t RESET_COMMAND    = 0xB6;
constexpr uint8_t STATUS_MEASURING = 1 << 3;  // set while a conversion is running
constexpr uint8_t STATUS_IM_UPDATE = 1 << 0;  // set while calibration is copied at boot
constexpr int     TIMEOUT_MS       = 100;

// ---- Bit packing (datasheet section 5.4) ------------------------------------
// ctrl_meas: osrs_t[7:5] | osrs_p[4:2] | mode[1:0]
constexpr uint8_t ctrlMeas(Bme280::Oversampling t, Bme280::Oversampling p, Bme280::Mode m) {
    return static_cast<uint8_t>((static_cast<uint8_t>(t) << 5) |
                                (static_cast<uint8_t>(p) << 2) | static_cast<uint8_t>(m));
}
// config: t_sb[7:5] | filter[4:2] | spi3w_en[0] (3-wire SPI off)
constexpr uint8_t configReg(Bme280::Standby sb, Bme280::Filter f) {
    return static_cast<uint8_t>((static_cast<uint8_t>(sb) << 5) | (static_cast<uint8_t>(f) << 2));
}
// ctrl_hum: osrs_h[2:0]
constexpr uint8_t ctrlHum(Bme280::Oversampling h) { return static_cast<uint8_t>(h); }

// Number of samples for an oversampling setting (Skip = 0, X1 = 1 ... X16 = 16)
constexpr int samples(Bme280::Oversampling o) {
    return o == Bme280::Oversampling::Skip ? 0 : 1 << (static_cast<int>(o) - 1);
}
}  // namespace

esp_err_t Bme280::readRegs(uint8_t reg, uint8_t *buf, size_t len) {
    // Write the register address, then read len bytes back in one transaction
    return i2c_master_transmit_receive(dev_, &reg, 1, buf, len, TIMEOUT_MS);
}

esp_err_t Bme280::writeReg(uint8_t reg, uint8_t value) {
    uint8_t data[2] = {reg, value};
    return i2c_master_transmit(dev_, data, sizeof(data), TIMEOUT_MS);
}

esp_err_t Bme280::begin(i2c_master_bus_handle_t bus, const Config &config) {
    // Adafruit boards default to 0x77; 0x76 if the address jumper is bridged
    for (uint8_t candidate : {0x77, 0x76}) {
        if (i2c_master_probe(bus, candidate, TIMEOUT_MS) == ESP_OK) {
            addr_ = candidate;
            break;
        }
    }
    if (addr_ == 0) return ESP_ERR_NOT_FOUND;

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = addr_;
    dev_cfg.scl_speed_hz = 100000;  // 100 kHz "standard mode" I2C
    esp_err_t err = i2c_master_bus_add_device(bus, &dev_cfg, &dev_);
    if (err != ESP_OK) return err;

    uint8_t id = 0;
    if ((err = readRegs(reg::CHIP_ID, &id, 1)) != ESP_OK) return err;
    if (id != CHIP_ID_BME280) return ESP_ERR_INVALID_RESPONSE;  // e.g. a BMP280 reads 0x58

    writeReg(reg::RESET, RESET_COMMAND);
    vTaskDelay(pdMS_TO_TICKS(10));  // datasheet: 2 ms start-up time

    // Wait for the sensor to finish copying its calibration data after reset
    uint8_t status = STATUS_IM_UPDATE;
    for (int i = 0; i < 10 && (status & STATUS_IM_UPDATE); i++) {
        if ((err = readRegs(reg::STATUS, &status, 1)) != ESP_OK) return err;
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if ((err = loadCalibration()) != ESP_OK) return err;
    return configure(config);
}

esp_err_t Bme280::configure(const Config &config) {
    config_ = config;
    esp_err_t err;
    // The datasheet warns that config writes may be ignored in Normal mode,
    // so go to Sleep first. ctrl_hum only takes effect after a ctrl_meas write.
    if ((err = writeReg(reg::CTRL_MEAS, ctrlMeas(Oversampling::Skip, Oversampling::Skip, Mode::Sleep))) != ESP_OK) return err;
    if ((err = writeReg(reg::CTRL_HUM, ctrlHum(config.humidity))) != ESP_OK) return err;
    if ((err = writeReg(reg::CONFIG, configReg(config.standby, config.filter))) != ESP_OK) return err;
    return writeReg(reg::CTRL_MEAS, ctrlMeas(config.temperature, config.pressure, config.mode));
}

esp_err_t Bme280::waitWhileMeasuring() {
    // Max measurement time (datasheet section 9.1), in microseconds
    int t_us = 1250 + 2300 * samples(config_.temperature);
    if (config_.pressure != Oversampling::Skip) t_us += 2300 * samples(config_.pressure) + 575;
    if (config_.humidity != Oversampling::Skip) t_us += 2300 * samples(config_.humidity) + 575;
    vTaskDelay(pdMS_TO_TICKS(t_us / 1000 + 1) + 1);

    uint8_t status = STATUS_MEASURING;
    for (int i = 0; i < 10 && (status & STATUS_MEASURING); i++) {
        esp_err_t err = readRegs(reg::STATUS, &status, 1);
        if (err != ESP_OK) return err;
        if (status & STATUS_MEASURING) vTaskDelay(pdMS_TO_TICKS(10));
    }
    return (status & STATUS_MEASURING) ? ESP_ERR_TIMEOUT : ESP_OK;
}

esp_err_t Bme280::loadCalibration() {
    uint8_t c[26];
    esp_err_t err = readRegs(reg::CALIB_00, c, sizeof(c));
    if (err != ESP_OK) return err;

    // All values are little-endian: low byte first
    auto u16 = [&](int i) { return static_cast<uint16_t>(c[i] | (c[i + 1] << 8)); };
    auto s16 = [&](int i) { return static_cast<int16_t>(u16(i)); };
    T1_ = u16(0);  T2_ = s16(2);  T3_ = s16(4);
    P1_ = u16(6);  P2_ = s16(8);  P3_ = s16(10); P4_ = s16(12); P5_ = s16(14);
    P6_ = s16(16); P7_ = s16(18); P8_ = s16(20); P9_ = s16(22);
    H1_ = c[25];

    uint8_t h[7];
    if ((err = readRegs(reg::CALIB_26, h, sizeof(h))) != ESP_OK) return err;
    H2_ = static_cast<int16_t>(h[0] | (h[1] << 8));
    H3_ = h[2];
    // H4 and H5 are 12-bit values packed around a shared byte (h[4])
    H4_ = static_cast<int16_t>((static_cast<int8_t>(h[3]) * 16) | (h[4] & 0x0F));
    H5_ = static_cast<int16_t>((static_cast<int8_t>(h[5]) * 16) | (h[4] >> 4));
    H6_ = static_cast<int8_t>(h[6]);
    return ESP_OK;
}

esp_err_t Bme280::read(Bme280Reading &out) {
    esp_err_t err;
    if (config_.mode == Mode::Forced) {
        // Forced mode: trigger one measurement, wait for it, then read
        err = writeReg(reg::CTRL_MEAS, ctrlMeas(config_.temperature, config_.pressure, Mode::Forced));
        if (err != ESP_OK) return err;
        if ((err = waitWhileMeasuring()) != ESP_OK) return err;
    }

    // Burst-read all 8 data registers at once so the values belong together
    uint8_t d[8];
    static_assert(reg::HUM_MSB + 2 - reg::PRESS_MSB == sizeof(d));
    if ((err = readRegs(reg::PRESS_MSB, d, sizeof(d))) != ESP_OK) return err;

    // Raw ADC values: pressure and temperature are 20-bit, humidity 16-bit
    int32_t adc_P = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    int32_t adc_T = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4);
    int32_t adc_H = (d[6] << 8) | d[7];

    // Temperature. t_fine is reused by the pressure and humidity formulas.
    double v1 = (adc_T / 16384.0 - T1_ / 1024.0) * T2_;
    double v2 = (adc_T / 131072.0 - T1_ / 8192.0);
    v2 = v2 * v2 * T3_;
    double t_fine = v1 + v2;
    out.temperature_c = static_cast<float>(t_fine / 5120.0);

    // Pressure, in pascals
    v1 = t_fine / 2.0 - 64000.0;
    v2 = v1 * v1 * P6_ / 32768.0;
    v2 = v2 + v1 * P5_ * 2.0;
    v2 = v2 / 4.0 + P4_ * 65536.0;
    v1 = (P3_ * v1 * v1 / 524288.0 + P2_ * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * P1_;
    double p = 0;
    if (v1 != 0) {
        p = 1048576.0 - adc_P;
        p = (p - v2 / 4096.0) * 6250.0 / v1;
        v1 = P9_ * p * p / 2147483648.0;
        v2 = p * P8_ / 32768.0;
        p = p + (v1 + v2 + P7_) / 16.0;
    }
    out.pressure_hpa = static_cast<float>(p / 100.0);

    // Relative humidity, in percent
    double h = t_fine - 76800.0;
    h = (adc_H - (H4_ * 64.0 + H5_ / 16384.0 * h)) *
        (H2_ / 65536.0 * (1.0 + H6_ / 67108864.0 * h * (1.0 + H3_ / 67108864.0 * h)));
    h = h * (1.0 - H1_ * h / 524288.0);
    if (h > 100.0) h = 100.0;
    if (h < 0.0) h = 0.0;
    out.humidity_pct = static_cast<float>(h);
    return ESP_OK;
}

// Compile-time checks: the default Config packs to the datasheet's example values
static_assert(ctrlMeas(Bme280::Oversampling::X1, Bme280::Oversampling::X1, Bme280::Mode::Normal) == 0x27);
static_assert(configReg(Bme280::Standby::Ms1000, Bme280::Filter::Off) == 0xA0);
static_assert(samples(Bme280::Oversampling::X16) == 16 && samples(Bme280::Oversampling::Skip) == 0);
