#ifndef _MAX98357A_AUDIO_CODEC_H
#define _MAX98357A_AUDIO_CODEC_H

#include "audio_codec.h"

#include <driver/gpio.h>

class Max98357aAudioCodec : public AudioCodec {
private:
    virtual int Read(int16_t* dest, int samples) override;
    virtual int Write(const int16_t* data, int samples) override;
    
    // 软件音量控制
    float output_volume_scale_ = 0.5f;  // 默认音量比例

public:
    Max98357aAudioCodec(int input_sample_rate, int output_sample_rate, 
                        gpio_num_t spk_bclk, gpio_num_t spk_ws, gpio_num_t spk_dout,
                        gpio_num_t mic_sck, gpio_num_t mic_ws, gpio_num_t mic_din);
    virtual ~Max98357aAudioCodec();

    virtual void SetOutputVolume(int volume) override;
    virtual void EnableInput(bool enable) override;
    virtual void EnableOutput(bool enable) override;
    
    bool VerifyMicrophoneWorking();
};

#endif // _MAX98357A_AUDIO_CODEC_H
