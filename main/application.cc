#include "application.h"
#include "board.h"
#include "display.h"
#include "system_info.h"
#include "ml307_ssl_transport.h"
#include "audio_codec.h"
#include "mqtt_protocol.h"
#include "websocket_protocol.h"
#include "font_awesome_symbols.h"
#include "iot/thing_manager.h"
#include "assets/zh/binary.h"
#include "wifi_station.h"
#include "esp_http_client.h"

#include <cstring>
#include <esp_log.h>
#include <cJSON.h>
#include <driver/gpio.h>
#include <arpa/inet.h>

#define TAG "Application"

static const char *const STATE_STRINGS[] = {
    "unknown",
    "starting",
    "configuring",
    "idle",
    "connecting",
    "listening",
    "speaking",
    "upgrading",
    "activating",
    "fatal_error",
    "invalid_state"};

Application::Application()
{
    event_group_ = xEventGroupCreate();
    background_task_ = new BackgroundTask(4096 * 8);

    // 注意：音乐客户端初始化已移至LateInitMusicClient方法
}

Application::~Application()
{
    if (background_task_ != nullptr)
    {
        delete background_task_;
    }
    vEventGroupDelete(event_group_);
}

// 延迟初始化音乐客户端
void Application::LateInitMusicClient()
{
    if (music_client_initialized_)
        return;

    // 等待WiFi连接
    int wait_count = 0;
    while (!WifiStation::GetInstance().IsConnected() && wait_count < 30)
    {
        vTaskDelay(1000 / portTICK_PERIOD_MS);
        wait_count++;
    }

    if (WifiStation::GetInstance().IsConnected())
    {
        ESP_LOGI(TAG, "🎵 WiFi已连接，初始化音乐客户端");
        music_client_init();
        music_client_initialized_ = true;
    }
    else
    {
        ESP_LOGW(TAG, "🎵 WiFi未连接，跳过音乐客户端初始化");
    }
}

// 实现音乐命令检查
bool Application::IsMusicCommand(const std::string &text)
{
    return music_client_is_music_command(text.c_str());
}

