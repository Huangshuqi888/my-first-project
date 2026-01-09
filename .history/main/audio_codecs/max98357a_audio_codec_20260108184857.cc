#include "max98357a_audio_codec.h"

#include <esp_log.h>
#include <driver/i2s_std.h>
#include <driver/gpio.h>

#define TAG "Max98357aAudioCodec"

Max98357aAudioCodec::Max98357aAudioCodec(int input_sample_rate, int output_sample_rate,
                                         gpio_num_t spk_bclk, gpio_num_t spk_ws, gpio_num_t spk_dout,
                                         gpio_num_t mic_sck, gpio_num_t mic_ws, gpio_num_t mic_din)
{
    duplex_ = false;
    input_sample_rate_ = input_sample_rate;
    output_sample_rate_ = output_sample_rate;

    // Create a new channel for speaker (MAX98357A)
    i2s_chan_config_t chan_cfg = {
        .id = (i2s_port_t)0,
        .role = I2S_ROLE_MASTER,
        .dma_desc_num = 6,
        .dma_frame_num = 240,
        .auto_clear_after_cb = true,
        .auto_clear_before_cb = false,
        .intr_priority = 0,
    };
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_handle_, nullptr));

    i2s_std_config_t std_cfg = {
        .clk_cfg = {
            .sample_rate_hz = (uint32_t)output_sample_rate_,
            .clk_src = I2S_CLK_SRC_DEFAULT,
            .mclk_multiple = I2S_MCLK_MULTIPLE_256,
#ifdef I2S_HW_VERSION_2
            .ext_clk_freq_hz = 0,
#endif
        },
        .slot_cfg = {.data_bit_width = I2S_DATA_BIT_WIDTH_16BIT, // MAX98357A使用16位数据
                     .slot_bit_width = I2S_SLOT_BIT_WIDTH_AUTO,
                     .slot_mode = I2S_SLOT_MODE_STEREO,    // MAX98357A是立体声放大器
                     .slot_mask = I2S_STD_SLOT_BOTH,       // 使用左右声道
                     .ws_width = I2S_DATA_BIT_WIDTH_32BIT, // 立体声需要32位WS宽度
                     .ws_pol = false,
                     .bit_shift = true,
#ifdef I2S_HW_VERSION_2
                     .left_align = true,
                     .big_endian = false,
                     .bit_order_lsb = false
#endif
        },
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, // MAX98357A不需要MCLK
                     .bclk = spk_bclk,
                     .ws = spk_ws,
                     .dout = spk_dout,
                     .din = I2S_GPIO_UNUSED,
                     .invert_flags = {.mclk_inv = false, .bclk_inv = false, .ws_inv = false}}};
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_handle_, &std_cfg));

    // Create a new channel for MIC (INMP441)
    chan_cfg.id = (i2s_port_t)1;
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, nullptr, &rx_handle_));

    // INMP441是单声道麦克风，需要重新设置完整的clk_cfg配置
    std_cfg.clk_cfg.sample_rate_hz = (uint32_t)input_sample_rate_;
    std_cfg.clk_cfg.clk_src = I2S_CLK_SRC_DEFAULT;
    std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
#ifdef I2S_HW_VERSION_2
    std_cfg.clk_cfg.ext_clk_freq_hz = 0;
