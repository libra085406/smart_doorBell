#include "doorbell_websocket.h"
#include "doorbell_codec.h"   // 新增：用于调用 doorbell_codec_write 播放声音
#include "doorbell_service.h" // 新增：用于调用 doorbell_is_speaker_enabled 查询喇叭开关
#include "sdkconfig.h"        // 新增：用于获取配置信息

#define TAG "doorbell_websocket"

static esp_websocket_client_handle_t websocket_audio_handle = NULL;
static esp_websocket_client_handle_t websocket_video_handle = NULL;

static void websocket_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    // 对传进来的handler_args进行强制类型转换，区分到底是哪个websocket的回调
    esp_websocket_client_handle_t current_client = (esp_websocket_client_handle_t)handler_args;

    esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;
    switch (event_id)
    {
    case WEBSOCKET_EVENT_BEGIN:
        ESP_LOGI(TAG, "WEBSOCKET_EVENT_BEGIN: %s", current_client == websocket_audio_handle ? "audio" : "video");
        break;
    case WEBSOCKET_EVENT_HEADER_RECEIVED:
        ESP_LOGI(TAG, "WEBSOCKET_EVENT_HEADER_RECEIVED: %.*s", data->data_len, data->data_ptr);
        break;
    case WEBSOCKET_EVENT_CONNECTED:
        ESP_LOGI(TAG, "WEBSOCKET_EVENT_CONNECTED: %s", current_client == websocket_audio_handle ? "audio" : "video");
        break;
    case WEBSOCKET_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "WEBSOCKET_EVENT_DISCONNECTED: %s", current_client == websocket_audio_handle ? "audio" : "video");
        break;
    case WEBSOCKET_EVENT_DATA:
        // 1. 如果是视频通道（单向推流不收数据），或者不是二进制音频帧（比如心跳包 opcode=10），直接跳过
        if (current_client == websocket_video_handle || data->op_code != 0x2)
        {
            break;
        }
        // 2. 只有当网页端点击了“开始发送我的声音”（BIT_REMOTE_SPK 为 1）时，才把 PCM 数据送给喇叭播放
        if (doorbell_is_speaker_enabled())
        {
            doorbell_codec_write((const uint8_t *)data->data_ptr, data->data_len);
        }
        break;
    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGW(TAG, "WEBSOCKET_EVENT_ERROR: %s", current_client == websocket_audio_handle ? "audio" : "video");
        break;
    case WEBSOCKET_EVENT_FINISH:
        ESP_LOGI(TAG, "WEBSOCKET_EVENT_FINISH: %s", current_client == websocket_audio_handle ? "audio" : "video");
        break;
    }
}

void doorbell_websocket_init(void)
{
    esp_websocket_client_config_t websocket_audio_cfg = {
        .uri = CONFIG_WS_AUDIO_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .reconnect_timeout_ms = 300,
        .network_timeout_ms = 3000,
    };
    esp_websocket_client_config_t websocket_image_cfg = {
        .uri = CONFIG_WS_VIDEO_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 10240,        // 分配 10KB 缓冲区，发 JPEG 大图更稳
        .reconnect_timeout_ms = 300, // 断线后 0.3 秒自动重连，无需手动点停止再开始
        .network_timeout_ms = 3000,  // 单次发送超过 3 秒判超时重连，防止底层死等
    };

    // init audio websockets
    websocket_audio_handle = esp_websocket_client_init(&websocket_audio_cfg);
    esp_websocket_register_events(websocket_audio_handle, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void *)websocket_audio_handle);
    // init video websocket
    websocket_video_handle = esp_websocket_client_init(&websocket_image_cfg);
    esp_websocket_register_events(websocket_video_handle, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void *)websocket_video_handle);
}

void doorbell_websocket_start(void)
{
    if (websocket_audio_handle)
        esp_websocket_client_start(websocket_audio_handle);
    if (websocket_video_handle)
        esp_websocket_client_start(websocket_video_handle);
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
        // 音频超时改短为 1000ms，宁可丢包也不积压卡顿
        esp_websocket_client_send_bin(websocket_audio_handle, data, len, pdMS_TO_TICKS(1000));
    }
}

void doorbell_websocket_send_image(const char *data, int len)
{
    if (websocket_video_handle && esp_websocket_client_is_connected(websocket_video_handle))
    {
        // 视频超时改短为 3000ms，保证实时低延迟
        esp_websocket_client_send_bin(websocket_video_handle, data, len, pdMS_TO_TICKS(3000));
    }
}
