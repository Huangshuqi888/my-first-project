// 临时文件：新的ParseOggOpusFrames函数实现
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
        uint32_t page_sequence = *(uint32_t*)(data + pos + 18);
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

                const uint8_t* opus_header = data + pos;
                if (memcmp(opus_header, "OpusHead", 8) == 0)
                {
                    uint32_t sample_rate = *(uint32_t*)(opus_header + 12);
                    ESP_LOGI(TAG, "检测到Opus采样率: %u Hz", sample_rate);

                    // 更新解码器采样率
                    SetDecodeSampleRate(sample_rate, 1); // 音乐文件使用单声道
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
                    // Opus帧最小应该有10字节（TOC字节 + 至少9字节的音频数据）
                    if (frame_size >= 10)
                    {
                        uint8_t frame_header = data[frame_start];

                        // 检查是否是有效的Opus帧头
                        // Opus帧头格式：
                        // bit 6-7: 配置（采样率/帧大小）
                        // bit 3-5: 立体体模式
                        // bit 0-2: 帧模式（代码）
                        // 帧头不应该包含 "Opus" 字符串
                        if (frame_size >= 4 && memcmp(data + frame_start, "Opus", 4) == 0) {
                            ESP_LOGW(TAG, "跳过Opus头部数据，大小: %zu", frame_size);
                        } else {
                            std::vector<uint8_t> frame(data + frame_start, data + frame_pos);
                            opus_frames.push_back(std::move(frame));
                            found_audio = true;
                            ESP_LOGD(TAG, "添加Opus帧，大小: %zu bytes, 头部: 0x%02x", frame_size, frame_header);

                            // 只打印前5个帧的详细信息
                            if (opus_frames.size() <= 5) {
                                ESP_LOGI(TAG, "帧%zu: 大小=%zu, 头部=0x%02x%02x%02x",
                                    opus_frames.size(), frame_size,
                                    frame_header,
                                    frame_size > 1 ? data[frame_start+1] : 0,
                                    frame_size > 2 ? data[frame_start+2] : 0);
                            }
                        }
                    } else if (frame_size > 0) {
                        ESP_LOGD(TAG, "跳过太小的帧，大小: %zu", frame_size);
                    }

                    // 开始新的帧
                    frame_start = frame_pos;
                }
            }
        }

        pos += page_data_size;
    }

    if (found_audio) {
        ESP_LOGI(TAG, "成功解析 %zu 个Opus帧", opus_frames.size());
        return true;
    } else {
        ESP_LOGE(TAG, "未找到任何Opus音频帧");
        return false;
    }
}
