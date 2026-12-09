#pragma once

#include "sdkconfig.h"

#include <esp_log.h>
#include <esp_system.h>
#include <nvs_flash.h>
#include <sys/param.h>
#include <string.h>
#include "esp_camera.h"

/**
 * @brief 初始化摄像头硬件驱动
 */
void doorbell_camera_init();

/**
 * @brief 采集并获取一帧图像数据
 * @return camera_fb_t* 指向图像帧缓冲区（Frame Buffer）的指针，失败时返回 NULL
 */
camera_fb_t *doorbell_camera_capture();

/**
 * @brief 归还已处理完毕的图像帧缓冲区，释放内存供驱动继续采集
 * @param fb 需要归还的帧缓冲区指针
 */
void doorbell_camera_fb_return(camera_fb_t *fb);