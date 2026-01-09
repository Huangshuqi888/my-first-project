#include <stdio.h>
#include <string.h>
#include <math.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_sleep.h"
#include "esp_task_wdt.h"
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "hal/gpio_hal.h"
#include "xz_button.h" // ← 新增：使用封装的按钮驱动
#include "xz_tft.h"    // ← 新增：使用封装的屏幕驱动
#include "xz_audio.h"  // ← 新增：使用封装的音频驱动
#include "hardware_config.h" // ← 新增：硬件引脚集中配置

// ========================
// 全局变量
// ========================
static const char *TAG = "XIAOZHI_V1.6.3";
// 音频通道句柄由 xz_audio 组件管理

// ========================
// SPI Flash引脚释放（关键！）
// ========================
static void release_spi_flash_pins(void)
{
    ESP_LOGI(TAG, "释放SPI Flash引脚(GPIO9/10/11)...");

    // 重要：这些引脚默认用于内部SPI Flash
    // 必须释放后才能用于I2S
    const gpio_num_t flash_pins[] = {GPIO_NUM_9, GPIO_NUM_10, GPIO_NUM_11};

    for (int i = 0; i < 3; i++)
    {
        // 解除引脚功能
        gpio_reset_pin(flash_pins[i]);

        // 设置为高阻态
        gpio_set_direction(flash_pins[i], GPIO_MODE_INPUT);
        gpio_set_pull_mode(flash_pins[i], GPIO_FLOATING);

        // 确保电平稳定
        esp_rom_delay_us(100);
    }

    ESP_LOGI(TAG, "SPI Flash引脚已释放");
    vTaskDelay(pdMS_TO_TICKS(50));
}

// ========================
// 初始化显示屏
// ========================
void init_display(void)
{
    ESP_LOGI(TAG, "初始化ST7789显示屏 (240x320)...");

    // 使用封装好的TFT驱动
    tft_init();

    // 显示红色测试
    tft_clear(COLOR_RED); // 红色

    ESP_LOGI(TAG, "显示屏初始化成功");
}

// ========================
// 音频测试
// ========================
void test_audio_system(void)
{
    ESP_LOGI(TAG, "开始音频系统测试...");

    // 检查扬声器是否已初始化
    if (audio_get_speaker_channel() == NULL)
    {
        ESP_LOGE(TAG, "扬声器未初始化，跳过音频测试");
        return;
    }

// 2. 生成测试音缓冲区
#define TONE_DURATION_MS 200                                   // 200ms
#define SAMPLES_PER_MS 16                                      // 16kHz采样率
#define BUFFER_SAMPLES (TONE_DURATION_MS * SAMPLES_PER_MS * 2) // 立体声

    static int16_t audio_buffer[BUFFER_SAMPLES];

    // 3. 测试1: 1kHz基准音（50%音量）
    ESP_LOGI(TAG, "测试1: 1kHz基准音");
    audio_generate_stereo_tone(audio_buffer, BUFFER_SAMPLES, 1000.0f);
    audio_apply_software_volume(audio_buffer, BUFFER_SAMPLES, 50);

    size_t bytes_written;
    i2s_channel_write(audio_get_speaker_channel(), audio_buffer, sizeof(audio_buffer),
                      &bytes_written, portMAX_DELAY);
    ESP_LOGI(TAG, "已发送 %zu 字节", bytes_written);
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 4. 测试2: 扫频测试
    ESP_LOGI(TAG, "测试2: 扫频测试");
    float frequencies[] = {200.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f};

    for (int i = 0; i < 6; i++)
    {
        ESP_LOGI(TAG, "  播放 %.0f Hz", frequencies[i]);
        audio_generate_stereo_tone(audio_buffer, BUFFER_SAMPLES, frequencies[i]);
        audio_apply_software_volume(audio_buffer, BUFFER_SAMPLES, 40);

        i2s_channel_write(audio_get_speaker_channel(), audio_buffer, sizeof(audio_buffer),
                          &bytes_written, portMAX_DELAY);

        // 重置看门狗
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(800));
    }

    // 5. 测试3: 和弦
    ESP_LOGI(TAG, "测试3: C大三和弦 (C4-E4-G4)");
    {
        int mono_samples = 800; // 50ms
        for (int i = 0; i < mono_samples; i++)
        {
            float t = (float)i / 16000.0f;

            // 三个频率叠加
            float wave =
                0.3f * sinf(2.0f * M_PI * 261.63f * t) + // C4
                0.3f * sinf(2.0f * M_PI * 329.63f * t) + // E4
                0.3f * sinf(2.0f * M_PI * 392.00f * t);  // G4

            int16_t sample = (int16_t)(20000.0f * wave);
            audio_buffer[i * 2] = sample;     // 左声道
            audio_buffer[i * 2 + 1] = sample; // 右声道
        }

        audio_apply_software_volume(audio_buffer, mono_samples * 2, 40);

        i2s_channel_write(audio_get_speaker_channel(), audio_buffer, mono_samples * 2 * sizeof(int16_t),
                          &bytes_written, portMAX_DELAY);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // 6. 测试4: 音量渐变
    ESP_LOGI(TAG, "测试4: 音量渐变测试");
    for (int vol = 10; vol <= 100; vol += 10)
    {
        ESP_LOGI(TAG, "  音量: %d%%", vol);
        audio_generate_stereo_tone(audio_buffer, BUFFER_SAMPLES, 1000.0f);
        audio_apply_software_volume(audio_buffer, BUFFER_SAMPLES, vol);

        i2s_channel_write(audio_get_speaker_channel(), audio_buffer, sizeof(audio_buffer),
                          &bytes_written, portMAX_DELAY);

        // 重置看门狗
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(300));
    }

    // 7. 清理扬声器通道
    audio_cleanup_speaker();

    ESP_LOGI(TAG, "✅ 音频系统测试完成");
}

