#pragma once

#include "esp_log.h"
#include "esp_crt_bundle.h"
#include "esp_websocket_client.h"

/**
 * @brief 初始化音频和视频 WebSocket 客户端
 */
void doorbell_websocket_init(void); 

/**
 * @brief 启动音视频 WebSocket 连接
 */
void doorbell_websocket_start(void);

/**
 * @brief 停止并关闭音视频 WebSocket 连接
 */
void doorbell_websocket_close(void);

/**
 * @brief 通过 WebSocket 发送二进制音频数据（PCM/编码帧）
 *
 * @param data 音频数据缓冲区指针
 * @param len  数据长度（字节）
 */
void doorbell_websocket_send_audio(const char *data, int len);

/**
 * @brief 通过 WebSocket 发送二进制视频图像数据（JPEG 帧）
 *
 * @param data 图像数据缓冲区指针
 * @param len  数据长度（字节）
 */
void doorbell_websocket_send_image(const char *data, int len);