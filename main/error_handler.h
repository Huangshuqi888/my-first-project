#ifndef _ERROR_HANDLER_H_
#define _ERROR_HANDLER_H_

#include <esp_log.h>
#include <esp_err.h>

// 更细致的错误处理函数，避免直接重启
#define SAFE_CHECK(expr, msg) do { \
    esp_err_t err = (expr); \
    if (err != ESP_OK) { \
        ESP_LOGE("ErrorHandler", "%s failed: %s (%s:%d)", msg, esp_err_to_name(err), __FILE__, __LINE__); \
        return err; \
    } \
} while(0)

// 尝试恢复函数，可以在具体实现中定义
extern void attempt_recovery(const char* operation, esp_err_t err);

#endif // _ERROR_HANDLER_H_
