#include "doorbell_codec.h"

i2c_master_bus_handle_t i2c0_bus_handle; // I2C0 总线句柄（与摄像头 SCCB 共用）
i2s_chan_handle_t i2s_tx_chan_handle;    // I2S 发送通道句柄（用于喇叭播放）
i2s_chan_handle_t i2s_rx_chan_handle;    // I2S 接收通道句柄（用于麦克风录音）
esp_codec_dev_handle_t codec_dev_handle; // 音频编解码器设备总句柄

// 引用嵌入到固件 Flash 中的本地门铃提示音 PCM 数据起止地址
extern const uint8_t menling_start[] asm("_binary_menling_pcm_start");
extern const uint8_t menling_end[] asm("_binary_menling_pcm_end");

void doorbell_codec_i2c_init(void)
{
    i2c_master_bus_config_t i2c_bus_config = {0};
    i2c_bus_config.i2c_port = I2C_NUM_0;                // 使用 I2C 端口 0
    i2c_bus_config.sda_io_num = GPIO_NUM_0;             // I2C 数据线 (SDA)
    i2c_bus_config.scl_io_num = GPIO_NUM_1;             // I2C 时钟线 (SCL)
    i2c_bus_config.clk_source = I2C_CLK_SRC_DEFAULT;    // 使用默认时钟源
    i2c_bus_config.glitch_ignore_cnt = 7;               // 滤波毛刺忽略周期数
    i2c_bus_config.flags.enable_internal_pullup = true; // 启用芯片内部上拉电阻
    i2c_new_master_bus(&i2c_bus_config, &i2c0_bus_handle);
}

void doorbell_codec_i2s_init(void)
{
    // 配置 I2S0 为主机模式（由 ESP32-S3 提供 MCLK/BCLK/WS 时钟）
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true; // 发送无数据时自动清空 DMA 缓冲区，防止播放尾音杂音

    // 标准飞利浦（Philips）I2S 格式：16kHz 采样率、16位深度、单声道
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(16, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = GPIO_NUM_3, // 主时钟引脚 (MCLK)
            .bclk = GPIO_NUM_2, // 位时钟引脚 (BCLK)
            .ws = GPIO_NUM_5,   // 声道选择/帧时钟引脚 (WS/LRCK)
            .dout = GPIO_NUM_6, // 数据输出引脚（ESP32 -> ES8311 播放）
            .din = GPIO_NUM_4,  // 数据输入引脚（ES8311 -> ESP32 录音）
        },
    };

    // 创建并初始化全双工 TX/RX 通道，随后使能通道
    i2s_new_channel(&chan_cfg, &i2s_tx_chan_handle, &i2s_rx_chan_handle);
    i2s_channel_init_std_mode(i2s_tx_chan_handle, &std_cfg);
    i2s_channel_init_std_mode(i2s_rx_chan_handle, &std_cfg);
    i2s_channel_enable(i2s_tx_chan_handle);
    i2s_channel_enable(i2s_rx_chan_handle);
}

void doorbell_codec_init(void)
{
    doorbell_codec_i2c_init();
    doorbell_codec_i2s_init();

    // 1. 创建音频数据接口（I2S）、控制接口（I2C）及 GPIO 控制接口
    audio_codec_i2s_cfg_t i2s_cfg = {
        .rx_handle = i2s_rx_chan_handle,
        .tx_handle = i2s_tx_chan_handle,
    };
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);

    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = I2C_NUM_0,
        .bus_handle = i2c0_bus_handle,
        .addr = 0x30, // ES8311 的 8 位 I2C 写地址（对应 7 位地址 0x18）
    };
    const audio_codec_ctrl_if_t *out_ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();

    // 2. 配置 ES8311 芯片工作参数（支持同时编解码、绑定功放使能引脚、启用主时钟）
    es8311_codec_cfg_t es8311_cfg = {
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH, // 同时开启 ADC 录音与 DAC 播放
        .ctrl_if = out_ctrl_if,
        .gpio_if = gpio_if,
        .pa_pin = GPIO_NUM_7, // 外部音频功放 (PA) 使能控制引脚
        .use_mclk = true,     // 使用外部输入的 MCLK 时钟
    };
    const audio_codec_if_t *out_codec_if = es8311_codec_new(&es8311_cfg);

    // 3. 创建通用编解码器设备实例，配置音量增益并按指定音频格式打开设备
    esp_codec_dev_cfg_t dev_cfg = {
        .codec_if = out_codec_if,
        .data_if = data_if,
        .dev_type = ESP_CODEC_DEV_TYPE_IN_OUT, // 双向音频设备（支持输入和输出）
    };
    codec_dev_handle = esp_codec_dev_new(&dev_cfg);

    esp_codec_dev_set_out_vol(codec_dev_handle, 20.0); // 设置喇叭输出音量
    esp_codec_dev_set_in_gain(codec_dev_handle, 20.0); // 设置麦克风输入增益 (dB)

    esp_codec_dev_sample_info_t fs = {
        .sample_rate = 16000,  // 采样率 16kHz
        .channel = 1,          // 单声道
        .bits_per_sample = 16, // 16位量化深度
    };
    esp_codec_dev_open(codec_dev_handle, &fs);
}

void doorbell_codec_write(const uint8_t *data, int data_len)
{
    esp_codec_dev_write(codec_dev_handle, (void *)data, data_len);
}

void doorbell_codec_read(const uint8_t *data, int data_len)
{
    esp_codec_dev_read(codec_dev_handle, (void *)data, data_len);
}

void doorbell_codec_play_menling(void)
{
    doorbell_codec_write(menling_start, menling_end - menling_start);
}