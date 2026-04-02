---
name: esp32-auto-iterative-dev
description: "Run an automatic iterative ESP32/ESP-IDF firmware workflow: design experiment, modify code, compile with idf.py (via do_build.ps1), flash (via do_flash.ps1), verify through serial logs (primary) or BLE test (secondary), analyze failures with hardware/software separation, and repeat until the requested behavior passes. Use when the user asks to keep debugging and iterating instead of stopping after a single code change."
---

# Skill-5: 迭代开发主循环

## 触发时机

- 模块已拆解（skill-4 完成），进入具体开发
- 用户说：继续调试 / keep going / 自己搞定 / auto iterative development / write code and debug it yourself / keep iterating until it works / continue debugging until success

---

## 主循环

```
知识库检索 → GPIO确认 → 实验设计 → 修改代码 → 编译+预警 → 烧录 → 验证 → 分析
     ↑                                                                         |
     └──────────────────────────── 未通过，下一轮 ────────────────────────────┘
```

---

## Step 0 — 知识库检索（每次进入 skill-5 时执行）

根据本次任务涉及的外设和工具，检索 knowledge-base 对应文件的匹配条目：

| 涉及内容 | 检索文件 | 关键词 |
|----------|----------|--------|
| UART / 串口输出 | `hal-patterns.md` | uart · vfs · stdin · printf |
| BLE / GATT | `known-bugs.md` + `hal-patterns.md` | ble · gatt · adv · cccd · notify · smp |
| FreeRTOS 任务/队列 | `rtos-patterns.md` | task · queue · semaphore · stack |
| I2C / SPI | `known-bugs.md` + `hal-patterns.md` | i2c · spi · timeout · ack |
| 调试 / 验证阶段 | `debug-recipes.md` | serial · log · crash · guru meditation |

---

## Step 1 — 路径确认（每次新会话执行一次）

ESP32-IDF 项目路径固定，确认以下脚本和文件存在：

```powershell
# 在 PowerShell 中确认工具链
Test-Path do_build.ps1
Test-Path do_flash.ps1
Test-Path serial_watch.py
Test-Path reset_device.py
Test-Path ble_test.py
Test-Path build/esp32.map   # 编译后生成
```

### 变量汇总表

| 变量 | 路径 | 用途 |
|------|------|------|
| 编译脚本 | `.\do_build.ps1` | idf.py build 封装 |
| 烧录脚本 | `.\do_flash.ps1` | idf.py flash 封装，COM14 |
| 串口监听 | `serial_watch.py COM14 <秒数>` | 不复位，纯监听 |
| 设备复位 | `reset_device.py COM14` | DTR/RTS 复位 + 读日志 |
| BLE 测试 | `ble_test.py [all|ping|scan]` | bleak 0.21.1 测试脚本 |
| 编译日志 | `build/` 目录下 `idf.py build` 输出 | 错误定位 |
| MAP 文件 | `build/esp32.map` | 符号地址查找，资源用量 |
| sdkconfig | `build/config/sdkconfig.h` | 确认 menuconfig 选项 |

---

## Step 2 — GPIO / 外设配置确认（写外设代码前必须执行）

**开始写任何外设驱动代码前，先与用户确认完整的引脚和接口映射。**

对照 `.context/hardware.context.md`，确认：

```
□ 所有用到的 GPIO 编号（ESP32-C3 引脚为 GPIO0~GPIO21）
□ 外设功能是否与 sdkconfig 中使能的选项一致
□ UART0（GPIO20/21）：调试串口，避免业务代码占用
□ USB JTAG（COM14）：仅作编程和监听，不安装 usb_serial_jtag 驱动
□ BLE：关闭 Classic BT，仅启用 BLE 模式
□ 任何不确定的引脚，必须在这里追问用户，不得假设
```

---

## Step 3 — 量化验收约定（每个新功能开始前）

**在开始开发一个功能前，先与用户约定量化的通过条件。**

| 功能类型 | 量化验收示例 |
|----------|-------------|
| BLE 广播 | "手机扫描能找到 'mechax' 设备" |
| BLE 连接 | "bleak 脚本连接成功，MTU 协商完成" |
| BLE 写入 | "WRITE_EVT 日志出现，回调触发，cmd 正确解析" |
| BLE 通知 | "CCCD 订阅后，ESP32 发送数据时 Python 收到 NOTIFY" |
| UART 数据 | "串口日志显示正确帧，XOR 校验通过" |
| FreeRTOS 任务 | "任务创建后 ESP_LOGI 正常输出，无 WDT 超时" |

未约定量化条件时，不得以"看起来合理"作为通过依据。

---

## Step 4 — 实验设计（每轮迭代开始前必须声明）

修改任何代码前，输出：

```
【本轮假设】：[例：BLE 连接失败原因是 CCCD Write Request 未回复，需要发送 ATT Response]
【排除目标】：[例：本步可排除"广播格式错误"和"SMP 配对失败"]
【判断条件】：
  通过 → [例：bleak 订阅 notify 成功，无 Unreachable 报错]
  失败 → [例：仍然 Unreachable，下步检查 handle 分配数量]
```

