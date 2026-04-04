# mechax ESP32 Phase 1 开发文档

## 1. 阶段目标

本阶段目标是先把 BLE 控制入口和协议骨架建立起来，为后续 `UART1` 下发、`UART1` 接收、再回传 APP 做准备。

本阶段已完成内容：

- BLE GATT 服务建立并可连接
- 自定义服务和特征定义完成
- APP 自定义帧协议定义完成
- BLE 收包 -> 协议解析 -> 命令分发链路完成
- 新增调试命令 `LOG_TO_UART0(0x11)`
- 新增 5 个挡位命令 `GEAR_1~GEAR_5(0x20~0x24)`
- BLE TX 特征回包路径修复完成
- 固件编译通过

本阶段未完成内容：

- 新固件尚未烧录成功
- `UART1` 实际业务命令格式还未最终确定
- `GEAR_1~GEAR_5` 还未接入真实硬件控制
- `UART1` 上行接收观察与回传 APP 仍未进入实测

## 2. 当前系统结构

当前关键模块：

- `main/main.c`
- `main/ble_server.h`
- `main/ble_server.c`
- `main/app_protocol.h`
- `main/app_protocol.c`
- `main/uart_driver.h`
- `main/uart_driver.c`
- `main/data_router.h`
- `main/data_router.c`
- `ble_test.py`

核心链路：

`APP -> BLE RX characteristic -> on_ble_data() -> app_protocol_parse() -> app_protocol_dispatch() -> 本地动作 / UART1 / BLE TX`

## 3. BLE 协议定义

### 3.1 设备和 GATT

- 设备名：`mechax`
- Service UUID：`000000ff-0000-1000-8000-00805f9b34fb`
- RX Characteristic UUID：`0000ff01-0000-1000-8000-00805f9b34fb`
- TX Characteristic UUID：`0000ff02-0000-1000-8000-00805f9b34fb`
- CCCD UUID：`0x2902`

### 3.2 应用层帧格式

所有 APP 发往 RX 的数据都采用：

```text
[0xAA][CMD:1][LEN:1][PAYLOAD:0~32][XOR:1]
```

校验规则：

```text
XOR = CMD ^ LEN ^ payload[0] ^ ... ^ payload[n-1]
```

约束：

- 帧头固定 `0xAA`
- `payload` 最大 32 字节
- 长度不足或 XOR 不对时，当前固件只记录日志，不回错误包

## 4. 当前命令定义

### 4.1 已有命令

| 命令名 | CMD | payload | 当前行为 |
|---|---:|---|---|
| `APP_CMD_PING` | `0x01` | 无 | 回 `0x01` |
| `APP_CMD_UART_TX` | `0x02` | 原始字节流 | 透传到 `UART1` |
| `APP_CMD_SET_OUTPUT` | `0x03` | `[channel][value]` | 仅日志，占位 |
| `APP_CMD_GET_STATUS` | `0x10` | 无 | 回 `10 00` 占位 |
| `APP_CMD_LOG_TO_UART0` | `0x11` | 原始字节流 | 打印到 `UART0`，回 `11 00` |
| `APP_CMD_GEAR_1` | `0x20` | 无 | 打印 `CMD_GEAR_1`，回 `20 00` |
| `APP_CMD_GEAR_2` | `0x21` | 无 | 打印 `CMD_GEAR_2`，回 `21 00` |
| `APP_CMD_GEAR_3` | `0x22` | 无 | 打印 `CMD_GEAR_3`，回 `22 00` |
| `APP_CMD_GEAR_4` | `0x23` | 无 | 打印 `CMD_GEAR_4`，回 `23 00` |
| `APP_CMD_GEAR_5` | `0x24` | 无 | 打印 `CMD_GEAR_5`，回 `24 00` |

### 4.2 当前测试样例

