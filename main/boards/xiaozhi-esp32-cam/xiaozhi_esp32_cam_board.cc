
#include "xiaozhi_esp32_cam_board.h"
#include "hardware_config.h"
#include "audio_codecs/max98357a_audio_codec.h"
#include "display/lcd_display.h"
#include "led/single_led.h"
#include "button.h"
#include "common/i2c_device.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/i2c.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_camera.h"

#define TAG "XIAOZHI_ESP32_CAM"

static const i2c_config_t i2c_conf = {
    .mode = I2C_MODE_MASTER,
    .sda_io_num = DISPLAY_MOSI_PIN,
    .scl_io_num = DISPLAY_CLK_PIN,
    .sda_pullup_en = GPIO_PULLUP_ENABLE,
    .scl_pullup_en = GPIO_PULLUP_ENABLE,
    .master.clk_speed = 100000
};

XiaozhiEsp32CamBoard::XiaozhiEsp32CamBoard() : audio_codec_(
        AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
        AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT,
        AUDIO_I2S_MIC_GPIO_SCK, AUDIO_I2S_MIC_GPIO_WS, AUDIO_I2S_MIC_GPIO_DIN),
                                            display_(nullptr, nullptr, 
                                                   DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT,
                                                   DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y,
                                                   DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY,
                                                   DisplayFonts{
                                                       .text_font = &font_awesome_16_4,
                                                       .icon_font = &font_awesome_16_4,
                                                       .emoji_font = &font_awesome_30_4
                                                   }),
                                            led_(BUILTIN_LED_GPIO) {
    // 初始化I2C
    ESP_ERROR_CHECK(i2c_param_config(I2C_NUM_0, &i2c_conf));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_NUM_0, i2c_conf.mode, 0, 0, 0));

    // 初始化SPI
    spi_bus_config_t buscfg = {
        .mosi_io_num = DISPLAY_MOSI_PIN,
        .miso_io_num = -1,
        .sclk_io_num = DISPLAY_CLK_PIN,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * 2 + 8
    };
    spi_bus_config_t buscfg_audio = {
        .mosi_io_num = AUDIO_I2S_SPK_GPIO_DOUT,
        .miso_io_num = -1,
        .sclk_io_num = AUDIO_I2S_SPK_GPIO_BCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 1024
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg_audio, SPI_DMA_CH_AUTO));

    // 初始化按钮
    button_init(BOOT_BUTTON_GPIO);
    button_init(TOUCH_BUTTON_GPIO);
    button_init(VOLUME_UP_BUTTON_GPIO);
    button_init(VOLUME_DOWN_BUTTON_GPIO);

    // 初始化摄像头
    camera_config_t camera_config = CAMERA_CONFIG;
    esp_err_t err = esp_camera_init(&camera_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Camera Init Failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Camera Init Success");
        
        // 获取摄像头传感器
        sensor_t *s = esp_camera_sensor_get();
        if (s) {
            // 设置摄像头参数
            s->set_framesize(s, FRAMESIZE_UXGA);  // 1600x1200
            s->set_quality(s, 12);                // JPEG质量
            s->set_brightness(s, 0);              // 亮度
            s->set_contrast(s, 0);                // 对比度
            s->set_saturation(s, 0);              // 饱和度
            s->set_special_effect(s, 0);           // 特效
            s->set_whitebal(s, 1);                 // 白平衡开启
            s->set_awb_gain(s, 1);                 // 自动白平衡增益
            s->set_wb_mode(s, 0);                  // 白平衡模式
            s->set_exposure_ctrl(s, 1);            // 曝光控制
            s->set_aec2(s, 0);                     // 自动曝光控制
            s->set_ae_level(s, 0);                 // 曝光级别
            s->set_aec_value(s, 300);              // 曝光值
            s->set_gain_ctrl(s, 1);                // 增益控制
            s->set_agc_gain(s, 0);                 // 自动增益控制
            s->set_gainceiling(s, GAINCEILING_2X); // 增益上限
            s->set_bpc(s, 0);                      // 坏点消除
            s->set_wpc(s, 1);                      // 白点消除
            s->set_raw_gma(s, 1);                  // 原始伽马
            s->set_lenc(s, 1);                     // 镜头校正
            s->set_hmirror(s, 0);                  // 水平镜像
            s->set_vflip(s, 0);                    // 垂直翻转
            s->set_dcw(s, 1);                      // DCW
            s->set_colorbar(s, 0);                 // 颜色条测试模式
        }
    }
}

XiaozhiEsp32CamBoard::~XiaozhiEsp32CamBoard() {
    // 释放摄像头资源
    esp_camera_deinit();
    
    i2c_driver_delete(I2C_NUM_0);
    spi_bus_free(SPI2_HOST);
    spi_bus_free(SPI3_HOST);
}

DECLARE_BOARD(XiaozhiEsp32CamBoard);
