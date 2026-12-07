#pragma once

#include "driver/i2c_master.h"

#include "driver/i2s_std.h"
#include "driver/i2s_tdm.h"
#include "soc/soc_caps.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"

void doorbell_codec_i2c_init();

void doorbell_codec_i2s_init();

void doorbell_codec_init();

void doorbell_codec_write(const uint8_t *data, int data_len);

void doorbell_codec_read(const uint8_t *data, int data_len);

void doorbell_codec_play_menling(void);