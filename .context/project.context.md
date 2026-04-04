# ESP32-C3 BLE + UART 双通信项目（mechax）

> 状态：🚧 开发中

## 项目概述
ESP32-C3 通过 BLE 与手机 APP 通信，同时通过 UART 与外部单片机通信；数据可以在两个通道间双向转发。

---

## 开发规格

- **目标**：两个独立通信通道的可靠收发
- **主要功能**：
  1. BLE GATT Server（TX/RX 特性）
  2. UART 驱动（与外部 MCU 通信）
  3. 数据路由：BLE ↔ UART 互转
  4. 应用层协议：`[0xAA][CMD:1][LEN:1][PAYLOAD:0~32][XOR:1]`
- **性能指标**：
  - BLE MTU 最小 23 bytes（已协商到 517 bytes）
  - UART 波特率 115200，缓冲 256 bytes
  - 吞吐量：不低于 10 KB/s

---

## 模块状态

| 模块 | 状态 | 验证方式 | 遗留问题 |
|------|------|----------|----------|
| BLE GATT 服务 | 🚧 开发中 | 历史上 ble_test.py all 通过；本轮已修复 TX 特征发送路径并编译通过 | 新固件尚未烧录，COM14 被占用；板上仍运行旧固件，导致 `0x11/0x20~0x24` 显示 Unknown CMD |
| app_protocol 协议解析 | ✅ 已验证 | BLE 收到指令正确解析；已新增 LOG_TO_UART0 和 1~5 挡命令协议 | 挡位命令当前仅日志 + BLE ACK，实际硬件控制仍为占位 |
| data_router 路由层 | ✅ 已验证 | UART→BLE 路由函数存在 | 无 |
| UART 驱动 | ✅ 已验证 | 串口日志正常输出 | 无 |
| ESP-NOW 通信 | ✅ 已验证 | 编译通过，WiFi STA + ESP-NOW + BLE 共存 | MAC 硬编码 C3=01 S3=02，信道扫描+心跳+单播 |
| 手机 APP 后端 | ⬜ 未开始 | 真机测试 | APP 后端开发中 |

状态说明：⬜ 未开始 · 🚧 开发中 · ✅ 已验证

---

## 资源用量

| 时间点 | Flash | RAM | 备注 |
|--------|-------|-----|------|
| 空工程 | ~150 KB | ~40 KB | IDF 基础库 |
| 当前固件 | ~1.36 MB | ~280 KB | BLE + UART + 协议层 + WiFi STA + ESP-NOW |
| 上限 | 4 MB | 384 KB | 芯片规格 |

---

## 当前 TODO
- [x] 填写硬件配置（hardware.context.md）
- [x] 初始化 BLE GATT 框架
- [x] 初始化 UART 驱动
- [x] 实现 BLE 读写回调（WRITE_EVT + CCCD）
- [x] 应用层协议帧解析（app_protocol）
- [x] 数据路由层（data_router）
- [x] 整合测试（ble_test.py all 全部通过）
- [x] 修复 Windows BLE GATT 缓存问题
- [x] 修复 CCCD 订阅 Unreachable（添加 ATT Response）
- [x] 更新所有 skill 文件为 ESP32/ESP-IDF 版本
- [x] 新增 APP 调试命令 `LOG_TO_UART0(0x11)`，支持把 payload 打印到 UART0
- [x] 定义 5 个挡位命令 `GEAR_1~GEAR_5(0x20~0x24)`
- [x] 修复 BLE TX 特征发送路径（初始化属性值 + 记录连接/通知状态 + 发送 notify）
- [x] 第一阶段完成：BLE 指令入口已建立，新增调试命令/挡位命令并完成协议定义与编译
- [ ] 第二阶段前：从 UART1 发送信息到主机上，完成发送先在主机调试，等待主机调试完成
- [ ] 第二阶段：从 UART1 接收主机信息，先观察 ESP32 是否稳定收到并打印到 UART0
- [ ] 第三阶段：UART1 收到信息后再转发给 APP，通过 BLE TX 回传并完成联调
- [ ] 释放 COM14 占用并烧录新固件
- [ ] 烧录后验证 `LOG_TO_UART0(0x11)`、`GEAR_1~GEAR_5(0x20~0x24)`、`PING`
- [ ] 准备 Python <= 3.12 的 BLE 测试环境，恢复项目基线 bleak 0.21.1
- [ ] 将 5 个挡位命令接入实际硬件控制逻辑
- [ ] 等待 APP 后端完成后进行端到端真机测试

---

## 已知问题
- USB JTAG secondary console 不可调用 `usb_serial_jtag_read_bytes`（驱动未安装，NULL 崩溃）
- stdin 映射到 GPIO20/21 物理 UART0，不是 USB JTAG，不可用于 PC 键盘输入
- Windows GATT 缓存：更换固件 UUID/服务结构后需清除 `HKLM\SYSTEM\CurrentControlSet\Services\BTHPORT\Parameters\Devices\<MAC>`
- bleak 3.0.1 有 GATT discovery timeout bug，需使用 0.21.1
- 宿主机当前仅有 Python 3.14.3，无法安装 `bleak==0.21.1`（要求 Python < 3.13）
- 当前新增协议命令：`0x11=LOG_TO_UART0`，`0x20~0x24=GEAR_1~GEAR_5`
- 挡位命令当前反馈：UART0 日志打印 `CMD_GEAR_X`，BLE TX 回 ACK `[cmd, 0x00]`
- 当前板上仍是旧固件：日志中 `0x11/0x20~0x24` 被识别为 Unknown CMD，说明新协议尚未烧入
- `do_flash.ps1` 当前阻塞：`COM14` 被其他进程占用，报 `PermissionError(13)`

---

## 工程基线状态
- ESP-IDF：v5.5.4
- 目标芯片：ESP32-C3
- 编译：`powershell -File do_build.ps1`
- 烧录：`powershell -File do_flash.ps1`（COM14）
- 串口监听：`python serial_watch.py COM14 <秒数>`
- 设备复位：`python reset_device.py COM14`
- BLE 测试：`python ble_test.py [all|ping|scan]`（项目基线 bleak 0.21.1；2026-04-02 临时用 bleak 3.0.1 完成 Windows 复测）
- 调试命令：`LOG_TO_UART0(0x11)`，payload 会打印到 UART0，并回 `11 00`
- 挡位命令：`GEAR_1~GEAR_5(0x20~0x24)`，当前回 `[cmd, 00]`
- 当前任务阻塞点：烧录 `do_flash.ps1` 失败，因为 `COM14` busy；需先关闭占用串口的程序
- 当前阶段划分：
  1. BLE 收命令并经 UART1 下发，定义命令格式
  2. 从主机 UART1 接收信息，先观察是否能收到
  3. 接收到后再调试转发到 APP
- MAP 文件：`build/esp32.map`
- sdkconfig：`build/config/sdkconfig.h`
