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

---

## [2026-04-11] 确认 UART 帧组装缺陷，暂不修复

**背景**：on_uart_data() 将每次 UART_DATA 事件直接交给 app_protocol_parse()，假设"一次回调=完整一帧"。UART 不保证事件边界等于协议帧边界，分包会导致整帧丢失，粘包会导致第二帧被静默忽略。
**决策**：记录问题，暂不修复。在进入高频通信或出现丢帧现象时再实施修复。
**修复方案**：在 UART 事件回调和协议解析之间加帧组装器（环形缓冲 + 按 [0xAA][CMD][LEN][PAYLOAD][XOR] 定界的状态机），支持分包拼接和粘包拆帧。
**暂缓原因**：当前 STM32 发帧频率低，实际还未触发丢帧；优先排查 C3↔S3 ESP-NOW 断联问题。

---

## [2026-04-11] UART0 硬件改接，文档同步更新

**背景**：commit 4d972a3 将 UART 驱动从 UART1(GPIO4/5) 切换到 UART0(GPIO21/20)，但 hardware.context.md 未同步。
**决策**：更新 hardware.context.md，UART0(GPIO21/20) 标注为与外部 MCU 通信 + 日志输出，移除 UART1 条目。
**原因**：板级接线已物理改接到 GPIO21/20，代码与硬件一致，仅文档滞后。

---

## [2026-04-11] ESP-NOW 从纯 STA 改为 APSTA 模式

**背景**：C3 与 S3 均以 WIFI_MODE_STA 运行但不连接 AP，ESP-NOW 通信持续周期性断联。已尝试关闭 modem sleep（`esp_wifi_set_ps(WIFI_PS_NONE)`）和降低 PHY 速率（`WIFI_PHY_RATE_1M_L`），但均未彻底解决。
**决策**：C3 改为 `WIFI_MODE_APSTA`，启动一个隐藏 SoftAP（信道 1，max_connection=0，不接受连接），ESP-NOW 仍走 STA 接口。
**原因**：纯 STA 未连接 AP 时，WiFi 驱动处于"等待连接"的半悬空状态，射频可能间歇休眠或内部信道评估导致不稳定。AP 子系统让驱动进入"正在服务"状态，射频常开、信道锁定。STA 接口 MAC = base MAC = C3 硬编码 MAC，兼容 S3 的 MAC 过滤。
**排除方案**：纯 WIFI_MODE_AP 模式——AP MAC = base+1 与 S3 MAC 冲突（24:0A:C4:00:00:02），S3 无法识别 C3 数据包；显式覆盖 AP MAC（`esp_wifi_set_mac`）——兼容性不确定。

---

## [2026-04-11] C3 删除信道扫描任务和心跳任务

**背景**：APSTA 模式下 AP 锁定信道 1，C3 不再需要扫描 S3 的信道。曾新增 `heartbeat_task` 每 200ms 向 S3 发心跳，但发现与 `espnow_driver_send` 共享信号量产生竞态条件（心跳 ACK 被误判为数据 ACK，导致丢包不重试），随后删除。
**决策**：删除 `channel_scan_task`、`heartbeat_task`，删除 `s_synced`/`s_channel`/`s_last_hb` 状态变量。`espnow_driver_is_synced()` 始终返回 true，`espnow_driver_send()` 不再检查 synced。C3 不主动发心跳，S3 靠自身发送心跳的 send callback ACK 判断 C3 存活。
**原因**：AP 模式射频始终就绪，无同步需求。C3 只有 `espnow_driver_send` 一处调用 `esp_now_send`，消除信号量竞态。

---

## [2026-04-11] ESP-NOW 发送增加 ACK 重试机制

**背景**：ESP-NOW 单播有 MAC 层 ACK，但 `esp_now_send` 是 fire-and-forget，丢包后无重试。
**决策**：注册 `esp_now_register_send_cb`，发送后通过信号量等待 ACK 结果（最多 30ms），ACK 失败则立即重试，最多 3 次。C3 和 S3 两端均实施。
**原因**：单次丢包概率约 5-10%，3 次独立重试后丢包概率降至 ~0.01%。30ms 超时基于 MAC 层 ACK 通常 <10ms 的特性，不会显著增加延迟。
**排除方案**：应用层定期重发——延迟大（原方案 400ms 重发间隔）；不重试——旋钮控制和状态上报丢包体验差。

