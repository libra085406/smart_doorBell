#pragma once

#include "iot_button.h"
#include "button_gpio.h"
#include "button_adc.h"
#include "esp_log.h"

/**
 * @brief Initialize the doorbell button
 * @param void
 * @return void
 */
void doorbell_button_init(void);

/**
 * @brief Register a callback for the front button
 * @param event The event to register for
 * @param cb The callback function
 * @param usr_data User data to pass to the callback function
 * @return void
 */
void doorbell_button_register_front_callback(button_event_t event, button_cb_t cb, void *usr_data);

/**
 * @brief Register a callback for the back button
 * @param event The event to register for
 * @param cb The callback function
 * @param usr_data User data to pass to the callback function
 * @return void
 */
void doorbell_button_register_back_callback(button_event_t event, button_cb_t cb, void *usr_data);