原则：每轮只改一个主要变量，必须能产生明确的是/否结论，不允许"试试看"。

---

## Step 5 — 添加测试点

根据需要添加最小化测试点：

- `ESP_LOGI(TAG, "...")` — 主要调试手段，通过串口日志验证
- 全局计数器变量（证明循环和周期任务在运行）
- BLE notify 发送（将关键状态推送到 Python 测试脚本）
- GPIO 翻转（证明中断触发时序，配合示波器使用）

**禁止**：在 FreeRTOS 任务中调用阻塞函数（vTaskDelay 除外）

---

## Step 6 — 修改代码

修改前检查：
- 引脚和外设配置已在 Step 2 确认
- BLE 操作必须在 GATTS/GAP 回调中执行（非线程安全）
- WRITE_EVT 中 `need_rsp=true` 的请求必须调用 `esp_ble_gatts_send_response`
- `esp_ble_gap_config_adv_data` 是异步调用，必须等 `ADV_DATA_SET_COMPLETE_EVT` 再 start_advertising
- GATT service handle 数量：1(service) + 2×2(char_decl+char_value) + 1(CCCD) = 最少 6
- `esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT)` 必须在 init 之前调用
- **所有编译/烧录命令使用 PowerShell 语法（do_build.ps1 / do_flash.ps1）**

---

## Step 7 — 编译 + 资源预警

```powershell
powershell -File do_build.ps1
```

检查编译输出（idf.py 会直接打印错误到 stdout）：

```powershell
# 如需搜索编译错误
# 错误会以 "error:" 或 "ERROR" 开头直接打印在编译输出中
```

**通过标准**：输出末尾显示 `Project build complete`。有 error 先逐行分析，禁止跳过直接烧录。

**资源预警**（每次编译后，从 MAP 文件提取）：

```powershell
# ESP32-C3: Flash 4MB (0x400000), IRAM ~300KB, DRAM ~300KB
# 从 build/ 目录的 size 输出或 map 文件获取
```

| 条件 | 动作 |
|------|------|
| Flash > 80% (3.2MB) | ⚠️ 告警，询问是否需要优化 |
| DRAM > 70% | ⚠️ 告警，检查堆栈和全局变量 |
| 单轮 Flash 增量 > 50KB | ⚠️ 询问原因，是否引入了不必要的组件 |

---

## Step 8 — 烧录

```powershell
powershell -File do_flash.ps1
```

**通过标准**：输出包含 `Hash of data verified` 和 `Hard resetting via RTS pin`。

| 失败现象 | 处理方式 |
|----------|----------|
| `Failed to connect to ESP32` | 检查 COM14 是否被其他程序占用，确认设备已上电 |
| `A fatal error occurred: Invalid head of packet` | 波特率或串口模式问题，检查 do_flash.ps1 参数 |
| 未见 `Hash of data verified` | 不得声称烧录成功，重试 |

---

## Step 9 — 验证行为

### 主通道：串口日志（默认，优先使用）

**skill 主动执行全部步骤，用户无需手动操作。**

**第一步：复位设备并采集日志**

```powershell
python reset_device.py COM14
```

这会通过 DTR/RTS 触发硬件复位，并读取启动后约 20 行日志。

**第二步：长时监听（需要观察运行时行为时）**

```powershell
python serial_watch.py COM14 <秒数> [输出文件]
```

例：`python serial_watch.py COM14 30 log.txt` — 不复位，监听 30 秒，输出到 log.txt。

**第三步：分析日志**

读取串口输出，定位关键事件：

```
□ 启动日志：BLE_SERVER: BLE Server initialized
□ 广播启动：BLE_SERVER: ADV_START_COMPLETE, advertising as 'mechax'
□ 连接事件：BLE_SERVER: CONNECT_EVT, conn_id=0
□ 写入事件：BLE_SERVER: RX Data len=X / CCCD write: 0x0001 (notify ON)
□ Guru Meditation：记录 MTVAL 和 PC 值，定位崩溃原因
```

**异常处理：**

| 异常 | 处理动作 |
|------|----------|
| `serial.SerialException: Access is denied` | COM14 被其他程序占用，关闭后重试 |
| 串口无输出 | 检查设备是否在崩溃循环，读取前几行看是否有 panic |
| 日志乱码 | 确认波特率 115200，ESP32-C3 USB JTAG 默认输出到 COM14 |

### 次要通道：BLE 功能测试

当需要验证 BLE 连接、写入、通知时：

```powershell
python ble_test.py all    # 完整测试序列（PING/GET_STATUS/SET_OUTPUT/UART_TX/notify）
python ble_test.py ping   # 只测 PING
python ble_test.py scan   # 只扫描，不连接
```

BLE 测试前置条件：
- 串口日志已确认 `advertising as 'mechax'`
- 如果 Windows 曾连接过该设备，需清除 GATT 缓存：
  ```
  HKLM\SYSTEM\CurrentControlSet\Services\BTHPORT\Parameters\Devices\<MAC>
  ```
- bleak 版本需为 0.21.1（`pip install bleak==0.21.1`）

---