---

## [2026-04-11] 关闭两端 CONFIG_ESP_WIFI_STA_DISCONNECTED_PM_ENABLE

**背景**：C3 通过 APSTA 模式稳定后，S3 仍间歇出现 2-6s 通信延迟。
**决策**：两端 sdkconfig 均改为 `# CONFIG_ESP_WIFI_STA_DISCONNECTED_PM_ENABLE is not set`。
**原因**：此编译期配置在 STA 未连接 AP 时让 WiFi 驱动进入省电模式，射频周期性休眠。`esp_wifi_set_ps(WIFI_PS_NONE)` 是运行时 API，无法覆盖此编译期行为。S3 首页不连 WiFi 时此配置导致射频休眠→收发失败→ACK 重试全部超时→fallback 到 2.5s 定期重发→累积延迟 5-6s。

---

## [2026-04-11] 删除 C3 heartbeat_task 修复信号量竞态

**背景**：C3 `heartbeat_task` 和 `espnow_driver_send` 在不同 FreeRTOS 任务中并发调用 `esp_now_send`，共享同一个二进制信号量 `s_send_sem`。心跳发送的 ACK 回调会给信号量，导致 `espnow_driver_send` 误判数据包已成功送达而不重试。
**决策**：删除 `heartbeat_task`，C3 不再主动发送心跳。S3 通过自身心跳的 send callback ACK（`on_data_sent` 中 `ESP_NOW_SEND_SUCCESS`）判断 C3 存活。
**原因**：消除信号量竞态后，`espnow_driver_send` 的 ACK 重试结果准确。C3 全代码仅一处调用 `esp_now_send`（`espnow_driver_send`），信号量不再有并发写入。
**排除方案**：加互斥锁序列化发送——增加复杂度且心跳仍消耗射频资源；将心跳合并到同一任务——C3 数据发送由 UART 回调驱动，时机不固定，难以合并。

---

## [2026-04-11] 通信延迟仍存在，待继续排查

**背景**：完成 APSTA 模式、sdkconfig PM 关闭、信号量竞态修复、事件驱动 send_task 后，通信延迟有改善但仍间歇出现。
**当前状态**：待排查。可能原因包括：2.4GHz 环境干扰、SPI 总线竞争（LCD DMA vs WiFi）、LVGL 1s 刷新定时器导致 UI 显示延迟、其他未知因素。
**已排除**：modem sleep、信道漂移、PHY 速率、信号量竞态、TX 缓冲区不足、send_task 轮询延迟。

---

## [2026-04-11] WiFi+ESP-NOW 信道同步：C3 端支持动态切换 AP 信道

**背景**：S3 需要连接 WiFi（用于智能助手功能），但 WiFi 连接后 STA 射频锁定到路由器信道，若 C3 仍在原始信道则 ESP-NOW 通信中断。
**决策**：新增 `ESPNOW_PKT_CHAN_REQ(0x03)` 包类型。S3 在调用 `esp_wifi_connect()` 前，先向 C3 发送 CHAN_REQ（含目标信道），C3 收到后通过 `esp_wifi_set_config(WIFI_IF_AP)` 动态修改 AP 信道。同时新增 `channel_watchdog_task`，若 S3 失联超过 5 秒且不在默认信道，自动回退到 ch1。
**原因**：C3 运行 APSTA 模式，AP 子系统锁定射频信道。修改 AP config 的 channel 字段即可让整个射频切到新信道，ESP-NOW 走 STA 接口自动跟随。预通知机制确保双方在 WiFi 连接前已处于同一信道。
**排除方案**：S3 连 WiFi 后 C3 扫描发现——扫描期间通信中断，恢复时间不确定；C3 也连同一个 WiFi——C3 无 WiFi 需求，增加复杂度和功耗；固定信道——限制用户可连接的路由器。

---

## [2026-04-17] C3→STM32 OTA 自测采用 S3 挡位 1 的边沿触发（已作废，见下一条）

