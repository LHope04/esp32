#include "data_router.h"
#include "ble_server.h"
#include "uart_driver.h"
#include "espnow_driver.h"
#include "esp_log.h"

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