```text
PING
AA 01 00 01

GEAR_1
AA 20 00 20

GEAR_2
AA 21 00 21

GEAR_3
AA 22 00 22

GEAR_4
AA 23 00 23

GEAR_5
AA 24 00 24
```

## 5. 代码模块详解

### 5.1 `main/main.c`

#### 入口函数

##### `void app_main(void)`

系统总入口。

输入：

- 无

输出：

- 无直接返回

主要流程：

1. 初始化日志
2. 初始化 NVS
3. 初始化 `data_router`
4. 初始化 `uart_driver`
5. 初始化 `ble_server`

#### BLE 收包入口

##### `static void on_ble_data(uint8_t *data, uint16_t len)`

函数入口：

- 来源：`ble_server.c` 在 `ESP_GATTS_WRITE_EVT` 收到 RX 特征写入时调用

输入参数：

- `data`：APP 写入的原始字节流
- `len`：原始字节长度

函数出口：

- 成功解析时调用 `app_protocol_dispatch(&pkt)`
- 解析失败时记录日志并返回

#### UART 上行入口

##### `static void on_uart_data(uint8_t *data, uint16_t len)`

函数入口：

- 来源：`uart_driver.c` 收到 `UART1` 数据后通过回调进入

输入参数：

- `data`：`UART1` 收到的原始数据
- `len`：收到长度

当前行为：

- 记录日志
- 调用 `data_router_uart_to_ble()` 转发到 BLE

注意：

- 当前这条链路代码已在结构上存在
- 但此阶段尚未完成新固件烧录和真实联调验证

### 5.2 `main/ble_server.h`

#### 类型定义

##### `typedef void (*ble_on_data_t)(uint8_t *data, uint16_t len);`

BLE 收包回调函数类型。

#### API 定义

##### `void ble_server_init(ble_on_data_t on_data_callback);`

作用：

- 初始化 BLE 控制器、GATT 服务、GAP 广播、回调注册

输入：

- `on_data_callback`：收到 RX 数据时的上层处理函数

##### `void ble_server_send_data(uint8_t *data, uint16_t len);`

作用：

- 更新 TX 特征值
- 在 notify 已开启时主动发送通知

输入：

- `data`：待发送数据
- `len`：发送长度

### 5.3 `main/ble_server.c`

#### 关键静态变量

| 变量 | 类型 | 作用 |
|---|---|---|
| `g_on_data_callback` | `ble_on_data_t` | 上层 BLE 收包回调 |
| `g_gatts_if` | `esp_gatt_if_t` | GATT 接口句柄 |
| `g_service_handle` | `uint16_t` | 服务 handle |
| `g_char_rx_handle` | `uint16_t` | RX 特征 handle |
| `g_char_tx_handle` | `uint16_t` | TX 特征 handle |
| `g_cccd_handle` | `uint16_t` | CCCD handle |
| `g_conn_id` | `uint16_t` | 当前连接 ID |
| `g_is_connected` | `bool` | 当前是否已连接 |
| `g_notify_enabled` | `bool` | 当前 notify 是否开启 |
| `g_adv_params` | `esp_ble_adv_params_t` | 广播参数 |
| `char_tx_value[256]` | `uint8_t[]` | TX 特征缓存 |
| `char_tx_attr` | `esp_attr_value_t` | TX 特征初始属性值定义 |

#### 关键函数

##### `static void gatts_event_handler(...)`

函数入口：

- BLE GATTS 回调统一入口

主要分支：

- `ESP_GATTS_REG_EVT`
  - 设置设备名
  - 配置广播数据
  - 创建服务
- `ESP_GATTS_CREATE_EVT`
  - 增加 RX/TX 特征
- `ESP_GATTS_ADD_CHAR_EVT`
  - 保存 RX/TX handle
  - 给 TX 加 CCCD
- `ESP_GATTS_WRITE_EVT`
  - 收到 RX 写入时调用 `g_on_data_callback`
  - 收到 CCCD 写入时维护 `g_notify_enabled`
  - `need_rsp=true` 时发送 ATT Response
