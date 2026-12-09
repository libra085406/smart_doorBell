#include "doorbell_wifi.h"

#define TAG "doorbell_wifi"

// Wi-Fi 连接状态事件标志组及事件位定义
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0 // 已成功连接 AP 并获取到 IP 地址
#define WIFI_FAIL_BIT BIT1      // Wi-Fi 连接失败

// BLE 蓝牙配网二维码参数定义
#define PROV_QR_VERSION "v1"
#define PROV_TRANSPORT_BLE "ble"
#define QRCODE_BASE_URL "https://espressif.github.io/esp-jumpstart/qrcode.html"

// 内部辅助函数声明
static void get_device_service_name(char *service_name, size_t max);
static void wifi_prov_print_qr(const char *name, const char *username, const char *pop, const char *transport);
static void doorbell_wifi_nvs_init(void);

/**
 * @brief Wi-Fi、IP 及蓝牙配网全局事件回调函数
 */
static void event_handler(void *arg, esp_event_base_t event_base,
                          int32_t event_id, void *event_data)
{
    // 1. Wi-Fi 链路层事件
    if (event_base == WIFI_EVENT)
    {
        if (event_id == WIFI_EVENT_STA_START)
        {
            ESP_LOGI(TAG, "正在连接 Wi-Fi 热点 (AP)...");
            esp_wifi_connect();
        }
        else if (event_id == WIFI_EVENT_STA_DISCONNECTED)
        {
            ESP_LOGW(TAG, "Wi-Fi 连接断开，正在尝试重连...");
            esp_wifi_connect();
        }
    }

    // 2. TCP/IP 协议栈事件
    if (event_base == IP_EVENT)
    {
        if (event_id == IP_EVENT_STA_GOT_IP)
        {
            ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
            ESP_LOGI(TAG, "Wi-Fi 连接成功，获取 IP 地址: " IPSTR, IP2STR(&event->ip_info.ip));
            xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        }
    }

    // 3. 配网管理器事件
    if (event_base == NETWORK_PROV_EVENT)
    {
        switch (event_id)
        {
        case NETWORK_PROV_START:
            ESP_LOGI(TAG, "蓝牙配网服务已启动，等待手机端配置...");
            break;

        case NETWORK_PROV_WIFI_CRED_RECV:
        {
            wifi_sta_config_t *wifi_sta_cfg = (wifi_sta_config_t *)event_data;
            ESP_LOGI(TAG, "收到配网凭据 -> SSID: %s | 密码: %s",
                     (const char *)wifi_sta_cfg->ssid,
                     (const char *)wifi_sta_cfg->password);
            break;
        }

        case NETWORK_PROV_WIFI_CRED_FAIL:
        {
            network_prov_wifi_sta_fail_reason_t *reason = (network_prov_wifi_sta_fail_reason_t *)event_data;
            ESP_LOGE(TAG, "Wi-Fi 配网失败！原因: %s,请重置设备后重新配网",
                     (*reason == NETWORK_PROV_WIFI_STA_AUTH_ERROR) ? "热点密码认证失败" : "未扫描到目标热点");
            network_prov_mgr_reset_wifi_sm_state_on_failure();
            break;
        }

        case NETWORK_PROV_WIFI_CRED_SUCCESS:
            ESP_LOGI(TAG, "Wi-Fi 配网验证成功");
            break;

        case NETWORK_PROV_END:
            // 配网流程结束，注销管理器并释放相关资源
            network_prov_mgr_deinit();
            break;

        default:
            break;
        }
    }

    // 4. BLE 蓝牙传输层连接事件
    if (event_base == PROTOCOMM_TRANSPORT_BLE_EVENT)
    {
        switch (event_id)
        {
        case PROTOCOMM_TRANSPORT_BLE_CONNECTED:
            ESP_LOGI(TAG, "手机蓝牙已建立连接");
            break;
        case PROTOCOMM_TRANSPORT_BLE_DISCONNECTED:
            ESP_LOGI(TAG, "手机蓝牙已断开连接");
            break;
        default:
            break;
        }
    }

    // 5. 配网安全会话握手事件
    if (event_base == PROTOCOMM_SECURITY_SESSION_EVENT)
    {
        switch (event_id)
        {
        case PROTOCOMM_SECURITY_SESSION_SETUP_OK:
            ESP_LOGI(TAG, "配网安全加密会话建立成功");
            break;
        case PROTOCOMM_SECURITY_SESSION_INVALID_SECURITY_PARAMS:
            ESP_LOGE(TAG, "安全会话建立失败：安全参数无效");
            break;
        case PROTOCOMM_SECURITY_SESSION_CREDENTIALS_MISMATCH:
            ESP_LOGE(TAG, "安全会话建立失败：校验码 (PoP) 不匹配");
            break;
        default:
            break;
        }
    }
}

void doorbell_wifi_reset(void)
{
    esp_wifi_restore();
    esp_restart();
}

