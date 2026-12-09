#include "doorbell_service.h"

#define TAG "doorbell_service"

// ================= 1. 业务状态位与内部数据结构 =================
// 使用 FreeRTOS 事件标志组的低 4 位（BIT0 ~ BIT3）作为全局状态机开关，实现多任务无锁协同
#define BIT_LOCAL_LCD BIT0    // [人在家场景] 门内 LCD 猫眼实时预览开关（由背面物理按键控制）
#define BIT_REMOTE_VIDEO BIT1 // [人在外场景] 摄像头 -> 网页端视频推流开关（由 MQTT 指令控制）
#define BIT_REMOTE_MIC BIT2   // [人在外场景] ESP32 麦克风 -> 网页端声音上传开关（由 MQTT 指令控制）
#define BIT_REMOTE_SPK BIT3   // [人在外场景] 网页端声音 -> ESP32 喇叭播放开关（由 MQTT 指令控制）

// 16kHz * 2字节 * 0.1s = 3200 字节（每 100ms 发一包，降低 Wi-Fi 并发压力）
#define AUDIO_PCM_CHUNK_SIZE 3200

// 远程业务位掩码：只要 BIT1/BIT2/BIT3 中任意一位为 1，就代表远程有媒体交互需求，必须维持 WebSocket 连接
#define REMOTE_ALL_MASK (BIT_REMOTE_VIDEO | BIT_REMOTE_MIC | BIT_REMOTE_SPK)

/**
 * @brief 视频帧队列数据包结构体
 * @note  为了避免在队列中直接拷贝几十 KB 的图像数据，队列只传递“指针 + 长度”（仅 8 字节），
 *        实际的 JPEG 图像数据存放在外部 8MB PSRAM 中，实现跨核心高效传输。
 */
typedef struct
{
    uint8_t *buf; // 指向 PSRAM 中拷贝出来的 JPEG 图像数据首地址
    size_t len;   // JPEG 图像数据的实际字节长度
} jpeg_packet_t;

// ================= 2. 私有静态状态变量（仅本文件可见，实现封装隔离） =================
static EventGroupHandle_t s_state_group = NULL; // 全局业务状态事件标志组句柄
static QueueHandle_t s_video_tx_queue = NULL;   // 跨核心视频帧指针传递队列句柄
static bool s_ws_is_running = false;            // 记录当前 WebSocket 双通道是否处于已启动状态

// ================= 3. 底层状态与生命周期管理 =================

/**
 * @brief 按需管理 WebSocket 连接生命周期（核心省电/省资源策略）
 * @note  开机时不主动连接 WebSocket；只有当任意远程业务位（视频/麦克风/喇叭）开启时才发起握手建连；
 *        当所有远程业务都关闭时，自动断开 WebSocket 释放 TCP/TLS 资源与后端连接池。
 */
static void update_websocket_lifecycle(void)
{
    // 读取当前所有业务状态位
    EventBits_t bits = xEventGroupGetBits(s_state_group);
    // 判断是否有任意一个远程功能处于开启状态
    bool need_ws = (bits & REMOTE_ALL_MASK) != 0;

    if (need_ws && !s_ws_is_running)
    {
        ESP_LOGI(TAG, "检测到远程业务开启，按需启动 WebSocket 连接...");
        doorbell_websocket_start();
        s_ws_is_running = true;
    }
    else if (!need_ws && s_ws_is_running)
    {
        ESP_LOGI(TAG, "所有远程业务已关闭，断开 WebSocket 释放资源...");
        doorbell_websocket_close();
        s_ws_is_running = false;
    }
}

/**
 * @brief 统一功能开关设置接口
 * @param feature_bit 要操作的业务状态位（如 BIT_LOCAL_LCD、BIT_REMOTE_VIDEO 等）
 * @param enable      true 为置位（开启），false 为清零（关闭）
 * @note  所有外部输入（物理按键、MQTT 远程指令）最终都收敛到此函数，保证状态变更与 WebSocket 启停严格同步。
 */
static void doorbell_set_feature(EventBits_t feature_bit, bool enable)
{
    if (enable)
    {
        xEventGroupSetBits(s_state_group, feature_bit);
    }
    else
    {
        xEventGroupClearBits(s_state_group, feature_bit);
    }

    // 每次状态翻转后，立即评估是否需要建立或断开 WebSocket 连接
    update_websocket_lifecycle();
}

// ================= 4. 外部事件回调（MQTT 远程指令 & 本地物理按键） =================

/**
 * @brief MQTT 控制指令业务回调（由 doorbell_mqtt.c 解析完 JSON 后触发）
 * @param cmd  动作指令："on" 或 "off"
 * @param type 媒体类型："audio" 或 "video"
 * @param dir  传输方向："client2esp"（网页到设备）或 "esp2client"（设备到网页）
 */
