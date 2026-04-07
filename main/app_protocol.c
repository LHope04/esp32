#include "app_protocol.h"
#include "uart_driver.h"
#include "ble_server.h"
#include "data_router.h"
#include "esp_log.h"
#include <string.h>
#include <ctype.h>
#include <stdio.h>

static const char *TAG = "APP_PROTO";

static void send_simple_ack(uint8_t cmd, uint8_t status)
{
    uint8_t ack[] = {cmd, status};
    ble_server_send_data(ack, sizeof(ack));
}

static void log_payload_to_uart0(const uint8_t *data, uint8_t len)
{
    char ascii[APP_PKT_MAX_PAYLOAD + 1] = {0};
    char hex[(APP_PKT_MAX_PAYLOAD * 3) + 1] = {0};
    size_t hex_pos = 0;

    for (uint8_t i = 0; i < len && i < APP_PKT_MAX_PAYLOAD; i++) {
        ascii[i] = isprint(data[i]) ? (char)data[i] : '.';
        if (hex_pos < sizeof(hex)) {
            int written = snprintf(&hex[hex_pos], sizeof(hex) - hex_pos,
                                   (i + 1 < len) ? "%02X " : "%02X", data[i]);
            if (written < 0) {
                break;
            }
            hex_pos += (size_t)written;
            if (hex_pos >= sizeof(hex)) {
                break;
            }
        }
    }

    ESP_LOGI(TAG, "APP_CMD_LOG_TO_UART0 len=%u ascii=\"%s\" hex=%s", len, ascii, hex);
}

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

    case APP_CMD_LOG_TO_UART0: {
        ESP_LOGI(TAG, "CMD_LOG_TO_UART0");
        log_payload_to_uart0(pkt->payload, pkt->len);
        send_simple_ack(APP_CMD_LOG_TO_UART0, 0x00);
        break;
    }

    case APP_CMD_GEAR_1:
    case APP_CMD_GEAR_2:
    case APP_CMD_GEAR_3:
    case APP_CMD_GEAR_4:
    case APP_CMD_GEAR_5: {
        uint8_t gear = (uint8_t)(pkt->cmd - APP_CMD_GEAR_1 + 1);
        ESP_LOGI(TAG, "CMD_GEAR_%u → UART1", gear);
        data_router_send_gear_to_mcu((int16_t)gear, 1);
        send_simple_ack((uint8_t)pkt->cmd, 0x00);
        break;
    }

    default:
        ESP_LOGW(TAG, "Unknown CMD: 0x%02X", pkt->cmd);
        break;
    }
}