// 处理音乐命令
void Application::HandleMusicCommand(const std::string &text)
{
    ESP_LOGI(TAG, "处理音乐命令: %s", text.c_str());

    char *response = music_client_send_command(text.c_str());
    if (response)
    {
        ESP_LOGI(TAG, "音乐服务器响应: %s", response);

        // 解析响应，判断是否成功
        cJSON *root = cJSON_Parse(response);
        bool success = false;
        std::string message = "";
        std::string direct_url = "";

        cJSON *format_item = nullptr;

        if (root)
        {
            cJSON *success_item = cJSON_GetObjectItem(root, "success");
            cJSON *message_item = cJSON_GetObjectItem(root, "message");
            cJSON *direct_url_item = cJSON_GetObjectItem(root, "direct_url");
            format_item = cJSON_GetObjectItem(root, "format");

            if (success_item && cJSON_IsBool(success_item))
            {
                success = cJSON_IsTrue(success_item);
            }

            if (message_item && cJSON_IsString(message_item) && message_item->valuestring)
            {
                message = std::string(message_item->valuestring);
            }

            if (direct_url_item && cJSON_IsString(direct_url_item) && direct_url_item->valuestring)
            {
                direct_url = std::string(direct_url_item->valuestring);
            }

            cJSON_Delete(root);
        }

        // 构建明确的消息发送给大模型
        std::string ai_message;
        if (success)
        {
            // 成功播放音乐
            ai_message = "【音乐播放成功】已在本地曲库找到并开始播放：" + message + "。用户说：" + text;
            ESP_LOGI(TAG, "✅ 音乐播放成功: %s", message.c_str());

            // 播放音频流
            if (!direct_url.empty())
            {
                // 检查音频格式
                bool is_pcm = true; // 强制所有音乐都用PCM播放

                if (is_pcm)
                {
                    ESP_LOGI(TAG, "🎵 开始流式播放PCM音频: %s", direct_url.c_str());

                    // 启用音频输出
                    auto codec = Board::GetInstance().GetAudioCodec();
                    codec->EnableOutput(true);

                    // 设置解码采样率
                    SetDecodeSampleRate(16000);

                    // 流式播放PCM
                    background_task_->Schedule([this, direct_url]()
                                               { PlayPcmStream(direct_url); });
                }
                else
                {
                    ESP_LOGI(TAG, "🎵 开始播放opus音频流: %s", direct_url.c_str());

                    // 启用音频输出
                    auto codec = Board::GetInstance().GetAudioCodec();
                    codec->EnableOutput(true);

                    // 设置解码采样率
                    SetDecodeSampleRate(16000);

                    // 发送HTTP请求获取opus文件并播放
                    background_task_->Schedule([this, direct_url]()
                                               {
                        ESP_LOGI(TAG, "开始下载并播放opus文件: %s", direct_url.c_str());

                    // 检查网络连接状态
                    if (!WifiStation::GetInstance().IsConnected())
                    {
                        ESP_LOGE(TAG, "WiFi未连接，无法下载音频文件");
                        return;
                    }

                    // 等待网络稳定
                    vTaskDelay(pdMS_TO_TICKS(100));

                    // 定义HTTP事件处理器
                    auto http_event_handler = [](esp_http_client_event_t *evt) -> esp_err_t
                    {
                        switch (evt->event_id)
                        {
                        case HTTP_EVENT_ERROR:
                            ESP_LOGI(TAG, "HTTP_EVENT_ERROR");
                            break;
                        case HTTP_EVENT_ON_CONNECTED:
                            ESP_LOGI(TAG, "HTTP连接已建立");
                            break;
                        case HTTP_EVENT_HEADER_SENT:
                            // DEBUG级别，不需要在INFO级别记录
                            break;
                        case HTTP_EVENT_ON_HEADER:
                            // 只记录关键头部信息
                            if (evt->header_key && strcmp(evt->header_key, "Content-Type") == 0)
                            {
                                ESP_LOGI(TAG, "Content-Type: %s", evt->header_value);
                            }
                            else if (evt->header_key && strcmp(evt->header_key, "Content-Length") == 0)
                            {
                                ESP_LOGI(TAG, "Content-Length: %s bytes", evt->header_value);
                            }
                            break;
                        case HTTP_EVENT_ON_DATA:
                            // DEBUG级别，不在INFO级别记录每个数据包
                            ESP_LOGV(TAG, "收到数据包: %d bytes", evt->data_len);
                            // 收集数据到缓冲区
                            if (evt->data_len > 0 && evt->data)
                            {
                                Application *app = static_cast<Application *>(evt->user_data);
                                if (app)
                                {
                                    app->CollectHttpData(evt->data, evt->data_len);
                                }
                            }
                            break;
                        case HTTP_EVENT_ON_FINISH:
                            ESP_LOGI(TAG, "HTTP请求完成");
                            break;
                        case HTTP_EVENT_DISCONNECTED:
                            ESP_LOGI(TAG, "HTTP连接已断开");
                            break;
                        case HTTP_EVENT_REDIRECT:
                            ESP_LOGD(TAG, "HTTP重定向");
                            break;
                        }
                        return ESP_OK;
                    };

                    esp_http_client_config_t config = {};
                    config.url = direct_url.c_str();
                    config.method = HTTP_METHOD_GET;
                    config.timeout_ms = 30000;
                    config.buffer_size = 8192;
                    config.buffer_size_tx = 8192;
                    config.user_data = this;
                    config.event_handler = http_event_handler;
                    config.disable_auto_redirect = false;
                    config.max_redirection_count = 5;
                    config.transport_type = HTTP_TRANSPORT_OVER_TCP;
                    config.skip_cert_common_name_check = true;
                    config.keep_alive_enable = false; // 禁用keep-alive，避免连接复用问题
                    config.is_async = true;
                    config.use_global_ca_store = false;
                    config.crt_bundle_attach = NULL;

                    esp_http_client_handle_t client = esp_http_client_init(&config);
                    if (client == NULL)
                    {
                        ESP_LOGE(TAG, "无法创建HTTP客户端");
                        return;
                    }

                    ESP_LOGI(TAG, "HTTP客户端创建成功，准备执行请求");

                    // 清空HTTP数据缓冲区
                    http_data_buffer_.clear();
                    http_total_read_ = 0;

                    // 执行HTTP请求
                    esp_err_t err = esp_http_client_perform(client);
                    if (err != ESP_OK)
                    {
                        ESP_LOGE(TAG, "HTTP请求失败: %s", esp_err_to_name(err));
                        esp_http_client_cleanup(client);
                        return;
                    }

                    ESP_LOGI(TAG, "HTTP请求执行完成");

                    // 获取HTTP状态码
                    int status_code = esp_http_client_get_status_code(client);
                    ESP_LOGI(TAG, "HTTP状态码: %d", status_code);

                    if (status_code != 200)
                    {
                        ESP_LOGE(TAG, "HTTP请求失败，状态码: %d", status_code);
                        esp_http_client_cleanup(client);
                        return;
                    }

                    int content_length = esp_http_client_get_content_length(client);
                    ESP_LOGI(TAG, "opus文件大小: %d bytes", content_length);

                    if (content_length <= 0)
                    {
                        ESP_LOGE(TAG, "文件大小无效: %d", content_length);
                        esp_http_client_cleanup(client);
                        return;
                    }

                    ESP_LOGI(TAG, "已收集 %d bytes opus数据", http_total_read_);

                    // 将opus数据添加到解码队列
                    if (http_total_read_ > 0 && !http_data_buffer_.empty())
                    {
                        // 在移动之前记录大小
                        size_t data_size = http_data_buffer_.size();

                        // 验证Opus数据有效性
                        if (data_size < 8)
                        {
                            ESP_LOGE(TAG, "Opus数据太小，无效: %zu bytes", data_size);
                            http_data_buffer_.clear();
                            http_total_read_ = 0;
                            esp_http_client_cleanup(client);
                            return;
                        }

                        // 检查Opus魔数
                        const uint8_t *data = http_data_buffer_.data();
                        if (data[0] != 'O' || data[1] != 'g' || data[2] != 'g' || data[3] != 'S')
                        {
                            ESP_LOGE(TAG, "无效的Opus文件格式");
                            http_data_buffer_.clear();
                            http_total_read_ = 0;
                            esp_http_client_cleanup(client);
                            return;
                        }

                        // 解析Ogg Opus帧
                        std::vector<std::vector<uint8_t>> opus_frames;
                        if (!ParseOggOpusFrames(http_data_buffer_, opus_frames))
                        {
                            ESP_LOGE(TAG, "解析Ogg Opus帧失败");
                            http_data_buffer_.clear();
                            http_total_read_ = 0;
                            esp_http_client_cleanup(client);
                            return;
                        }

                        ESP_LOGI(TAG, "成功解析 %zu 个Opus帧", opus_frames.size());

                        // 将Opus帧分批添加到解码队列，避免一次性占用过多内存
                        const size_t max_frames_per_batch = 10; // 每批最多10帧
                        std::unique_lock<std::mutex> lock(mutex_);
                        is_music_data_ = true;
                        
                        for (size_t i = 0; i < opus_frames.size(); i += max_frames_per_batch)
                        {
                            size_t end_idx = std::min(i + max_frames_per_batch, opus_frames.size());
                            for (size_t j = i; j < end_idx; j++)
                            {
                                audio_decode_queue_.emplace_back(std::move(opus_frames[j]));
                            }
                            
                            // 每批帧处理后短暂延迟，让解码器有机会处理
                            if (end_idx < opus_frames.size())
                            {
                                lock.unlock();
                                vTaskDelay(pdMS_TO_TICKS(10));
                                lock.lock();
                            }
                        }
                        
                        ESP_LOGI(TAG, "已将 %zu 个Opus帧添加到解码队列", opus_frames.size());
                    }
                    else
                    {
                        ESP_LOGE(TAG, "没有收到任何opus数据");
                    }

                    esp_http_client_cleanup(client); });
                }
            }
            else
            {
                ESP_LOGW(TAG, "未找到音频URL");
            }
        }
        else
        {
            // 未找到音乐
            ai_message = "【音乐播放失败】在本地曲库中未找到相关歌曲：" + message + "。用户说：" + text;
            ESP_LOGI(TAG, "❌ 音乐播放失败: %s", message.c_str());
        }

        // 发送消息给大模型
        ESP_LOGI(TAG, "发送给大模型的消息: %s", ai_message.c_str());
        protocol_->SendCustomText(ai_message);

        // 通过TTS播报响应
        SendTtsResponse(response);

        free(response);
    }
}

// 发送TTS响应
void Application::SendTtsResponse(const std::string &text)
{
    // 构建TTS JSON消息
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "type", "tts");
    cJSON_AddStringToObject(root, "text", text.c_str());
    cJSON_AddStringToObject(root, "action", "play");

    char *json_str = cJSON_PrintUnformatted(root);
    if (json_str)
    {
        // 通过你的消息队列发送TTS请求
        // 例如：SendToMainQueue(json_str);
        ESP_LOGD(TAG, "发送TTS消息: %s", json_str);

        // 这里需要根据你的实际消息机制来发送
        // 如果使用 thing_manager，可能是：
        // thing_manager_->SendMessage(json_str);

        free(json_str);
    }

    cJSON_Delete(root);
}

