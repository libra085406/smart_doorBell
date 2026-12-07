#include "doorbell_mqtt.h"
#include "sdkconfig.h"

#define TAG "doorbell_mqtt"

static doorbell_mqtt_callback_t g_callback = NULL;
static esp_mqtt_client_handle_t s_client   = NULL;
static bool s_is_connected                 = false;

static void log_error_if_nonzero(const char *message, int error_code)
{
    if (error_code != 0)
    {
        ESP_LOGE(TAG, "Last error %s: 0x%x", message, error_code);
    }
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    ESP_LOGD(TAG, "Event dispatched from event loop base=%s, event_id=%" PRIi32 "", base, event_id);
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;
    int msg_id;

    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_CONNECTED");
        s_is_connected = true;
        msg_id = esp_mqtt_client_subscribe(client, CONFIG_MQTT_CMD_TOPIC, 0);
        ESP_LOGI(TAG, "sent subscribe successful, msg_id=%d", msg_id);
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_DISCONNECTED");
        s_is_connected = false;
        break;

    case MQTT_EVENT_SUBSCRIBED:
        ESP_LOGI(TAG, "MQTT_EVENT_SUBSCRIBED, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_UNSUBSCRIBED:
        ESP_LOGI(TAG, "MQTT_EVENT_UNSUBSCRIBED, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_PUBLISHED:
        ESP_LOGI(TAG, "MQTT_EVENT_PUBLISHED, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_DATA:
        ESP_LOGI(TAG, "MQTT_EVENT_DATA");
        printf("TOPIC=%.*s\r\n", event->topic_len, event->topic);
        printf("DATA=%.*s\r\n", event->data_len, event->data);

        cJSON *root = cJSON_ParseWithLength(event->data, event->data_len);
        if (root == NULL)
        {
            ESP_LOGW(TAG, "JSON 解析失败，忽略非法数据");
            break;
        }

        cJSON *cmd_item  = cJSON_GetObjectItem(root, "cmd");
        cJSON *type_item = cJSON_GetObjectItem(root, "type");
        cJSON *dir_item  = cJSON_GetObjectItem(root, "dir");

        if (cJSON_IsString(cmd_item) && cJSON_IsString(type_item) && cJSON_IsString(dir_item))
        {
            if (g_callback != NULL)
            {
                g_callback(cmd_item->valuestring, type_item->valuestring, dir_item->valuestring);
            }
        }
        else
        {
            ESP_LOGW(TAG, "JSON 缺少必要字段 (cmd/type/dir)");
        }

        cJSON_Delete(root);
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGI(TAG, "MQTT_EVENT_ERROR");
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT)
        {
            log_error_if_nonzero("reported from esp-tls", event->error_handle->esp_tls_last_esp_err);
            log_error_if_nonzero("reported from tls stack", event->error_handle->esp_tls_stack_err);
            log_error_if_nonzero("captured as transport's socket errno", event->error_handle->esp_transport_sock_errno);
            ESP_LOGI(TAG, "Last errno string (%s)", strerror(event->error_handle->esp_transport_sock_errno));
        }
        break;

    default:
        ESP_LOGI(TAG, "Other event id:%d", event->event_id);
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
        ESP_LOGW(TAG, "MQTT 未连接，无法发送消息");
        return;
    }
    int msg_id = esp_mqtt_client_publish(s_client, topic, data, 0, 0, 0);
    ESP_LOGI(TAG, "发送成功, topic=%s, msg_id=%d", topic, msg_id);
}