- `ESP_GATTS_CONNECT_EVT`
  - 记录 `conn_id`
  - 标记连接状态
- `ESP_GATTS_DISCONNECT_EVT`
  - 清理连接状态
  - 重新开始广播

##### `static void gap_event_handler(...)`

函数入口：

- GAP 回调入口

主要分支：

- `ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT`
  - 广播数据配置完成后开始广播
- `ESP_GAP_BLE_ADV_START_COMPLETE_EVT`
  - 输出广播启动结果日志

##### `void ble_server_init(ble_on_data_t on_data_callback)`

函数入口：

- `app_main()` 调用

作用：

- 释放 Classic BT 内存
- 初始化并启用 BLE
- 配置无绑定安全模式
- 注册 GATTS/GAP 回调

##### `void ble_server_send_data(uint8_t *data, uint16_t len)`

函数入口：

- `app_protocol_dispatch()`
- `data_router_uart_to_ble()`

当前实现：

1. 拷贝到 `char_tx_value`
2. 更新 TX 特征值
3. 若已连接且 notify 已启用，则调用 `esp_ble_gatts_send_indicate(..., false)`

关键出口：

- 成功则客户端可以收到 TX notify
- 若客户端未订阅通知，则只更新 attribute，不主动推送

### 5.4 `main/app_protocol.h`

#### 常量定义

##### `#define APP_PKT_HEADER 0xAA`

协议帧头。

##### `#define APP_PKT_MAX_PAYLOAD 32`

最大 payload 长度。

#### 类型定义

##### `typedef enum app_cmd_t`

当前命令枚举，包含：

- `APP_CMD_PING`
- `APP_CMD_UART_TX`
- `APP_CMD_SET_OUTPUT`
- `APP_CMD_GET_STATUS`
- `APP_CMD_LOG_TO_UART0`
- `APP_CMD_GEAR_1`
- `APP_CMD_GEAR_2`
- `APP_CMD_GEAR_3`
- `APP_CMD_GEAR_4`
- `APP_CMD_GEAR_5`

##### `typedef struct app_packet_t`

字段：

- `cmd`
- `len`
- `payload[32]`

##### `typedef enum app_parse_result_t`

解析结果：

- `APP_PARSE_OK`
- `APP_PARSE_NO_HDR`
- `APP_PARSE_TOO_SHORT`
- `APP_PARSE_BAD_LEN`
- `APP_PARSE_BAD_XOR`

#### API 定义

##### `app_parse_result_t app_protocol_parse(const uint8_t *data, uint16_t len, app_packet_t *out);`

入口：

- `on_ble_data()`

出口：

- 返回解析状态
- 若成功则写入 `out`

##### `uint16_t app_protocol_build(const app_packet_t *pkt, uint8_t *buf);`

作用：

- 把结构化命令封装成原始帧

当前状态：

- 已实现
- 当前主要在文档和测试意义上保留，固件内部尚未大量使用

##### `void app_protocol_dispatch(const app_packet_t *pkt);`

作用：

- 分发业务命令

### 5.5 `main/app_protocol.c`

#### 关键静态函数

##### `static void send_simple_ack(uint8_t cmd, uint8_t status)`

作用：

- 构造 2 字节 ACK
- 通过 BLE TX 发出

当前 ACK 格式：

```text
[cmd][status]
```

例如：

- `LOG_TO_UART0` 成功：`11 00`
- `GEAR_1` 成功：`20 00`

##### `static void log_payload_to_uart0(const uint8_t *data, uint8_t len)`

作用：

- 把 payload 以 ASCII 和 HEX 两种形式打印到 `UART0`

当前打印格式：

```text
APP_CMD_LOG_TO_UART0 len=xx ascii="..." hex=...
```

#### 核心函数

##### `app_parse_result_t app_protocol_parse(...)`

