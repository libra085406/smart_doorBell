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
 * @brief 初始化公共解码缓冲区（在系统启动时调用一次即可）
 */
esp_err_t doorbell_common_init(void);

/**
 * @brief 通用 JPEG 转 RGB565 接口（支持静态 Flash 图片 & 摄像头帧）
 * 
 * @param jpg_data  JPEG 原始数据指针
 * @param jpg_len   JPEG 数据长度（字节）
 * @param out_buf   输出 RGB565 缓冲区指针（传 NULL 则使用内部公共缓冲区）
 * @return uint8_t* 成功返回解码后的 RGB565 像素指针，失败返回 NULL
 */
uint8_t *doorbell_common_jpeg2rgb565(const uint8_t *jpg_data, size_t jpg_len, uint8_t *out_buf);