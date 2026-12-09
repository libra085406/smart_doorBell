#include "doorbell_button.h"

#define TAG "doorbell_button"

// 两个 ADC 分压按键的设备句柄（共用同一路 ADC 通道，通过不同电压区间区分）
static button_handle_t sw2_adc_btn_handle = NULL; // 正面按键（原理图位号 SW2）
static button_handle_t sw3_adc_btn_handle = NULL; // 反面按键（原理图位号 SW3）

/**
 * @brief 初始化门铃前后两个 ADC 按键
 */
void doorbell_button_init(void)
{
    // 1. 初始化正面 ADC 按键（对应原理图 SW2，电压范围 0mV ~ 500mV）
    const button_config_t sw2_btn_cfg = {0};
    button_adc_config_t sw2_btn_adc_cfg = {
        .unit_id = ADC_UNIT_1, // 使用 ADC1
        .adc_channel = 7,      // 对应 ADC1 通道 7
        .button_index = 0,     // 该 ADC 通道下的第 0 号按键
        .min = 0,              // 触发电压下限 (mV)
        .max = 500,            // 触发电压上限 (mV)
    };
    sw2_adc_btn_handle = NULL;
    iot_button_new_adc_device(&sw2_btn_cfg, &sw2_btn_adc_cfg, &sw2_adc_btn_handle);
    if (sw2_adc_btn_handle == NULL)
    {
        ESP_LOGE(TAG, "正面按键 (SW2) 创建失败");
    }

    // 2. 初始化反面 ADC 按键（对应原理图 SW3，电压范围 1300mV ~ 1800mV）
    const button_config_t sw3_btn_cfg = {0};
    button_adc_config_t sw3_btn_adc_cfg = {
        .unit_id = ADC_UNIT_1, // 使用 ADC1
        .adc_channel = 7,      // 对应 ADC1 通道 7
        .button_index = 1,     // 该 ADC 通道下的第 1 号按键
        .min = 1300,           // 触发电压下限 (mV)
        .max = 1800,           // 触发电压上限 (mV)
    };
    sw3_adc_btn_handle = NULL;
    iot_button_new_adc_device(&sw3_btn_cfg, &sw3_btn_adc_cfg, &sw3_adc_btn_handle);
    if (sw3_adc_btn_handle == NULL)
    {
        ESP_LOGE(TAG, "反面按键 (SW3) 创建失败");
    }
}

void doorbell_button_register_front_callback(button_event_t event, button_cb_t cb, void *usr_data)
{
    if (sw2_adc_btn_handle != NULL)
    {
        iot_button_register_cb(sw2_adc_btn_handle, event, NULL, cb, usr_data);
    }
}

void doorbell_button_register_back_callback(button_event_t event, button_cb_t cb, void *usr_data)
{
    if (sw3_adc_btn_handle != NULL)
    {
        iot_button_register_cb(sw3_adc_btn_handle, event, NULL, cb, usr_data);
    }
}