#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include <string.h>
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "lwip/err.h"
#include "lwip/sys.h"

#include <network_provisioning/manager.h>
#include <network_provisioning/scheme_ble.h>
#include "qrcode.h"

/**
 * @brief 清除 NVS 中保存的 Wi-Fi 配网信息并重启设备（恢复出厂网络配置）
 */
void doorbell_wifi_reset(void);

/**
 * @brief 初始化 Wi-Fi 及 BLE 蓝牙配网模块（阻塞等待直到成功联网）
 */
void doorbell_wifi_init(void);