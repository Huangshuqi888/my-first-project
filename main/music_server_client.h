// main/music_server_client.h
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>

// 初始化音乐客户端
void music_client_init();

// 发送语音命令到音乐服务器
char* music_client_send_command(const char *command);

// 检查是否是音乐相关命令
bool music_client_is_music_command(const char *text);

// 检查是否是音乐控制命令
bool music_client_is_music_control_command(const char *text);

// 获取服务器状态（用于测试）
char* music_client_get_status();

#ifdef __cplusplus
}
#endif