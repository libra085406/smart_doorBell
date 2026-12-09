#include "doorbell_led.h"

// 是否启用 DMA 驱动 LED 灯带（1：启用，0：禁用；注：RMT DMA 功能仅 ESP32-S3/P4 等芯片支持）
#define LED_STRIP_USE_DMA 0

#if LED_STRIP_USE_DMA
#define LED_STRIP_LED_COUNT 256           // DMA 模式下支持的灯珠数量
#define LED_STRIP_MEMORY_BLOCK_WORDS 1024 // RMT DMA 内存块大小（单位：字）
#else
#define LED_STRIP_LED_COUNT 2          // 开发板载 WS2812 灯珠数量（共 2 颗）
#define LED_STRIP_MEMORY_BLOCK_WORDS 0 // 设为 0 由驱动自动分配合适的内存块大小
#endif

// WS2812 灯带控制引脚定义
#define LED_STRIP_GPIO_PIN 46

// RMT 定时器分辨率设为 10MHz（1 tick = 0.1us，满足 WS2812 单总线高精度时序要求）
#define LED_STRIP_RMT_RES_HZ (10 * 1000 * 1000)

static const char *TAG = "doorbell_led";

led_strip_handle_t led_strip_handle; // LED 灯带设备句柄
static uint8_t led_on_off_flag = 0;  // 当前灯带开关状态标志（0：熄灭，1：点亮）

void doorbell_led_init(void)
{
    // 1. 配置灯带基础硬件参数
    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_STRIP_GPIO_PIN,                        // 灯带数据线连接的 GPIO 引脚
        .max_leds = LED_STRIP_LED_COUNT,                             // 灯珠总数
        .led_model = LED_MODEL_WS2812,                               // 灯珠型号为 WS2812
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB, // 色彩分量排列顺序为 GRB
        .flags = {
            .invert_out = false, // 不反转输出信号电平
        },
    };

    // 2. 配置 RMT 驱动后端参数
    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,                    // 使用默认时钟源
        .resolution_hz = LED_STRIP_RMT_RES_HZ,             // RMT 计数器时钟频率 (10MHz)
        .mem_block_symbols = LED_STRIP_MEMORY_BLOCK_WORDS, // RMT 通道占用的内存块大小
        .flags = {
            .with_dma = LED_STRIP_USE_DMA, // 是否开启 DMA（驱动大量灯珠时可提升性能）
        },
    };

    // 3. 创建并注册 RMT 灯带设备实例
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip_handle));
    ESP_LOGI(TAG, "基于 RMT 后端的 LED 灯带对象创建成功");
}

void doorbell_led_on(void)
{
    ESP_ERROR_CHECK(led_strip_set_pixel(led_strip_handle, 0, 255, 255, 255));
    ESP_ERROR_CHECK(led_strip_set_pixel(led_strip_handle, 1, 255, 255, 255));
    led_strip_refresh(led_strip_handle); // 刷新数据到灯珠使其生效
    led_on_off_flag = 1;
}

void doorbell_led_off(void)
{
    ESP_ERROR_CHECK(led_strip_clear(led_strip_handle));
    led_on_off_flag = 0;
}

void doorbell_led_toggle(void)
{
    if (led_on_off_flag == 0)
    {
        doorbell_led_on();
    }
    else if (led_on_off_flag == 1)
    {
        doorbell_led_off();
    }
}