static void mqtt_cmd_handler(const char *cmd, const char *type, const char *dir)
{
    bool is_on = (strcmp(cmd, "on") == 0);

    // 1. 音频控制分支
    if (strcmp(type, "audio") == 0)
    {
        if (strcmp(dir, "client2esp") == 0)
        {
            // 网页点击【开始/停止发送我的声音】 -> 控制本地喇叭是否播放网页语音
            doorbell_set_feature(BIT_REMOTE_SPK, is_on);
            ESP_LOGI(TAG, "远程对讲喇叭 -> %s", is_on ? "开启" : "关闭");
        }
        else if (strcmp(dir, "esp2client") == 0)
        {
            // 网页点击【开始/停止接听来访者声音】 -> 控制本地麦克风采集推流
            doorbell_set_feature(BIT_REMOTE_MIC, is_on);
            ESP_LOGI(TAG, "远程麦克风采集 -> %s", is_on ? "开启" : "关闭");
        }
    }
    // 2. 视频控制分支
    else if (strcmp(type, "video") == 0 && strcmp(dir, "esp2client") == 0)
    {
        // 网页点击【开始/停止播放视频】 -> 控制摄像头采集推流
        doorbell_set_feature(BIT_REMOTE_VIDEO, is_on);
        ESP_LOGI(TAG, "远程摄像头推流 -> %s", is_on ? "开启" : "关闭");
    }
}

/**
 * @brief 本地物理按键事件回调（由 iot_button 组件触发）
 * @param button_handle 触发事件的按键句柄
 * @param usr_data      注册时绑定的按键功能编号（1:前面门铃键, 2:背面短按, 3:背面长按）
 */
static void button_register(void *button_handle, void *usr_data)
{
    int id = (int)usr_data;

    if (id == 1)
    {
        // [场景1：门外访客按门铃] 翻转状态指示灯并播放本地门铃提示音，同时向 MQTT 服务器发布“门铃事件”
        ESP_LOGI(TAG, "前面按键短按：访客按门铃");
        doorbell_led_toggle();
        doorbell_codec_play_menling();
        doorbell_mqtt_publish("teacher/event", "{\"event\":\"ring\"}");
    }
    else if (id == 2)
    {
        // [场景2：人在家短按背面按键] 翻转本地 LCD 猫眼预览开关（注意：此操作不触发 WebSocket 联网）
        bool cur = (xEventGroupGetBits(s_state_group) & BIT_LOCAL_LCD) != 0;
        doorbell_set_feature(BIT_LOCAL_LCD, !cur);
        ESP_LOGI(TAG, "背面按键短按：本地猫眼屏幕预览 -> %s", !cur ? "开启" : "关闭");
    }
    else if (id == 3)
    {
        // [场景3：背面按键长按] 清除 Wi-Fi 配网信息并重启进入重新配网模式
        ESP_LOGI(TAG, "背面按键长按：重置 Wi-Fi 配网");
        doorbell_wifi_reset();
    }
}

// ================= 5. 双核并发任务（Core 1 跑多媒体硬件，Core 0 跑网络收发） =================

/**
 * @brief 【Core 1 任务】摄像头采图、本地 LCD 解码刷屏与视频帧分发
 * @note  绑定在 Core 1（应用核心），与 Core 0 的 Wi-Fi/TCP 协议栈物理隔离。
 *        本地屏幕解码与网络发送通过队列彻底解耦，哪怕 Wi-Fi 严重卡顿，门内 LCD 画面依然满帧丝滑。
 */
