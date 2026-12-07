#include "doorbell_common.h"

static const char *TAG = "doorbell_common";

// 内部独占的解码缓冲区，外部通过函数返回值获取，不直接暴露全局变量
static uint8_t *s_rgb565_buf = NULL;

esp_err_t doorbell_common_init(void)
{
    if (s_rgb565_buf == NULL)
    {
        s_rgb565_buf = (uint8_t *)heap_caps_malloc(COMMON_RGB565_BUF_SIZE, MALLOC_CAP_SPIRAM);
        if (s_rgb565_buf == NULL)
        {
            ESP_LOGE(TAG, "Failed to allocate RGB565 buffer in PSRAM");
            return ESP_ERR_NO_MEM;
        }
    }
    return ESP_OK;
}

uint8_t *doorbell_common_jpeg2rgb565(const uint8_t *jpg_data, size_t jpg_len, uint8_t *out_buf)
{
    if (jpg_data == NULL || jpg_len == 0)
    {
        ESP_LOGE(TAG, "Invalid JPEG input");
        return NULL;
    }

    // 如果调用者没传自定义缓冲区，就使用公共内部缓冲区（自动懒加载初始化）
    uint8_t *target_buf = out_buf;
    if (target_buf == NULL)
    {
        if (s_rgb565_buf == NULL && doorbell_common_init() != ESP_OK)
        {
            return NULL;
        }
        target_buf = s_rgb565_buf;
    }

    esp_jpeg_image_cfg_t jpeg_cfg = {
        .indata = (uint8_t *)jpg_data,
        .indata_size = jpg_len,
        .outbuf = target_buf,
        .outbuf_size = COMMON_RGB565_BUF_SIZE,
        .out_format = JPEG_IMAGE_FORMAT_RGB565,
        .out_scale = JPEG_IMAGE_SCALE_0,
        .flags = {
            .swap_color_bytes = 1,
        }};

    esp_jpeg_image_output_t outimg;
    esp_err_t ret = esp_jpeg_decode(&jpeg_cfg, &outimg);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "JPEG decode failed: %s", esp_err_to_name(ret));
        return NULL;
    }

    return target_buf;
}