void Application::CheckNewVersion()
{
    auto &board = Board::GetInstance();
    auto display = board.GetDisplay();
    // Check if there is a new firmware version available
    ota_.SetPostData(board.GetJson());

    while (true)
    {
        if (ota_.CheckVersion())
        {
            if (ota_.HasNewVersion())
            {
                Alert("OTA 升级", "正在升级系统", "happy", std::string(p3_upgrade_start, p3_upgrade_end - p3_upgrade_start));
                // Wait for the chat state to be idle
                do
                {
                    vTaskDelay(pdMS_TO_TICKS(3000));
                } while (GetDeviceState() != kDeviceStateIdle);

                // Use main task to do the upgrade, not cancelable
                Schedule([this, &board, display]()
                         {
                    SetDeviceState(kDeviceStateUpgrading);
                    
                    display->SetIcon(FONT_AWESOME_DOWNLOAD);
                    display->SetChatMessage("system", "新版本 " + ota_.GetFirmwareVersion());

                    board.SetPowerSaveMode(false);
#if CONFIG_USE_AUDIO_PROCESSING
                    wake_word_detect_.StopDetection();
#endif
                    // 预先关闭音频输出，避免升级过程有音频操作
                    auto codec = board.GetAudioCodec();
                    codec->EnableInput(false);
                    codec->EnableOutput(false);
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        audio_decode_queue_.clear();
                    }
                    background_task_->WaitForCompletion();
                    delete background_task_;
                    background_task_ = nullptr;
                    vTaskDelay(pdMS_TO_TICKS(1000));

                    ota_.StartUpgrade([display](int progress, size_t speed) {
                        char buffer[64];
                        snprintf(buffer, sizeof(buffer), "%d%% %zuKB/s", progress, speed / 1024);
                        display->SetChatMessage("system", buffer);
                    });

                    // If upgrade success, the device will reboot and never reach here
                    display->SetStatus("更新失败");
                    ESP_LOGI(TAG, "Firmware upgrade failed...");
                    vTaskDelay(pdMS_TO_TICKS(3000));
                    Reboot(); });
            }
            else
            {
                ota_.MarkCurrentVersionValid();
                display->ShowNotification("版本 " + ota_.GetCurrentVersion());

                // Check if the activation code is valid
                if (ota_.HasActivationCode())
                {
                    SetDeviceState(kDeviceStateActivating);
                    ShowActivationCode();
                }
                else
                {
                    SetDeviceState(kDeviceStateIdle);
                    display->SetChatMessage("system", "");
                    return;
                }
            }
        }

        // Check again in 60 seconds
        vTaskDelay(pdMS_TO_TICKS(60000));
    }
}

void Application::ShowActivationCode()
{
    auto &message = ota_.GetActivationMessage();
    auto &code = ota_.GetActivationCode();

    struct digit_sound
    {
        char digit;
        const char *sound_data_start;
        const char *sound_data_end;
    };
    digit_sound digit_sounds[] = {
        {'0', p3_0_start, p3_0_end},
        {'1', p3_1_start, p3_1_end},
        {'2', p3_2_start, p3_2_end},
        {'3', p3_3_start, p3_3_end},
        {'4', p3_4_start, p3_4_end},
        {'5', p3_5_start, p3_5_end},
        {'6', p3_6_start, p3_6_end},
        {'7', p3_7_start, p3_7_end},
        {'8', p3_8_start, p3_8_end},
        {'9', p3_9_start, p3_9_end},
    };
    std::string sound = std::string(p3_activation_start, p3_activation_end - p3_activation_start);
    for (const auto &digit : code)
    {
        auto it = std::find_if(digit_sounds, digit_sounds + sizeof(digit_sounds) / sizeof(digit_sound),
                               [digit](const digit_sound &ds)
                               { return ds.digit == digit; });
        if (it != digit_sounds + sizeof(digit_sounds) / sizeof(digit_sound))
        {
            sound += std::string(it->sound_data_start, it->sound_data_end - it->sound_data_start);
        }
    }
    Alert("激活设备", message, "happy", sound);
}

void Application::Alert(const std::string &status, const std::string &message, const std::string &emotion, const std::string &sound)
{
    ESP_LOGW(TAG, "Alert %s: %s [%s]", status.c_str(), message.c_str(), emotion.c_str());
    auto display = Board::GetInstance().GetDisplay();
    display->SetStatus(status);
    display->SetEmotion(emotion);
    display->SetChatMessage("system", message);
    if (!sound.empty())
    {
        PlayLocalFile(sound.data(), sound.size());
    }
}

void Application::PlayLocalFile(const char *data, size_t size)
{
    ESP_LOGI(TAG, "PlayLocalFile: %zu bytes", size);
    auto codec = Board::GetInstance().GetAudioCodec();
    codec->EnableOutput(true);
    SetDecodeSampleRate(16000);
    for (const char *p = data; p < data + size;)
    {
        auto p3 = (BinaryProtocol3 *)p;
        p += sizeof(BinaryProtocol3);

        auto payload_size = ntohs(p3->payload_size);
        std::vector<uint8_t> opus;
        opus.resize(payload_size);
        memcpy(opus.data(), p3->payload, payload_size);
        p += payload_size;

        std::lock_guard<std::mutex> lock(mutex_);
        is_music_data_ = false;
        audio_decode_queue_.emplace_back(std::move(opus));
    }
}

void Application::ToggleChatState()
{
    Schedule([this]()
             {
        if (device_state_ == kDeviceStateActivating) {
            Reboot();
            return;
        }

        if (!protocol_) {
            ESP_LOGE(TAG, "Protocol not initialized");
            return;
        }

        if (device_state_ == kDeviceStateIdle) {
            SetDeviceState(kDeviceStateConnecting);
            if (!protocol_->OpenAudioChannel()) {
                Alert("ERROR", "无法建立音频通道");
                SetDeviceState(kDeviceStateIdle);
                return;
            }

            keep_listening_ = true;
            protocol_->SendStartListening(kListeningModeAutoStop);
            SetDeviceState(kDeviceStateListening);
        } else if (device_state_ == kDeviceStateSpeaking) {
            AbortSpeaking(kAbortReasonNone);
        } else if (device_state_ == kDeviceStateListening) {
            protocol_->CloseAudioChannel();
        } });
}

