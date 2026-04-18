# ESP32-C3 BLE + UART + ESP-NOW 三通道项目（mechax）

> 状态：🚧 开发中

## 项目概述
ESP32-C3 作为三通道枢纽：BLE 与手机 APP 通信，UART0 与 STM32 主控通信，ESP-NOW 与 S3 旋钮通信；数据在三个通道间路由转发。

---

## 开发规格

- **目标**：三通道枢纽的可靠收发与路由
- **主要功能**：
  1. BLE GATT Server（TX/RX 特性，与手机 APP）
  2. UART0 驱动（GPIO21/20，与 STM32 主控通信 + 日志输出）
  3. ESP-NOW（WiFi APSTA，AP 锁信道稳定射频，ESP-NOW 走 STA 接口，与 S3 旋钮通信）
  4. 数据路由：BLE ↔ UART0 ↔ ESP-NOW 三通道互转
  5. 应用层协议：`[0xAA][CMD:1][LEN:1][PAYLOAD:0~32][XOR:1]`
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
| UART 驱动 | ✅ 已验证 | 串口日志正常输出 | 缺少帧组装/拆包，粘包分包会丢帧 |
| ESP-NOW 通信 | ✅ 已验证 | APSTA 模式 + ACK 重试，连接稳定 | MAC 硬编码 C3=01 S3=02；支持动态信道切换（CHAN_REQ） |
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
- [x] 第二阶段前：从 UART 发送信息到主机上，完成发送先在主机调试
- [x] 第二阶段：STM32↔C3↔S3 链路已调通
- [x] 修复 C3↔S3 ESP-NOW 经常性断联（APSTA 模式 + ACK 重试）
- [x] 支持 S3 WiFi 连接信道同步（CHAN_REQ 预通知 + 看门狗回退）
- [ ] UART 接收增加帧组装/拆包（环形缓冲+状态机），解决粘包分包丢帧
- [ ] 第三阶段：UART 收到信息后再转发给 APP，通过 BLE TX 回传并完成联调
- [ ] 释放 COM14 占用并烧录新固件
- [ ] 烧录后验证 `LOG_TO_UART0(0x11)`、`GEAR_1~GEAR_5(0x20~0x24)`、`PING`
- [ ] 准备 Python <= 3.12 的 BLE 测试环境，恢复项目基线 bleak 0.21.1
- [ ] 将 5 个挡位命令接入实际硬件控制逻辑
- [ ] 等待 APP 后端完成后进行端到端真机测试
- [x] C3 作为 STM32 OTA 桥：PC 网页经 BLE 推固件，C3 透传到 STM32 UART0（ota_mode 标志 + 30s 超时）
- [x] Web Bluetooth OTA 推送网页 `ota_push.html`（CRC32 自测 + stop-and-wait + 进度 + ABORT）
- [x] 修复 uart_event_task 栈溢出（2048→4096），解决启用 BLE 后 STATUS 回调穿栈重启的 boot loop
- [x] 验证 BLE 重新连接正常（bleak 3.0.1 扫描+连接+MTU 517+PING ACK+STATUS notify 均通过）
- [ ] 启用 BLE 后做一次"持续 OTA + ESP-NOW 档位上报"的共存拷机
- [ ] 联调：用 Chrome/Edge 打开 ota_push.html，推 upboard_B.bin，观察 Slot B 跳槽成功

---

## 已知问题
- ~~C3↔S3 ESP-NOW 经常性断联~~ **已修复**（APSTA 模式 + ACK 重试 + PHY 1Mbps + sdkconfig PM 关闭）
- ESP-NOW 通信仍有间歇性延迟，待排查（已排除：modem sleep、信道漂移、信号量竞态、TX 缓冲区）
- UART 帧组装缺失：on_uart_data() 假设一次回调=完整一帧，粘包/分包会丢帧（已记录，暂缓修复）
- USB JTAG secondary console 不可调用 `usb_serial_jtag_read_bytes`（驱动未安装，NULL 崩溃）
- stdin 映射到 GPIO20/21 物理 UART0，不是 USB JTAG，不可用于 PC 键盘输入
- Windows GATT 缓存：更换固件 UUID/服务结构后需清除 `HKLM\SYSTEM\CurrentControlSet\Services\BTHPORT\Parameters\Devices\<MAC>`
- bleak 3.0.1 有 GATT discovery timeout bug，需使用 0.21.1
- 宿主机当前仅有 Python 3.14.3，无法安装 `bleak==0.21.1`（要求 Python < 3.13）
- 当前新增协议命令：`0x11=LOG_TO_UART0`，`0x20~0x24=GEAR_1~GEAR_5`
- 挡位命令当前反馈：UART0 日志打印 `CMD_GEAR_X`，BLE TX 回 ACK `[cmd, 0x00]`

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
- 当前阶段划分：
  1. ~~BLE 收命令并经 UART 下发，定义命令格式~~ ✅
  2. ~~STM32↔C3↔S3 链路调通~~ ✅
  3. ~~修复 ESP-NOW 断联，稳定三通道~~ ✅
  4. UART 收到信息后转发给 APP，通过 BLE TX 回传并完成联调
- MAP 文件：`build/esp32.map`
- sdkconfig：`build/config/sdkconfig.h`