## Step 10 — 常见问题检查

### 编译失败

idf.py 直接在终端输出错误，常见类型：

```
□ undefined reference to 'xxx' → CMakeLists.txt 缺少 REQUIRES 组件
□ no such file or directory → INCLUDE_DIRS 路径错误
□ implicit declaration of function → 缺少头文件 include
□ 'ESP_GATT_...' undeclared → 缺少 #include "esp_gatts_api.h"
```

### 烧录失败

- `Failed to connect` → COM14 被占用（关闭串口监听程序），或 ESP32 未处于下载模式
- 检查 do_flash.ps1 中 COM 口和波特率设置

### 设备崩溃循环（Guru Meditation）

```
□ Load access fault (MTVAL=0x4) → NULL 指针解引用，driver 未初始化就调用
□ Illegal instruction → 栈溢出，增大任务栈大小
□ Interrupt wdt timeout → 中断中有阻塞操作，或任务死循环
□ Task watchdog → 某任务长时间不调用 vTaskDelay 或其他让权操作
```

关键原则：**不要在 USB JTAG secondary console 模式下调用 usb_serial_jtag_read_bytes**，该驱动未安装，调用会 NULL 解引用崩溃。

### BLE 无法连接 / GATT 服务不可见

```
□ 确认串口日志有 ADV_START_COMPLETE
□ Windows GATT 缓存：删除注册表中该设备的缓存条目后重新配对
□ bleak 版本：降级到 0.21.1（3.0.1 有 GATT discovery timeout bug）
□ SMP 配对提示：确认 ESP_LE_AUTH_NO_BOND + ESP_IO_CAP_NONE 已设置
```

### BLE notify 订阅失败（Unreachable）

```
□ CCCD Write Request 需要 ATT Response：确认 WRITE_EVT 中 need_rsp=true 时调用了 send_response
□ handle 数量不足：esp_ble_gatts_create_service 第三参数至少为 6
```

---

## Step 11 — 失败分析：软硬分离

验证未通过时，将嫌疑分两列列出：

```
【软件侧嫌疑】                        【硬件侧嫌疑】
- BLE 初始化顺序错误                  - 天线/RF 屏蔽
- GATT handle 分配不足                - USB JTAG 连接问题
- FreeRTOS 任务栈溢出                 - 电源不稳定
- 异步回调时序问题                    - COM 口驱动问题
- CMakeLists.txt 组件依赖缺失         - 模块损坏
```

切入原则：优先排查软件侧（可通过串口日志直接确认），软件侧完全排除后再进入硬件侧。

---

## Step 12 — 假设排除日志

每轮结束时记录（写入会话工作区，防止下一轮兜圈子）：

```
轮次 N：假设[xxx]，结果[成立/不成立]，排除了[yyy]，下轮方向[zzz]
```

---

## Step 13 — 硬件移交协议

当以下条件**同时满足**时，停止软件迭代，输出精确移交报告：

- 所有相关日志已确认软件配置正确
- 代码逻辑经过分析确认无误
- 3 轮以上迭代后现象仍未改变

**移交报告格式**（禁止泛化表述"可能是硬件问题"）：

```
【已排除（软件侧，附证据）】
- BLE 广播：串口日志确认 ADV_START_COMPLETE
- GATT 服务：handle 分配 6，服务启动日志正常
- 代码逻辑：WRITE_EVT 有 send_response 调用

【当前嫌疑（硬件侧）】
- RF 信号强度未测量
- USB JTAG 与 BLE 是否有干扰未确认

【建议人工操作】
1. 用手机 nRF Connect 扫描，确认信号强度（RSSI > -80dBm）
2. 确认 COM14 驱动版本（VID_303A PID_1001）
3. 测量 3.3V 电源电压（ESP32-C3 供电要求 3.0~3.6V）
```

---

## 执行规则

- 编译和烧录必须通过 `do_build.ps1` 和 `do_flash.ps1`（PowerShell 脚本），不得直接调用 idf.py（需要完整的 IDF 环境变量）
- 验证默认使用串口日志（`reset_device.py` + `serial_watch.py`），BLE 功能测试用 `ble_test.py`
- 设备崩溃循环时，先读串口日志确认 panic 原因，再修改代码
- 不得在单次失败后停止，除非遇到具体的外部阻塞
- 不得在没有量化验证结果的情况下报告成功
- 开始写任何外设代码前，必须先与用户确认完整的 GPIO 映射（Step 2）

---

## 命令速查

| 操作 | 命令 |
|------|------|
| 编译 | `powershell -File do_build.ps1` |
| 烧录 | `powershell -File do_flash.ps1` |
| 复位 + 读日志 | `python reset_device.py COM14` |
| 纯监听串口 | `python serial_watch.py COM14 <秒数> [文件]` |
| BLE 完整测试 | `python ble_test.py all` |
| BLE 只测 PING | `python ble_test.py ping` |
| BLE 只扫描 | `python ble_test.py scan` |
| 查变量地址 | `grep "变量名" build/esp32.map` |
| 查 sdkconfig | `grep "CONFIG_xxx" build/config/sdkconfig.h` |
