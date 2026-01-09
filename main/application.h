#ifndef _APPLICATION_H_
#define _APPLICATION_H_

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>

#include <string>
#include <mutex>
#include <list>

#include <opus_encoder.h>
#include <opus_decoder.h>
#include <opus_resampler.h>

#include "protocol.h"
#include "ota.h"
#include "background_task.h"
#include "music_server_client.h"

#if CONFIG_USE_AUDIO_PROCESSING
#include "wake_word_detect.h"
#include "audio_processor.h"
#endif

#define SCHEDULE_EVENT (1 << 0)
#define AUDIO_INPUT_READY_EVENT (1 << 1)
#define AUDIO_OUTPUT_READY_EVENT (1 << 2)

enum DeviceState {
    kDeviceStateUnknown,
    kDeviceStateStarting,
    kDeviceStateWifiConfiguring,
    kDeviceStateIdle,
    kDeviceStateConnecting,
    kDeviceStateListening,
    kDeviceStateSpeaking,
    kDeviceStateUpgrading,
    kDeviceStateActivating,
    kDeviceStateFatalError
};

#define OPUS_FRAME_DURATION_MS 60

class Application {
public:
    static Application& GetInstance() {
        static Application instance;
        return instance;
    }
    // 删除拷贝构造函数和赋值运算符
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    void Start();
    DeviceState GetDeviceState() const { return device_state_; }
    bool IsVoiceDetected() const { return voice_detected_; }
    void Schedule(std::function<void()> callback);
    void SetDeviceState(DeviceState state);
    void Alert(const std::string& status, const std::string& message, const std::string& emotion = "", const std::string& sound = "");
    void AbortSpeaking(AbortReason reason);
    void ToggleChatState();
    void StartListening();
    void StopListening();
    void UpdateIotStates();
    void Reboot();
    void LateInitMusicClient();
    void HandleMusicCommand(const std::string& text);
    void HandleMusicControlCommand(const std::string& text);
    void MonitorAudioState();

private:
    Application();
    ~Application();

    // 新增音乐控制相关
    bool is_music_command_ = false;
    bool music_client_initialized_ = false;

    // 新增私有方法
    bool IsMusicCommand(const std::string& text);
    bool IsMusicControlCommand(const std::string& text);
    void SendTtsResponse(const std::string& text);
    bool IsNetworkStable();
    void HandleMusicCommandWithRetry(const std::string& text, int max_retries);
    void CollectHttpData(const void* data, size_t len);
    bool ParseOggOpusFrames(const std::vector<uint8_t>& ogg_data, std::vector<std::vector<uint8_t>>& opus_frames);
    void PlayPcmStream(const std::string& url);
    void WritePcmToI2S(const uint8_t* data, size_t len);

#if CONFIG_USE_AUDIO_PROCESSING
    WakeWordDetect wake_word_detect_;
    AudioProcessor audio_processor_;
#endif
    Ota ota_;
    std::mutex mutex_;
    std::list<std::function<void()>> main_tasks_;
    std::unique_ptr<Protocol> protocol_;
    EventGroupHandle_t event_group_;
    volatile DeviceState device_state_ = kDeviceStateUnknown;
    bool keep_listening_ = false;
    bool aborted_ = false;
    bool voice_detected_ = false;
    std::string last_iot_states_;

    // Audio encode / decode
    BackgroundTask* background_task_ = nullptr;
    std::chrono::steady_clock::time_point last_output_time_;
    std::list<std::vector<uint8_t>> audio_decode_queue_;
    std::list<std::vector<int16_t>> pcm_play_queue_;
    static const size_t MAX_PCM_QUEUE_SIZE = 50;  // 限制PCM队列大小，防止积压

    // HTTP数据缓冲区
    std::vector<uint8_t> http_data_buffer_;
    size_t http_total_read_ = 0;
    bool is_music_data_ = false;
    bool pcm_download_paused_ = false;  // PCM下载暂停标志

    std::unique_ptr<OpusEncoderWrapper> opus_encoder_;
    std::unique_ptr<OpusDecoderWrapper> opus_decoder_;

    int opus_decode_sample_rate_ = -1;
    int opus_decode_channels_ = 1;
    OpusResampler input_resampler_;
    OpusResampler reference_resampler_;
    OpusResampler output_resampler_;

    void MainLoop();
    void InputAudio();
    void OutputAudio();
    void ResetDecoder();
    void SetDecodeSampleRate(int sample_rate, int channels = 1);
    void CheckNewVersion();
    void ShowActivationCode();

    void PlayLocalFile(const char* data, size_t size);
};

#endif // _APPLICATION_H_
