#pragma once

#include <stdbool.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "doorbell_common.h"
#include "doorbell_button.h"
#include "doorbell_led.h"
#include "doorbell_codec.h"
#include "doorbell_wifi.h"
#include "doorbell_lcd.h"
#include "doorbell_camera.h"
#include "doorbell_mqtt.h"
#include "doorbell_websocket.h"

/**
 * @brief 启动智能门铃业务调度中心
 * @note  必须在所有底层外设（按键、LED、音频、LCD、摄像头）以及网络基础（WiFi、WebSocket init）
 *        初始化完成后调用。内部会自动注册按键/MQTT回调并拉起双核并发任务。
 */
void doorbell_service_start(void);

/**
 * @brief 查询本地喇叭播放开关状态
 * @note  供 doorbell_websocket.c 在接收下行音频流（WEBSOCKET_EVENT_DATA）时调用，
 *        决定是否将网页端传来的 PCM 音频数据写入 ES8311 编解码器播放。
 * @return true  允许播放（网页端已点击“开始发送我的声音”）
 * @return false 禁止播放（丢弃接收到的音频数据）
 */
bool doorbell_is_speaker_enabled(void);