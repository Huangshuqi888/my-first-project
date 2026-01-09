#include "watchdog.h"
#include <esp_log.h>

// 看门狗实现
void Watchdog::Initialize(int timeout_seconds) {
    ESP_LOGI("Watchdog", "初始化看门狗，超时时间: %d秒", timeout_seconds);

    // 使用ESP-IDF 5.5的新API
    esp_task_wdt_config_t twdt_config = {
        .timeout_ms = timeout_seconds * 1000,
        .idle_core_mask = 0,  // 所有核心
        .trigger_panic = true
    };

    ESP_ERROR_CHECK(esp_task_wdt_init(&twdt_config));
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
}

void Watchdog::Feed() {
    esp_task_wdt_reset();
}

void Watchdog::InitializeForTask(TaskHandle_t task_handle, int timeout_seconds) {
    ESP_LOGI("Watchdog", "为任务添加看门狗，超时时间: %d秒", timeout_seconds);

    // 使用ESP-IDF 5.5的新API
    esp_task_wdt_config_t twdt_config = {
        .timeout_ms = timeout_seconds * 1000,
        .idle_core_mask = 0,  // 所有核心
        .trigger_panic = true
    };

    ESP_ERROR_CHECK(esp_task_wdt_init(&twdt_config));
    ESP_ERROR_CHECK(esp_task_wdt_add(task_handle));
}
