// main.cpp: starting point for an ESP-IDF project in C++.
//
// ESP-IDF calls app_main() once at boot. Unlike Arduino there is no loop():
// you start FreeRTOS tasks, and each task runs its own infinite loop.

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <numeric>
#include <type_traits>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2c_types.h"
#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/projdefs.h"
#include "freertos/task.h"

#include "bme280/bme280.h"
#include "hal/i2c_types.h"
#include "xtensa/corebits.h"

static const char *TAG = "app"; // shows up in front of every log line

constexpr gpio_num_t SDA_PIN = GPIO_NUM_8;
constexpr gpio_num_t SCL_PIN = GPIO_NUM_9;

// BME280 operating ranges
constexpr float MAX_TEMP_C = 60.0f, MIN_TEMP_C = -40.0f;
constexpr float MAX_HUM = 100.0f, MIN_HUM = 0.0f;
constexpr float MAX_PRES = 1100.0f, MIN_PRES = 300.0f;

// 4 Readings must be the same in order to be a stuck sensor reading
constexpr size_t STUCK_LIMIT = 4;

// Lab01 B: Part D
struct TempHistory {
    static constexpr size_t SIZE = 60;
    float temps[SIZE];
    size_t head = 0;
    size_t count = 0;

    void push(float t);       // store, move head, grow count
    void print_stats() const; // min / max / avg over count
};

void TempHistory::push(float t) {
    temps[head] = t;
    head = (head + 1) % SIZE;
    if (count < SIZE) count++;
}

void TempHistory::print_stats() const {
    if (count == 0) return;

    float min = *std::min_element(temps, temps + count);
    float max = *std::max_element(temps, temps + count);
    float avg =  std::accumulate(temps, temps + count, 0.0f) / count;
 
    printf("Address of static array %p\n", (void *)temps);

    ESP_LOGI(TAG, "Last %u: min: %.1f F | max %.1f F | avg: %.1f F", count, min, max, avg);
}

// ---- Example task: replace this with your own work ------------------------
static void heartbeat_task(void *arg) {
    int count = 0;
    while (true) {
        ESP_LOGI(TAG, "heartbeat %d", count++);
        vTaskDelay(pdMS_TO_TICKS(1000)); // sleep 1 s; never busy-wait in a task
    }
}

static bool same_reading(const Bme280Reading &a, const Bme280Reading &b) {
    if ((a.temperature_c == b.temperature_c) && (a.humidity_pct == b.humidity_pct) &&
        (a.pressure_hpa == b.pressure_hpa))
        return true;

    return false;
}

static bool reading_is_plausible(const Bme280Reading &r) {
    if (r.temperature_c > MAX_TEMP_C || r.temperature_c < MIN_TEMP_C) {
        ESP_LOGI(TAG, "Invalid temperature (not withing operating range)");
        return false;
    } else if (r.humidity_pct > MAX_HUM || r.humidity_pct < MIN_HUM) {
        ESP_LOGI(TAG, "Invalid humidity(not withing operating range)");
        return false;
    } else if (r.pressure_hpa > MAX_PRES || r.pressure_hpa < MIN_PRES) {
        ESP_LOGI(TAG, "Invalid pressure (not withing operating range)");
        return false;
    }

    return true;
}

static void sensor_task(void *arg) {
    Bme280 &sensor = *static_cast<Bme280 *>(arg);
    Bme280Reading reading;

    static TempHistory history;

    size_t ok_count = 0, err_count = 0, good_readings_count = 0;

    Bme280Reading prev_reading = {};
    size_t same_read_count = 0;

    while (true) {
        esp_err_t err = sensor.read(reading);
        if (err != ESP_OK) {
            err_count++;
            good_readings_count = 0;
            ESP_LOGW(TAG, "Read failed: %s (ok %u err %u)", esp_err_to_name(err), ok_count,
                     err_count);
        } else {
            ok_count++;
            if (reading_is_plausible(reading)) {
                good_readings_count++;
                float temp_f = reading.temperature_c * 9.0f / 5.0f + 32.0f;
                ESP_LOGI(
                    TAG,
                    "Temperature: %.1f F | Humidity: %.2f %% | Pressure: %.1f hPa (ok %u err %u)",
                    temp_f, reading.humidity_pct, reading.pressure_hpa, ok_count, err_count);
                if (same_reading(prev_reading, reading)) {
                    same_read_count++;
                } else {
                    same_read_count = 0;
                    history.push(temp_f);
                }

                if (good_readings_count % 10 == 0) {
                    history.print_stats();
                    ESP_LOGI(TAG, "Bytes unused: %u", uxTaskGetStackHighWaterMark(nullptr));
                }

                if (same_read_count == STUCK_LIMIT) {
                    good_readings_count = 0;
                    ESP_LOGW(TAG, "Pass 4 readings have been the same, reading is stuck. Trying to "
                                  "reconfigure sensor.");
                    esp_err_t err = sensor.configure(Bme280::Config{});
                    if (err != ESP_OK) {
                        err_count++;
                        ESP_LOGW(TAG, "Configure failed: %s (ok %u err %u)", esp_err_to_name(err),
                                 ok_count, err_count);
                    } else {
                        ESP_LOGI(TAG, "Successfully reconfigured.");
                    }
                }
            }
            prev_reading = reading;
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// ---- Prints what the chip has, handy for checking a new board -------------
static void print_board_info() {
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_size = 0;
    esp_flash_get_size(nullptr, &flash_size);

    ESP_LOGI(TAG, "Chip: ESP32-S3 rev v%d.%d, %d cores", chip.revision / 100, chip.revision % 100,
             chip.cores);
    ESP_LOGI(TAG, "Flash: %lu MB", flash_size / (1024 * 1024));
    ESP_LOGI(TAG, "PSRAM: %u KB free", heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    ESP_LOGI(TAG, "Internal RAM: %u KB free", heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
}

extern "C" void app_main() {
    // Setup the program's bus
    i2c_master_bus_config_t bus_config = {};
    bus_config.i2c_port = I2C_NUM_0;
    bus_config.sda_io_num = SDA_PIN;
    bus_config.scl_io_num = SCL_PIN;
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.glitch_ignore_cnt = 7;
    bus_config.flags.enable_internal_pullup = true;

    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));

    static Bme280 sensor;
    esp_err_t err = sensor.begin(bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BME280 not found (%s). Check wiring", esp_err_to_name(err));
        return;
    }

    print_board_info();

    // xTaskCreate(function, name, stack size in bytes, argument, priority, handle)
    xTaskCreate(heartbeat_task, "heartbeat", 4096, nullptr, 5, nullptr);

    // Part A:
    xTaskCreate(sensor_task, "sensortask", 4096, &sensor, 5, nullptr);

    // app_main can return; the tasks it started keep running.
}
