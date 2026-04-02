---
name: project-baseline
description: "在 ESP-IDF 工程配置完成后，对工程进行体检：sdkconfig 审查、空工程编译、烧录验证、建立 Flash/RAM 基线。确保后续开发建立在干净的基础上。在全新项目或接手陌生工程时使用。"
---

# Skill-3: 工程基线验证

## 触发时机

- 全新项目 `idf.py create-project` 或模板生成后，开始业务开发之前
- 对一个陌生的已有工程接手开发时

---

## 执行步骤

### 第一步：sdkconfig 配置审查

对照 `.context/hardware.context.md`，逐项检查 sdkconfig 实际配置：

**BLE 配置检查**
```powershell
Select-String "CONFIG_BT_ENABLED|CONFIG_BT_BLUEDROID|CONFIG_BT_CTRL" sdkconfig
```
- `CONFIG_BT_ENABLED=y` — BLE 总开关
- `CONFIG_BT_BLUEDROID_ENABLED=y` — Bluedroid 协议栈（不是 NimBLE）
- `CONFIG_BT_CTRL_MODE_EFF=1` — 只运行 BLE（已释放 Classic BT 内存）

**Console 配置检查**
```powershell
Select-String "CONFIG_ESP_CONSOLE" sdkconfig
```
- 确认 UART0 或 USB JTAG secondary 作为 console
- 如用 USB JTAG secondary console：不安装 usb_serial_jtag RX 驱动，不可调用 `usb_serial_jtag_read_bytes`

**组件依赖检查**

查看 `main/CMakeLists.txt`：
```cmake
idf_component_register(SRCS "..."
                       INCLUDE_DIRS "."
                       REQUIRES esp_common bt driver freertos nvs_flash esp_event)
```

确认 `REQUIRES` 包含所有用到的组件，缺少会导致链接错误。

发现问题：记录到 `.context/decisions.log.md`，修改 sdkconfig 或 CMakeLists.txt，然后重新编译。

### 第二步：空工程编译

在不添加任何业务逻辑的情况下，编译初始工程：

```powershell
powershell -File do_build.ps1
```

**通过标准**：输出末尾显示 `Project build complete`，无 `error:` 行。

常见问题：
- `No such file or directory: xxx.h` → CMakeLists.txt 中 INCLUDE_DIRS 路径错误
- `Undefined reference to 'esp_xxx'` → REQUIRES 缺少对应组件
- `Unknown component 'esp_vfs'` → IDF 5.x 中 VFS 已合并到 `driver`，从 REQUIRES 移除
- 编译警告：逐条检查，`-Werror` 模式下警告即错误

### 第三步：建立 Flash/RAM 基线

编译通过后，从构建输出提取资源用量基线：

```powershell
# idf.py build 会在末尾输出 esptool.py 的 binary size 信息
# 也可以读取 build/esp32.map 获取详细符号信息
```

记录到 `.context/project.context.md`：

```markdown
## 资源用量基线（空工程或最简功能）
- Flash 二进制大小：X KB / 4096 KB（占比 X%）
- IRAM 用量：X KB
- DRAM 用量：X KB
- 建立时间：[日期]
```

这个基线作为后续 skill-5 中资源预警的对比基准。

### 第四步：烧录验证

将工程烧录到板上，确认工具链端到端通畅：

```powershell
powershell -File do_flash.ps1
```

**通过标准**：输出包含 `Hash of data verified`。

常见问题：
- `Failed to connect to ESP32` → COM14 被其他程序占用，或设备未上电
- `esptool: command not found` → do_flash.ps1 中 IDF_PATH 未正确设置
- 校验失败 → 擦除后重试（`idf.py erase_flash`）

### 第五步：基础功能冒烟测试

烧录成功后，触发复位并确认基础行为：

```powershell
python reset_device.py COM14
```

确认以下最基础的输出正常：

```
□ 启动日志（app_main 中 ESP_LOGI 有输出）
□ 无 Guru Meditation（无崩溃循环）
□ NVS 初始化成功（"nvs_flash_init" 无 error）
□ BLE 初始化（"BLE Server initialized"）
□ BLE 广播启动（"ADV_START_COMPLETE, advertising as 'mechax'"）
```

**通过标准**：串口有稳定输出，无崩溃，手机能扫描到 "mechax"。

### 第六步：写入基线记录

在 `.context/project.context.md` 中更新：

```markdown
## 工程基线状态
- 基线建立时间：[日期]
- ESP-IDF 版本：v5.5.4
- 目标芯片：ESP32-C3
- 空工程编译：✅ 0 Error
- 烧录验证：✅ Hash verified
- 串口冒烟：✅ 启动日志正常
- BLE 广播冒烟：✅ 手机可扫描
- Flash 基线：X KB / 4096 KB
- IRAM 基线：X KB
- DRAM 基线：X KB
```

---

## 执行规则

- 基线验证必须在添加任何业务代码之前完成
- 编译有 Warning 不能忽视，必须逐条判断是否是潜在问题
- 烧录失败不得假设硬件正常，必须排查工具链和目标连接
- 基线数据是后续资源管理的唯一参考，必须准确记录
- 不使用 idf.py monitor（会触发 DTR/RTS 复位），改用 serial_watch.py 和 reset_device.py
