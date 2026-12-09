#pragma once

#include "string.h"
#include "cJSON.h"
#include "esp_event.h"
#include "esp_log.h"
#include "mqtt_client.h"

// 定义函数指针
typedef void (*doorbell_mqtt_callback_t)(const char *cmd, const char *type, const char *dir);

/**
 * @brief 初始化并启动 MQTT 客户端
 */
void doorbell_mqtt_init(void);

/**
 * @brief 注册接收控制指令后的业务回调函数
 * @param callback 回调函数指针
 */
void doorbell_mqtt_set_callback(doorbell_mqtt_callback_t callback);

/**
 * @brief 向指定 MQTT 主题发布消息（QoS 0，不保留）
 * @param topic 目标主题名称
 * @param data  待发送的字符串载荷
 */
void doorbell_mqtt_publish(const char *topic, const char *data);