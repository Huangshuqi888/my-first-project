// 共享协议定义 - C++版本
// 音乐服务协议 v1.0

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>

// 匹配类型枚举
namespace MatchType {
    const std::string EXACT = "exact";       // 精确匹配
    const std::string FUZZY = "fuzzy";       // 模糊匹配
    const std::string NOT_FOUND = "not_found"; // 未找到
    const std::string NEED_CONFIRM = "need_confirm"; // 需要确认
}

// 动作类型枚举
namespace ActionType {
    const std::string PLAY = "play";
    const std::string PAUSE = "pause";
    const std::string NEXT = "next";
    const std::string VOLUME = "volume";
    const std::string SEARCH = "search";
    const std::string ERROR = "error";
    const std::string CONFIRM = "confirm";
}

// 统一响应结构
struct MusicResponse {
    std::string action;          // 动作类型
    std::string match_type;       // 匹配类型
    std::string original_query;    // 原始查询
    std::string matched_song;     // 匹配到的歌曲
    float similarity;             // 相似度
    std::string message;          // 显示给用户的消息
    bool success;                // 是否成功
    std::string data;            // 额外数据（JSON字符串）

    // 构造函数
    MusicResponse() : similarity(0.0f), success(false) {}

    // 从JSON字符串解析
    bool FromJson(const std::string& json_str);

    // 转换为JSON字符串
    std::string ToJson() const;
};

#endif // PROTOCOL_H
