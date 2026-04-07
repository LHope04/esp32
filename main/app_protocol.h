#ifndef APP_PROTOCOL_H
#define APP_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

// ─── 帧格式 ────────────────────────────────────────────────────────────────
// [0xAA][CMD:1][LEN:1][PAYLOAD:0~32][XOR:1]
// XOR = CMD ^ LEN ^ payload[0] ^ ... ^ payload[LEN-1]
// ─────────────────────────────────────────────────────────────────────────────

#define APP_PKT_HEADER     0xAA
#define APP_PKT_MAX_PAYLOAD 32

// ─── 命令类型 ─────────────────────────────────────────────────────────────
typedef enum {
    APP_CMD_PING       = 0x01,  // 心跳/连通测试，无 payload；回复 PONG
    APP_CMD_UART_TX    = 0x02,  // 透传数据到 UART1，payload: [data...]
    APP_CMD_SET_OUTPUT = 0x03,  // 设置输出通道，payload: [channel:1][value:1]
    APP_CMD_GET_STATUS = 0x10,  // 查询设备状态，无 payload；通过 BLE TX 特性回复
    APP_CMD_LOG_TO_UART0 = 0x11, // 调试日志输出，payload: [text/data...]，打印到 UART0
    APP_CMD_GEAR_1     = 0x20,  // 切换到 1 挡，无 payload
    APP_CMD_GEAR_2     = 0x21,  // 切换到 2 挡，无 payload
    APP_CMD_GEAR_3     = 0x22,  // 切换到 3 挡，无 payload
    APP_CMD_GEAR_4     = 0x23,  // 切换到 4 挡，无 payload
    APP_CMD_GEAR_5     = 0x24,  // 切换到 5 挡，无 payload
} app_cmd_t;

/* UART1 命令码 (C3 ↔ STM32) */
#define UART1_CMD_PING        0x01  /* C3→STM32: 心跳 */
#define UART1_CMD_SET_GEAR    0x20  /* C3→STM32: [gear_lo, gear_hi, on] */
#define UART1_CMD_PING_REPLY  0x81  /* STM32→C3: 心跳回复 */
#define UART1_CMD_STATUS      0xA0  /* STM32→C3: 8字节状态 */

// ─── 数据包结构 ───────────────────────────────────────────────────────────
typedef struct {
    app_cmd_t cmd;
    uint8_t   len;
    uint8_t   payload[APP_PKT_MAX_PAYLOAD];
} app_packet_t;

// ─── 解析结果 ─────────────────────────────────────────────────────────────
typedef enum {
    APP_PARSE_OK      = 0,
    APP_PARSE_NO_HDR,   // 缺帧头
    APP_PARSE_TOO_SHORT,// 数据不足
    APP_PARSE_BAD_LEN,  // payload 长度超限
    APP_PARSE_BAD_XOR,  // 校验失败
} app_parse_result_t;

// ─── API ──────────────────────────────────────────────────────────────────
// 解析原始字节 → app_packet_t
app_parse_result_t app_protocol_parse(const uint8_t *data, uint16_t len, app_packet_t *out);

// 构建原始字节帧（写入 buf，返回总长度；buf 需至少 APP_PKT_MAX_PAYLOAD+4 字节）
uint16_t app_protocol_build(const app_packet_t *pkt, uint8_t *buf);

// 处理解析好的包（统一入口，BLE 和 UART0 注入共用）
void app_protocol_dispatch(const app_packet_t *pkt);

#endif // APP_PROTOCOL_H