**背景**：需要在不改 S3/APP 代码、不占用新命令码的前提下，人工触发一次 C3→STM32 的 OTA 流程（擦 Slot B → 复制 A→B → 写参数区 → 软复位 → Bootloader 跳 B）。
**决策**：在 `on_espnow_data` 中对 S3 上报的 gear 做边沿检测，`prev_gear != 1 && cmd.gear == 1` 时通过 UART0 发一帧 `AA F0 00 F0`（cmd=0xF0 / len=0 / XOR=0xF0），随后 `return` 不再下发常规 SET_GEAR，避免干扰 OTA。初始 `s_current_gear` 改为 -1，首次收到 gear=1 即触发。
**原因**：边沿触发避免 S3 周期性重发 gear=1 导致多次触发 OTA；-1 初值保证新固件烧录后第一次推到 1 档也能触发；OTA 期间 STM32 忙（约 1.5s 无数据），此时不再发挡位命令可减少冲突。
**排除方案**：新增专用 APP 命令码触发——需要同步改 APP/协议层，成本高于一次性自测；每次收到 gear=1 都触发——会在 OTA 进行中再次发起，干扰流程。

---

## [2026-04-17] C3 作为 STM32 OTA 桥：BLE 入口 + 无条件透传 + ota_mode 标志

**背景**：正式 OTA 方案由 PC 网页经 BLE 向 C3 推送固件，C3 透传到 STM32 USART2。STM32 侧协议固定为 `[0xAA][CMD][LEN][PAYLOAD][XOR]`，OTA 命令 0xF1=START / 0xF2=DATA(offset:4 + chunk:≤128) / 0xF3=END(crc32:4) / 0xF4=ABORT，ACK 固定 5B（`AA | cmd | 01 | STATUS | XOR`，cmd 因含 0x80 位而与请求同值，靠 LEN=1 区分）。DATA 帧最大 136B，远超现有 `APP_PKT_MAX_PAYLOAD=32`。上一条的 `AA F0 00 F0` 自测路径作废，测试命令不再需要。
**决策**：
1. 引入 `s_ota_mode` 标志 + 30s 无活动超时（`ota_watchdog_task`）。
2. BLE RX：`s_ota_mode=true` 时无条件 `uart_driver_send`；否则若首字节 `0xAA` + 次字节 ∈ {F1,F2,F3,F4} 则切模式 + 透传当帧，其他走原 `app_protocol_dispatch`。
3. UART0 RX：`s_ota_mode=true` 时无条件 `ble_server_send_data` notify；否则走原 PING_REPLY/STATUS 解析。
4. ESP-NOW：S3 档位包照收，仅更新 `s_current_gear`/`s_current_on`，**OTA 期间不下发 SET_GEAR**。
5. 进入 OTA 模式时 `esp_log_level_set("*", ESP_LOG_NONE)`——UART0 TX 既是日志也是 STM32 数据通道，日志字节会毒化 OTA 流；退出时恢复 `ESP_LOG_INFO`。非 OTA 期间保持日志（STM32 RxISR 在 WAIT_HEADER 状态丢弃非 0xAA 字节，可容忍）。
6. `ble_server_init(on_ble_data)` 重新启用（之前为测 ESP-NOW 稳定性注释掉了）。
**原因**：隔壁 Claude 的兜底建议——BLE→UART 无条件透传，解耦透传正确性与协议解析正确性；只用"帧头 + OTA cmd"启发式决定是否切模式，即使 BLE 分片导致后续碎片不以 0xAA 起始也能正确透传。严格 stop-and-wait 节奏由 PC 网页保证（DATA 超时 1.5s、START/END 超时 3s）。STM32 侧同步加 `OtaProto_IsBusy()`，OTA 期间抑制自发 STATUS，避免与 ACK 交错占用带宽。
**排除方案**：只透传 OTA 帧 + 其他走 dispatch——要求 BLE 分片每段都独立判定，鲁棒性差；扩 `APP_PKT_MAX_PAYLOAD` 到 132——全链路内存/缓冲放大，收益不抵；USB JTAG 做 OTA 入口——secondary console RX 驱动未装（历史崩溃记录），且网页端不便用串口。
