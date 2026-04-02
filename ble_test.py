"""
mechax BLE 测试脚本
用法:
    python ble_test.py          # 运行所有测试
    python ble_test.py ping     # 只发 PING
    python ble_test.py scan     # 只扫描，不连接

依赖: pip install bleak
"""

import asyncio
import sys
import struct
from bleak import BleakScanner, BleakClient

# ─── 设备信息 ─────────────────────────────────────────────────────────────
DEVICE_NAME = "mechax"

# 16-bit UUID → 128-bit 标准格式
SERVICE_UUID = "000000ff-0000-1000-8000-00805f9b34fb"
CHAR_RX_UUID = "0000ff01-0000-1000-8000-00805f9b34fb"  # 手机写入（ESP32 接收）
CHAR_TX_UUID = "0000ff02-0000-1000-8000-00805f9b34fb"  # ESP32 通知（手机接收）

# ─── 协议构建 ──────────────────────────────────────────────────────────────
# 帧格式: [0xAA][CMD][LEN][PAYLOAD...][XOR]
HDR = 0xAA

CMD_PING       = 0x01
CMD_UART_TX    = 0x02
CMD_SET_OUTPUT = 0x03
CMD_GET_STATUS = 0x10
CMD_LOG_TO_UART0 = 0x11
CMD_GEAR_1 = 0x20
CMD_GEAR_2 = 0x21
CMD_GEAR_3 = 0x22
CMD_GEAR_4 = 0x23
CMD_GEAR_5 = 0x24

def build_packet(cmd: int, payload: bytes = b"") -> bytes:
    length = len(payload)
    xor = cmd ^ length
    for b in payload:
        xor ^= b
    return bytes([HDR, cmd, length]) + payload + bytes([xor])

def parse_response(data: bytes) -> str:
    if not data:
        return "(empty)"
    return " ".join(f"{b:02X}" for b in data)

# ─── 通知回调 ─────────────────────────────────────────────────────────────
def on_notify(sender, data: bytearray):
    print(f"  [NOTIFY] {parse_response(data)}")

# ─── 扫描 ─────────────────────────────────────────────────────────────────
async def scan():
    print("扫描 BLE 设备（5秒）...")
    devices = await BleakScanner.discover(timeout=5.0)
    found = [d for d in devices if d.name and DEVICE_NAME.lower() in d.name.lower()]
    print(f"找到 {len(devices)} 个设备，其中 mechax: {len(found)} 个")
    for d in found:
        print(f"  [OK] {d.name}  {d.address}")
    for d in devices:
        if d not in found and d.name:
            print(f"  - {d.name}  {d.address}")
    return found[0] if found else None

# ─── 发送一个包并等待通知 ────────────────────────────────────────────────
async def send(client: BleakClient, cmd: int, payload: bytes = b"", label: str = ""):
    pkt = build_packet(cmd, payload)
    desc = label or f"CMD=0x{cmd:02X}"
    print(f"  → {desc}  raw={parse_response(pkt)}")
    await client.write_gatt_char(CHAR_RX_UUID, pkt, response=False)
    await asyncio.sleep(0.3)   # 等通知

# ─── 测试序列 ─────────────────────────────────────────────────────────────
async def run_tests(client: BleakClient):
    # 打印发现的服务和特性（帮助调试 handle）
    print("\n[0] GATT 服务列表:")
    for svc in client.services:
        print(f"  Service {svc.uuid}")
        for ch in svc.characteristics:
            print(f"    Char {ch.uuid}  handle=0x{ch.handle:04X}  props={ch.properties}")
            for desc in ch.descriptors:
                print(f"      Desc {desc.uuid}  handle=0x{desc.handle:04X}")

    print("\n[1] PING (写入 RX 特性)")
    await send(client, CMD_PING, label="PING")

    print("\n[2] GET_STATUS")
    await send(client, CMD_GET_STATUS, label="GET_STATUS")

    print("\n[3] SET_OUTPUT ch=0 val=255")
    await send(client, CMD_SET_OUTPUT, bytes([0x00, 0xFF]), label="SET_OUTPUT ch0=255")

    print("\n[4] UART_TX 'Hello'")
    await send(client, CMD_UART_TX, b"Hello", label="UART_TX 'Hello'")

    print("\n[5] LOG_TO_UART0 'Hello from app'")
    await send(client, CMD_LOG_TO_UART0, b"Hello from app", label="LOG_TO_UART0 'Hello from app'")

    print("\n[6] GEAR_3")
    await send(client, CMD_GEAR_3, label="GEAR_3")

    print("\n[7] 尝试订阅 TX 通知")
    try:
        await client.start_notify(CHAR_TX_UUID, on_notify)
        await asyncio.sleep(1)
        await client.stop_notify(CHAR_TX_UUID)
        print("  通知订阅成功")
    except Exception as e:
        print(f"  通知订阅失败（可忽略）: {e}")

# ─── 主流程 ───────────────────────────────────────────────────────────────
async def main():
    cmd_arg = sys.argv[1].lower() if len(sys.argv) > 1 else "all"

    # 扫描
    device = await scan()
    if not device:
        print(f"\n[FAIL] 未找到 '{DEVICE_NAME}'，请确认设备已开机且蓝牙广播正常")
        return
    if cmd_arg == "scan":
        return

    # 连接（传 device 对象避免 Windows GATT 缓存问题，最多重试 3 次）
    client = None
    for attempt in range(3):
        print(f"\n连接 {device.name} ({device.address})... 第{attempt+1}次")
        try:
            client = BleakClient(device, timeout=30.0)
            await client.connect()
            break
        except Exception as e:
            print(f"  连接失败: {e}")
            if attempt < 2:
                await asyncio.sleep(3)
            else:
                print("[FAIL] 3次均失败，退出")
                return

    print(f"[OK] 已连接  MTU={client.mtu_size}")
    try:
        if cmd_arg == "ping":
            await client.start_notify(CHAR_TX_UUID, on_notify)
            await send(client, CMD_PING, label="PING")
            await asyncio.sleep(0.5)
            await client.stop_notify(CHAR_TX_UUID)
        else:
            await run_tests(client)
        print("\n[OK] 测试完成")
    finally:
        await client.disconnect()

if __name__ == "__main__":
    asyncio.run(main())