入口：

- `on_ble_data()`

处理内容：

1. 检查帧头
2. 检查最小长度
3. 检查 payload 长度上限
4. 检查 XOR
5. 输出 `app_packet_t`

##### `uint16_t app_protocol_build(...)`

作用：

- 反向构造协议帧

##### `void app_protocol_dispatch(const app_packet_t *pkt)`

当前支持分支：

- `APP_CMD_PING`
- `APP_CMD_UART_TX`
- `APP_CMD_SET_OUTPUT`
- `APP_CMD_GET_STATUS`
- `APP_CMD_LOG_TO_UART0`
- `APP_CMD_GEAR_1~5`

各分支当前出口：

- `PING`
  - BLE TX 回单字节 `0x01`
- `UART_TX`
  - 调用 `uart_driver_send()`
- `SET_OUTPUT`
  - 仅日志
- `GET_STATUS`
  - 回 `10 00`
- `LOG_TO_UART0`
  - 打印到 `UART0`
  - 回 `11 00`
- `GEAR_1~5`
  - 打印 `CMD_GEAR_X`
  - 回 `[cmd, 00]`

### 5.6 `main/uart_driver.h`

#### 类型定义

##### `typedef void (*uart_on_data_t)(uint8_t *data, uint16_t len);`

UART 收包回调类型。

#### API 定义

##### `void uart_driver_init(uart_on_data_t on_data_callback);`

作用：

- 初始化 `UART1`
- 建立事件队列和接收任务

##### `void uart_driver_send(uint8_t *data, uint16_t len);`

作用：

- 将数据发往 `UART1`

### 5.7 `main/uart_driver.c`

#### 关键宏

| 宏 | 值 | 含义 |
|---|---:|---|
| `UART_PORT` | `UART_NUM_1` | 使用 UART1 |
| `UART_TX_GPIO` | `GPIO_NUM_4` | UART1 TX |
| `UART_RX_GPIO` | `GPIO_NUM_5` | UART1 RX |
| `UART_BAUD` | `115200` | 波特率 |
| `UART_BUF_SIZE` | `256` | 缓冲区大小 |
| `UART_QUEUE_SIZE` | `10` | 事件队列长度 |

#### 关键变量

| 变量 | 类型 | 作用 |
|---|---|---|
| `g_on_data_callback` | `uart_on_data_t` | 收包后回调上层 |
| `uart_queue` | `QueueHandle_t` | UART 事件队列 |

#### 关键函数

##### `static void uart_event_task(void *pvParameters)`

入口：

- `uart_driver_init()` 创建任务

处理流程：

- 等待 UART 事件
- 收到 `UART_DATA` 时读取数据
- 调用 `g_on_data_callback`
- 溢出时清空 FIFO 和队列

出口：

- 正常时把数据回调到 `on_uart_data()`

##### `void uart_driver_init(uart_on_data_t on_data_callback)`

作用：

- 安装 `UART1` 驱动
- 配置波特率和引脚
- 创建 UART 事件任务

##### `void uart_driver_send(uint8_t *data, uint16_t len)`

作用：

- 调用 `uart_write_bytes()` 发数据到 `UART1`

### 5.8 `main/data_router.c`

当前是简单路由层。

#### `void data_router_init(void)`

- 当前仅打印初始化日志

#### `void data_router_ble_to_uart(uint8_t *data, uint16_t len)`

- 当前直接把 BLE 数据透传给 `UART1`

#### `void data_router_uart_to_ble(uint8_t *data, uint16_t len)`

- 当前直接把 `UART1` 收到的数据通过 BLE TX 发送

## 6. 变量、入口、出口汇总

### 6.1 系统级入口

| 入口 | 所在文件 | 调用方 | 输出 |
|---|---|---|---|
| `app_main()` | `main.c` | ESP-IDF runtime | 初始化整个系统 |
| `ble_server_init()` | `ble_server.c` | `app_main()` | 建立 BLE |
| `uart_driver_init()` | `uart_driver.c` | `app_main()` | 建立 UART1 |

