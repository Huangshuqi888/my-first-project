// main/music_server_client.c
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_http_client.h"
#include "cJSON.h"
#include "music_server_client.h"

static const char *TAG = "MusicClient";

// 配置 - 可以放在配置文件中
#define MUSIC_SERVER_IP "192.168.10.103"  // 音乐服务器IP地址
#define MUSIC_SERVER_PORT 5000

static char server_url[100] = {0};

// 初始化
void music_client_init(void) {
    snprintf(server_url, sizeof(server_url), "http://%s:%d", MUSIC_SERVER_IP, MUSIC_SERVER_PORT);
    ESP_LOGI(TAG, "音乐服务器地址: %s", server_url);
}

// HTTP POST请求
static char* http_post(const char *endpoint, const char *json_body) {
    char url[150];
    snprintf(url, sizeof(url), "%s%s", server_url, endpoint);

    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 5000,
        .disable_auto_redirect = true,
        .event_handler = NULL,
        .buffer_size = 1024,
        .buffer_size_tx = 1024,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, json_body, strlen(json_body));

    // 先打开连接
    esp_err_t err = esp_http_client_open(client, strlen(json_body));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP连接失败: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return strdup("网络连接失败");
    }
    
    // 写入请求数据
    int written = esp_http_client_write(client, json_body, strlen(json_body));
    if (written < 0) {
        ESP_LOGE(TAG, "HTTP写入失败");
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return strdup("网络发送失败");
    }
    // 获取响应头
    esp_http_client_fetch_headers(client);
    
    int status_code = esp_http_client_get_status_code(client);
    if (status_code != 200) {
        ESP_LOGE(TAG, "服务器返回错误状态码: %d", status_code);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return strdup("服务器响应错误");
    }

    int content_len = esp_http_client_get_content_length(client);
    
    
    // 确保缓冲区足够大
    int buffer_size = (content_len > 0) ? content_len + 1 : 4096;  // 默认4KB缓冲区，增加缓冲区大小
    char *response = malloc(buffer_size);
    if (!response) {
        ESP_LOGE(TAG, "内存分配失败");
        esp_http_client_cleanup(client);
        return strdup("内存分配失败");
    }
    
    // 读取响应数据
    int total_read = 0;
    int read_len = 0;
    
    // 循环读取，直到读取所有数据
    while (total_read < buffer_size - 1) {
        read_len = esp_http_client_read(client, response + total_read, buffer_size - 1 - total_read);
        if (read_len <= 0) {
            break;
        }
        total_read += read_len;
        
    }
    
    response[total_read] = '\0';
    
        
    
    
    if (total_read == 0) {
        ESP_LOGW(TAG, "服务器返回空响应");
        free(response);
        esp_http_client_cleanup(client);
        return strdup("服务器返回空响应");
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return response;
}

// 解析JSON响应
static char* parse_json_response(const char *json_str) {
    
    cJSON *root = cJSON_Parse(json_str);
    if (!root) {
        // 获取cJSON解析错误信息
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr) {
            ESP_LOGE(TAG, "JSON解析失败: %s, 错误位置: %s", json_str, error_ptr);
        } else {
            ESP_LOGE(TAG, "JSON解析失败: %s", json_str);
        }

        // 尝试直接返回原始响应内容
        if (json_str && strlen(json_str) > 0) {
            return strdup(json_str);
        }
        return strdup("服务器响应格式错误");
    }

    cJSON *success = cJSON_GetObjectItem(root, "success");
    cJSON *message = cJSON_GetObjectItem(root, "message");
    cJSON *song = cJSON_GetObjectItem(root, "song");
    cJSON *file_url = cJSON_GetObjectItem(root, "file_url");

    char *result = NULL;
    if (success && cJSON_IsTrue(success)) {
        if (message && cJSON_IsString(message) && message->valuestring) {
            // 如果有message字段，使用它
            result = strdup(message->valuestring);
        } else if (song && cJSON_IsString(song) && song->valuestring) {
            // 如果有song字段但没有message，使用song
            char buffer[200];
            snprintf(buffer, sizeof(buffer), "找到歌曲: %s", song->valuestring);
            result = strdup(buffer);
        } else if (file_url && cJSON_IsString(file_url) && file_url->valuestring) {
            // 如果有file_url字段，使用它
            char buffer[200];
            snprintf(buffer, sizeof(buffer), "播放链接: %s", file_url->valuestring);
            result = strdup(buffer);
        } else {
            // 否则返回成功信息
            result = strdup("命令执行成功");
        }
    } else {
        cJSON *error = cJSON_GetObjectItem(root, "error");
        if (error && cJSON_IsString(error) && error->valuestring) {
            char buffer[200];
            snprintf(buffer, sizeof(buffer), "错误: %s", error->valuestring);
            result = strdup(buffer);
        } else if (message && cJSON_IsString(message) && message->valuestring) {
            // 如果有message字段，使用它作为错误信息
            char buffer[200];
            snprintf(buffer, sizeof(buffer), "%s", message->valuestring);
            result = strdup(buffer);
        } else {
            result = strdup("命令执行失败");
        }
    }

    cJSON_Delete(root);

    // 返回原始JSON字符串，而不是解析后的文本
    // 这样application.cc可以正确解析JSON
    free(result);
    return strdup(json_str);
}

