# 决策记录

> 只追加，不修改历史。每条记录对应一个具体决策。

---

## [2026-04-02] BLE 广播改为异步两阶段启动

**背景**：BLE 广播后手机扫描不到 mechax，串口日志显示 ADV 未启动。
**决策**：将 `esp_ble_gap_start_advertising` 移到 `ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT` 回调中调用，而不是在 `ESP_GATTS_REG_EVT` 中直接调用。
**原因**：`esp_ble_gap_config_adv_data` 是异步操作，在数据设置完成之前调用 start_advertising 无效。
**排除方案**：加 `vTaskDelay` 等待——不可靠，受调度影响；保持原位调用——对 API 语义理解有误。

---

## [2026-04-02] GATT service handle 数量从 4 改为 6

**背景**：服务创建后添加 characteristic 时报 handle 分配失败。
**决策**：`esp_ble_gatts_create_service` 第三参数从 4 改为 6。
**原因**：1(service) + 2×2(char_decl+char_value) + 1(CCCD) = 6，原来的 4 不够。
**排除方案**：不加 CCCD——需要通知功能，CCCD 必须有。

---

## [2026-04-02] 移除 usb_serial_jtag 注入任务

**背景**：设备出现崩溃循环，串口日志显示 Guru Meditation: Load access fault, MTVAL=0x4。
**决策**：完全删除从 USB JTAG 读取输入的 `usb_inject_task`，不尝试从 PC 通过 COM14 向 ESP32 输入数据。
**原因**：USB JTAG secondary console 模式下 RX 驱动未安装，`usb_serial_jtag_read_bytes` 调用导致 NULL 指针解引用崩溃。这是所有 BLE 连接失败的根本原因——设备在崩溃循环中无法建立 BLE 连接。
**排除方案**：安装 usb_serial_jtag 驱动——与 secondary console 模式冲突；用 UART0 stdin——UART0 接 GPIO20/21，不是 USB JTAG，PC 键盘输入到不了。

---

## [2026-04-02] BLE SMP 设置为无绑定模式

**背景**：Windows 在 BLE 连接后自动发起配对请求，导致 SMP error 并断连。
**决策**：在 `ble_server_init` 中设置 `ESP_LE_AUTH_NO_BOND` + `ESP_IO_CAP_NONE`。
**原因**：当前场景不需要配对和绑定，关闭 SMP 安全要求可阻止 Windows 发起配对流程。
**排除方案**：处理配对流程——增加复杂度，且 APP 后端尚未完成，暂时不需要。

---

## [2026-04-02] WRITE_EVT 添加 ATT Response

**背景**：bleak `start_notify` 返回 `Could not start notify: Unreachable`，Windows 订阅 CCCD 失败。
**决策**：在 `ESP_GATTS_WRITE_EVT` 处理中，当 `param->write.need_rsp == true` 时调用 `esp_ble_gatts_send_response`。
**原因**：CCCD 写入是 Write Request（需要 ATT Response），ESP32 未回复导致 Windows ATT 层超时断连。
**排除方案**：改用 Write Command（无需回复）——客户端行为由 bleak/Windows 决定，不可控。

---

## [2026-04-02] 串口工具改用 serial_watch.py 而非 idf.py monitor

**背景**：需要监听串口但不想触发 ESP32 复位。
**决策**：使用自定义 `serial_watch.py`（不设置 DTR/RTS），设备复位用 `reset_device.py`。
**原因**：`idf.py monitor` 会通过 DTR/RTS 触发硬件复位；在 BLE 测试场景中需要设备保持运行状态同时监听日志。
**排除方案**：idf.py monitor——触发复位；直接 pyserial——已封装为脚本。

---

## [2026-04-02] BLE 测试工具选用 bleak 0.21.1

**背景**：bleak 3.0.1 安装后 `ble_test.py` 连接成功但 GATT 服务发现始终超时。
**决策**：降级到 bleak 0.21.1。
**原因**：bleak 3.0.1 在 Windows WinRT 后端存在 GATT discovery timeout bug，0.21.1 稳定。
**排除方案**：使用 nRF Connect 手机 APP——可用但不能自动化测试；继续用 3.0.1 找 workaround——问题在 bleak 内部，绕过代价高。

---

## [2026-04-02] skill 文件全部迁移为 ESP32/ESP-IDF 版本

**背景**：所有 .skills/ 文件内容基于 STM32/Keil/ST-Link，与本项目工具链不符。
**决策**：重写 skill-0 到 skill-6 所有文件，替换为 ESP32-C3 + ESP-IDF v5.5.4 + do_build.ps1/do_flash.ps1 工具链。
**原因**：skill 文件中的 Keil 命令、ST-Link 内存直读、CubeMX 配置检查对本项目完全无效，会导致错误的调试路径。
**排除方案**：保留 STM32 内容并注释——降低可读性，且两个项目不会同时活跃。

---

## [2026-04-02] Windows BLE 复测临时使用 bleak 3.0.1

**背景**：本轮需要在 Windows 主机上复跑 `ble_test.py all`，但宿主机当前只有 Python 3.14.3，而项目基线 `bleak 0.21.1` 的要求是 Python < 3.13，无法安装。
**决策**：本轮验证临时在宿主机安装 `bleak 3.0.1`，完成一次扫描、连接、GATT 枚举、写入和通知订阅复测，同时保留项目基线仍为 `bleak 0.21.1`。
**原因**：先验证当前固件是否在现有 Windows 环境下仍可正常连接与交互，比停在环境阻塞处更有信息量；同时不把临时版本替代为正式测试基线，避免掩盖已知兼容性差异。
**排除方案**：直接跳过复测——无法回答用户“再跑一轮”的请求；安装 Python 3.12 后再测——当前会话内成本更高，且不是完成本轮验证的最短路径。
