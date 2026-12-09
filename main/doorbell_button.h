#pragma once

#include "iot_button.h"
#include "button_gpio.h"
#include "button_adc.h"
#include "esp_log.h"

/**
 * @brief 初始化门铃按键
 */
void doorbell_button_init(void);

/**
 * @brief 为前按键注册事件回调函数
 *
 * @param event    需要监听的按键事件类型
 * @param cb       事件触发时调用的回调函数
 * @param usr_data 传递给回调函数的用户自定义数据指针
 */
void doorbell_button_register_front_callback(button_event_t event, button_cb_t cb, void *usr_data);

/**
 * @brief 为后按键注册事件回调函数
 *
 * @param event    需要监听的按键事件类型
 * @param cb       事件触发时调用的回调函数
 * @param usr_data 传递给回调函数的用户自定义数据指针
 */
void doorbell_button_register_back_callback(button_event_t event, button_cb_t cb, void *usr_data);