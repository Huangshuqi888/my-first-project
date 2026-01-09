// main/music_server_discovery.c
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_http_client.h"
#include "../shared/protocol.h"
#include "music_server_client.h"

static const char *TAG = "MusicDiscovery";

// 服务器发现函数
bool discover_music_server(void) {
    ESP_LOGI(TAG, "🎵 开始发现本地音乐服务器...");

    // 尝试连接到默认服务器
    esp_http_client_config_t config = {
        .url = "http://192.168.10.103:5000/discovery",
        .method = HTTP_METHOD_GET,
        .timeout_ms = 3000,
        .event_handler = NULL,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        ESP_LOGE(TAG, "无法创建HTTP客户端");
        return false;
    }

    esp_err_t err = esp_http_client_perform(client);
    int status_code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err == ESP_OK && status_code == 200) {
        ESP_LOGI(TAG, "🎵 发现本地音乐服务器在 192.168.10.103:5000");
        return true;
    }

    // 如果发现失败，使用默认地址
    ESP_LOGW(TAG, "🎵 未发现本地音乐服务器，使用默认地址");
    return false;
}
