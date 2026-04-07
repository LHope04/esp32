#include "data_router.h"
#include "ble_server.h"
#include "uart_driver.h"
#include "espnow_driver.h"
#include "espnow_protocol.h"
#include "app_protocol.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "DATA_ROUTER";

void data_router_init(void) {
    ESP_LOGI(TAG, "Data router initialized");
}

void data_router_ble_to_uart(uint8_t *data, uint16_t len) {
    if (data && len > 0) {
        ESP_LOGI(TAG, "BLE -> UART: %d bytes", len);
        uart_driver_send(data, len);
    }
}

void data_router_espnow_to_uart(uint8_t *data, uint16_t len) {
    if (data && len > 0) {
        ESP_LOGI(TAG, "ESPNOW -> UART: %d bytes", len);
        uart_driver_send(data, len);
    }
}

void data_router_uart_to_ble(uint8_t *data, uint16_t len) {
    if (data && len > 0) {
        ESP_LOGI(TAG, "UART -> BLE+ESPNOW: %d bytes", len);
        ble_server_send_data(data, len);
        espnow_driver_send(data, len);
    }
}

void data_router_send_gear_to_mcu(int16_t gear, uint8_t on)
{
    app_packet_t pkt = {
        .cmd = (app_cmd_t)UART1_CMD_SET_GEAR,
        .len = 3,
    };
    pkt.payload[0] = (uint8_t)(gear & 0xFF);
    pkt.payload[1] = (uint8_t)((gear >> 8) & 0xFF);
    pkt.payload[2] = on;

    uint8_t buf[APP_PKT_MAX_PAYLOAD + 4];
    uint16_t frame_len = app_protocol_build(&pkt, buf);
    uart_driver_send(buf, frame_len);
    ESP_LOGI(TAG, "MCU TX: SET_GEAR gear=%d on=%d", gear, on);
}

void data_router_forward_mcu_status(const uint8_t *payload, uint8_t len)
{
    if (len < 8) {
        ESP_LOGW(TAG, "MCU STATUS payload 不足: %d", len);
        return;
    }

    /* 解包并转发给 S3 (ESP-NOW) */
    espnow_c3_data_t status = {
        .water_temp_x10   = (int16_t)(payload[0] | (payload[1] << 8)),
        .battery_pct      = payload[2],
        .total_power_w    = (uint16_t)(payload[3] | (payload[4] << 8)),
        .error_flags      = payload[5],
        .ambient_temp_x10 = (int16_t)(payload[6] | (payload[7] << 8)),
        .reserved         = {0},
    };
    espnow_driver_send((uint8_t *)&status, sizeof(status));

    ESP_LOGI(TAG, "MCU → S3+BLE: 水温=%.1f°C 电量=%d%% 功率=%dW 环温=%.1f°C",
             status.water_temp_x10 / 10.0f, status.battery_pct,
             status.total_power_w, status.ambient_temp_x10 / 10.0f);

    /* 转发给 BLE APP */
    ble_server_send_data((uint8_t *)payload, len);
}
