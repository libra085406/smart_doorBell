#pragma once

#include "driver/i2c_master.h"

#include "driver/i2s_std.h"
#include "driver/i2s_tdm.h"
#include "soc/soc_caps.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"

/**
 * @brief 初始化 I2C0 主机总线（用于配置 ES8311 寄存器及摄像头通信）
 */
void doorbell_codec_i2c_init();

/**
 * @brief 初始化 I2S0 全双工数字音频接口（同时开启收发通道）
 */
void doorbell_codec_i2s_init();

/**
 * @brief 初始化 ES8311 音频编解码器及功放控制
 */
void doorbell_codec_init();

/**
 * @brief 向编解码器写入 PCM 音频数据并通过喇叭播放
 * @param data     待播放的 PCM 数据缓冲区指针
 * @param data_len 数据长度（字节）
 */
void doorbell_codec_write(const uint8_t *data, int data_len);

/**
 * @brief 从编解码器麦克风通道读取采集到的 PCM 音频数据
 * @param data     用于存放录音数据的缓冲区指针
 * @param data_len 期望读取的数据长度（字节）
 */
void doorbell_codec_read(const uint8_t *data, int data_len);

/**
 * @brief 播放内置在固件中的本地门铃提示音（menling.pcm）
 */
void doorbell_codec_play_menling(void);