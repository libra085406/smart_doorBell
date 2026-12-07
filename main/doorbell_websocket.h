#pragma once

#include "esp_log.h"
#include "esp_crt_bundle.h"
#include "esp_websocket_client.h"

void doorbell_websocket_init(void); 

void doorbell_websocket_start(void);

void doorbell_websocket_close(void);

void doorbell_websocket_send_audio(const char *data, int len);

void doorbell_websocket_send_image(const char *data, int len);