#include <stdio.h>
#include <string.h>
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

/* S3 旋钮数据结构（与 S3 端完全一致） */
typedef struct {
    int16_t  thermostat_sp;   /* 设定温度 16-30 °C */
    uint8_t  thermostat_on;   /* 1=ON, 0=OFF */
} __attribute__((packed)) espnow_knob_data_t;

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
    if (len == sizeof(espnow_knob_data_t)) {
        espnow_knob_data_t knob;
        memcpy(&knob, data, sizeof(knob));
        ESP_LOGI("S3_旋钮", "设定温度=%d°C 开关=%s",
                 knob.thermostat_sp,
                 knob.thermostat_on ? "开" : "关");
        return;
    }

    /* 非旋钮数据，尝试 app_protocol 解析 */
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
