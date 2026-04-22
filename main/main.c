#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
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

/* ─── OTA 透传模式 ───────────────────────────────────────────────────────
 * 触发：BLE RX 看到 0xAA + (0xF1/F2/F3/F4) 任一帧即进入。
 * 行为：BLE RX 字节无条件灌 UART0；UART0 RX 字节无条件灌 BLE notify；
 *       UART0 日志静默；ESP-NOW 档位命令暂停下发（仅更新本地缓存）。
 * 退出：30 秒无 OTA 字节活动（BLE RX / UART RX 任一有活动都续期）。
 *       STM32 在 OTA_END OK ACK 后 ~60ms 软复位 → Bootloader 跳 Slot B →
 *       Slot B 冷启动，期间 UART 沉默，ESP32 侧靠超时自然退出。
 */
#define OTA_TIMEOUT_MS  30000

static volatile bool     s_ota_mode        = false;
static volatile uint32_t s_ota_deadline_ms = 0;

static inline uint32_t now_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

static void ota_mode_enter(uint8_t cmd)
{
    s_ota_deadline_ms = now_ms() + OTA_TIMEOUT_MS;
    if (s_ota_mode) return;
    s_ota_mode = true;
    ESP_LOGW(TAG, "*** OTA 透传模式 ON (trigger cmd=0x%02X) ***", cmd);
    /* 关闭所有日志：UART0 日志 TX 与 STM32 数据共用 GPIO21，OTA 期间不能混入。 */
    esp_log_level_set("*", ESP_LOG_NONE);
}

static void ota_mode_exit(const char *reason)
{
    if (!s_ota_mode) return;
    s_ota_mode = false;
    esp_log_level_set("*", ESP_LOG_INFO);
    ESP_LOGW(TAG, "*** OTA 透传模式 OFF (%s) ***", reason ? reason : "?");
}

static inline void ota_bump_deadline(void)
{
    if (s_ota_mode) s_ota_deadline_ms = now_ms() + OTA_TIMEOUT_MS;
}

static void ota_watchdog_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (s_ota_mode && (int32_t)(now_ms() - s_ota_deadline_ms) > 0) {
            ota_mode_exit("timeout");
        }
    }
}

static inline bool is_ota_start_frame(const uint8_t *d, uint16_t len)
{
    if (len < 2 || d[0] != 0xAA) return false;
    uint8_t c = d[1];
    return (c == 0xF1 || c == 0xF2 || c == 0xF3 || c == 0xF4);
}

/* ── BLE 接收回调 ── */
static void on_ble_data(uint8_t *data, uint16_t len)
{
    /* OTA 模式：无条件透传 PC → STM32（不解析内容）。 */
    if (s_ota_mode) {
        uart_driver_send(data, len);
        ota_bump_deadline();
        return;
    }

    /* 检测到 OTA 起始帧：切模式并透传当帧。 */
    if (is_ota_start_frame(data, len)) {
        ota_mode_enter(data[1]);
        uart_driver_send(data, len);
        return;
    }

    /* 正常业务：沿用现有 app_protocol 解析 + dispatch（PING/GEAR/...）。 */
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

        /* OTA 期间不发 SET_GEAR，避免业务帧混入 OTA 字节流；仅缓存状态。 */
        if (s_ota_mode) {
            /* 日志级别已设为 NONE，这里不再打印 */
            return;
        }

        ESP_LOGI("S3_旋钮", "档位=%d 开关=%s → UART1",
                 cmd.gear, cmd.on ? "开" : "关");
        data_router_send_gear_to_mcu(cmd.gear, cmd.on);
        return;
    }

    ESP_LOGW(TAG, "ESPNOW 未知数据 len=%d (期望=%d)", len, sizeof(espnow_knob_data_t));
}

/* ── UART 接收回调（解析 STM32 协议帧） ── */
static void on_uart_data(uint8_t *data, uint16_t len)
{
    /* OTA 模式：区分 OTA ACK 与业务帧。
     *   OTA ACK   = 0xAA + (F1/F2/F3/F4)    → 透传给 PC
     *   业务帧    = 0xAA + 其他 CMD(如 A0)  → STM32 已跳到 Slot B 冷启动，
     *                                         立即退出 OTA 并走正常解析。
     * STATUS 帧到达即秒级恢复 ESP-NOW 推流给 S3 屏幕，不用等 30s 超时。 */
    if (s_ota_mode) {
        if (is_ota_start_frame(data, len)) {
            ble_server_send_data(data, len);
            return;
        }
        ota_mode_exit("STM32 business frame seen");
        /* fall through → 正常解析 */
    }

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
    ble_server_init(on_ble_data);         // BLE 作为 OTA 入口（PC 网页 → BLE → UART0 → STM32）

    xTaskCreate(ota_watchdog_task, "ota_wd", 2048, NULL, 2, NULL);

#if DEBUG_SIMULATED_DATA
    xTaskCreate(simulated_report_task, "sim_report", 2048, NULL, 3, NULL);
#endif

    ESP_LOGI(TAG, "All modules initialized");
}
