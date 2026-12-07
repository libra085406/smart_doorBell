#pragma once

#include "string.h"
#include "cJSON.h"
#include "esp_event.h"
#include "esp_log.h"
#include "mqtt_client.h"

// 定义函数指针
typedef void (*doorbell_mqtt_callback_t)(const char *cmd, const char *type, const char *dir);

void doorbell_mqtt_init(void);

void doorbell_mqtt_set_callback(doorbell_mqtt_callback_t callback);

void doorbell_mqtt_publish(const char *topic, const char *data);