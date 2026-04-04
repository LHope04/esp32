# ESP-NOW C3 端实现文档

> 配套 S3（JC3636K718 Knob）的 ESP-NOW 通信层
> ESP-IDF v5.x · ESP32-C3

---

## 1. 概述

S3 每隔 1 秒广播一个**心跳包**，包含它当前所在的 WiFi 信道。
C3 的任务是：

1. 上电后扫信道，找到 S3 的心跳包。
2. 锁定该信道，进入正常通信状态。
3. 如果超过 5 秒收不到心跳，重新扫信道（应对 S3 切换了 WiFi 网络）。

---

## 2. 数据包格式

与 S3 共享同一个结构体（两端必须完全一致）：

```c
#define ESPNOW_PKT_HEARTBEAT  0x01
#define ESPNOW_PKT_DATA       0x02
#define ESPNOW_MAX_PAYLOAD    245

typedef struct {
    uint8_t  type;       // ESPNOW_PKT_*
    uint8_t  channel;    // 发送方当前信道
    uint16_t seq;        // 滚动序号（用于检测丢包）
    uint8_t  len;        // payload 字节数（心跳包为 0）
    uint8_t  payload[ESPNOW_MAX_PAYLOAD];
} __attribute__((packed)) espnow_packet_t;
```

---

## 3. C3 状态机

```
┌────────────────┐
│   SCANNING     │  上电 / 失联 5 秒后进入
│  轮询 ch1-13   │
└───────┬────────┘
        │ 收到心跳包（type=0x01），记录 channel 字段
        ▼
┌────────────────┐        超过 5 秒未收到心跳
│   SYNCED       │ ─────────────────────────────→ SCANNING
│  正常收发数据  │
└────────────────┘
```

---

## 4. 初始化顺序

```c
// 1. NVS
nvs_flash_init();

// 2. WiFi – STA 模式，不连接任何 AP
esp_netif_init();
esp_event_loop_create_default();
esp_netif_create_default_wifi_sta();
wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
esp_wifi_init(&cfg);
esp_wifi_set_mode(WIFI_MODE_STA);
esp_wifi_start();
// 不调用 esp_wifi_connect()

// 3. ESP-NOW
esp_now_init();
esp_now_register_recv_cb(on_data_recv);

// 4. 注册广播 peer
esp_now_peer_info_t peer = {
    .channel = 0,
    .encrypt = false,
    .ifidx   = WIFI_IF_STA,
};
memset(peer.peer_addr, 0xFF, 6);
esp_now_add_peer(&peer);

// 5. 启动扫信道任务
xTaskCreate(channel_scan_task, "espnow_scan", 3072, NULL, 5, NULL);
```

---

## 5. 扫信道任务

```c
static volatile bool     s_synced   = false;
static volatile uint8_t  s_channel  = 1;
static volatile uint32_t s_last_hb  = 0;  // xTaskGetTickCount() 时的心跳时刻

#define SYNC_TIMEOUT_MS   5000
#define SCAN_DWELL_MS     150   // 每个信道等待时间

static void channel_scan_task(void *arg)
{
    while (true) {
        // 已同步状态：监听超时
        if (s_synced) {
            uint32_t elapsed = (xTaskGetTickCount() - s_last_hb)
                               * portTICK_PERIOD_MS;
            if (elapsed < SYNC_TIMEOUT_MS) {
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
            // 超时，重新扫描
            s_synced = false;
            ESP_LOGI(TAG, "heartbeat timeout, re-scanning");
        }

        // 扫描阶段：轮询 ch1-13
        for (uint8_t ch = 1; ch <= 13; ch++) {
            esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
            vTaskDelay(pdMS_TO_TICKS(SCAN_DWELL_MS));

            if (s_synced) {
                ESP_LOGI(TAG, "synced on channel %d", s_channel);
                break;
            }
        }
    }
}
```

---

## 6. 接收回调

```c
static void on_data_recv(const esp_now_recv_info_t *info,
                         const uint8_t *data, int len)
{
    if (len < 5) return;  // 至少要有 header
    const espnow_packet_t *pkt = (const espnow_packet_t *)data;

    if (pkt->type == ESPNOW_PKT_HEARTBEAT) {
        uint8_t s3_channel = pkt->channel;

        if (!s_synced || s_channel != s3_channel) {
            // 信道变了，立刻切过去
            s_channel = s3_channel;
            esp_wifi_set_channel(s3_channel, WIFI_SECOND_CHAN_NONE);
            s_synced = true;
            ESP_LOGI(TAG, "channel sync → %d", s3_channel);
        }
        s_last_hb = xTaskGetTickCount();
    }
    else if (pkt->type == ESPNOW_PKT_DATA) {
        // 处理应用层数据
        handle_app_data(pkt->payload, pkt->len);
    }
}
```

---

## 7. 发送数据到 S3

```c
esp_err_t c3_send(const uint8_t *data, size_t len)
{
    static uint16_t seq = 0;
    static const uint8_t broadcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

    espnow_packet_t pkt = {
        .type    = ESPNOW_PKT_DATA,
        .channel = s_channel,
        .seq     = seq++,
        .len     = (uint8_t)len,
    };
    memcpy(pkt.payload, data, len);

    size_t total = offsetof(espnow_packet_t, payload) + len;
    return esp_now_send(broadcast, (uint8_t *)&pkt, total);
}
```

---

## 8. CMakeLists.txt 依赖

ESP-NOW 是 ESP-IDF 内置组件，无需额外下载。

```cmake
idf_component_register(
    SRCS "main.c" "espnow_c3.c"
    INCLUDE_DIRS "."
    REQUIRES esp_wifi esp_event nvs_flash
)
```

---

## 9. 时序说明

| 事件 | C3 行为 | 恢复时间 |
|------|---------|---------|
| 首次上电 | 扫信道直到找到 S3 心跳 | ≤ 13 × 150ms ≈ 2 秒 |
| S3 连上用户 WiFi（信道变化） | 心跳包 channel 字段变了，立刻切换 | ≤ 1 秒（下一个心跳） |
| S3 断开 WiFi，回到 ch1 | 同上 | ≤ 1 秒 |
| S3 掉电或超出范围 | 5 秒超时后重新扫信道 | 5 秒 + S3 恢复时间 |

---

## 10. 注意事项

- C3 的 `esp_wifi_set_channel()` **只能在未连接 AP 时调用**，C3 不连 AP 所以始终可以调用。
- S3 连接 WiFi 后，其信道由 AP 决定，无法在 S3 侧手动改变。
- ESP-NOW 单包最大 **250 字节**，header 占 5 字节，实际 payload ≤ 245 字节。
- `esp_now_send()` 发送广播（`FF:FF:FF:FF:FF:FF`）时不会有 ACK，不保证到达。若需要可靠传输，应用层需加重传机制。
