#pragma once

#include "sdkconfig.h"

#include <esp_log.h>
#include <esp_system.h>
#include <nvs_flash.h>
#include <sys/param.h>
#include <string.h>
#include "esp_camera.h"

void doorbell_camera_init();

camera_fb_t *doorbell_camera_capture();

void doorbell_camera_fb_return(camera_fb_t *fb);