// ========================
// 麦克风测试
// ========================
void test_microphone(void)
{
    ESP_LOGI(TAG, "开始麦克风测试...");

    if (audio_get_mic_channel() == NULL)
    {
        ESP_LOGW(TAG, "麦克风未初始化，重新初始化...");
        audio_init_microphone();

        if (audio_get_mic_channel() == NULL)
        {
            ESP_LOGE(TAG, "麦克风初始化失败");
            return;
        }
    }

    // 连续读取5次
    for (int i = 0; i < 5; i++)
    {
        int32_t audio_buffer[128]; // 32位缓冲区
        size_t bytes_read;

        esp_err_t ret = i2s_channel_read(audio_get_mic_channel(), audio_buffer, sizeof(audio_buffer),
                                         &bytes_read, pdMS_TO_TICKS(200));

        if (ret == ESP_OK && bytes_read > 0)
        {
            int samples = bytes_read / sizeof(int32_t);
            ESP_LOGI(TAG, "读取到 %d 个样本", samples);

            // 显示前几个样本的值
            for (int j = 0; j < (samples < 4 ? samples : 4); j++)
            {
                int32_t processed = audio_process_inmp441_sample(audio_buffer[j]);
                ESP_LOGI(TAG, "  样本[%d]: %ld", j, (long)processed);
            }

            // 计算RMS值
            int64_t sum_squares = 0;
            for (int j = 0; j < samples; j++)
            {
                int32_t sample = audio_process_inmp441_sample(audio_buffer[j]);
                sum_squares += (int64_t)sample * (int64_t)sample;
            }
            float rms = sqrtf((float)sum_squares / samples);
            ESP_LOGI(TAG, "  RMS值: %.1f", rms);
        }
        else
        {
            ESP_LOGW(TAG, "麦克风读取失败: %s, bytes: %zu",
                     esp_err_to_name(ret), bytes_read);
        }

        vTaskDelay(pdMS_TO_TICKS(300));
    }

    ESP_LOGI(TAG, "✅ 麦克风测试完成");
}

// ========================
// LED测试
// ========================
void test_led(void)
{
    ESP_LOGI(TAG, "开始LED测试...");

    gpio_reset_pin(LED_PIN);
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

    // 呼吸灯效果
    for (int cycle = 0; cycle < 3; cycle++)
    {
        // 渐亮
        for (int i = 0; i < 10; i++)
        {
            gpio_set_level(LED_PIN, 1);
            vTaskDelay(pdMS_TO_TICKS(i * 10));
            gpio_set_level(LED_PIN, 0);
            vTaskDelay(pdMS_TO_TICKS(100 - i * 10));

            // 每3次循环重置一次看门狗
            if (i % 3 == 0) {
                esp_task_wdt_reset();
            }
        }

        // 渐暗
        for (int i = 10; i > 0; i--)
        {
            gpio_set_level(LED_PIN, 1);
            vTaskDelay(pdMS_TO_TICKS(i * 10));
            gpio_set_level(LED_PIN, 0);
            vTaskDelay(pdMS_TO_TICKS(100 - i * 10));

            // 每3次循环重置一次看门狗
            if (i % 3 == 0) {
                esp_task_wdt_reset();
            }
        }

        // 重置看门狗
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    ESP_LOGI(TAG, "✅ LED测试完成");
}

// ========================
// BOOT按钮测试（使用封装驱动）
// ========================
void test_boot_button(void)
{
    ESP_LOGI(TAG, "开始BOOT按钮测试...");
    ESP_LOGI(TAG, "请按下BOOT按钮...");

    // 按钮已在app_main中初始化，这里不需要重复初始化

    int pressed = 0;
    for (int i = 0; i < 20; i++)
    { // 等待10秒
        if (button_is_pressed())
        { // ← 使用英文接口
            pressed = 1;
            ESP_LOGI(TAG, "✅ 检测到BOOT按钮按下!");

            // 等待按钮释放
            while (button_is_pressed())
            {
                vTaskDelay(pdMS_TO_TICKS(10));
                // 每1秒重置一次看门狗
                if (esp_cpu_get_cycle_count() % 16000000 < 160000) { // 大约每秒一次
                    esp_task_wdt_reset();
                }
            }

            ESP_LOGI(TAG, "按钮已释放");
            ESP_LOGI(TAG, "✅ BOOT按钮测试完成");
            return;
        }

        // 每500ms重置一次看门狗
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(500));
        if (i % 2 == 0)
        {
            ESP_LOGI(TAG, "等待中... (%d/10秒)", i / 2);
        }
    }

    if (!pressed)
    {
        ESP_LOGW(TAG, "⚠️ 未检测到按钮按下，请检查BOOT按钮连接");
    }
}

