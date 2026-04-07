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

// ─── 状态变量 ���───────────────────────────────────────────────────────────
static volatile bool     s_synced   = false;
static volatile uint8_t  s_channel  = 1;
static volatile uint32_t s_last_hb  = 0;

static espnow_on_data_t  g_on_data_callback = NULL;
static QueueHandle_t     s_recv_queue = NULL;
static uint16_t          s_tx_seq = 0;

static const uint8_t s_s3_mac[6] = S3_MAC;

#define SYNC_TIMEOUT_MS   3000
#define SCAN_DWELL_MS     80
#define RECV_QUEUE_SIZE   5

// ─── 接收队列消息 ───���────────────────────────────────────────────────────
typedef struct {
    uint16_t len;
    uint8_t  data[ESPNOW_MAX_PAYLOAD];
} espnow_msg_t;

// ─── 接收回调（WiFi task 上下文，必须快速返回） ──────────────────────────
static void espnow_recv_cb(const esp_now_recv_info_t *info,
                           const uint8_t *data, int len)
{
    // 校验发送方 MAC
    if (memcmp(info->src_addr, s_s3_mac, 6) != 0) {
        return;
    }

    if (len < 5) return;
    const espnow_packet_t *pkt = (const espnow_packet_t *)data;

    if (pkt->type == ESPNOW_PKT_HEARTBEAT) {
        uint8_t s3_channel = pkt->channel;
        if (!s_synced || s_channel != s3_channel) {
            s_channel = s3_channel;
            esp_wifi_set_channel(s3_channel, WIFI_SECOND_CHAN_NONE);
            s_synced = true;
            ESP_LOGI(TAG, "channel sync -> %d", s3_channel);
        }
        s_last_hb = xTaskGetTickCount();
    }
    else if (pkt->type == ESPNOW_PKT_DATA && pkt->len > 0) {
        espnow_msg_t msg;
        msg.len = pkt->len;
        if (msg.len > ESPNOW_MAX_PAYLOAD) msg.len = ESPNOW_MAX_PAYLOAD;
        memcpy(msg.data, pkt->payload, msg.len);
        xQueueSend(s_recv_queue, &msg, 0);
    }
}

// ─── 数据处理任务 ��───────────────────���───────────────────────────────────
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

// ─── 信道扫描任务 ────────────────────────────────────��───────────────────
static void channel_scan_task(void *arg)
{
    while (true) {
        if (s_synced) {
            uint32_t elapsed = (xTaskGetTickCount() - s_last_hb)
                               * portTICK_PERIOD_MS;
            if (elapsed < SYNC_TIMEOUT_MS) {
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
            s_synced = false;
            ESP_LOGI(TAG, "heartbeat timeout, retry last ch%d first", s_channel);

            /* 先在最后已知信道等 1.2s（3 个心跳周期） */
            esp_wifi_set_channel(s_channel, WIFI_SECOND_CHAN_NONE);
            vTaskDelay(pdMS_TO_TICKS(1200));
            if (s_synced) {
                ESP_LOGI(TAG, "recovered on ch%d", s_channel);
                continue;
            }
            ESP_LOGI(TAG, "last ch failed, full scan");
        }

        for (uint8_t ch = 1; ch <= 13; ch++) {
            esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
            ESP_LOGD(TAG, "scanning ch%d", ch);
            vTaskDelay(pdMS_TO_TICKS(SCAN_DWELL_MS));

            if (s_synced) {
                ESP_LOGI(TAG, "synced on channel %d", s_channel);
                break;
            }
        }
    }
}

// ─── WiFi STA 初始化（不连 AP） ─────────────────────────────────────────
static void wifi_sta_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi STA initialized (no AP connection)");
}

// ─── 公共 API ────────────────────────────────────────────────────────────
void espnow_driver_init(espnow_on_data_t on_data_callback)
{
    g_on_data_callback = on_data_callback;

    // 设定 C3 自身 MAC（必须在 WiFi/BT init 之前）
    uint8_t c3_mac[6] = C3_MAC;
    ESP_ERROR_CHECK(esp_base_mac_addr_set(c3_mac));
    ESP_LOGI(TAG, "C3 MAC set to %02X:%02X:%02X:%02X:%02X:%02X",
             c3_mac[0], c3_mac[1], c3_mac[2], c3_mac[3], c3_mac[4], c3_mac[5]);

    // WiFi STA
    wifi_sta_init();

    // ESP-NOW
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_recv_cb));

    // 添加 S3 为单播 peer
    esp_now_peer_info_t peer = {
        .channel = 0,
        .encrypt = false,
        .ifidx   = WIFI_IF_STA,
    };
    memcpy(peer.peer_addr, s_s3_mac, 6);
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    ESP_LOGI(TAG, "S3 peer added: %02X:%02X:%02X:%02X:%02X:%02X",
             s_s3_mac[0], s_s3_mac[1], s_s3_mac[2],
             s_s3_mac[3], s_s3_mac[4], s_s3_mac[5]);

    // 创建接收队列和任务
    s_recv_queue = xQueueCreate(RECV_QUEUE_SIZE, sizeof(espnow_msg_t));
    xTaskCreate(espnow_process_task, "espnow_proc", 2560, NULL, 8, NULL);
    xTaskCreate(channel_scan_task, "espnow_scan", 3072, NULL, 5, NULL);

    ESP_LOGI(TAG, "ESP-NOW driver initialized");
}

esp_err_t espnow_driver_send(const uint8_t *data, uint16_t len)
{
    if (!s_synced) {
        ESP_LOGW(TAG, "not synced, send dropped");
        return ESP_ERR_INVALID_STATE;
    }
    if (len > ESPNOW_MAX_PAYLOAD) {
        return ESP_ERR_INVALID_SIZE;
    }

    espnow_packet_t pkt = {
        .type    = ESPNOW_PKT_DATA,
        .channel = s_channel,
        .seq     = s_tx_seq++,
        .len     = (uint8_t)len,
    };
    memcpy(pkt.payload, data, len);

    size_t total = offsetof(espnow_packet_t, payload) + len;
    esp_err_t ret = esp_now_send(s_s3_mac, (uint8_t *)&pkt, total);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "send failed: %s", esp_err_to_name(ret));
    }
    return ret;
}

bool espnow_driver_is_synced(void)
{
    return s_synced;
}
