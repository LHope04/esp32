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
#include "espnow_protocol.h"

static const char *TAG = "APP_MAIN";

/* ── 调试开关：1=模拟数据  0=真实串口数据 ── */
#define DEBUG_SIMULATED_DATA  0

/* ── 当前档位（S3 旋钮写入，模拟上报读取） ── */
static volatile int16_t s_current_gear = 1;
static volatile uint8_t s_current_on   = 0;

/* ── BLE 接收回调 ── */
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

/* ── ESP-NOW 接收回调（S3 旋钮指令） ── */
static void on_espnow_data(uint8_t *data, uint16_t len)
{
    if (len == sizeof(espnow_knob_data_t)) {
        espnow_knob_data_t cmd;
        memcpy(&cmd, data, sizeof(cmd));
        s_current_gear = cmd.gear;
        s_current_on   = cmd.on;
        ESP_LOGI("S3_旋钮", "档位=%d 开关=%s → UART1",
                 cmd.gear, cmd.on ? "开" : "关");
        /* 转发到 STM32 */
        data_router_send_gear_to_mcu(cmd.gear, cmd.on);
        return;
    }

    ESP_LOGW(TAG, "ESPNOW 未知数据 len=%d (期望=%d)", len, sizeof(espnow_knob_data_t));
}

/* ── UART 接收回调（解析 STM32 协议帧） ── */
static void on_uart_data(uint8_t *data, uint16_t len)
{
    app_packet_t pkt;
    app_parse_result_t res = app_protocol_parse(data, len, &pkt);
    if (res != APP_PARSE_OK) {
        ESP_LOGW(TAG, "UART1 parse failed: %d (raw len=%d)", res, len);
        return;
    }

    switch ((uint8_t)pkt.cmd) {
    case UART1_CMD_PING_REPLY:
        ESP_LOGI(TAG, "STM32 PONG");
        break;
    case UART1_CMD_STATUS:
        data_router_forward_mcu_status(pkt.payload, pkt.len);
        break;
    default:
        ESP_LOGW(TAG, "UART1 未知 CMD: 0x%02X", (uint8_t)pkt.cmd);
        break;
    }
}

#if DEBUG_SIMULATED_DATA
/* ── 发送状态给 S3 ── */
static void send_status_to_s3(float water_temp, uint8_t bat_pct,
                               uint16_t power_w, float ambient_temp,
                               uint8_t error_flags)
{
    espnow_c3_data_t status = {
        .water_temp_x10   = (int16_t)(water_temp * 10),
        .battery_pct      = bat_pct,
        .total_power_w    = power_w,
        .error_flags      = error_flags,
        .ambient_temp_x10 = (int16_t)(ambient_temp * 10),
        .reserved         = {0},
    };
    espnow_driver_send((uint8_t *)&status, sizeof(status));
}
/* ── 根据档位计算模拟值 ──
 * 档位 1-10:
 *   功率: 5W(档1) ~ 60W(档10)，线性插值
 *   水温: 30°C(档1) ~ 5°C(档10)，档位越高水温越低
 */
static void sim_calc(int16_t gear, float *water_temp, uint16_t *power_w)
{
    if (gear < 1)  gear = 1;
    if (gear > 10) gear = 10;
    /* 功率: 5 + (gear-1) * (60-5) / (10-1) */
    *power_w = (uint16_t)(5 + (gear - 1) * 55 / 9);
    /* 水温: 30 - (gear-1) * (30-5) / (10-1) */
    *water_temp = 30.0f - (gear - 1) * 25.0f / 9.0f;
}

/* ── 模拟数据定时上报任务 ── */
static void simulated_report_task(void *arg)
{
    uint8_t  sim_battery_pct  = 85;
    float    sim_ambient_temp = 22.0f;
    uint8_t  sim_error_flags  = 0x00;

    while (true) {
        if (espnow_driver_is_synced()) {
            float    sim_water_temp;
            uint16_t sim_power_w;
            sim_calc(s_current_gear, &sim_water_temp, &sim_power_w);

            /* 关机时功率归零，水温保持 */
            if (!s_current_on) {
                sim_power_w = 0;
            }

            send_status_to_s3(sim_water_temp, sim_battery_pct,
                              sim_power_w, sim_ambient_temp,
                              sim_error_flags);
            ESP_LOGI("模拟上报", "档位=%d %s 水温=%.1f°C 功率=%dW 电量=%d%% 环温=%.1f°C",
                     s_current_gear, s_current_on ? "开" : "关",
                     sim_water_temp, sim_power_w, sim_battery_pct,
                     sim_ambient_temp);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
#endif

void app_main(void)
{
    ESP_LOGI(TAG, "mechax starting...");

#if DEBUG_SIMULATED_DATA
    ESP_LOGW(TAG, "*** 调试模式：使用模拟数据 ***");
#else
    ESP_LOGI(TAG, "正式模式：使用串口真实数据");
#endif

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    data_router_init();
    espnow_driver_init(on_espnow_data);   // WiFi STA + ESP-NOW，必须在 BLE 之前
    uart_driver_init(on_uart_data);
    // ble_server_init(on_ble_data);  // 暂时关闭 BLE，测试 ESP-NOW 稳定性

#if DEBUG_SIMULATED_DATA
    xTaskCreate(simulated_report_task, "sim_report", 2048, NULL, 3, NULL);
#endif

    ESP_LOGI(TAG, "All modules initialized");
}
