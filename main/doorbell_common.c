#include "doorbell_common.h"

static const char *TAG = "doorbell_common";

// 模块内部独占的 RGB565 解码缓冲区（驻留在 PSRAM 中），外部通过函数返回值获取指针，避免直接暴露全局变量
static uint8_t *s_rgb565_buf = NULL;

esp_err_t doorbell_common_init(void)
{
    if (s_rgb565_buf == NULL)
    {
        // RGB565 帧缓冲体积较大（如 320x240x2 = 150KB），分配在外部 PSRAM 中以节省宝贵的内部 SRAM
        s_rgb565_buf = (uint8_t *)heap_caps_malloc(COMMON_RGB565_BUF_SIZE, MALLOC_CAP_SPIRAM);
        if (s_rgb565_buf == NULL)
        {
            ESP_LOGE(TAG, "PSRAM 中分配 RGB565 解码缓冲区失败");
            return ESP_ERR_NO_MEM;
        }
    }
    return ESP_OK;
}

uint8_t *doorbell_common_jpeg2rgb565(const uint8_t *jpg_data, size_t jpg_len, uint8_t *out_buf)
{
    if (jpg_data == NULL || jpg_len == 0)
    {
        ESP_LOGE(TAG, "输入的 JPEG 数据无效");
        return NULL;
    }

    // 若调用者未指定外部目标缓冲区，则使用模块内部公共缓冲区（支持首次调用时懒加载初始化）
    uint8_t *target_buf = out_buf;
    if (target_buf == NULL)
    {
        if (s_rgb565_buf == NULL && doorbell_common_init() != ESP_OK)
        {
            return NULL;
        }
        target_buf = s_rgb565_buf;
    }

    // 配置 ESP-JPEG 解码参数
    esp_jpeg_image_cfg_t jpeg_cfg = {
        .indata = (uint8_t *)jpg_data,
        .indata_size = jpg_len,
        .outbuf = target_buf,
        .outbuf_size = COMMON_RGB565_BUF_SIZE,
        .out_format = JPEG_IMAGE_FORMAT_RGB565, // 输出 16 位 RGB565 色彩格式
        .out_scale = JPEG_IMAGE_SCALE_0,        // 保持 1:1 原始分辨率不缩放
        .flags = {
            .swap_color_bytes = 1, // 交换 RGB565 高低字节顺序，适配 SPI LCD 屏幕的大端序传输，防止颜色异常
        },
    };

    esp_jpeg_image_output_t outimg;
    esp_err_t ret = esp_jpeg_decode(&jpeg_cfg, &outimg);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "JPEG 解码失败: %s", esp_err_to_name(ret));
        return NULL;
    }

    return target_buf;
}