### 6.2 数据入口

| 入口 | 来源 | 当前出口 |
|---|---|---|
| `on_ble_data()` | RX characteristic 写入 | `app_protocol_parse()` -> `app_protocol_dispatch()` |
| `on_uart_data()` | UART1 收到数据 | `data_router_uart_to_ble()` |

### 6.3 数据出口

| 出口 | 作用 |
|---|---|
| `ble_server_send_data()` | 发往 APP |
| `uart_driver_send()` | 发往 UART1 |
| `ESP_LOGI()` | 发往 UART0 日志 |

## 7. 当前已知问题

### 7.1 已定位问题

1. 旧固件里 TX 特征发送路径有问题  
现象：

- `PING` 后出现：
  `Error in gatts_set_attribute_value, attribute value should not be NULL here`

处理：

- 已修复源码
- 已编译通过
- 尚未完成烧录验证

2. 新命令在板上显示 Unknown CMD  
现象：

- `0x11`
- `0x20`
- `0x21`
- `0x22`

被打印为 `Unknown CMD`

结论：

- 当前板上仍运行旧固件
- 不是 APP 发包格式本身错误

3. 烧录阻塞  
现象：

- `do_flash.ps1` 失败
- `COM14` 被占用

结论：

- 必须先释放 `COM14`，再烧录新固件

## 8. 当前未知项

以下内容当前仍未最终确定：

### 8.1 `UART1` 下发命令格式

目前只定义了 BLE 层命令格式，`UART1` 发给外部主机/下位机的最终业务命令格式还未定。

未知参数包括：

- 帧头是否需要
- 命令码字段长度
- 长度字段是否需要
- 校验方式是否沿用 XOR
- 挡位命令在 UART1 是否也采用 `0x20~0x24`
- 是否需要 ACK/重试机制

### 8.2 挡位命令实际业务含义

目前 `GEAR_1~5` 只表示协议入口，并不代表已经绑定：

- PWM 值
- GPIO 输出
- 串口业务帧
- 某个电机/风扇档位

这些仍未知。

### 8.3 `UART1` 上行数据的应用层格式

当前 `on_uart_data()` 收到数据后直接转发 BLE，但还没有确认：

- 上位机会发裸字节还是结构化帧
- 是否需要分包/粘包处理
- 是否需要先打印调试再回传

## 9. 下一阶段接续建议

### 第二阶段

目标：

- 从主机往 `UART1` 发数据
- 先确认 ESP32 能不能稳定接收到

建议动作：

1. 释放 `COM14`
2. 烧录新固件
3. 在 `on_uart_data()` 中增加更明确的 `UART0` 调试打印
4. 从主机向 `GPIO5/GPIO4` 对应链路发送测试数据
5. 观察 `UART0` 日志是否收到正确长度和内容

### 第三阶段

目标：

- `UART1` 收到数据后再回传给 APP

建议动作：

1. 确认 `data_router_uart_to_ble()` 的上行格式
2. 明确 TX 回给 APP 的格式是裸字节还是统一协议帧
3. 用 APP/测试脚本做端到端验证

## 10. 当前阶段结论

本阶段可以认为“协议入口和软件骨架已经完成”，但还不能认为“功能联调完成”。

更准确的状态是：

- 协议定义已完成
- 代码分层已完成
- BLE 命令入口已完成
- 编译已通过
- 板级实测还卡在烧录

当前阶段完成结论：

```text
阶段一已完成：
BLE 指令入口、命令协议、调试命令、5 挡命令、BLE TX 回包路径修复已完成。

阶段二待开始：
主机 -> UART1 -> ESP32 接收观察。

阶段三待开始：
UART1 -> ESP32 -> APP 回传联调。
```
