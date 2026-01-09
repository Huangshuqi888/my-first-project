#include "error_handler.h"
#include "application.h"
#include "board.h"

// 尝试恢复函数的具体实现
void attempt_recovery(const char* operation, esp_err_t err) {
    ESP_LOGI("ErrorHandler", "尝试恢复操作: %s (错误: %s)", operation, esp_err_to_name(err));

    // 根据不同的错误类型尝试不同的恢复策略
    switch(err) {
        case ESP_ERR_NO_MEM:
            // 内存不足，尝试释放一些缓存
            ESP_LOGI("ErrorHandler", "内存不足，尝试释放缓存");
            // 这里可以添加具体的内存释放逻辑
            break;

        case ESP_ERR_TIMEOUT:
            // 超时错误，尝试重置相关组件
            ESP_LOGI("ErrorHandler", "操作超时，尝试重置相关组件");
            // 这里可以添加具体的重置逻辑
            break;

        case ESP_ERR_NOT_FOUND:
            // 资源未找到，尝试重新初始化
            ESP_LOGI("ErrorHandler", "资源未找到，尝试重新初始化");
            // 这里可以添加具体的重新初始化逻辑
            break;

        default:
            // 其他错误，记录并继续
            ESP_LOGW("ErrorHandler", "未处理的错误类型: %s", esp_err_to_name(err));
            break;
    }

    // 如果是严重错误，可能需要重启系统
    if (err == ESP_FAIL) {
        ESP_LOGW("ErrorHandler", "严重错误，准备重启系统");
        // 保存当前状态
        auto& app = Application::GetInstance();
        app.SaveStateBeforeReboot();

        // 延迟重启，给状态保存一些时间
        vTaskDelay(pdMS_TO_TICKS(1000));

        esp_restart();
    }
}
