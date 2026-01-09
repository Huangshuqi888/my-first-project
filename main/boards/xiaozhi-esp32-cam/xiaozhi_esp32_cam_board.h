
#ifndef XIAOZHI_ESP32_CAM_BOARD_H
#define XIAOZHI_ESP32_CAM_BOARD_H

#include "wifi_board.h"
#include "audio_codecs/max98357a_audio_codec.h"
#include "display/lcd_display.h"
#include "led/single_led.h"

class XiaozhiEsp32CamBoard : public WifiBoard {
public:
    XiaozhiEsp32CamBoard();
    ~XiaozhiEsp32CamBoard();

    virtual std::string GetBoardType() override { return "xiaozhi-esp32-cam"; }
    virtual AudioCodec* GetAudioCodec() override { return &audio_codec_; }
    virtual Display* GetDisplay() override { return &display_; }
    virtual Led* GetLed() override { return &led_; }

private:
    Max98357aAudioCodec audio_codec_;
    LcdDisplay display_;
    SingleLed led_;
};

#endif
