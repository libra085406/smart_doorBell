#pragma once

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "jpeg_decoder.h"

#define COMMON_IMG_W 320
#define COMMON_IMG_H 240
#define COMMON_RGB565_BUF_SIZE (COMMON_IMG_W * COMMON_IMG_H * sizeof(uint16_t))

/**
 * @brief 初始化公共图像解码资源（在 PSRAM 中预分配 RGB565 输出缓冲区）
 * @return esp_err_t ESP_OK 表示初始化成功，ESP_ERR_NO_MEM 表示 PSRAM 内存不足
 */
esp_err_t doorbell_common_init(void);

/**
 * @brief 将 JPEG 压缩图像解码为 RGB565 原始像素格式（供本地 LCD 屏幕显示）
 * @param jpg_data 输入的 JPEG 图像数据缓冲区指针
 * @param jpg_len  输入的 JPEG 图像字节长度
 * @param out_buf  外部传入的输出缓冲区指针；若传 NULL，则自动使用内部预分配的公共缓冲区
 * @return uint8_t* 解码成功返回 RGB565 像素数据首地址，失败返回 NULL
 */
uint8_t *doorbell_common_jpeg2rgb565(const uint8_t *jpg_data, size_t jpg_len, uint8_t *out_buf);