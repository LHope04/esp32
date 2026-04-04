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

---

## [2026-04-02] APP 挡位控制采用 5 个独立命令码

**背景**：APP 侧有固定的 5 个挡位，需要在 BLE 协议层给出直接可调用的控制指令，并让联调时能立刻看到反馈。
**决策**：定义 5 个独立命令 `GEAR_1~GEAR_5`，命令码分别为 `0x20~0x24`；同时增加调试命令 `LOG_TO_UART0(0x11)`，用于把 APP 发送内容直接打印到 UART0。
**原因**：独立命令码比“单命令 + 挡位 payload”更直观，APP 映射更简单；`LOG_TO_UART0` 可以快速验证链路与命令分发，不依赖实际硬件动作。
**排除方案**：复用 `SET_OUTPUT(0x03)` 传挡位参数——语义过于泛化，不利于 APP 固定接口开发；复用 `UART_TX(0x02)`——会和现有 UART1 透传逻辑混淆。

---

## [2026-04-02] BLE TX 回包改为显式维护属性值并按通知状态发送

**背景**：旧固件在处理 `PING` 回包时日志出现 `BT_GATT: Error in gatts_set_attribute_value, attribute value should not be NULL here`，且 TX 回包路径不稳定。
**决策**：为 TX 特征添加初始属性缓存，连接时记录 `conn_id`，在 CCCD 写入时记录 notify 开关，发送数据时先更新属性值，再在已连接且通知开启时调用 `esp_ble_gatts_send_indicate(..., need_confirm=false)`。
**原因**：当前业务回包依赖 TX 特征通知，单纯调用 `esp_ble_gatts_set_attr_value` 且未给特征初始化属性值会触发 GATT 层错误，也不会主动把数据推给客户端。
**排除方案**：继续只写 attribute 不发 notify——客户端收不到业务回包；维持空属性值指针——会继续触发 GATT 错误。

---

## [2026-04-04] 新增 ESP-NOW 模块，C3 作为三通道枢纽

**背景**：项目需要与 S3（JC3636K718 Knob 旋钮）通过 ESP-NOW 通信，同时保留现有 BLE 与手机 APP 的连接。
**决策**：C3 成为中心枢纽，同时维护 BLE（手机 APP）、ESP-NOW（S3 旋钮）、UART1（主控 MCU）三个通道。下行命令 APP 和 S3 平等，last-write-wins；上行状态主控→C3 后同时转发 BLE 和 ESP-NOW。
**原因**：S3 旋钮和手机 APP 控制同一套主控参数，不需要冲突仲裁，简单覆盖即可；主控状态需要两端实时同步。
**排除方案**：ESP-NOW 替代 BLE——手机 APP 需要 BLE，不可替代；S3 通过 UART 直连主控——S3 与主控物理距离不定，无线更灵活。

---

## [2026-04-04] BLE + WiFi STA 共存方案

**背景**：ESP-NOW 需要 WiFi STA 模式，而项目已有 BLE GATT Server。
**决策**：ESP32-C3 同时开启 BLE + WiFi STA（不连接 AP），共存运行。
**原因**：ESP32-C3 支持 BLE + WiFi 共存（共享射频，时分复用）；RAM 预估 200KB(BLE) + 60~80KB(WiFi) ≈ 280KB，在 384KB 限制内。C3 不连接 AP，WiFi 仅用于 ESP-NOW 收发和信道切换，负载较轻。
**排除方案**：分两个 ESP32——增加硬件成本和复杂度；仅用 BLE——S3 端不支持 BLE。

---

## [2026-04-04] 自定义分区表，Flash size 改为 4MB

**背景**：加入 WiFi 栈后 binary 从 ~820KB 增长到 ~1.36MB，超出默认 SINGLE_APP 分区（1MB）。
**决策**：创建 `partitions.csv` 自定义分区表（factory 2MB），sdkconfig Flash size 改为 4MB。
**原因**：ESP32-C3 实际 Flash 是 4MB，之前 sdkconfig 错误配置为 2MB；自定义分区给 app 2MB 空间，剩余 35% 余量。
**排除方案**：用 SINGLE_APP_LARGE（1.5MB）——余量太小，后续增加功能可能再次超限。
