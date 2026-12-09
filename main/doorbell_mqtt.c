#include "doorbell_mqtt.h"
#include "sdkconfig.h" // 用于获取 menuconfig 中的配置宏

#define TAG "doorbell_mqtt"

static doorbell_mqtt_callback_t g_callback = NULL; // 外部注册的指令接收回调函数
static esp_mqtt_client_handle_t s_client = NULL;   // MQTT 客户端句柄
static bool s_is_connected = false;                // 当前 MQTT 连接状态标志

/**
 * @brief 若错误码非零，则打印底层错误详情
 */
static void log_error_if_nonzero(const char *message, int error_code)
{
    if (error_code != 0)
    {
        ESP_LOGE(TAG, "底层错误 [%s]: 0x%x", message, error_code);
    }
}

/**
 * @brief MQTT 全局事件回调函数
 */
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    ESP_LOGD(TAG, "事件循环分发: base=%s, event_id=%" PRIi32 "", base, event_id);
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;
    int msg_id;

    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT 服务器连接成功");
        s_is_connected = true;
        // 连接成功后订阅控制指令主题（QoS 0）
        msg_id = esp_mqtt_client_subscribe(client, CONFIG_MQTT_CMD_TOPIC, 0);
        ESP_LOGI(TAG, "已发送订阅请求, topic=%s, msg_id=%d", CONFIG_MQTT_CMD_TOPIC, msg_id);
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT 服务器连接已断开");
        s_is_connected = false;
        break;

    case MQTT_EVENT_SUBSCRIBED:
        ESP_LOGI(TAG, "主题订阅成功, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_UNSUBSCRIBED:
        ESP_LOGI(TAG, "已取消主题订阅, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_PUBLISHED:
        ESP_LOGI(TAG, "消息发布成功, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_DATA:
        ESP_LOGI(TAG, "收到订阅消息 -> 主题: %.*s | 内容: %.*s",
                 event->topic_len, event->topic,
                 event->data_len, event->data);

        // 按指定长度解析 JSON 载荷（避免未以 '\0' 结尾导致越界）
        cJSON *root = cJSON_ParseWithLength(event->data, event->data_len);
        if (root == NULL)
        {
            ESP_LOGW(TAG, "JSON 解析失败，忽略非法数据");
            break;
        }

        // 提取控制指令的三个核心字段：cmd（命令）、type（类型）、dir（方向/参数）
        cJSON *cmd_item = cJSON_GetObjectItem(root, "cmd");
        cJSON *type_item = cJSON_GetObjectItem(root, "type");
        cJSON *dir_item = cJSON_GetObjectItem(root, "dir");

        if (cJSON_IsString(cmd_item) && cJSON_IsString(type_item) && cJSON_IsString(dir_item))
        {
            if (g_callback != NULL)
            {
                g_callback(cmd_item->valuestring, type_item->valuestring, dir_item->valuestring);
            }
        }
        else
        {
            ESP_LOGW(TAG, "JSON 缺少必要字段或类型错误 (需包含字符串类型的 cmd/type/dir)");
        }

        cJSON_Delete(root);
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT 发生运行错误");
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT)
        {
            log_error_if_nonzero("esp-tls 底层报告", event->error_handle->esp_tls_last_esp_err);
            log_error_if_nonzero("TLS 协议栈报告", event->error_handle->esp_tls_stack_err);
            log_error_if_nonzero("传输层 Socket 错误码", event->error_handle->esp_transport_sock_errno);
            ESP_LOGE(TAG, "Socket 错误描述: %s", strerror(event->error_handle->esp_transport_sock_errno));
        }
        break;

    default:
        ESP_LOGI(TAG, "收到其他 MQTT 事件, event_id=%d", event->event_id);
        break;
    }
}

void doorbell_mqtt_init(void)
{
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = CONFIG_BROKER_URL,
    };

    s_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(s_client);
}

void doorbell_mqtt_set_callback(doorbell_mqtt_callback_t callback)
{
    g_callback = callback;
}

void doorbell_mqtt_publish(const char *topic, const char *data)
{
    if (s_client == NULL || !s_is_connected)
    {
        ESP_LOGW(TAG, "MQTT 未连接，无法发送消息 (topic=%s)", topic);
        return;
    }

    int msg_id = esp_mqtt_client_publish(s_client, topic, data, 0, 0, 0);
    ESP_LOGI(TAG, "消息已提交发送, topic=%s, msg_id=%d", topic, msg_id);
}