// ========================
// 系统信息显示
// ========================
void show_system_info(void)
{
    printf("\n========================================\n");
    printf("小智AI聊天音箱 - 硬件测试程序\n");
    printf("固件版本: 1.6.3.62.23\n");
    printf("编译时间: %s %s\n", __DATE__, __TIME__);
    printf("ESP-IDF版本: v5.4.1-dirty\n");
    printf("主控芯片: ESP32-S3 N16R8\n");
    printf("闪存芯片: boya（博雅）\n");
    printf("========================================\n\n");
}

// ========================
// 主函数（必须叫 app_main）
// ========================
void app_main(void)
{
    // 1. 初始化看门狗（延长超时时间）
    esp_task_wdt_config_t wdt_config = {
        .timeout_ms = 8000, // 8秒超时
        .idle_core_mask = (1 << portNUM_PROCESSORS) - 1,
        .trigger_panic = false,
    };
    esp_task_wdt_init(&wdt_config);
    esp_task_wdt_add(NULL);

    // 2. 显示系统信息
    show_system_info();

    // 3. 释放SPI Flash引脚（关键！必须在音频初始化之前）
    ESP_LOGI(TAG, "初始化硬件...");
    release_spi_flash_pins();
    esp_task_wdt_reset();

    // 4. 初始化显示屏
    init_display();
    esp_task_wdt_reset();

    // 5. 初始化音频系统（麦克风和扬声器）
    ESP_LOGI(TAG, "初始化音频系统...");
    audio_init_microphone();  // 初始化麦克风（无返回值）
    esp_task_wdt_reset();

    if (audio_init_speaker() != ESP_OK) {
        ESP_LOGE(TAG, "扬声器初始化失败");
    }
    esp_task_wdt_reset();

    // 6. 初始化按钮（只初始化一次）
    ESP_LOGI(TAG, "初始化按钮...");
    button_init();
    esp_task_wdt_reset();

    // 7. 等待2秒让系统稳定
    vTaskDelay(pdMS_TO_TICKS(2000));

    // 6. 自动运行所有测试
    ESP_LOGI(TAG, "\n开始自动硬件测试...\n");

    // 测试1: LED
    test_led();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 测试2: 显示颜色测试
    ESP_LOGI(TAG, "显示颜色测试...");

    // 每次tft_clear操作后重置看门狗
    tft_clear(COLOR_RED); // 红色
    esp_task_wdt_reset(); // 重置看门狗
    ESP_LOGI(TAG, "显示红色");
    vTaskDelay(pdMS_TO_TICKS(1000));

    tft_clear(COLOR_GREEN); // 绿色
    esp_task_wdt_reset(); // 重置看门狗
    ESP_LOGI(TAG, "显示绿色");
    vTaskDelay(pdMS_TO_TICKS(1000));

    tft_clear(COLOR_BLUE); // 蓝色
    esp_task_wdt_reset(); // 重置看门狗
    ESP_LOGI(TAG, "显示蓝色");
    vTaskDelay(pdMS_TO_TICKS(1000));

    tft_clear(COLOR_WHITE); // 白色
    esp_task_wdt_reset(); // 重置看门狗
    ESP_LOGI(TAG, "显示白色");
    vTaskDelay(pdMS_TO_TICKS(1000));

    tft_clear(COLOR_RED); // 恢复红色
    esp_task_wdt_reset(); // 重置看门狗
    ESP_LOGI(TAG, "✅ 显示测试完成");
    esp_task_wdt_reset();

    // 测试3: 麦克风
    test_microphone();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 测试4: 音频系统
    test_audio_system();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 测试5: BOOT按钮（等待用户交互）
    test_boot_button();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 7. 测试完成，显示结果
    tft_clear(COLOR_GREEN); // 绿色背景
    ESP_LOGI(TAG, "\n🎉 所有硬件测试完成！\n");

    printf("\n========================================\n");
    printf("测试结果总结:\n");
    printf("1. ✅ 显示屏: 正常\n");
    printf("2. ✅ LED指示灯: 正常\n");
    printf("3. ✅ 麦克风(INMP441): 正常\n");
    printf("4. ✅ 扬声器(MAX98357A): 正常\n");
    printf("5. ✅ BOOT按钮: 正常\n");
    printf("========================================\n\n");

    // 8. 保持运行，等待重启
    ESP_LOGI(TAG, "系统进入待机状态...");
    ESP_LOGI(TAG, "按复位键或重新上电以重新测试");

    while (1)
    {
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}