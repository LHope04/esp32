---
name: project-memory
description: "在每次会话开始时读取项目上下文，在会话结束时将本次进展写回。确保每个新会话都能热接入项目，无需重新解释背景。当用户开启新终端或新会话时自动触发。"
---

# Skill-0: 项目记忆管理

## 触发时机

- 任意新会话开始
- 用户说"继续开发"、"新终端"、"换会话"
- 在执行其他任何 skill 之前

---

## 会话开始：冷启动握手

### 第一步：读取上下文文件

按顺序读取：

```
.context/project.context.md
.context/hardware.context.md
.context/decisions.log.md
```

如果文件不存在，说明是全新项目，执行初始化（见下方）。

### 第二步：复述项目状态

用一段话输出，包含：

- 项目名称和目标
- 已完成的模块（状态：✅）
- 进行中的模块（状态：🚧）和当前卡点
- 未开始的模块（状态：⬜）
- 当前 Flash/RAM 用量
- 遗留的已知问题

### 第三步：确认本次任务

输出：

```
本次任务：[用户描述的任务]
将使用：skill-[N]
完成后更新：[列出会变动的文件]
```

等待用户确认后再开始执行。

---

## 会话结束：写回

每次会话结束，或用户说"保存进度"、"更新状态"时执行。

### 更新 project.context.md

- 把本次完成的模块状态改为 ✅
- 更新 Flash/RAM 用量（从 `build/esp32.map` 读取）
- 更新 todo 列表
- 记录遗留的已知问题

### 追加 decisions.log.md

每条决策按格式追加，不修改历史：

```markdown
## [YYYY-MM-DD] <决策标题>

**背景**：[为什么需要做这个决策]
**决策**：[选择了什么方案]
**原因**：[为什么选这个，而不是其他方案]
**排除方案**：[试过或考虑过但放弃的方案，以及原因]
```

### 写回 knowledge-base（按需）

判断标准：本次会话发现的经验是否对其他项目也有价值？

- 发现 ESP-IDF 的已知 bug 或陷阱 → 追加到 `knowledge-base/known-bugs.md`
- 总结出一个外设驱动通用套路 → 追加到 `knowledge-base/hal-patterns.md`
- 找到一个有效的故障排查路径 → 追加到 `knowledge-base/debug-recipes.md`
- RTOS 使用模式 → 追加到 `knowledge-base/rtos-patterns.md`

写回格式：追加到对应文件末尾，注明项目来源和日期。

---

## 全新项目初始化

如果 `.context/` 目录不存在，创建以下文件：

**`.context/project.context.md`**：
```markdown
# 项目名称

## 项目概述
[一句话描述项目目标]

## 模块状态

| 模块 | 状态 | 验证方式 | 遗留问题 |
|------|------|----------|----------|
| | ⬜ 未开始 | | |

## 资源用量（最近一次编译）
- Flash：— / 4MB
- IRAM：— / ~300KB
- DRAM：— / ~300KB

## 当前 TODO
- [ ]

## 已知问题
（无）
```

**`.context/hardware.context.md`**：
```markdown
# 硬件配置

## 芯片信息
- 型号：ESP32-C3（RISC-V，单核 160MHz）
- Flash：4MB（外置 SPI Flash）
- RAM：400KB（SRAM，IRAM+DRAM）
- 无线：BLE 5.0，Wi-Fi 2.4GHz
- 调试接口：USB JTAG（COM14，VID_303A PID_1001）

## 引脚映射

| 外设 | 功能 | GPIO | 备注 |
|------|------|------|------|
| UART0 | TX | GPIO21 | 调试串口（USB JTAG 内部连接） |
| UART0 | RX | GPIO20 | 调试串口 |

## 外设配置

| 外设 | 模式 | 参数 | 备注 |
|------|------|------|------|
| BLE | GATT Server | BLE 5.0 | 广播名 mechax |
| UART0 | 异步 | 115200 8N1 | 调试输出，通过 USB JTAG 读取 |

## 重要约束
- USB JTAG secondary console 模式：不安装 usb_serial_jtag RX 驱动，调用 usb_serial_jtag_read_bytes 会 NULL 崩溃
- UART0 stdin：物理接到 GPIO20/21，不是 USB JTAG，不能用于从 PC 键盘输入
- BLE + Classic BT：esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT) 必须在 init 前调用

## 原理图摘要
（待填写）
```

**`.context/decisions.log.md`**：
```markdown
# 决策记录

> 只追加，不修改历史。每条记录对应一个具体决策。
```

---

## 执行规则

- 不得跳过冷启动握手直接开始开发
- 不得在未读取上下文的情况下修改代码
- 会话中途如果发现 hardware.context.md 有误，立即更正并记录
- 写回时如果不确定某个字段的新值，保留旧值并在 TODO 中标注
