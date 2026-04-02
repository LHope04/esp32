#include "app_protocol.h"
#include "uart_driver.h"
#include "ble_server.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "APP_PROTO";

// ─── 解析 ─────────────────────────────────────────────────────────────────
app_parse_result_t app_protocol_parse(const uint8_t *data, uint16_t len, app_packet_t *out)
{
    if (len < 1 || data[0] != APP_PKT_HEADER) return APP_PARSE_NO_HDR;
    // 最小帧: header + cmd + len + xor = 4 bytes
    if (len < 4) return APP_PARSE_TOO_SHORT;

    uint8_t cmd      = data[1];
    uint8_t pay_len  = data[2];

    if (pay_len > APP_PKT_MAX_PAYLOAD) return APP_PARSE_BAD_LEN;
    if (len < (uint16_t)(4 + pay_len)) return APP_PARSE_TOO_SHORT;

    // XOR 校验：CMD ^ LEN ^ payload
    uint8_t xor_calc = cmd ^ pay_len;
    for (uint8_t i = 0; i < pay_len; i++) xor_calc ^= data[3 + i];
    uint8_t xor_recv = data[3 + pay_len];
    if (xor_calc != xor_recv) return APP_PARSE_BAD_XOR;

    out->cmd = (app_cmd_t)cmd;
    out->len = pay_len;
    memcpy(out->payload, &data[3], pay_len);
    return APP_PARSE_OK;
}

// ─── 构建 ─────────────────────────────────────────────────────────────────
uint16_t app_protocol_build(const app_packet_t *pkt, uint8_t *buf)
{
    buf[0] = APP_PKT_HEADER;
    buf[1] = (uint8_t)pkt->cmd;
    buf[2] = pkt->len;
    memcpy(&buf[3], pkt->payload, pkt->len);
    uint8_t xor_val = buf[1] ^ buf[2];
    for (uint8_t i = 0; i < pkt->len; i++) xor_val ^= pkt->payload[i];
    buf[3 + pkt->len] = xor_val;
    return (uint16_t)(4 + pkt->len);
}

// ─── 调度（BLE 和 UART0 注入共用） ────────────────────────────────────────
void app_protocol_dispatch(const app_packet_t *pkt)
{
    switch (pkt->cmd) {

    case APP_CMD_PING: {
        ESP_LOGI(TAG, "CMD_PING → PONG");
        // 回复 PONG：直接用 BLE TX 特性发一个字节 0x01
        uint8_t pong = 0x01;
        ble_server_send_data(&pong, 1);
        break;
    }

    case APP_CMD_UART_TX: {
        ESP_LOGI(TAG, "CMD_UART_TX: %d bytes → UART1", pkt->len);
        uart_driver_send((uint8_t *)pkt->payload, pkt->len);
        break;
    }

    case APP_CMD_SET_OUTPUT: {
        if (pkt->len < 2) {
            ESP_LOGW(TAG, "CMD_SET_OUTPUT: payload too short");
            break;
        }
        uint8_t channel = pkt->payload[0];
        uint8_t value   = pkt->payload[1];
        ESP_LOGI(TAG, "CMD_SET_OUTPUT: ch=%d val=%d", channel, value);
        // TODO: 接入实际输出控制逻辑
        break;
    }

    case APP_CMD_GET_STATUS: {
        ESP_LOGI(TAG, "CMD_GET_STATUS");
        // TODO: 收集状态，通过 BLE TX 发回
        uint8_t status_rsp[] = {0x10, 0x00}; // 占位：cmd echo + status=OK
        ble_server_send_data(status_rsp, sizeof(status_rsp));
        break;
    }

    default:
        ESP_LOGW(TAG, "Unknown CMD: 0x%02X", pkt->cmd);
        break;
    }
}