void Application::StartListening()
{
    Schedule([this]()
             {
        if (device_state_ == kDeviceStateActivating) {
            Reboot();
            return;
        }

        if (!protocol_) {
            ESP_LOGE(TAG, "Protocol not initialized");
            return;
        }
        
        keep_listening_ = false;
        if (device_state_ == kDeviceStateIdle) {
            if (!protocol_->IsAudioChannelOpened()) {
                SetDeviceState(kDeviceStateConnecting);
                if (!protocol_->OpenAudioChannel()) {
                    SetDeviceState(kDeviceStateIdle);
                    Alert("ERROR", "无法建立音频通道");
                    return;
                }
            }
            protocol_->SendStartListening(kListeningModeManualStop);
            SetDeviceState(kDeviceStateListening);
        } else if (device_state_ == kDeviceStateSpeaking) {
            AbortSpeaking(kAbortReasonNone);
            protocol_->SendStartListening(kListeningModeManualStop);
            // FIXME: Wait for the speaker to empty the buffer
            vTaskDelay(pdMS_TO_TICKS(120));
            SetDeviceState(kDeviceStateListening);
        } });
}

void Application::StopListening()
{
    Schedule([this]()
             {
        if (device_state_ == kDeviceStateListening) {
            protocol_->SendStopListening();
            SetDeviceState(kDeviceStateIdle);
        } });
}

/// @brief
void Application::Start()
{
    auto &board = Board::GetInstance();
    SetDeviceState(kDeviceStateStarting);

    /* Setup the display */
    auto display = board.GetDisplay();

    /* Setup the audio codec */
    auto codec = board.GetAudioCodec();
    opus_decode_sample_rate_ = codec->output_sample_rate();
    opus_decoder_ = std::make_unique<OpusDecoderWrapper>(opus_decode_sample_rate_, 1, 20); // 使用20ms帧大小
    opus_encoder_ = std::make_unique<OpusEncoderWrapper>(16000, 1, OPUS_FRAME_DURATION_MS);
    // For ML307 boards, we use complexity 5 to save bandwidth
    // For other boards, we use complexity 3 to save CPU
    if (board.GetBoardType() == "ml307")
    {
        ESP_LOGI(TAG, "ML307 board detected, setting opus encoder complexity to 5");
        opus_encoder_->SetComplexity(5);
    }
    else
    {
        ESP_LOGI(TAG, "WiFi board detected, setting opus encoder complexity to 3");
        opus_encoder_->SetComplexity(3);
    }

    if (codec->input_sample_rate() != 16000)
    {
        input_resampler_.Configure(codec->input_sample_rate(), 16000);
        reference_resampler_.Configure(codec->input_sample_rate(), 16000);
    }
    codec->OnInputReady([this, codec]()
                        {
        BaseType_t higher_priority_task_woken = pdFALSE;
        xEventGroupSetBitsFromISR(event_group_, AUDIO_INPUT_READY_EVENT, &higher_priority_task_woken);
        return higher_priority_task_woken == pdTRUE; });
    codec->OnOutputReady([this]()
                         {
        BaseType_t higher_priority_task_woken = pdFALSE;
        xEventGroupSetBitsFromISR(event_group_, AUDIO_OUTPUT_READY_EVENT, &higher_priority_task_woken);
        return higher_priority_task_woken == pdTRUE; });

    // 确保音频输入被启用
    codec->Start();

    /* Start the main loop */
    xTaskCreate([](void *arg)
                {
        Application* app = (Application*)arg;
        app->MainLoop();
        vTaskDelete(NULL); }, "main_loop", 4096 * 2, this, 2, nullptr);

    /* Wait for the network to be ready */
    board.StartNetwork();

    // 延迟初始化音乐客户端
    LateInitMusicClient();

    // Initialize the protocol
    display->SetStatus("加载协议...");
#ifdef CONFIG_CONNECTION_TYPE_WEBSOCKET
    protocol_ = std::make_unique<WebsocketProtocol>();
#else
    protocol_ = std::make_unique<MqttProtocol>();
#endif
    protocol_->OnNetworkError([this](const std::string &message)
                              { Alert("ERROR", message); });
    protocol_->OnIncomingAudio([this](std::vector<uint8_t> &&data)
                               {
        std::lock_guard<std::mutex> lock(mutex_);
        if (device_state_ == kDeviceStateSpeaking) {
            is_music_data_ = false;
            audio_decode_queue_.emplace_back(std::move(data));
        } });
    protocol_->OnAudioChannelOpened([this, codec, &board]()
                                    {
        board.SetPowerSaveMode(false);
        if (protocol_->server_sample_rate() != codec->output_sample_rate()) {
            ESP_LOGW(TAG, "服务器的音频采样率 %d 与设备输出的采样率 %d 不一致，重采样后可能会失真",
                protocol_->server_sample_rate(), codec->output_sample_rate());
        }
        SetDecodeSampleRate(protocol_->server_sample_rate());
        // 物联网设备描述符
        last_iot_states_.clear();
        auto& thing_manager = iot::ThingManager::GetInstance();
        protocol_->SendIotDescriptors(thing_manager.GetDescriptorsJson()); });
    protocol_->OnAudioChannelClosed([this, &board]()
                                    {
        board.SetPowerSaveMode(true);
        Schedule([this]() {
            auto display = Board::GetInstance().GetDisplay();
            display->SetChatMessage("", "");
            SetDeviceState(kDeviceStateIdle);
        }); });
    protocol_->OnIncomingJson([this, display](const cJSON *root)
                              {
        // Parse JSON data
        auto type = cJSON_GetObjectItem(root, "type");

        if (strcmp(type->valuestring, "tts") == 0) {

            auto state = cJSON_GetObjectItem(root, "state");
            if (strcmp(state->valuestring, "start") == 0) {
                Schedule([this]() {
                    aborted_ = false;
                    if (device_state_ == kDeviceStateIdle || device_state_ == kDeviceStateListening) {
                        SetDeviceState(kDeviceStateSpeaking);
                    }
                });
            } else if (strcmp(state->valuestring, "stop") == 0) {
                Schedule([this]() {
                    if (device_state_ == kDeviceStateSpeaking) {
                        background_task_->WaitForCompletion();
                        if (keep_listening_) {
                            protocol_->SendStartListening(kListeningModeAutoStop);
                            SetDeviceState(kDeviceStateListening);
                        } else {
                            SetDeviceState(kDeviceStateIdle);
                        }
                    }
                });
            } else if (strcmp(state->valuestring, "sentence_start") == 0) {
                auto text = cJSON_GetObjectItem(root, "text");
                if (text != NULL) {
                    ESP_LOGI(TAG, "<< %s", text->valuestring);
                    Schedule([this, display, message = std::string(text->valuestring)]() {
                        display->SetChatMessage("assistant", message);
                    });
                }
            }
        } else if (strcmp(type->valuestring, "stt") == 0) {
            auto text = cJSON_GetObjectItem(root, "text");
            if (text != NULL) {
                ESP_LOGI(TAG, ">> %s", text->valuestring);
                std::string message = std::string(text->valuestring);
                
                // 先检查是否是音乐命令
                if (IsMusicCommand(message)) {
                    ESP_LOGI(TAG, "检测到音乐命令，优先处理");
                    HandleMusicCommand(message);

                    // 显示原始用户消息
                    Schedule([this, display, message]() {
                        display->SetChatMessage("user", message);
                    });
                } else {
                    // 原来的处理逻辑
                    Schedule([this, display, message]() {
                        display->SetChatMessage("user", message);
                    });
                }
            }
        } else if (strcmp(type->valuestring, "llm") == 0) {
            auto emotion = cJSON_GetObjectItem(root, "emotion");
            if (emotion != NULL) {
                Schedule([this, display, emotion_str = std::string(emotion->valuestring)]() {
                    display->SetEmotion(emotion_str);
                });
            }
        } else if (strcmp(type->valuestring, "iot") == 0) {
            auto commands = cJSON_GetObjectItem(root, "commands");
            if (commands != NULL) {
                auto& thing_manager = iot::ThingManager::GetInstance();
                for (int i = 0; i < cJSON_GetArraySize(commands); ++i) {
                    auto command = cJSON_GetArrayItem(commands, i);
                    thing_manager.Invoke(command);
                }
            }
        } });

    // Check for new firmware version or get the MQTT broker address
    ota_.SetCheckVersionUrl(CONFIG_OTA_VERSION_URL);
    ota_.SetHeader("Device-Id", SystemInfo::GetMacAddress().c_str());
    ota_.SetHeader("Client-Id", board.GetUuid());
    xTaskCreate([](void *arg)
                {
        Application* app = (Application*)arg;
        app->CheckNewVersion();
        vTaskDelete(NULL); }, "check_new_version", 4096 * 2, this, 1, nullptr);

#if CONFIG_USE_AUDIO_PROCESSING
    audio_processor_.Initialize(codec->input_channels(), codec->input_reference());
    audio_processor_.OnOutput([this](std::vector<int16_t> &&data)
                              { background_task_->Schedule([this, data = std::move(data)]() mutable
                                                           { opus_encoder_->Encode(std::move(data), [this](std::vector<uint8_t> &&opus)
                                                                                   { Schedule([this, opus = std::move(opus)]()
                                                                                              { protocol_->SendAudio(opus); }); }); }); });

    wake_word_detect_.Initialize(codec->input_channels(), codec->input_reference());
    wake_word_detect_.OnVadStateChange([this](bool speaking)
                                       { Schedule([this, speaking]()
                                                  {
            if (device_state_ == kDeviceStateListening) {
                if (speaking) {
                    voice_detected_ = true;
                } else {
                    voice_detected_ = false;
                }
                auto led = Board::GetInstance().GetLed();
                led->OnStateChanged();
            } }); });

    wake_word_detect_.OnWakeWordDetected([this](const std::string &wake_word)
                                         { Schedule([this, &wake_word]()
                                                    {
            if (device_state_ == kDeviceStateIdle) {
                SetDeviceState(kDeviceStateConnecting);
                wake_word_detect_.EncodeWakeWordData();

                if (!protocol_->OpenAudioChannel()) {
                    ESP_LOGE(TAG, "Failed to open audio channel");
                    SetDeviceState(kDeviceStateIdle);
                    wake_word_detect_.StartDetection();
                    return;
                }
                
                std::vector<uint8_t> opus;
                // Encode and send the wake word data to the server
                while (wake_word_detect_.GetWakeWordOpus(opus)) {
                    protocol_->SendAudio(opus);
                }
                // Set the chat state to wake word detected
                protocol_->SendWakeWordDetected(wake_word);
                ESP_LOGI(TAG, "Wake word detected: %s", wake_word.c_str());
                keep_listening_ = true;
                SetDeviceState(kDeviceStateListening);
            } else if (device_state_ == kDeviceStateSpeaking) {
                AbortSpeaking(kAbortReasonWakeWordDetected);
            }

            // Resume detection
            wake_word_detect_.StartDetection(); }); });
    wake_word_detect_.StartDetection();
#endif

    SetDeviceState(kDeviceStateIdle);
}

