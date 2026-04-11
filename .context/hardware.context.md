# 硬件配置 - ESP32-C3

> ESP-IDF 5.5.4 · USB-TTL 烧录

## 芯片信息

| 字段 | 值 |
|------|-----|
| 型号 | ESP32-C3 |
| 主频 | 160 MHz |
| Flash | 4 MB |
| RAM | 384 KB SRAM |

---

## 引脚映射

| 外设 | 功能 | MCU 引脚 | 电平 | 上下拉 | 备注 |
|------|------|----------|------|--------|------|
| UART0 | 与外部 MCU 通信 | TX=GPIO21, RX=GPIO20 | 3.3V | — | 数据通信通道，波特率 115200；同时承载日志输出 |
| BLE | 蓝牙低功耗 | 内置无线电 | — | — | 与手机 APP 通信 |
| WiFi STA + ESP-NOW | 无线数据链路 | 内置无线电 | — | — | 与 S3 旋钮通信，不连接 AP |

---

## 外设配置

| 外设 | 模式 | 关键参数 | DMA | 中断 | 备注 |
|------|------|----------|-----|------|------|
| UART0 | UART | 115200 8N1 | 禁用 | 启用 | 与外部 MCU 通信 + 日志输出 |
| BLE (GATT) | GATT Server | TX 特性 + RX 特性 | — | — | 完整的 GATT 服务框架 |
| WiFi STA | ESP-NOW | 不连接 AP，仅 ESP-NOW 收发 | — | — | 与 S3 旋钮通信，时分复用射频 |

---

## 调试接口

| 接口 | 说明 |
|------|------|
| USB JTAG | COM14（VID_303A PID_1001），用于编程和串口监听 |
| 串口波特率 | 115200，ESP32-C3 USB JTAG 桥接到 PC |

---

## 已知约束

- ESP32-C3 BLE 栈占用约 200KB RAM
- UART0 缓冲 256 bytes
- 同时通信需考虑 task 优先级避免丢包
- USB JTAG secondary console 模式：不安装 usb_serial_jtag RX 驱动，**禁止**调用 `usb_serial_jtag_read_bytes`（NULL 崩溃）
- UART0 stdin 接 GPIO20/21 物理引脚，不是 USB JTAG，PC 键盘输入无效
- `esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT)` 必须在 `esp_bt_controller_init` 之前调用
