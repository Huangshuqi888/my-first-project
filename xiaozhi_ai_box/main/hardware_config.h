
// 小智AI音箱 - 硬件引脚配置
// 所有硬件引脚的集中定义

#ifndef _HARDWARE_CONFIG_H_
#define _HARDWARE_CONFIG_H_

#include "driver/gpio.h"

// LED引脚
#define LED_PIN GPIO_NUM_2 // 状态LED

// TFT显示屏引脚
#define TFT_MOSI_PIN GPIO_NUM_47 // 屏幕SDA/数据
#define TFT_SCLK_PIN GPIO_NUM_21 // 屏幕SCL/时钟
#define TFT_CS_PIN   GPIO_NUM_41 // 屏幕片选
#define TFT_DC_PIN   GPIO_NUM_40 // 屏幕数据/命令
#define TFT_RST_PIN  GPIO_NUM_45 // 屏幕复位
#define TFT_BL_PIN   GPIO_NUM_42 // 屏幕背光

// 音频引脚
#define MIC_WS_PIN      GPIO_NUM_4     // INMP441 WS/LRCLK
#define MIC_SCK_PIN     GPIO_NUM_5     // INMP441 SCK/BCLK
#define MIC_SD_PIN      GPIO_NUM_6     // INMP441 SD/DATA OUT

#define SPK_BCLK_PIN    GPIO_NUM_10    // MAX98357A BCLK
#define SPK_LRCK_PIN    GPIO_NUM_9     // MAX98357A LRCLK/WS
#define SPK_DIN_PIN     GPIO_NUM_11    // MAX98357A DIN

// 按钮引脚
#define BUTTON_PIN   GPIO_NUM_0

#endif // _HARDWARE_CONFIG_H_