void Application::Schedule(std::function<void()> callback)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        main_tasks_.push_back(std::move(callback));
    }
    xEventGroupSetBits(event_group_, SCHEDULE_EVENT);
}

// The Main Loop controls the chat state and websocket connection
// If other tasks need to access the websocket or chat state,
// they should use Schedule to call this function
void Application::MainLoop()
{
    while (true)
    {
        auto bits = xEventGroupWaitBits(event_group_,
                                        SCHEDULE_EVENT | AUDIO_INPUT_READY_EVENT | AUDIO_OUTPUT_READY_EVENT,
                                        pdTRUE, pdFALSE, portMAX_DELAY);

        if (bits & AUDIO_INPUT_READY_EVENT)
        {
            InputAudio();
        }
        if (bits & AUDIO_OUTPUT_READY_EVENT)
        {
            OutputAudio();
        }
        if (bits & SCHEDULE_EVENT)
        {
            std::unique_lock<std::mutex> lock(mutex_);
            std::list<std::function<void()>> tasks = std::move(main_tasks_);
            lock.unlock();
            for (auto &task : tasks)
            {
                task();
            }
        }
    }
}

void Application::ResetDecoder()
{
    std::lock_guard<std::mutex> lock(mutex_);
    opus_decoder_->ResetState();
    audio_decode_queue_.clear();
    pcm_play_queue_.clear();
    last_output_time_ = std::chrono::steady_clock::now();
}

void Application::OutputAudio()
{
    auto now = std::chrono::steady_clock::now();
    auto codec = Board::GetInstance().GetAudioCodec();
    const int max_silence_seconds = 10;

    std::unique_lock<std::mutex> lock(mutex_);

    // 优先处理PCM数据（音乐播放）
    if (!pcm_play_queue_.empty())
    {
        last_output_time_ = now;
        auto pcm = std::move(pcm_play_queue_.front());
        pcm_play_queue_.pop_front();
        size_t queue_size = pcm_play_queue_.size();
        lock.unlock();

        // 直接输出PCM数据到I2S
        codec->OutputData(pcm);

        // 定期输出队列状态
        static int play_count = 0;
        if (++play_count % 100 == 0)
        {
            ESP_LOGI(TAG, "PCM播放: 队列大小=%zu, 每批样本数=%zu", queue_size, pcm.size());
        }
        return;
    }

    // 如果没有PCM数据，处理Opus数据
    if (audio_decode_queue_.empty())
    {
        // Disable the output if there is no audio data for a long time
        if (device_state_ == kDeviceStateIdle)
        {
            auto duration = std::chrono::duration_cast<std::chrono::seconds>(now - last_output_time_).count();
            if (duration > max_silence_seconds)
            {
                codec->EnableOutput(false);
            }
        }
        return;
    }

    if (device_state_ == kDeviceStateListening)
    {
        audio_decode_queue_.clear();
        return;
    }

    last_output_time_ = now;
    auto opus = std::move(audio_decode_queue_.front());
    audio_decode_queue_.pop_front();
    lock.unlock();

    background_task_->Schedule([this, codec, opus = std::move(opus)]() mutable
                               {
        if (aborted_) {
            return;
        }

        // 直接解码Opus帧（音乐和TTS数据都使用相同的解码方式）
        // 注意：音乐数据已经在下载时解析为Opus帧，这里直接解码即可
        std::vector<int16_t> pcm;
        if (!opus_decoder_->Decode(std::move(opus), pcm)) {
            ESP_LOGE(TAG, "解码Opus数据失败");
            return;
        }

        // Resample if the sample rate is different
        if (opus_decode_sample_rate_ != codec->output_sample_rate()) {
            int target_size = output_resampler_.GetOutputSamples(pcm.size());
            std::vector<int16_t> resampled(target_size);
            output_resampler_.Process(pcm.data(), pcm.size(), resampled.data());
            pcm = std::move(resampled);
        }

        codec->OutputData(pcm); });
}