#endif
    // INMP441是单声道麦克风，需要重新设置完整的slot_cfg配置
    std_cfg.slot_cfg.data_bit_width = I2S_DATA_BIT_WIDTH_16BIT;
    std_cfg.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;
    std_cfg.slot_cfg.slot_mode = I2S_SLOT_MODE_MONO;
    std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    std_cfg.slot_cfg.ws_width = I2S_DATA_BIT_WIDTH_16BIT; // INMP441使用16位WS宽度
    std_cfg.slot_cfg.ws_pol = true;                       // INMP441需要WS极性反转
    std_cfg.slot_cfg.bit_shift = false;                   // INMP441不需要位位移
    std_cfg.gpio_cfg.bclk = mic_sck;
    std_cfg.gpio_cfg.ws = mic_ws;
    std_cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    std_cfg.gpio_cfg.din = mic_din;
    esp_err_t ret = i2s_channel_init_std_mode(rx_handle_, &std_cfg);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to initialize I2S RX channel: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "I2S RX config: bclk=%d, ws=%d, din=%d, sample_rate=%d, slot_mode=%d",
                 mic_sck, mic_ws, mic_din, input_sample_rate_, I2S_SLOT_MODE_MONO);
    }
    else
    {
        ESP_LOGI(TAG, "MAX98357A and INMP441 channels created");
        ESP_LOGI(TAG, "I2S RX config: bclk=%d, ws=%d, din=%d, sample_rate=%d, slot_mode=%d",
                 mic_sck, mic_ws, mic_din, input_sample_rate_, I2S_SLOT_MODE_MONO);
    }
}

Max98357aAudioCodec::~Max98357aAudioCodec()
{
    if (rx_handle_ != nullptr)
    {
        ESP_ERROR_CHECK(i2s_channel_disable(rx_handle_));
    }
    if (tx_handle_ != nullptr)
    {
        ESP_ERROR_CHECK(i2s_channel_disable(tx_handle_));
    }
}

int Max98357aAudioCodec::Read(int16_t *dest, int samples)
{
    static int read_count = 0;
    size_t bytes_read;
    esp_err_t ret = i2s_channel_read(rx_handle_, dest, samples * sizeof(int16_t), &bytes_read, portMAX_DELAY);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "i2s_read failed: %d", ret);
        return 0;
    }

    read_count++;
    if (read_count % 100 == 0)
    {
        // 检查数据是否全是0
        bool all_zero = true;
        int32_t sum = 0;
        for (size_t i = 0; i < bytes_read / sizeof(int16_t); i++)
        {
            if (dest[i] != 0)
            {
                all_zero = false;
            }
            sum += abs(dest[i]);
        }
        int32_t avg_amplitude = sum / (bytes_read / sizeof(int16_t));
        ESP_LOGI(TAG, "Read: #%d, samples=%d, all_zero=%d, avg_amplitude=%d",
                 read_count, bytes_read / sizeof(int16_t), all_zero, avg_amplitude);
    }

    return bytes_read / sizeof(int16_t);
}

int Max98357aAudioCodec::Write(const int16_t *data, int samples)
{
    // 对于立体声MAX98357A，我们需要复制单声道数据到左右声道
    int16_t *stereo_data = (int16_t *)malloc(samples * 2 * sizeof(int16_t));
    if (stereo_data == nullptr)
    {
        ESP_LOGE(TAG, "Failed to allocate memory for stereo data");
        return 0;
    }

    // 将单声道数据复制到左右声道并应用音量调整
    for (int i = 0; i < samples; i++)
    {
        // 应用音量调整
        int32_t adjusted_sample = (int32_t)(data[i] * output_volume_scale_);

        // 限制在16位范围内
        if (adjusted_sample > 32767)
            adjusted_sample = 32767;
        if (adjusted_sample < -32768)
            adjusted_sample = -32768;

        stereo_data[i * 2] = (int16_t)adjusted_sample;     // 左声道
        stereo_data[i * 2 + 1] = (int16_t)adjusted_sample; // 右声道
    }

    size_t bytes_written;
    esp_err_t ret = i2s_channel_write(tx_handle_, stereo_data, samples * 2 * sizeof(int16_t), &bytes_written, portMAX_DELAY);
    free(stereo_data);

    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "i2s_write failed: %d", ret);
        return 0;
    }
    return bytes_written / sizeof(int16_t);
}

void Max98357aAudioCodec::SetOutputVolume(int volume)
{
    // MAX98357A没有音量控制，音量控制通常在软件中完成
    ESP_LOGI(TAG, "Setting software volume to %d", volume);

    // 限制音量范围在0-100
    if (volume < 0)
        volume = 0;
    if (volume > 100)
        volume = 100;

    // 将音量转换为0.0-1.0的比例
    output_volume_scale_ = (float)volume / 100.0f;

    // 更新基类的音量值
    output_volume_ = volume;

    ESP_LOGI(TAG, "Software volume scale set to %.2f", output_volume_scale_);
}