static void media_capture_task(void *arg)
{
    uint8_t lcd_skip_cnt = 0;

    while (1)
    {
        EventBits_t bits = xEventGroupWaitBits(
            s_state_group,
            BIT_LOCAL_LCD | BIT_REMOTE_VIDEO,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY);

        camera_fb_t *fb = doorbell_camera_capture();
        if (!fb)
        {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        // 过滤缺少 JPEG 结束标记 (0xFF 0xD9) 的残缺帧，防止解码花屏或网页闪烁
        if (fb->len < 2 || fb->buf[fb->len - 2] != 0xFF || fb->buf[fb->len - 1] != 0xD9)
        {
            doorbell_camera_fb_return(fb);
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }

        // 1. 远程推流开启时，每帧都拷贝到 PSRAM 队列发往网页
        if (bits & BIT_REMOTE_VIDEO)
        {
            if (uxQueueSpacesAvailable(s_video_tx_queue) > 0)
            {
                uint8_t *psram_copy = heap_caps_malloc(fb->len, MALLOC_CAP_SPIRAM);
                if (psram_copy)
                {
                    memcpy(psram_copy, fb->buf, fb->len);
                    jpeg_packet_t pkt = {.buf = psram_copy, .len = fb->len};
                    if (xQueueSend(s_video_tx_queue, &pkt, 0) != pdTRUE)
                    {
                        free(psram_copy);
                    }
                }
            }
        }

        // 2. 判断本轮是否需要刷新本地 LCD（双开时每 4 帧刷 1 次，单开本地时每帧都刷）
        bool need_draw_lcd = false;
        uint8_t *rgb = NULL;
        if (bits & BIT_LOCAL_LCD)
        {
            if (bits & BIT_REMOTE_VIDEO)
            {
                if (++lcd_skip_cnt >= 4)
                {
                    lcd_skip_cnt = 0;
                    need_draw_lcd = true;
                }
            }
            else
            {
                lcd_skip_cnt = 0;
                need_draw_lcd = true;
            }

            if (need_draw_lcd)
            {
                rgb = doorbell_common_jpeg2rgb565(fb->buf, fb->len, NULL);
            }
        }

        // 3. 提前归还摄像头 DMA 帧缓冲，使后续 SPI 刷屏与下一帧采图并行
        doorbell_camera_fb_return(fb);

        // 4. 推送 RGB565 到本地屏幕
        if (need_draw_lcd && rgb)
        {
            doorbell_lcd_image_show(rgb);
        }

        // 5. 动态调节周期：刚刷过屏则少等，未刷屏则维持 ~25~30 FPS 恒定节拍，避免突发性拥塞
        vTaskDelay(pdMS_TO_TICKS(need_draw_lcd ? 5 : 30));
    }
}

/**
 * @brief 【Core 0 任务】网络视频发送任务
 * @note  绑定在 Core 0（与 LwIP 网络协议栈同核），专门负责耗时的 WebSocket 图像发送，
 *        发送完毕后负责释放由 Core 1 在 PSRAM 中分配的图像内存。
 */
static void net_video_tx_task(void *arg)
{
    jpeg_packet_t pkt;
    while (1)
    {
        // 阻塞等待 Core 1 投递过来的视频帧指针
        if (xQueueReceive(s_video_tx_queue, &pkt, portMAX_DELAY) == pdTRUE)
        {
            // 发送二进制 JPEG 数据（内部自带连接状态判断与超时丢帧保护）
            doorbell_websocket_send_image((const char *)pkt.buf, pkt.len);

            // 无论发送成功还是因刚握手未连上而跳过，都必须在此释放 PSRAM 内存，形成闭环
            free(pkt.buf);
        }
    }
}

/**
 * @brief 【Core 0 任务】网络音频采集与上传任务
 * @note  绑定在 Core 0，优先级设为 6（高于视频任务的 5），确保在音视频并发时优先保障语音流畅不卡顿。
 */
static void net_audio_tx_task(void *arg)
{
    // 在内部高速 SRAM 中分配 PCM 录音缓冲区
    uint8_t *pcm_buf = heap_caps_malloc(AUDIO_PCM_CHUNK_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!pcm_buf)
    {
        ESP_LOGE(TAG, "音频发送缓冲区分配失败，任务退出");
        vTaskDelete(NULL);
        return;
    }

    while (1)
    {
        // 阻塞等待：仅当网页端开启“接听来访者声音(BIT_REMOTE_MIC)”时才唤醒录音
        xEventGroupWaitBits(s_state_group, BIT_REMOTE_MIC, pdFALSE, pdFALSE, portMAX_DELAY);

        // I2S DMA 阻塞读取 100ms 音频数据（读取期间会自动让出 CPU 给同核网络任务）
        doorbell_codec_read(pcm_buf, AUDIO_PCM_CHUNK_SIZE);

        // 通过 WebSocket 音频通道推送至服务器
        doorbell_websocket_send_audio((const char *)pcm_buf, AUDIO_PCM_CHUNK_SIZE);
    }
}

// ================= 6. 对外公开 API =================

bool doorbell_is_speaker_enabled(void)
{
    if (s_state_group == NULL)
    {
        return false;
    }
    // 原子读取状态位，判断远程对讲喇叭开关（BIT_REMOTE_SPK）是否开启
    return (xEventGroupGetBits(s_state_group) & BIT_REMOTE_SPK) != 0;
}

void doorbell_service_start(void)
{
    // 0.关闭 Wi-Fi 省电模式，确保 Wi-Fi 网络始终在线
    esp_wifi_set_ps(WIFI_PS_NONE);

    // 1. 创建 FreeRTOS 事件标志组与深度为 1 的视频指针队列
    s_state_group = xEventGroupCreate();
    s_video_tx_queue = xQueueCreate(1, sizeof(jpeg_packet_t));

    // 2. 绑定本地物理按键的短按与长按业务回调
    doorbell_button_register_front_callback(BUTTON_SINGLE_CLICK, button_register, (void *)1);
    doorbell_button_register_back_callback(BUTTON_SINGLE_CLICK, button_register, (void *)2);
    doorbell_button_register_back_callback(BUTTON_LONG_PRESS_START, button_register, (void *)3);

    // 3. 先注册 MQTT 业务指令解析回调，再启动 MQTT 客户端连接（防止漏掉刚连上时的离线/保留消息）
    doorbell_mqtt_set_callback(mqtt_cmd_handler);
    doorbell_mqtt_init();

    // 4. 创建并固定双核并发任务：
    // Core 1 专注图像采集与本地解码；Core 0 专注网络收发（音频优先级 6 > 视频优先级 5）
    xTaskCreatePinnedToCore(media_capture_task, "media_cap", 4096, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(net_audio_tx_task, "net_aud_tx", 4096, NULL, 6, NULL, 0);
    xTaskCreatePinnedToCore(net_video_tx_task, "net_vid_tx", 4096, NULL, 5, NULL, 0);

    ESP_LOGI(TAG, "Doorbell service started successfully.");
}