void Application::InputAudio()
{
    static int input_count = 0;
    auto codec = Board::GetInstance().GetAudioCodec();
    std::vector<int16_t> data;
    if (!codec->InputData(data))
    {
        return;
    }

    input_count++;
    if (input_count % 100 == 0)
    { // 每100次输入输出一次日志
        // 计算音频数据的幅度
        int32_t sum = 0;
        for (size_t i = 0; i < data.size(); i++)
        {
            sum += abs(data[i]);
        }
        int32_t avg_amplitude = sum / data.size();
        ESP_LOGI(TAG, "InputAudio: #%d, samples: %d, sample_rate: %d, channels: %d, avg_amp: %d",
                 input_count, data.size(), codec->input_sample_rate(), codec->input_channels(), avg_amplitude);
    }

    if (codec->input_sample_rate() != 16000)
    {
        if (codec->input_channels() == 2)
        {
            auto mic_channel = std::vector<int16_t>(data.size() / 2);
            auto reference_channel = std::vector<int16_t>(data.size() / 2);
            for (size_t i = 0, j = 0; i < mic_channel.size(); ++i, j += 2)
            {
                mic_channel[i] = data[j];
                reference_channel[i] = data[j + 1];
            }
            auto resampled_mic = std::vector<int16_t>(input_resampler_.GetOutputSamples(mic_channel.size()));
            auto resampled_reference = std::vector<int16_t>(reference_resampler_.GetOutputSamples(reference_channel.size()));
            input_resampler_.Process(mic_channel.data(), mic_channel.size(), resampled_mic.data());
            reference_resampler_.Process(reference_channel.data(), reference_channel.size(), resampled_reference.data());
            data.resize(resampled_mic.size() + resampled_reference.size());
            for (size_t i = 0, j = 0; i < resampled_mic.size(); ++i, j += 2)
            {
                data[j] = resampled_mic[i];
                data[j + 1] = resampled_reference[i];
            }
        }
        else
        {
            auto resampled = std::vector<int16_t>(input_resampler_.GetOutputSamples(data.size()));
            input_resampler_.Process(data.data(), data.size(), resampled.data());
            data = std::move(resampled);
        }
    }

#if CONFIG_USE_AUDIO_PROCESSING
    if (audio_processor_.IsRunning())
    {
        audio_processor_.Input(data);
    }
    if (wake_word_detect_.IsDetectionRunning())
    {
        wake_word_detect_.Feed(data);
    }
#else
    if (device_state_ == kDeviceStateListening)
    {
        background_task_->Schedule([this, data = std::move(data)]() mutable
                                   { opus_encoder_->Encode(std::move(data), [this](std::vector<uint8_t> &&opus)
                                                           { Schedule([this, opus = std::move(opus)]()
                                                                      { protocol_->SendAudio(opus); }); }); });
    }
#endif
}

void Application::AbortSpeaking(AbortReason reason)
{
    ESP_LOGI(TAG, "Abort speaking");
    aborted_ = true;
    protocol_->SendAbortSpeaking(reason);
}

void Application::SetDeviceState(DeviceState state)
{
    if (device_state_ == state)
    {
        return;
    }

    device_state_ = state;
    ESP_LOGI(TAG, "STATE: %s", STATE_STRINGS[device_state_]);
    // The state is changed, wait for all background tasks to finish
    background_task_->WaitForCompletion();
    // 监控I2S状态
    MonitorAudioState();

    auto &board = Board::GetInstance();
    auto codec = board.GetAudioCodec();
    auto display = board.GetDisplay();
    auto led = board.GetLed();
    led->OnStateChanged();
    switch (state)
    {
    case kDeviceStateUnknown:
    case kDeviceStateIdle:
        display->SetStatus("待命");
        display->SetEmotion("neutral");
#ifdef CONFIG_USE_AUDIO_PROCESSING
        audio_processor_.Start();
        codec->EnableInput(true);
#endif
        break;
    case kDeviceStateConnecting:
        display->SetStatus("连接中...");
        break;
    case kDeviceStateListening:
        display->SetStatus("聆听中...");
        display->SetEmotion("neutral");
        ResetDecoder();
        opus_encoder_->ResetState();
#if CONFIG_USE_AUDIO_PROCESSING
        audio_processor_.Start();
#endif
        UpdateIotStates();
        break;
    case kDeviceStateSpeaking:
        display->SetStatus("说话中...");
        ResetDecoder();
        codec->EnableOutput(true);
#if CONFIG_USE_AUDIO_PROCESSING
        audio_processor_.Stop();
#endif
        break;
    default:
        // Do nothing
        break;
    }
}

void Application::SetDecodeSampleRate(int sample_rate, int channels)
{
    if (opus_decode_sample_rate_ == sample_rate)
    {
        return;
    }

    opus_decode_sample_rate_ = sample_rate;
    opus_decoder_.reset();
    opus_decoder_ = std::make_unique<OpusDecoderWrapper>(opus_decode_sample_rate_, channels, 20); // 使用20ms帧大小

    auto codec = Board::GetInstance().GetAudioCodec();
    if (opus_decode_sample_rate_ != codec->output_sample_rate())
    {
        ESP_LOGI(TAG, "Resampling audio from %d to %d", opus_decode_sample_rate_, codec->output_sample_rate());
        output_resampler_.Configure(opus_decode_sample_rate_, codec->output_sample_rate());
    }
}

void Application::UpdateIotStates()
{
    auto &thing_manager = iot::ThingManager::GetInstance();
    auto states = thing_manager.GetStatesJson();
    if (states != last_iot_states_)
    {
        last_iot_states_ = states;
        protocol_->SendIotStates(states);
    }
}