// 发送语音命令
char* music_client_send_command(const char *command) {

    // 构建JSON请求
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "command", command);

    char *json_body = cJSON_PrintUnformatted(root);
    char *http_response = http_post("/api/music/play_clean", json_body);

    free(json_body);
    cJSON_Delete(root);

    if (!http_response) {
        return strdup("请求失败");
    }

    char *parsed_response = parse_json_response(http_response);
    free(http_response);

    return parsed_response;
}

// 检查是否是音乐播放命令
bool music_client_is_music_command(const char *text) {
    if (!text || strlen(text) < 2) {
        return false;
    }

    // 仅识别音乐播放命令，不包括控制命令
    const char *play_keywords[] = {
        "播放", "来一首", "放一首", "我想听", "我要听", "放首歌",
        "听歌", "放音乐", "来点音乐", "放点音乐", "听音乐"
    };

    // 检查是否包含音乐播放关键词
    for (size_t i = 0; i < sizeof(play_keywords) / sizeof(play_keywords[0]); i++) {
        if (strstr(text, play_keywords[i]) != NULL) {
            ESP_LOGD(TAG, "检测到音乐播放关键词: %s", play_keywords[i]);
            return true;
        }
    }

    // 如果包含歌手名或歌名，也认为是音乐播放命令
    const char *artists[] = {
        "周杰伦", "林俊杰", "陈奕迅", "张学友", "王菲", "邓紫棋", "薛之谦",
        "李荣浩", "毛不易", "华晨宇", "张杰", "大欢", "半山听雨"
    };

    for (size_t i = 0; i < sizeof(artists) / sizeof(artists[0]); i++) {
        if (strstr(text, artists[i]) != NULL) {
            ESP_LOGD(TAG, "检测到歌手名: %s", artists[i]);
            return true;
        }
    }

    return false;
}

// 检查是否是音乐控制命令
bool music_client_is_music_control_command(const char *text) {
    if (!text || strlen(text) < 2) {
        return false;
    }

    // 音乐控制关键词
    const char *control_keywords[] = {
        "暂停", "停止", "音量", "下一首", "上一首", 
        "随机播放", "单曲循环", "列表循环", "继续播放", "恢复播放"
    };

    for (size_t i = 0; i < sizeof(control_keywords) / sizeof(control_keywords[0]); i++) {
        if (strstr(text, control_keywords[i]) != NULL) {
            ESP_LOGD(TAG, "检测到音乐控制关键词: %s", control_keywords[i]);
            return true;
        }
    }

    return false;
}

// 获取服务器状态
char* music_client_get_status(void) {
    char url[150];
    snprintf(url, sizeof(url), "%s/status", server_url);

    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 3000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);

    esp_err_t err = esp_http_client_perform(client);
    if (err != ESP_OK) {
        esp_http_client_cleanup(client);
        return strdup("连接服务器失败");
    }

    int content_len = esp_http_client_get_content_length(client);
    char *response = malloc(content_len + 1);
    if (response) {
        esp_http_client_read(client, response, content_len);
        response[content_len] = '\0';
    }

    esp_http_client_cleanup(client);
    return response ? response : strdup("获取状态失败");
}