void doorbell_wifi_init(void)
{
    // 1. 初始化 NVS（用于持久化存储 Wi-Fi 账号密码）与底层网络协议栈
    doorbell_wifi_nvs_init();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_wifi_event_group = xEventGroupCreate();

    // 2. 创建默认 Wi-Fi STA 网络接口并初始化 Wi-Fi 驱动
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // 3. 注册 Wi-Fi、IP 及蓝牙配网相关的系统事件监听
    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    esp_event_handler_instance_t instance_network_prov;
    esp_event_handler_instance_t instance_ble_transport;
    esp_event_handler_instance_t instance_security_session;

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_got_ip));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(NETWORK_PROV_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_network_prov));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(PROTOCOMM_TRANSPORT_BLE_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_ble_transport));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(PROTOCOMM_SECURITY_SESSION_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_security_session));

    // 4. 初始化蓝牙配网管理器（配网完成后自动释放 BLE 占用的内存）
    esp_netif_create_default_wifi_ap();
    network_prov_mgr_config_t config = {
        .network_prov_wifi_conn_cfg = {
            .wifi_conn_attempts = 5, // 单次配网最大尝试连接热点次数
        },
        .scheme = network_prov_scheme_ble,
        .scheme_event_handler = NETWORK_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BLE,
    };
    ESP_ERROR_CHECK(network_prov_mgr_init(config));

    // 5. 查询 NVS 判断设备是否已配过网
    bool provisioned = false;
    ESP_ERROR_CHECK(network_prov_mgr_is_wifi_provisioned(&provisioned));

    if (!provisioned)
    {
        ESP_LOGI(TAG, "设备尚未配网，启动 BLE 蓝牙配网流程...");

        // 生成唯一蓝牙广播名称（格式：PROV_XXXXXX）
        char service_name[12];
        get_device_service_name(service_name, sizeof(service_name));

        // 配置 Security 1 安全等级与持有证明校验码 (PoP)
        network_prov_security_t security = NETWORK_PROV_SECURITY_1;
        const char *pop = "abcd1234";
        const char *username = NULL;

        // 设置自定义 BLE 服务 UUID（与 Espressif 官方配网 App 匹配）
        uint8_t custom_service_uuid[] = {
            0xb4,
            0xdf,
            0x5a,
            0x1c,
            0x3f,
            0x6b,
            0xf4,
            0xbf,
            0xea,
            0x4a,
            0x82,
            0x03,
            0x04,
            0x90,
            0x1a,
            0x02,
        };
        network_prov_scheme_ble_set_service_uuid(custom_service_uuid);

        // 启动蓝牙配网并在串口打印配网二维码
        ESP_ERROR_CHECK(network_prov_mgr_start_provisioning(security, (const void *)pop, service_name, NULL));
        wifi_prov_print_qr(service_name, username, pop, PROV_TRANSPORT_BLE);
    }
    else
    {
        ESP_LOGI(TAG, "检测到已保存的配网信息，直接启动 Wi-Fi STA 连接...");
        // 释放配网管理器并释放蓝牙内存
        network_prov_mgr_deinit();
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_wifi_start();
    }

    ESP_LOGI(TAG, "Wi-Fi STA 模式初始化完成，等待网络连接就绪...");

    // 6. 阻塞等待直到成功获取 IP 地址，确保后续 MQTT/WebSocket 启动时网络已可用
    xEventGroupWaitBits(s_wifi_event_group,
                        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                        pdFALSE,
                        pdFALSE,
                        portMAX_DELAY);

    ESP_LOGI(TAG, "Wi-Fi 初始化及联网流程完成，网络已就绪");
}

/**
 * @brief 基于 STA MAC 地址后三字节生成唯一的蓝牙配网广播名称（如 PROV_9EA928）
 * @param service_name 输出名称字符串缓冲区
 * @param max          缓冲区最大长度
 */
static void get_device_service_name(char *service_name, size_t max)
{
    uint8_t eth_mac[6];
    const char *ssid_prefix = "PROV_";
    esp_wifi_get_mac(WIFI_IF_STA, eth_mac);
    snprintf(service_name, max, "%s%02X%02X%02X",
             ssid_prefix, eth_mac[3], eth_mac[4], eth_mac[5]);
}

/**
 * @brief 生成配网 JSON 载荷并在串口终端打印二维码及备用网页链接
 * @param name      蓝牙广播设备名称
 * @param username  安全会话用户名（Security 1 模式下为 NULL）
 * @param pop       持有证明校验码 (Proof of Possession)
 * @param transport 传输方式（如 "ble"）
 */
static void wifi_prov_print_qr(const char *name, const char *username, const char *pop, const char *transport)
{
    if (!name)
    {
        ESP_LOGW(TAG, "无法生成配网二维码：缺少设备名称参数");
        return;
    }

    char payload[150] = {0};
    if (pop)
    {
        snprintf(payload, sizeof(payload),
                 "{\"ver\":\"%s\",\"name\":\"%s\",\"pop\":\"%s\",\"transport\":\"%s\"}",
                 PROV_QR_VERSION, name, pop, PROV_TRANSPORT_BLE);
    }
    else
    {
        snprintf(payload, sizeof(payload),
                 "{\"ver\":\"%s\",\"name\":\"%s\",\"transport\":\"%s\"}",
                 PROV_QR_VERSION, name, PROV_TRANSPORT_BLE);
    }

    ESP_LOGI(TAG, "请使用 Espressif 配网 App 扫描下方二维码进行配网：");
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    esp_qrcode_generate(&cfg, payload);
    ESP_LOGI(TAG, "若终端无法正常显示二维码，可复制以下链接到浏览器打开：\n%s?data=%s",
             QRCODE_BASE_URL, payload);
}

/**
 * @brief 初始化非易失性存储 (NVS)，若分区满或版本不兼容则自动擦除重建
 */
static void doorbell_wifi_nvs_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
}