// main.cpp: starting point for an ESP-IDF project in C++.
//
// ESP-IDF calls app_main() once at boot. Unlike Arduino there is no loop():
// you start FreeRTOS tasks, and each task runs its own infinite loop.

#include <cstdio>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_flash.h"
#include "driver/gpio.h"

static const char msg[] = "Hello, World"; // Part B: const string
int counter = 1; // Part B: Global variable

// Part C: 50kb array
// static const uint8_t table[50000] = {1};
static uint8_t table[50000] = {0};

static const char *TAG = "app";  // shows up in front of every log line

// ---- Example task: replace this with your own work ------------------------
static void heartbeat_task(void *arg) {
    int count = 0;
    while (true) {
        ESP_LOGI(TAG, "heartbeat %d", count++);
        vTaskDelay(pdMS_TO_TICKS(1000));  // sleep 1 s; never busy-wait in a task
    }
}

// ---- Prints what the chip has, handy for checking a new board -------------
static void print_board_info() {
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_size = 0;
    esp_flash_get_size(nullptr, &flash_size);

    ESP_LOGI(TAG, "Chip: ESP32-S3 rev v%d.%d, %d cores", chip.revision / 100,
             chip.revision % 100, chip.cores);
    ESP_LOGI(TAG, "Flash: %lu MB", flash_size / (1024 * 1024));
    ESP_LOGI(TAG, "PSRAM: %u KB free",
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
    ESP_LOGI(TAG, "Internal RAM: %u KB free",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
}

static void stack_test_task(void* arg) {
    printf("start:          %u bytes unused\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));

    volatile uint8_t buf[5000];
    buf[0] = 1;
    // for(int i=0;i<5000; i++) {
    //     buf[i] = i;
    // }

    printf("after buffer: %u bytes unused\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));

    vTaskDelete(nullptr);
}

extern "C" void app_main() {
    print_board_info();

    // xTaskCreate(function, name, stack size in bytes, argument, priority, handle)
    xTaskCreate(heartbeat_task, "heartbeat", 4096, nullptr, 5, nullptr);

    // ---------------------------------------------
    // Part B:
    int local = 3; // Part B: Local
    char* heap_buf = (char* )malloc(1000); // Part B: heap
    char* psram_buf = (char*)heap_caps_malloc(1000, MALLOC_CAP_SPIRAM); // Part B: PSRAM
    
    printf("const string    : %p\n", (void *)msg);
    printf("global          : %p\n", (void *)&counter);
    printf("local           : %p\n", (void *)&local);
    printf("heap            : %p\n", (void *)heap_buf);
    printf("PSRAM           : %p\n", (void *)psram_buf);
    printf("function        : %p\n", (void *)app_main);
    // ---------------------------------------------

    // ---------------------------------------------
    // Part c:
    printf("table at %p, table[0] = %d\n", (void*)table, table[0]);
    // ---------------------------------------------
    
    // ---------------------------------------------
    // Part D:
    // Part D (crashes on purpose): xTaskCreate(stack_test_task, "stack_test", 4096, nullptr, 5, nullptr);
    // ---------------------------------------------

    // app_main can return; the tasks it started keep running.
}