void Application::CollectHttpData(const void *data, size_t len)
{
    if (!data || len == 0)
    {
        return;
    }

    const uint8_t *byte_data = static_cast<const uint8_t *>(data);

    // 检查缓冲区大小限制（最大10MB）
    const size_t MAX_BUFFER_SIZE = 10 * 1024 * 1024;
    size_t old_size = http_data_buffer_.size();

    if (old_size + len > MAX_BUFFER_SIZE)
    {
        ESP_LOGE(TAG, "HTTP数据缓冲区超出限制: %zu + %zu > %zu", old_size, len, MAX_BUFFER_SIZE);
        return;
    }

    // 检查可用内存
    size_t free_heap = esp_get_free_heap_size();
    size_t required_memory = old_size + len;

    if (free_heap < required_memory + 1024 * 1024) // 保留至少1MB的空闲内存
    {
        ESP_LOGE(TAG, "内存不足，无法扩展缓冲区。可用: %zu bytes, 需要: %zu bytes", free_heap, required_memory);
        return;
    }

    // 扩展缓冲区
    try
    {
        http_data_buffer_.resize(old_size + len);
    }
    catch (const std::bad_alloc &e)
    {
        ESP_LOGE(TAG, "内存分配失败: %s", e.what());
        return;
    }

    // 复制数据
    memcpy(http_data_buffer_.data() + old_size, byte_data, len);
    http_total_read_ += len;

    ESP_LOGD(TAG, "已收集HTTP数据: %d bytes, 总计: %d bytes", len, http_total_read_);
}

bool Application::ParseOggOpusFrames(const std::vector<uint8_t> &ogg_data, std::vector<std::vector<uint8_t>> &opus_frames)
{
    const uint8_t *data = ogg_data.data();
    size_t size = ogg_data.size();
    size_t pos = 0;
    bool found_audio = false;
    bool parsed_header = false;

    ESP_LOGI(TAG, "开始解析Ogg数据，大小: %zu bytes", size);

    // 跳过Ogg头部
    while (pos < size)
    {
        // 检查Ogg页面头部魔数
        if (pos + 27 > size)
        {
            ESP_LOGE(TAG, "Ogg页面头部不完整，pos=%zu, size=%zu", pos, size);
            return false;
        }

        if (memcmp(data + pos, "OggS", 4) != 0)
        {
            ESP_LOGE(TAG, "无效的Ogg页面头部，pos=%zu", pos);
            return false;
        }

        // 读取页面类型
        uint8_t header_type = data[pos + 5];
        ESP_LOGD(TAG, "Ogg页面类型: 0x%02x, pos=%zu", header_type, pos);

        // 读取页面序号
        uint32_t page_sequence = *(uint32_t *)(data + pos + 18);
        ESP_LOGD(TAG, "Ogg页面序号: %u", page_sequence);

        // 读取页面段数
        uint8_t page_segments = data[pos + 26];

        // 跳过头部
        pos += 27;

        if (pos + page_segments > size)
        {
            ESP_LOGE(TAG, "Ogg页面段表不完整，pos=%zu, page_segments=%d", pos, page_segments);
            return false;
        }

        // 计算数据总长度
        size_t page_data_size = 0;
        for (int i = 0; i < page_segments; i++)
        {
            page_data_size += data[pos + i];
        }
        ESP_LOGD(TAG, "Ogg页面数据大小: %zu bytes", page_data_size);

        // 跳过段表
        pos += page_segments;

        if (pos + page_data_size > size)
        {
            ESP_LOGE(TAG, "Ogg页面数据不完整，pos=%zu, page_data_size=%zu", pos, page_data_size);
            return false;
        }

        // 跳过Opus头部和注释页面
        if (header_type & 0x02)
        {
            // 开始页面（包含Opus头部）
            ESP_LOGI(TAG, "跳过Opus头部页面，大小: %zu bytes", page_data_size);

            // 解析Opus头部获取采样率
            if (!parsed_header && page_data_size >= 19)
            {
                // Opus头部格式：
                // "OpusHead" (8 bytes)
                // version (1 byte)
                // channels (1 byte)
                // preskip (2 bytes, little endian)
                // sample_rate (4 bytes, little endian)
                // output_gain (2 bytes, little endian)
                // mapping_family (1 byte)

                const uint8_t *opus_header = data + pos;
                if (memcmp(opus_header, "OpusHead", 8) == 0)
                {
                    uint32_t sample_rate = *(uint32_t *)(opus_header + 12);
                    ESP_LOGI(TAG, "检测到Opus采样率: %u Hz", sample_rate);

                    // 更新解码器采样率
                    SetDecodeSampleRate(sample_rate);
                    parsed_header = true;
                }
            }

            pos += page_data_size;
            continue;
        }

        // 跳过注释页面
        if (header_type & 0x04)
        {
            ESP_LOGI(TAG, "跳过Opus注释页面，大小: %zu bytes", page_data_size);
            pos += page_data_size;
            continue;
        }

        // 提取Opus帧数据
        // Ogg页面可能包含多个Opus帧，需要根据段表分割
        if (page_data_size > 0)
        {
            size_t frame_start = pos;
            size_t frame_pos = pos;

            // 回到段表位置
            size_t seg_table_pos = pos - page_segments;

            // 遍历段表，提取每个Opus帧
            for (int i = 0; i < page_segments; i++)
            {
                uint8_t seg_size = data[seg_table_pos + i];
                frame_pos += seg_size;

                // 当段值 < 255 时，表示当前帧结束
                if (seg_size < 255)
                {
                    size_t frame_size = frame_pos - frame_start;

                    // 跳过太小的帧（可能是填充数据）
                    if (frame_size >= 3)
                    {
                        uint8_t frame_header = data[frame_start];

                        // 跳过包含 "Opus" 字符串的残留头部数据
                        if (memcmp(data + frame_start, "Opus", 4) != 0)
                        {
                            std::vector<uint8_t> frame(data + frame_start, data + frame_pos);
                            opus_frames.push_back(std::move(frame));
                            found_audio = true;
                            ESP_LOGD(TAG, "添加Opus帧，大小: %zu bytes, 头部: 0x%02x", frame_size, frame_header);

                            // 只打印前5个帧的详细信息
                            if (opus_frames.size() <= 5)
                            {
                                ESP_LOGI(TAG, "帧%zu: 大小=%zu, 头部=0x%02x%02x%02x",
                                         opus_frames.size(), frame_size,
                                         frame_header,
                                         frame_size > 1 ? data[frame_start + 1] : 0,
                                         frame_size > 2 ? data[frame_start + 2] : 0);
                            }
                        }
                        else
                        {
                            ESP_LOGW(TAG, "跳过无效帧，大小: %zu, 头部: 0x%02x", frame_size, frame_header);
                        }
                    }

                    // 开始新的帧
                    frame_start = frame_pos;
                }
            }

            // 添加最后一个帧
            if (frame_pos - frame_start > 0)
            {
                size_t frame_size = frame_pos - frame_start;
                uint8_t frame_header = data[frame_start];

                // 跳过无效帧（不是Opus帧）
                if (frame_size >= 3 &&
                    memcmp(data + frame_start, "Opus", 4) != 0)
                {
                    std::vector<uint8_t> frame(data + frame_start, data + frame_pos);
                    opus_frames.push_back(std::move(frame));
                    found_audio = true;
                    ESP_LOGD(TAG, "添加Opus帧，大小: %zu bytes", frame_size);
                }
                else
                {
                    ESP_LOGW(TAG, "跳过最后一个无效帧，大小: %zu, 头部: 0x%02x", frame_size, frame_header);
                }
            }
        }

        pos += page_data_size;
    }

    if (found_audio)
    {
        ESP_LOGI(TAG, "成功解析 %zu 个Opus帧", opus_frames.size());
        return true;
    }
    else
    {
        ESP_LOGE(TAG, "未找到任何Opus音频帧");
        return false;
    }
}

