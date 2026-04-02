---
name: integration-and-handoff
description: "在所有模块完成后执行全功能集成测试、可靠性验收、代码审查，生成交付文档，并将可复用经验写回 knowledge-base。在项目所有功能模块通过单模块验证后使用。"
---

# Skill-6: 集成验收 + 知识沉淀

## 触发时机

- 所有模块在 skill-5 中完成单独验证
- `project.context.md` 中无 🚧 状态的模块
- 准备交付或归档项目

---

## 执行步骤

### 第一步：集成冒烟测试

将所有模块合并，执行最基础的端到端验证：

```powershell
powershell -File do_build.ps1
powershell -File do_flash.ps1
python reset_device.py COM14
```

检查启动日志，确认：
- 所有模块初始化成功（无 ESP_ERROR_CHECK 触发）
- BLE 广播正常启动（`ADV_START_COMPLETE`）
- UART 驱动初始化正常
- 无 Guru Meditation

然后用 BLE 测试脚本跑完整链路：

```powershell
python ble_test.py all
```

**通过标准**：连接成功，4 条写入命令均无报错，notify 订阅成功。

发现集成问题：回到 skill-5 处理，不在本 skill 内迭代。

### 第二步：可靠性验收

对照 skill-1 中定义的可靠性验收标准，逐项测试：

**BLE 连接稳定性**

```
□ 连接后发送 50 条 PING，无断连
□ 主动断开后重连 3 次，每次均成功
□ 设备重启后重新扫描，广播恢复正常
```

**FreeRTOS 安全检查**

对照 skill-4 的实时性声明表，逐条验证：

```
□ BLE 回调中无阻塞函数调用（vTaskDelay / uart_write_bytes blocking）
□ 共享全局变量有正确的 volatile 声明（如被中断和任务共享）
□ 跨任务通信使用队列/信号量，而非裸共享变量
```

**堆栈检查**

```powershell
# 在代码中加入 uxTaskGetStackHighWaterMark 打印各任务剩余栈
# 串口日志中查看各任务水位线
python serial_watch.py COM14 10
```

确认各任务栈剩余 > 512 字节（水位线 > 0x200）。

**长时间稳定测试**

按 skill-1 规格约定的时长运行（最少 30 分钟）：

```powershell
python serial_watch.py COM14 1800 stability_log.txt
```

检查日志：
- 无 Guru Meditation（Panic）
- 无 Task Watchdog 超时
- 无 heap 耗尽（`ESP_ERR_NO_MEM`）
- BLE 断连后广播重启正常

**BLE 边界测试**

```
□ 发送最大长度 payload（32 字节）
□ 发送空 payload（len=0）
□ 发送 XOR 错误的帧（期望 APP_PARSE_BAD_XOR，不崩溃）
□ 快速连续发送 10 条指令（无乱序、无丢失）
□ 断电重启后 BLE 重新广播并可连接
```

### 第三步：最终资源确认

读取最终编译的资源用量：

```powershell
# 编译输出末尾的 binary 大小
powershell -File do_build.ps1 2>&1 | Select-String "Total sizes|Flash|IRAM|DRAM"
```

记录到 `project.context.md`：

```markdown
## 最终资源用量
- Flash 二进制：X KB / 4096 KB（占比 X%）
- IRAM：X KB
- DRAM：X KB
- 对比基线：Flash +X KB，IRAM +X KB，DRAM +X KB
```

### 第四步：生成交付文档

输出以下文档，保存到 `docs/` 目录：

**`docs/README.md`** — 项目概述

```markdown
# mechax ESP32-C3 固件说明

## 功能概述
- BLE GATT Server（服务 UUID: 0x00FF）
- RX Characteristic（0xFF01）：接收手机/PC 写入的命令帧
- TX Characteristic（0xFF02）：通知方向，ESP32 主动推送数据

## 硬件要求
- ESP32-C3（USB JTAG 版本，COM14）
- 编程工具：ESP-IDF v5.5.4

## 编译和烧录
powershell -File do_build.ps1
powershell -File do_flash.ps1

## 串口监听
python reset_device.py COM14        # 复位并读启动日志
python serial_watch.py COM14 30     # 纯监听 30 秒

## BLE 测试
pip install bleak==0.21.1
python ble_test.py all              # 完整测试序列

## 协议格式
帧：[0xAA][CMD:1][LEN:1][PAYLOAD:0~32][XOR:1]
XOR = CMD ^ LEN ^ PAYLOAD[0] ^ ... ^ PAYLOAD[N-1]

## 已知限制
- USB JTAG secondary console 模式下不可调用 usb_serial_jtag_read_bytes
- stdin 映射到 GPIO20/21（物理 UART0），不是 USB JTAG
- bleak 3.0.1 有 GATT discovery timeout bug，需使用 0.21.1
```

**`docs/module-interface.md`** — 模块接口文档

列出所有对外接口，包含函数签名、参数说明、调用约束。

### 第五步：知识沉淀 — 写回 knowledge-base

**写入 `known-bugs.md`**

格式：
```markdown
## ESP32-C3 [外设] [问题描述]

- **症状**：
- **根因**：
- **解决方案**：
- **参考**：[ESP-IDF 版本 / GitHub issue]
- **来源项目**：[项目名] [日期]
```

示例（来自本项目已解决的问题）：

```markdown
## ESP32-C3 BLE GATT 通知订阅失败（Windows GATT Unreachable）

- **症状**：bleak start_notify 返回 Unreachable
- **根因**：CCCD Write Request 需要 ATT Response，ESP32 未调用 send_response
- **解决方案**：WRITE_EVT 中检查 param->write.need_rsp，调用 esp_ble_gatts_send_response
- **来源项目**：mechax esp32 2025-xx

## ESP32-C3 usb_serial_jtag_read_bytes NULL 崩溃

- **症状**：Load access fault，MTVAL=0x4，崩溃循环
- **根因**：USB JTAG secondary console 模式下 RX 驱动未安装，直接调用读取 API 导致 NULL 解引用
- **解决方案**：不安装 usb_serial_jtag 驱动，不调用 usb_serial_jtag_read_bytes
- **来源项目**：mechax esp32 2025-xx
```

**写入 `hal-patterns.md`**

```markdown
## ESP32-C3 BLE GATT Server 初始化模式

**适用场景**：Bluedroid GATT Server，需要广播 + 写入 + 通知

**关键要点**：
1. esp_ble_gap_config_adv_data 是异步的，必须等 ADV_DATA_SET_COMPLETE_EVT 再 start_advertising
2. esp_ble_gatts_create_service 的 handle 数量：1 + char数×2 + descriptor数 ≥ 6
3. WRITE_EVT 中 need_rsp=true 时必须调用 esp_ble_gatts_send_response，否则 Windows 超时断连
4. SMP 设置：ESP_LE_AUTH_NO_BOND + ESP_IO_CAP_NONE 阻止 Windows 发起配对
5. 断连后重启广播：在 DISCONNECT_EVT 中调用 esp_ble_gap_start_advertising

**来源项目**：mechax esp32 2025-xx
```

### 第六步：归档项目上下文

在 `project.context.md` 顶部追加：

```markdown
> **状态：已归档** — 归档日期：[日期] · 交付版本：[git tag 或版本号]
```

---

## 执行规则

- 可靠性验收条目不得省略，这是嵌入式与普通软件交付的核心差异
- 长时间稳定测试不得缩短，最少 30 分钟（`serial_watch.py COM14 1800`）
- 知识沉淀不是可选步骤，每个项目都应至少贡献一条经验到 knowledge-base
- 发现集成问题不在本 skill 内处理，返回 skill-5