void Max98357aAudioCodec::EnableInput(bool enable)
{
    ESP_LOGI(TAG, "=== ENABLE INPUT: %s ===", enable ? "ON" : "OFF");

    // 移除这个检查，因为硬件状态可能和软件状态不同步
    // if (enable == input_enabled_) {
    //     return;
    // }

    if (enable)
    {
        if (rx_handle_ != nullptr)
        {
            // 如果通道已经启用，先禁用它
            if (input_enabled_)
            {
                i2s_channel_disable(rx_handle_);
                vTaskDelay(pdMS_TO_TICKS(50)); // 短暂延迟
            }

            esp_err_t ret = i2s_channel_enable(rx_handle_);
            if (ret == ESP_OK || ret == ESP_ERR_INVALID_STATE)
            {
                ESP_LOGI(TAG, "✅ I2S输入通道启用成功");

                // 验证麦克风真的有数据
                if (VerifyMicrophoneWorking())
                {
                    input_enabled_ = true;
                    ESP_LOGI(TAG, "✅ 麦克风验证通过，输入已启用");
                }
                else
                {
                    ESP_LOGE(TAG, "❌ 麦克风无数据输出");
                }
            }
            else
            {
                ESP_LOGE(TAG, "❌ 启用失败: %s", esp_err_to_name(ret));
            }
        }
    }
    else
    {
        // 禁用逻辑
        if (rx_handle_ != nullptr && input_enabled_)
        {
            esp_err_t ret = i2s_channel_disable(rx_handle_);
            if (ret == ESP_OK || ret == ESP_ERR_INVALID_STATE)
            {
                input_enabled_ = false;
                ESP_LOGI(TAG, "Microphone input DISABLED");
            }
            else
            {
                ESP_LOGE(TAG, "Failed to disable input: %s", esp_err_to_name(ret));
            }
        }
    }
}

bool Max98357aAudioCodec::VerifyMicrophoneWorking()
{
    int16_t buffer[160];
    size_t bytes_read;

    // 尝试读取3次
    for (int i = 0; i < 3; i++)
    {
        esp_err_t ret = i2s_channel_read(rx_handle_, buffer, sizeof(buffer),
                                         &bytes_read, 100);
        if (ret == ESP_OK && bytes_read > 0)
        {
            ESP_LOGI(TAG, "验证成功：读取到 %d 字节", bytes_read);

            // 检查数据是否全是0
            bool all_zero = true;
            int32_t sum = 0;
            for (size_t j = 0; j < bytes_read / sizeof(int16_t); j++)
            {
                if (buffer[j] != 0)
                {
                    all_zero = false;
                }
                sum += abs(buffer[j]);
            }
            int32_t avg_amplitude = sum / (bytes_read / sizeof(int16_t));
            ESP_LOGI(TAG, "麦克风数据检查: all_zero=%d, avg_amplitude=%d", all_zero, avg_amplitude);

            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    return false;
}

void Max98357aAudioCodec::EnableOutput(bool enable)
{
    // 检查是否需要改变状态
    if (enable == output_enabled_)
    {
        return;
    }

    if (enable)
    {
        // 检查通道是否已经启用，避免重复启用
        if (tx_handle_ != nullptr)
        {
            esp_err_t ret = i2s_channel_enable(tx_handle_);
            if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE)
            {
                ESP_LOGE(TAG, "Failed to enable output channel: %s", esp_err_to_name(ret));
                return; // 如果启用失败，不更新标志位
            }
        }
    }
    else
    {
        if (tx_handle_ != nullptr)
        {
            ESP_ERROR_CHECK(i2s_channel_disable(tx_handle_));
        }
    }

    // 更新标志位
    output_enabled_ = enable;
    ESP_LOGI(TAG, "Set output enable to %s", enable ? "true" : "false");
}
