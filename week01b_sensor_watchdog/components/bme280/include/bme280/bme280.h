// bme280.h: a small BME280 driver written directly against the Bosch datasheet,
// using ESP-IDF's I2C master driver. No Arduino, no Adafruit library.
#pragma once

#include <cstdint>
#include "driver/i2c_master.h"
#include "esp_err.h"

struct Bme280Reading {
    float temperature_c;
    float humidity_pct;
    float pressure_hpa;
};

class Bme280 {
public:
    // ---- Settings (datasheet section 5.4) ---------------------------------

    // Oversampling: average N samples per measurement. More = less noise,
    // slower and more power. Skip turns that measurement off.
    enum class Oversampling : uint8_t { Skip = 0, X1 = 1, X2 = 2, X4 = 3, X8 = 4, X16 = 5 };

    // Sleep: idle, no measurements. Forced: measure once, then sleep.
    // Normal: measure continuously, resting `standby` between measurements.
    enum class Mode : uint8_t { Sleep = 0, Forced = 1, Normal = 3 };

    // IIR filter: smooths out short spikes (doors slamming, wind) in
    // pressure and temperature. Higher = smoother but slower to respond.
    enum class Filter : uint8_t { Off = 0, X2 = 1, X4 = 2, X8 = 3, X16 = 4 };

    // Rest time between measurements in Normal mode
    enum class Standby : uint8_t {
        Ms0_5 = 0, Ms62_5 = 1, Ms125 = 2, Ms250 = 3,
        Ms500 = 4, Ms1000 = 5, Ms10 = 6, Ms20 = 7,
    };

    struct Config {
        Oversampling temperature = Oversampling::X1;
        Oversampling pressure    = Oversampling::X1;
        Oversampling humidity    = Oversampling::X1;
        Mode         mode        = Mode::Normal;
        Filter       filter      = Filter::Off;
        Standby      standby     = Standby::Ms1000;
    };

    // Bosch's recommended profiles (datasheet section 3.5)
    static constexpr Config WeatherMonitoring() {
        return {Oversampling::X1, Oversampling::X1, Oversampling::X1,
                Mode::Forced, Filter::Off, Standby::Ms1000};
    }
    static constexpr Config IndoorNavigation() {
        return {Oversampling::X2, Oversampling::X16, Oversampling::X1,
                Mode::Normal, Filter::X16, Standby::Ms0_5};
    }

    // ---- API ---------------------------------------------------------------

    // Finds the sensor on the bus (address 0x77, or 0x76), checks its chip ID,
    // loads its factory calibration and applies `config`.
    esp_err_t begin(i2c_master_bus_handle_t bus, const Config &config);
    esp_err_t begin(i2c_master_bus_handle_t bus) { return begin(bus, Config{}); }  // defaults

    // Change settings later, e.g. switch to a different profile
    esp_err_t configure(const Config &config);

    // Reads all three values. In Forced mode this triggers a measurement and
    // waits for it to finish first.
    esp_err_t read(Bme280Reading &out);

    uint8_t address() const { return addr_; }

private:
    esp_err_t readRegs(uint8_t reg, uint8_t *buf, size_t len);
    esp_err_t writeReg(uint8_t reg, uint8_t value);
    esp_err_t loadCalibration();
    esp_err_t waitWhileMeasuring();

    i2c_master_dev_handle_t dev_ = nullptr;
    uint8_t addr_ = 0;
    Config config_{};

    // Factory calibration constants, unique to each sensor (datasheet 4.2.2)
    uint16_t T1_ = 0; int16_t T2_ = 0, T3_ = 0;
    uint16_t P1_ = 0; int16_t P2_ = 0, P3_ = 0, P4_ = 0, P5_ = 0, P6_ = 0, P7_ = 0, P8_ = 0, P9_ = 0;
    uint8_t H1_ = 0, H3_ = 0; int16_t H2_ = 0, H4_ = 0, H5_ = 0; int8_t H6_ = 0;
};
