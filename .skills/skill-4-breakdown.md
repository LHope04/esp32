---
name: task-breakdown
description: "将开发规格拆解为可独立迭代的模块，定义模块间接口契约，为每个模块决策是否需要 mock 测试桩，并显式声明实时性约束。在进入 skill-5 迭代开发之前使用。"
---

# Skill-4: 任务拆解 + Mock 决策

## 触发时机

- 已有开发规格文档（skill-1 输出），准备进入开发
- 新功能模块开发前

---

## 执行步骤

### 第一步：拆分模块

将规格中的功能拆分为独立模块，原则：

- 每个模块有清晰的单一职责
- 模块间通过函数接口或 FreeRTOS 队列通信，而非共享全局变量
- 每个模块可以独立验证（有独立的验收条件）

输出模块列表示例：

```
功能：BLE 接收命令 → 解析 → 执行 → UART 转发

模块：
1. ble_server      — BLE GATT Server，接收写入，触发回调
2. app_protocol    — 帧格式解析（0xAA CMD LEN PAYLOAD XOR），XOR 校验
3. data_router     — 路由层，BLE → UART 或 UART → BLE
4. uart_driver     — UART0 读写驱动
```

### 第二步：定义接口契约

每对相邻模块之间定义接口，写入代码或注释中，在开发前锁定：

```c
// ble_server → app_protocol
// 当 BLE 收到 RX characteristic 写入时触发
typedef void (*ble_on_data_t)(uint8_t *data, uint16_t len);

// app_protocol：帧格式 [0xAA][CMD:1][LEN:1][PAYLOAD:0-32][XOR:1]
typedef enum {
    APP_CMD_PING       = 0x01,
    APP_CMD_UART_TX    = 0x02,
    APP_CMD_SET_OUTPUT = 0x03,
    APP_CMD_GET_STATUS = 0x10,
} app_cmd_t;

typedef struct {
    app_cmd_t cmd;
    uint8_t   len;
    uint8_t   payload[32];
} app_packet_t;

// data_router → ble_server（通知方向）
void ble_server_send_data(uint8_t *data, uint16_t len);

// data_router → uart_driver
void uart_driver_send(uint8_t *data, uint16_t len);
```

接口契约锁定后，各模块可以独立开发和测试。

### 第三步：Mock 决策

为每个模块打标签，判断是否需要 mock 测试桩：

**[mock 优先]** — 逻辑复杂、错误路径多、不需要真实硬件验证逻辑正确性

适用场景：
- 协议解析 / 帧封包（自定义帧、MODBUS）
- 重试逻辑、超时处理、XOR/CRC 校验
- 状态机（多状态跳转、边界条件、异常回退）
- 数据处理（滤波、标定曲线、数据融合）

**[直接上板]** — 现象即真相，mock 无法验证

适用场景：
- BLE GATT 初始化和广播（依赖 Bluedroid 协议栈）
- UART 驱动（需真实串口验证波特率和帧格式）
- FreeRTOS 任务调度和时序（需真实 RTOS 验证）
- GPIO 操作（需真实引脚验证）
- 所有电气相关（上拉、电平、信号完整性）
- 外设 bring-up 第一步（先确认硬件链路再谈 mock）

输出示例：

```markdown
| 模块 | Mock 决策 | 原因 |
|------|-----------|------|
| ble_server | [直接上板] | 依赖 Bluedroid 协议栈，无法 mock |
| app_protocol | [mock 优先] | 纯帧解析逻辑，有 XOR 校验，需测试多种异常帧 |
| data_router | [mock 优先] | 路由逻辑简单但需测边界条件 |
| uart_driver | [直接上板] | 需真实串口验证波特率和 VFS 集成 |
```

### 第四步：实时性声明

对每个涉及中断或时序的模块，显式声明：

```markdown
## 实时性约束

| 模块 | 运行上下文 | 截止时间 | 共享资源 | 保护机制 |
|------|------------|----------|----------|----------|
| ble_server | Bluedroid 事件任务（系统内部） | 无硬实时要求 | g_char_rx_handle 等全局 handle | 初始化后只读 |
| app_protocol | 调用方上下文（同步） | 无 | 无 | — |
| uart_driver | FreeRTOS 任务 | 无 | uart_tx_buf | 禁止在 BLE 回调中直接调用阻塞发送 |
```

注意：Bluedroid 的 GATTS/GAP 回调运行在 Bluedroid 内部事件任务中，**不能在回调中调用阻塞函数**（如 `vTaskDelay`、`uart_write_bytes` 阻塞版本）。

### 第五步：生成 Mock 桩（[mock 优先] 模块）

对标记 [mock 优先] 的模块，生成简单 PC 可编译测试：

```c
// test_app_protocol.c
// 编译：gcc -o test test_app_protocol.c app_protocol.c
// 运行：./test

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "app_protocol.h"

void test_ping_parse(void) {
    // build_packet: [0xAA][0x01][0x00][XOR=0x01]
    uint8_t pkt[] = {0xAA, 0x01, 0x00, 0x01};
    app_packet_t out;
    app_parse_result_t res = app_protocol_parse(pkt, sizeof(pkt), &out);
    assert(res == APP_PARSE_OK);
    assert(out.cmd == APP_CMD_PING);
    assert(out.len == 0);
    printf("PASS test_ping_parse\n");
}

void test_bad_header(void) {
    uint8_t pkt[] = {0xBB, 0x01, 0x00, 0x01};
    app_packet_t out;
    app_parse_result_t res = app_protocol_parse(pkt, sizeof(pkt), &out);
    assert(res == APP_PARSE_NO_HDR);
    printf("PASS test_bad_header\n");
}

void test_bad_xor(void) {
    uint8_t pkt[] = {0xAA, 0x01, 0x00, 0xFF};  // wrong XOR
    app_packet_t out;
    app_parse_result_t res = app_protocol_parse(pkt, sizeof(pkt), &out);
    assert(res == APP_PARSE_BAD_XOR);
    printf("PASS test_bad_xor\n");
}

int main(void) {
    test_ping_parse();
    test_bad_header();
    test_bad_xor();
    printf("All tests passed\n");
    return 0;
}
```

### 第六步：确定开发顺序

按以下优先级排序：

1. 风险最高的模块优先（BLE / 通信 / 实时相关）
2. 被其他模块依赖的底层模块优先
3. [mock 优先] 模块可以并行开发（在 PC 上测试，不依赖 ESP32）

---

## 执行规则

- 接口契约必须在开发前锁定，中途修改接口必须通知所有依赖方
- 实时性声明不可跳过，涉及 BLE 回调或 FreeRTOS 任务的模块必须明确写出共享资源和保护机制
- Mock 决策是工程判断，不是所有模块都需要 mock
- [mock 优先] 模块的测试必须覆盖至少一条正常路径和一条错误路径
- BLE 相关模块不可 mock（Bluedroid 内部状态机无法在 PC 上模拟）
