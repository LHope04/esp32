#ifndef ESPNOW_DRIVER_H
#define ESPNOW_DRIVER_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

// ─── MAC 地址（两端硬编码，互相只认对方） ────────────���────────────────────
#define C3_MAC  {0x24, 0x0A, 0xC4, 0x00, 0x00, 0x01}
#define S3_MAC  {0x24, 0x0A, 0xC4, 0x00, 0x00, 0x02}

// ─── ESP-NOW 数据包格式（与 S3 端完全一致） ─────────────────���────────────
#define ESPNOW_PKT_HEARTBEAT  0x01
#define ESPNOW_PKT_DATA       0x02
#define ESPNOW_PKT_CHAN_REQ   0x03   // S3 请求 C3 切换信道
#define ESPNOW_MAX_PAYLOAD    245

typedef struct {
    uint8_t  type;       // ESPNOW_PKT_*
    uint8_t  channel;    // 发送方当前信道
    uint16_t seq;        // 滚动序号
    uint8_t  len;        // payload 字节数（心跳包为 0）
    uint8_t  payload[ESPNOW_MAX_PAYLOAD];
} __attribute__((packed)) espnow_packet_t;

// ─── 回调类型 ────────────────────────────────────────────────────────────
typedef void (*espnow_on_data_t)(uint8_t *data, uint16_t len);

// ─── API ────────────────────���────────────────────────────────────────────
// ���始化 WiFi STA + ESP-NOW + 信道扫描任务
void espnow_driver_init(espnow_on_data_t on_data_callback);

// 发送数据给 S3（自动封装为 espnow_packet_t type=DATA）
esp_err_t espnow_driver_send(const uint8_t *data, uint16_t len);

// 查询是否已与 S3 同步
bool espnow_driver_is_synced(void);

#endif // ESPNOW_DRIVER_H
