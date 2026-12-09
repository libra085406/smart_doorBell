#pragma once

#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_heap_caps.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"

#include "jpeg_decoder.h"

#include "doorbell_common.h"

/**
 * @brief 初始化 SPI 总线、ST7789 LCD 面板驱动、背光控制及 DMA 刷新缓冲区
 */
void doorbell_lcd_init(void);

/**
 * @brief 将整帧 RGB565 图像数据分块推送到 LCD 屏幕显示
 * @param image_data 指向 320x240 RGB565 像素缓冲区的首地址（通常位于 PSRAM 中）
 */
void doorbell_lcd_image_show(uint8_t *image_data);

/**
 * @brief LCD 显示功能自检函数（解码并显示固件内置的静态测试图片 image.jpg）
 */
void doorbell_lcd_test(void);