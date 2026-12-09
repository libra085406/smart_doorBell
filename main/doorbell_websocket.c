#include "doorbell_websocket.h"
#include "doorbell_codec.h"   // 用于调用 doorbell_codec_write 播放音频
#include "doorbell_service.h" // 用于查询远程喇叭开关状态
#include "sdkconfig.h"        // 用于获取 menuconfig 中的配置宏

#define TAG "doorbell_websocket"

// 音频和视频的 WebSocket 客户端句柄
static esp_websocket_client_handle_t websocket_audio_handle = NULL;
static esp_websocket_client_handle_t websocket_video_handle = NULL;

/**
 * @brief WebSocket 全局事件回调函数（音频与视频共用）
 */
static void websocket_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    // 通过传入的自定义参数区分当前触发事件的是音频通道还是视频通道
    esp_websocket_client_handle_t current_client = (esp_websocket_client_handle_t)handler_args;
    const char *channel_name = (current_client == websocket_audio_handle) ? "音频" : "视频";

    esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;

    switch (event_id)
    {
    case WEBSOCKET_EVENT_BEGIN:
        ESP_LOGI(TAG, "[%s通道] 开始启动 WebSocket 客户端", channel_name);
        break;

    case WEBSOCKET_EVENT_HEADER_RECEIVED:
        ESP_LOGI(TAG, "[%s通道] 收到握手响应头: %.*s", channel_name, data->data_len, data->data_ptr);
        break;

    case WEBSOCKET_EVENT_CONNECTED:
        ESP_LOGI(TAG, "[%s通道] WebSocket 连接成功", channel_name);
        break;

    case WEBSOCKET_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "[%s通道] WebSocket 连接已断开", channel_name);
        break;

    case WEBSOCKET_EVENT_DATA:
        // 1. 过滤视频通道；同时兼容完整二进制帧 (0x2) 与 TCP 拆包后的续传帧 (0x0)
        if (current_client == websocket_video_handle || (data->op_code != 0x2 && data->op_code != 0x0))
        {
            break;
        }
        // 2. 16-bit PCM 每采样占 2 字节，按偶数长度截断写入，防止视频高负载拆包时高低字节错位引发尖啸
        if (doorbell_is_speaker_enabled() && data->data_len >= 2)
        {
            int valid_len = data->data_len & ~1;
            doorbell_codec_write((const uint8_t *)data->data_ptr, valid_len);
        }
        break;

    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGE(TAG, "[%s通道] WebSocket 发生错误", channel_name);
        break;

    case WEBSOCKET_EVENT_FINISH:
        ESP_LOGI(TAG, "[%s通道] WebSocket 会话结束", channel_name);
        break;

    default:
        break;
    }
}

void doorbell_websocket_init(void)
{
    // 音频 WebSocket 配置
    esp_websocket_client_config_t websocket_audio_cfg = {
        .uri = CONFIG_WS_AUDIO_URL,
        .buffer_size = 4096,                        // 增大音频发送缓冲区（需大于单次发送的 3200 字节），防止写满断连
        .reconnect_timeout_ms = 300,                // 断线后 300ms 自动重连
        .network_timeout_ms = 3000,                 // 网络请求超时时间 3s
        .crt_bundle_attach = esp_crt_bundle_attach, // 绑定默认根证书包以支持 WSS 加密连接
    };

    // 视频 WebSocket 配置
    esp_websocket_client_config_t websocket_image_cfg = {
        .uri = CONFIG_WS_VIDEO_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 10240,        // 分配 10KB 发送缓冲区，避免传输单帧较大的 JPEG 图片时发生拆包或溢出
        .reconnect_timeout_ms = 300, // 断线后 300ms 自动重连，恢复画面推流
        .network_timeout_ms = 3000,  // 单次发送超过 3s 判定超时并触发重连，防止底层任务阻塞
    };

    // 初始化并注册音频 WebSocket 事件
    websocket_audio_handle = esp_websocket_client_init(&websocket_audio_cfg);
    esp_websocket_register_events(websocket_audio_handle, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void *)websocket_audio_handle);

    // 初始化并注册视频 WebSocket 事件
    websocket_video_handle = esp_websocket_client_init(&websocket_image_cfg);
    esp_websocket_register_events(websocket_video_handle, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void *)websocket_video_handle);
}

void doorbell_websocket_start(void)
{
    if (websocket_audio_handle)
    {
        esp_websocket_client_start(websocket_audio_handle);
    }
    if (websocket_video_handle)
    {
        esp_websocket_client_start(websocket_video_handle);
    }
}

void doorbell_websocket_close(void)
{
    if (websocket_audio_handle)
    {
        esp_websocket_client_stop(websocket_audio_handle);
    }
    if (websocket_video_handle)
    {
        esp_websocket_client_stop(websocket_video_handle);
    }
}

void doorbell_websocket_send_audio(const char *data, int len)
{
    if (websocket_audio_handle && esp_websocket_client_is_connected(websocket_audio_handle))
    {
        // 超时设为 500ms，网络偶发抖动时直接丢弃当前包，防止等锁导致后续语音积压和重连
        esp_websocket_client_send_bin(websocket_audio_handle, data, len, pdMS_TO_TICKS(500));
    }
}

void doorbell_websocket_send_image(const char *data, int len)
{
    if (websocket_video_handle && esp_websocket_client_is_connected(websocket_video_handle))
    {
        // 设置发送超时为 800ms，保障视频监控画面的实时性与低延迟
        esp_websocket_client_send_bin(websocket_video_handle, data, len, pdMS_TO_TICKS(800));
    }
}