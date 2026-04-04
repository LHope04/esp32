#pragma once
#include <stdint.h>

/* ── S3 -> C3：旋钮控制指令 ── */
typedef struct {
    int16_t  gear;   /* 档位 1-10 */
    uint8_t  on;     /* 1=开 0=关 */
} __attribute__((packed)) espnow_knob_data_t;

/* ── C3 -> S3：设备状态上报 ── */
typedef struct {
    int16_t  water_temp_x10;    /* 水温x10，如 245 = 24.5°C  */
    uint8_t  battery_pct;       /* 电量 0-100                 */
    uint16_t total_power_w;     /* 功率 W                     */
    uint8_t  error_flags;       /* bit0=过温 bit1=干烧        */
    int16_t  ambient_temp_x10;  /* 环境温度x10                */
    uint8_t  reserved[4];       /* 预留填0                    */
} __attribute__((packed)) espnow_c3_data_t;
