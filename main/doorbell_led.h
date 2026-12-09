#pragma once

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "esp_log.h"
#include "esp_err.h"

/**
 * @brief 初始化板载 WS2812 RGB 灯带（基于 RMT 外设后端）
 */
void doorbell_led_init(void);

/**
 * @brief 点亮全部板载 LED 灯珠（默认显示白光，RGB = 255, 255, 255）
 */
void doorbell_led_on(void);

/**
 * @brief 熄灭全部板载 LED 灯珠
 */
void doorbell_led_off(void);

/**
 * @brief 翻转板载 LED 灯带的亮灭状态
 */
void doorbell_led_toggle(void);