void Application::Reboot()
{
    ESP_LOGI(TAG, "Rebooting...");
    esp_restart();
}

void Application::MonitorAudioState()
{
    auto &board = Board::GetInstance();
    auto codec = board.GetAudioCodec();
    ESP_LOGI(TAG, "AUDIO_MONITOR: 输出状态: %s, 输入状态: %s",
             codec->IsOutputEnabled() ? "开" : "关",
             codec->IsInputEnabled() ? "开" : "关");
}

void Application::WritePcmToI2S(const uint8_t *data, size_t len)
{
    auto &board = Board::GetInstance();
    auto codec = board.GetAudioCodec();

    // 播放音乐时强制启用输出
    if (!codec->IsOutputEnabled())
    {
        codec->EnableOutput(true);
    }

    // 将PCM数据转换为int16_t数组
    int samples = len / sizeof(int16_t);
    const int16_t *pcm_data = reinterpret_cast<const int16_t *>(data);

    // 将数据放入队列，在OutputAudio中播放
    std::vector<int16_t> pcm_chunk(pcm_data, pcm_data + samples);

    std::unique_lock<std::mutex> lock(mutex_);

    // 限制队列大小，防止数据积压
    if (pcm_play_queue_.size() >= MAX_PCM_QUEUE_SIZE)
    {
        // 队列已满，丢弃最旧的数据
        pcm_play_queue_.pop_front();
        ESP_LOGW(TAG, "PCM队列已满，丢弃最旧的数据");
    }

    pcm_play_queue_.push_back(std::move(pcm_chunk));
    size_t queue_size = pcm_play_queue_.size();
    lock.unlock();

    // 通知OutputAudio任务有数据可播放
    xEventGroupSetBits(event_group_, AUDIO_OUTPUT_READY_EVENT);

    // 定期输出队列状态
    static int write_count = 0;
    if (++write_count % 50 == 0)
    {
        ESP_LOGI(TAG, "PCM写入: 队列大小=%zu, 样本数=%d", queue_size, samples);
    }
}

void Application::PlayPcmStream(const std::string &url)
{
    ESP_LOGI(TAG, "开始流式播放PCM: %s", url.c_str());

    // 检查网络连接状态
    if (!WifiStation::GetInstance().IsConnected())
    {
        ESP_LOGE(TAG, "WiFi未连接，无法下载PCM文件");
        return;
    }

    // 等待网络稳定
    vTaskDelay(pdMS_TO_TICKS(100));

    // 定义HTTP事件处理器
    auto http_event_handler = [](esp_http_client_event_t *evt) -> esp_err_t
    {
        switch (evt->event_id)
        {
        case HTTP_EVENT_ERROR:
            ESP_LOGI(TAG, "HTTP_EVENT_ERROR");
            break;
        case HTTP_EVENT_ON_CONNECTED:
            ESP_LOGI(TAG, "HTTP连接已建立");
            break;
        case HTTP_EVENT_HEADER_SENT:
            break;
        case HTTP_EVENT_ON_HEADER:
            // 记录关键头部信息
            if (evt->header_key && strcmp(evt->header_key, "Content-Type") == 0)
            {
                ESP_LOGI(TAG, "Content-Type: %s", evt->header_value);
            }
            else if (evt->header_key && strcmp(evt->header_key, "Content-Length") == 0)
            {
                ESP_LOGI(TAG, "Content-Length: %s bytes", evt->header_value);
            }
            else if (evt->header_key && strcmp(evt->header_key, "X-Sample-Rate") == 0)
            {
                ESP_LOGI(TAG, "Sample-Rate: %s Hz", evt->header_value);
            }
            break;
        case HTTP_EVENT_ON_DATA:
            // 直接将PCM数据写入I2S，不保存到内存
            if (evt->data_len > 0 && evt->data)
            {
                Application *app = static_cast<Application *>(evt->user_data);
                if (app)
                {
                    app->WritePcmToI2S(static_cast<const uint8_t *>(evt->data), evt->data_len);
                }
            }
            break;
        case HTTP_EVENT_ON_FINISH:
            ESP_LOGI(TAG, "PCM流式播放完成");
            break;
        case HTTP_EVENT_DISCONNECTED:
            ESP_LOGI(TAG, "HTTP连接已断开");
            break;
        case HTTP_EVENT_REDIRECT:
            ESP_LOGD(TAG, "HTTP重定向");
            break;
        }
        return ESP_OK;
    };

    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = 30000;
    config.buffer_size = 4096;
    config.buffer_size_tx = 4096;
    config.user_data = this;
    config.event_handler = http_event_handler;
    config.disable_auto_redirect = false;
    config.max_redirection_count = 5;
    config.transport_type = HTTP_TRANSPORT_OVER_TCP;
    config.skip_cert_common_name_check = true;
    config.keep_alive_enable = false;
    config.is_async = true;
    config.use_global_ca_store = false;
    config.crt_bundle_attach = NULL;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL)
    {
        ESP_LOGE(TAG, "无法创建HTTP客户端");
        return;
    }

    ESP_LOGI(TAG, "HTTP客户端创建成功，准备执行请求");

    // 执行HTTP请求
    esp_err_t err = esp_http_client_perform(client);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "HTTP请求失败: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return;
    }

    ESP_LOGI(TAG, "HTTP请求执行完成");

    // 获取HTTP状态码
    int status_code = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "HTTP状态码: %d", status_code);

    if (status_code != 200)
    {
        ESP_LOGE(TAG, "HTTP请求失败，状态码: %d", status_code);
        esp_http_client_cleanup(client);
        return;
    }

    esp_http_client_cleanup(client);
}