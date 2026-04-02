---
name: hardware-context
description: "读取原理图、数据手册关键章节和现有驱动代码，提取引脚映射、外设配置，生成 hardware.context.md。同时检索 knowledge-base 匹配当前芯片和外设的已知问题。在项目启动或遇到硬件相关异常时使用。"
---

# Skill-2: 硬件上下文感知

## 触发时机

- 全新项目，完成 skill-1 之后
- 新增外设或修改硬件配置时
- 遭遇硬件相关异常，需要重新核实硬件配置时

---

## 执行步骤

### 第一步：收集输入材料

请用户提供或确认以下材料的路径：

| 材料 | 说明 | 是否必须 |
|------|------|----------|
| 原理图 PDF / 图片 | 用于提取引脚连接关系 | 必须 |
| 数据手册（Technical Reference Manual） | 寄存器定义、外设章节 | 必须 |
| `sdkconfig` 文件 | ESP-IDF menuconfig 已配置的外设选项 | 有则提供 |
| 现有驱动代码 | 扫描已有驱动，避免重复或冲突 | 有则提供 |
| ESP32-C3 Errata | 芯片已知硅勘误 | 有则提供 |

### 第二步：从原理图提取引脚映射

读取原理图，提取所有与 ESP32 相连的外设引脚，输出表格：

```markdown
## 引脚映射

| 外设 | 功能 | GPIO | 电平 | 上下拉 | 备注 |
|------|------|------|------|--------|------|
| UART0 | TX | GPIO21 | 3.3V | 无 | USB JTAG 内部连接，调试串口 |
| UART0 | RX | GPIO20 | 3.3V | 无 | USB JTAG 内部连接，调试串口 |
| I2C0  | SCL | GPIO6  | 3.3V | 外部上拉 4.7kΩ | 传感器 |
| I2C0  | SDA | GPIO7  | 3.3V | 外部上拉 4.7kΩ | 传感器 |
```

重点关注：
- GPIO0~GPIO21 共 22 个引脚，部分有 strapping 功能（GPIO8/9 影响启动模式）
- USB JTAG 固定连接 GPIO18/GPIO19（D-/D+），不可复用
- UART0 默认 GPIO20（RX）/GPIO21（TX），通过 USB JTAG 桥接到 PC

### 第三步：确认 sdkconfig 外设配置

从 `sdkconfig` 文件中确认已使能的选项：

```markdown
## sdkconfig 关键配置

- CONFIG_BT_ENABLED=y                 # BLE 使能
- CONFIG_BT_BLUEDROID_ENABLED=y       # Bluedroid 协议栈
- CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG  # USB JTAG 作为 console（secondary）
- CONFIG_ESP_CONSOLE_UART_DEFAULT=y   # UART0 作为 primary console
- CONFIG_UART_ISR_IN_IRAM             # UART ISR 驻留 IRAM
```

从 `build/config/sdkconfig.h` 读取编译后的实际值：

```powershell
Select-String "CONFIG_BT_ENABLED|CONFIG_ESP_CONSOLE" build/config/sdkconfig.h
```

### 第四步：整理外设配置

每个使用到的外设输出一条记录：

```markdown
## 外设配置

| 外设 | 模式 | 关键参数 | 中断 | 备注 |
|------|------|----------|------|------|
| BLE  | GATT Server | 广播名 mechax，BLE 5.0 | 事件回调 | Classic BT 内存已释放 |
| UART0 | 异步 | 115200 8N1 | 无（VFS/console 管理） | 调试输出 |
```

### 第五步：检索 knowledge-base

根据当前项目使用的芯片型号和外设，检索：

1. **`known-bugs.md`**：搜索 ESP32-C3 + 各外设关键词
   - 找到匹配项：在 hardware.context.md 中标注"已知问题：[描述]，见 known-bugs.md"

2. **`hal-patterns.md`**：搜索当前使用的外设类型
   - 找到匹配：在开发备注中标注可参考的模式

### 第六步：扫描现有驱动代码

扫描 `main/` 目录（ESP-IDF 项目结构）：

- 列出已有驱动文件及其实现的功能
- 标注与本次开发可能冲突的部分（尤其是共享外设：UART0、BLE 回调）
- 标注可以直接复用的部分

### 第七步：写入 hardware.context.md

将以上所有内容整理写入 `.context/hardware.context.md`，作为后续所有开发的硬件参考。

---

## 执行规则

- 不能凭记忆填写引脚配置，必须从原理图实际读取
- sdkconfig 配置必须与实际文件一致，不能假设
- 发现引脚冲突或功能不匹配，立即上报，不得绕过
- 检索 knowledge-base 是必须步骤，不能跳过
- 如果某些材料用户无法提供，明确记录"未确认"，不得猜测填写
