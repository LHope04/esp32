#include <stdio.h>
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ble_server.h"
#include "uart_driver.h"
#include "data_router.h"
#include "app_protocol.h"
#include "espnow_driver.h"

static const char *TAG = "APP_MAIN";

static void on_ble_data(uint8_t *data, uint16_t len)
{
    app_packet_t pkt;
    app_parse_result_t res = app_protocol_parse(data, len, &pkt);
    if (res != APP_PARSE_OK) {
        ESP_LOGW(TAG, "BLE parse failed: %d (raw len=%d)", res, len);
        return;
    }
    app_protocol_dispatch(&pkt);
}

static void on_espnow_data(uint8_t *data, uint16_t len)
{
    app_packet_t pkt;
    app_parse_result_t res = app_protocol_parse(data, len, &pkt);
    if (res != APP_PARSE_OK) {
        ESP_LOGW(TAG, "ESPNOW parse failed: %d (raw len=%d)", res, len);
        return;
    }
    app_protocol_dispatch(&pkt);
}

static void on_uart_data(uint8_t *data, uint16_t len)
{
    ESP_LOGI(TAG, "UART -> BLE+ESPNOW: %d bytes", len);
    data_router_uart_to_ble(data, len);
}

void app_main(void)
{
    ESP_LOGI(TAG, "mechax starting...");

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    data_router_init();
    espnow_driver_init(on_espnow_data);   // WiFi STA + ESP-NOW，必须在 BLE 之前
    uart_driver_init(on_uart_data);
    ble_server_init(on_ble_data);

    ESP_LOGI(TAG, "All modules initialized");
}
