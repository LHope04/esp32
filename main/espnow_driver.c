#include "espnow_driver.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_now.h"
#include "esp_mac.h"
#include <string.h>

static const char *TAG = "ESPNOW";

// ─── 状态变量 ────────────────────────────────────────────────────────────
static espnow_on_data_t  g_on_data_callback = NULL;
static QueueHandle_t     s_recv_queue = NULL;
static uint16_t          s_tx_seq = 0;
static volatile bool     s_send_ack = false;
static SemaphoreHandle_t s_send_sem = NULL;

static const uint8_t s_s3_mac[6] = S3_MAC;

#define AP_CHANNEL       1
#define RECV_QUEUE_SIZE  5

// ─── 接收队列消息 ────────────────────────────────────────────────────────
typedef struct {
    uint16_t len;
    uint8_t  data[ESPNOW_MAX_PAYLOAD];
} espnow_msg_t;

// ─── 发送回调（ACK 跟踪） ────────────────────────────────────────────────
static void espnow_send_cb(const esp_now_send_info_t *tx_info,
                           esp_now_send_status_t status)
{
    if (!tx_info || !tx_info->des_addr) return;
    if (memcmp(tx_info->des_addr, s_s3_mac, 6) != 0) return;
    s_send_ack = (status == ESP_NOW_SEND_SUCCESS);
    xSemaphoreGive(s_send_sem);
}

// ─── 接收回调（WiFi task 上下文，必须快速返回） ──────────────────────────
static void espnow_recv_cb(const esp_now_recv_info_t *info,
                           const uint8_t *data, int len)
{
    if (memcmp(info->src_addr, s_s3_mac, 6) != 0) return;
    if (len < (int)offsetof(espnow_packet_t, payload)) return;

    const espnow_packet_t *pkt = (const espnow_packet_t *)data;
    if (pkt->type == ESPNOW_PKT_DATA && pkt->len > 0) {
        espnow_msg_t msg;
        msg.len = pkt->len;
        if (msg.len > ESPNOW_MAX_PAYLOAD) msg.len = ESPNOW_MAX_PAYLOAD;
        memcpy(msg.data, pkt->payload, msg.len);
        xQueueSend(s_recv_queue, &msg, 0);
    }
}

// ─── 数据处理任务 ────────────────────────────────────────────────────────
static void espnow_process_task(void *arg)
{
    espnow_msg_t msg;
    while (true) {
        if (xQueueReceive(s_recv_queue, &msg, portMAX_DELAY) == pdPASS) {
            if (g_on_data_callback) {
                g_on_data_callback(msg.data, msg.len);
            }
        }
    }
}

// ─── WiFi APSTA 初始化（AP 锁信道，ESP-NOW 走 STA） ─────────────────────
static void wifi_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));

    wifi_config_t ap_cfg = {
        .ap = {
            .ssid           = "ESP32C3_ESPNOW",
            .ssid_len       = 14,
            .channel        = AP_CHANNEL,
            .max_connection = 0,
            .authmode       = WIFI_AUTH_WPA2_PSK,
            .password       = "espnow00",
            .ssid_hidden    = 1,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    ESP_LOGI(TAG, "WiFi APSTA initialized, AP on ch %d (hidden, PS=NONE)", AP_CHANNEL);
}

// ─── 公共 API ────────────────────────────────────────────────────────────
void espnow_driver_init(espnow_on_data_t on_data_callback)
{
    g_on_data_callback = on_data_callback;

    uint8_t c3_mac[6] = C3_MAC;
    ESP_ERROR_CHECK(esp_base_mac_addr_set(c3_mac));
    ESP_LOGI(TAG, "C3 MAC set to %02X:%02X:%02X:%02X:%02X:%02X",
             c3_mac[0], c3_mac[1], c3_mac[2], c3_mac[3], c3_mac[4], c3_mac[5]);

    wifi_init();

    /* ESP-NOW */
    s_send_sem = xSemaphoreCreateBinary();
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_recv_cb));
    ESP_ERROR_CHECK(esp_now_register_send_cb(espnow_send_cb));

    esp_err_t rate_err = esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_1M_L);
    if (rate_err != ESP_OK) {
        ESP_LOGW(TAG, "set espnow rate failed: %s", esp_err_to_name(rate_err));
    }

    esp_now_peer_info_t peer = {
        .channel = 0,
        .encrypt = false,
        .ifidx   = WIFI_IF_STA,
    };
    memcpy(peer.peer_addr, s_s3_mac, 6);
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    ESP_LOGI(TAG, "S3 peer added");

    s_recv_queue = xQueueCreate(RECV_QUEUE_SIZE, sizeof(espnow_msg_t));
    xTaskCreate(espnow_process_task, "espnow_proc", 2560, NULL, 8, NULL);

    ESP_LOGI(TAG, "ESP-NOW driver initialized (APSTA, ch %d)", AP_CHANNEL);
}

#define SEND_RETRY_MAX   3
#define SEND_ACK_WAIT_MS 30

esp_err_t espnow_driver_send(const uint8_t *data, uint16_t len)
{
    if (len > ESPNOW_MAX_PAYLOAD) return ESP_ERR_INVALID_SIZE;

    size_t total = offsetof(espnow_packet_t, payload) + len;

    for (int attempt = 0; attempt < SEND_RETRY_MAX; attempt++) {
        espnow_packet_t pkt = {
            .type    = ESPNOW_PKT_DATA,
            .channel = AP_CHANNEL,
            .seq     = s_tx_seq++,
            .len     = (uint8_t)len,
        };
        memcpy(pkt.payload, data, len);

        s_send_ack = false;
        xSemaphoreTake(s_send_sem, 0);
        esp_err_t ret = esp_now_send(s_s3_mac, (uint8_t *)&pkt, total);
        if (ret != ESP_OK) continue;

        if (xSemaphoreTake(s_send_sem, pdMS_TO_TICKS(SEND_ACK_WAIT_MS)) == pdTRUE
            && s_send_ack) {
            return ESP_OK;
        }
    }
    ESP_LOGW(TAG, "send failed after %d retries", SEND_RETRY_MAX);
    return ESP_FAIL;
}

bool espnow_driver_is_synced(void)
{
    return true;
}
