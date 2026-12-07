#include "doorbell_common.h"
#include "doorbell_button.h"
#include "doorbell_led.h"
#include "doorbell_codec.h"
#include "doorbell_wifi.h"
#include "doorbell_lcd.h"
#include "doorbell_camera.h"
#include "doorbell_websocket.h"
#include "doorbell_service.h"

void app_main(void)
{
    // 0. 初始化公共解码缓冲区
    doorbell_common_init();

    // 1. 初始化物理按键底层驱动（具体按键业务回调由 doorbell_service_start 注册）
    doorbell_button_init();

    // 2. 初始化 LED 灯
    doorbell_led_init();

    // 3. 初始化音频编解码器（ES8311）
    doorbell_codec_init();

    // 4. 初始化 Wi-Fi 并阻塞等待连接成功
    doorbell_wifi_init();

    // 5. 初始化 LCD 屏幕并显示开机静态画面
    doorbell_lcd_init();
    doorbell_lcd_test();

    // 6. 初始化摄像头（OV2640）
    doorbell_camera_init();

    // 7. 仅初始化 WebSocket 客户端参数（暂不发起连接，由 service 根据远程业务按需启停）
    doorbell_websocket_init();

    // 8. 启动智能门铃业务调度中心（注册按键/MQTT回调、启动 MQTT、拉起双核音视频任务）
    doorbell_service_start();
}