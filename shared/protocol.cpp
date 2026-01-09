// 共享协议实现 - C++版本
#include "protocol.h"
#include "cJSON.h"
#include <cstring>
#include <cstdio>

// 从JSON字符串解析
bool MusicResponse::FromJson(const std::string& json_str) {
    cJSON *root = cJSON_Parse(json_str.c_str());
    if (!root) {
        return false;
    }

    // 解析各个字段
    cJSON *item;

    item = cJSON_GetObjectItem(root, "action");
    if (item && cJSON_IsString(item) && item->valuestring) {
        action = item->valuestring;
    }

    item = cJSON_GetObjectItem(root, "match_type");
    if (item && cJSON_IsString(item) && item->valuestring) {
        match_type = item->valuestring;
    }

    item = cJSON_GetObjectItem(root, "original_query");
    if (item && cJSON_IsString(item) && item->valuestring) {
        original_query = item->valuestring;
    }

    item = cJSON_GetObjectItem(root, "matched_song");
    if (item && cJSON_IsString(item) && item->valuestring) {
        matched_song = item->valuestring;
    }

    item = cJSON_GetObjectItem(root, "similarity");
    if (item && cJSON_IsNumber(item)) {
        similarity = static_cast<float>(item->valuedouble);
    }

    item = cJSON_GetObjectItem(root, "message");
    if (item && cJSON_IsString(item) && item->valuestring) {
        message = item->valuestring;
    }

    item = cJSON_GetObjectItem(root, "success");
    if (item && cJSON_IsBool(item)) {
        success = cJSON_IsTrue(item);
    }

    item = cJSON_GetObjectItem(root, "data");
    if (item) {
        char *json_data = cJSON_Print(item);
        if (json_data) {
            data = json_data;
            free(json_data);
        }
    }

    cJSON_Delete(root);
    return true;
}

// 转换为JSON字符串
std::string MusicResponse::ToJson() const {
    cJSON *root = cJSON_CreateObject();

    cJSON_AddStringToObject(root, "action", action.c_str());
    cJSON_AddStringToObject(root, "match_type", match_type.c_str());
    cJSON_AddStringToObject(root, "original_query", original_query.c_str());
    cJSON_AddStringToObject(root, "matched_song", matched_song.c_str());
    cJSON_AddNumberToObject(root, "similarity", similarity);
    cJSON_AddStringToObject(root, "message", message.c_str());
    cJSON_AddBoolToObject(root, "success", success);

    if (!data.empty()) {
        cJSON *data_obj = cJSON_Parse(data.c_str());
        if (data_obj) {
            cJSON_AddItemToObject(root, "data", data_obj);
        } else {
            cJSON_AddStringToObject(root, "data", data.c_str());
        }
    }

    char *json_str = cJSON_PrintUnformatted(root);
    std::string result(json_str ? json_str : "");

    if (json_str) {
        free(json_str);
    }

    cJSON_Delete(root);
    return result;
}
