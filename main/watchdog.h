#ifndef _WATCHDOG_H_
#define _WATCHDOG_H_

#include <esp_task_wdt.h>
#include <esp_log.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 看门狗管理器，防止系统死锁
class Watchdog {
public:
    static void Initialize(int timeout_seconds = 10);
    static void Feed();
    static void InitializeForTask(TaskHandle_t task_handle, int timeout_seconds = 10);
};

// 简化的看门狗喂狗宏
#define WATCHDOG_FEED() Watchdog::Feed()

#endif // _WATCHDOG_H_
