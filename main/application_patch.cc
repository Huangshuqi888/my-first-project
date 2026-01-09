// 临时补丁文件，用于添加采样率日志
// 请手动将以下代码插入到 application.cc 的第 942 行之后

ESP_LOGI(TAG, "采样率检查: 解码=%d Hz, 输出=%d Hz, 声道=%d",
         opus_decode_sample_rate_, codec->output_sample_rate(), opus_decode_channels_);
