#include "doorbell_button.h"

#define TAG "doorbell_button"

static button_handle_t sw2_adc_btn_handle;
static button_handle_t sw3_adc_btn_handle;

void doorbell_button_init(void)
{
    // 创建adc按键1(对应原理图sw2)
    const button_config_t sw2__btn_cfg = {0};
    button_adc_config_t sw2_btn_adc_cfg = {
        .unit_id = ADC_UNIT_1,
        .adc_channel = 7,
        .button_index = 0,
        .min = 0,
        .max = 500,
    };
    sw2_adc_btn_handle = NULL;
    iot_button_new_adc_device(&sw2__btn_cfg, &sw2_btn_adc_cfg, &sw2_adc_btn_handle);
    if (sw2_adc_btn_handle == NULL)
    {
        ESP_LOGE(TAG, "Button sw2 create failed");
    }

    // 创建adc按键1(对应原理图sw3)
    const button_config_t sw3__btn_cfg = {0};
    button_adc_config_t sw3_btn_adc_cfg = {
        .unit_id = ADC_UNIT_1,
        .adc_channel = 7,
        .button_index = 1,
        .min = 1300,
        .max = 1800,
    };
    sw3_adc_btn_handle = NULL;
    iot_button_new_adc_device(&sw3__btn_cfg, &sw3_btn_adc_cfg, &sw3_adc_btn_handle);
    if (sw3_adc_btn_handle == NULL)
    {
        ESP_LOGE(TAG, "Button sw3 create failed");
    }
}

// 开发板正面按键(sw2)注册回调函数
void doorbell_button_register_front_callback(button_event_t event, button_cb_t cb, void *usr_data)
{
    iot_button_register_cb(sw2_adc_btn_handle, event, NULL, cb, usr_data);
}

// 开发板反面按键(sw3)注册回调函数
void doorbell_button_register_back_callback(button_event_t event, button_cb_t cb, void *usr_data)
{
    iot_button_register_cb(sw3_adc_btn_handle, event, NULL, cb, usr_data);
}