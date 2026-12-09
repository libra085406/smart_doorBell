#include "doorbell_camera.h"

#define TAG "doorbell_camera"

// 摄像头控制与通信引脚定义
#define CAM_PIN_PWDN -1  // 未使用电源休眠控制引脚
#define CAM_PIN_RESET -1 // 未使用硬件复位引脚（驱动内部将执行软件复位）
#define CAM_PIN_XCLK 37  // 外部时钟信号输出引脚
#define CAM_PIN_SIOD 0   // SCCB (I2C) 数据引脚（注：当前配置由外部总线托管，见下方 -1）
#define CAM_PIN_SIOC 1   // SCCB (I2C) 时钟引脚

// 摄像头 DVP 8位并行数据引脚定义
#define CAM_PIN_D7 38
#define CAM_PIN_D6 36
#define CAM_PIN_D5 35
#define CAM_PIN_D4 33
#define CAM_PIN_D3 10
#define CAM_PIN_D2 12
#define CAM_PIN_D1 11
#define CAM_PIN_D0 9

// 摄像头同步信号引脚定义
#define CAM_PIN_VSYNC 41 // 帧同步信号（垂直同步）
#define CAM_PIN_HREF 39  // 行同步信号（水平参考）
#define CAM_PIN_PCLK 34  // 像素时钟信号

// 摄像头硬件与图像采集参数配置
static camera_config_t camera_config = {
    .pin_pwdn = CAM_PIN_PWDN,
    .pin_reset = CAM_PIN_RESET,
    .pin_xclk = CAM_PIN_XCLK,

    // 设为 -1 表示复用外部已初始化的 I2C0 总线（如与音频 Codec 共用总线），避免驱动重复初始化 I2C 冲突
    .pin_sccb_sda = -1,
    .pin_sccb_scl = -1,
    .sccb_i2c_port = 0,

    // 数据与同步信号映射
    .pin_d7 = CAM_PIN_D7,
    .pin_d6 = CAM_PIN_D6,
    .pin_d5 = CAM_PIN_D5,
    .pin_d4 = CAM_PIN_D4,
    .pin_d3 = CAM_PIN_D3,
    .pin_d2 = CAM_PIN_D2,
    .pin_d1 = CAM_PIN_D1,
    .pin_d0 = CAM_PIN_D0,
    .pin_vsync = CAM_PIN_VSYNC,
    .pin_href = CAM_PIN_HREF,
    .pin_pclk = CAM_PIN_PCLK,

    // XCLK 时钟频率设为 20MHz（对于 OV2640，使用 20MHz 或 10MHz 实验模式可获得更高帧率）
    .xclk_freq_hz = 20000000,
    .ledc_timer = LEDC_TIMER_0,     // 用于生成 XCLK 时钟的 LEDC 定时器
    .ledc_channel = LEDC_CHANNEL_0, // 用于生成 XCLK 时钟的 LEDC 通道

    // 图像格式与分辨率（ESP32-S 系列下使用 JPEG 格式可获得最高传输帧率）
    .pixel_format = PIXFORMAT_JPEG, // 输出 JPEG 压缩格式（可选 YUV422 / GRAYSCALE / RGB565 / JPEG）
    .frame_size = FRAMESIZE_QVGA,   // 分辨率设为 QVGA (320x240)

    .jpeg_quality = 14,                // JPEG 压缩质量（0~63，数值越小画质越高、体积越大）
    .fb_count = 2,                     // 帧缓冲区数量（大于 1 时驱动工作在连续采集双缓冲模式）
    .fb_location = CAMERA_FB_IN_PSRAM, // 将帧缓冲区分配在外部 PSRAM 中，节省内部 SRAM
    .grab_mode = CAMERA_GRAB_LATEST,   // 采集模式：总是获取最新一帧，丢弃旧帧以降低视频流延迟
    .jpeg_buffer_size = 32768,         // 自定义单帧 JPEG 缓冲区大小为 32KB（设为 0 则使用默认值）
};

/**
 * @brief 初始化摄像头硬件驱动
 */
void doorbell_camera_init(void)
{
    esp_err_t err = esp_camera_init(&camera_config);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "摄像头初始化失败, 错误码: 0x%x", err);
    }
}

/**
 * @brief 采集并获取一帧图像数据
 * @return camera_fb_t* 指向图像帧缓冲区（Frame Buffer）的指针，失败时返回 NULL
 */
camera_fb_t *doorbell_camera_capture(void)
{
    return esp_camera_fb_get();
}

/**
 * @brief 归还已处理完毕的图像帧缓冲区，释放内存供驱动继续采集
 * @param fb 需要归还的帧缓冲区指针
 */
void doorbell_camera_fb_return(camera_fb_t *fb)
{
    if (fb != NULL)
    {
        esp_camera_fb_return(fb);
    }
}