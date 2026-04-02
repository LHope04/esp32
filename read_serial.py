import serial
import time
import sys

port = sys.argv[1] if len(sys.argv) > 1 else 'COM14'
duration = float(sys.argv[2]) if len(sys.argv) > 2 else 10
send_cmd = sys.argv[3] if len(sys.argv) > 3 else None

try:
    s = serial.Serial(port, 115200, timeout=0.1)
    # 触发硬件复位（DTR/RTS 组合，esptool 风格）
    s.setDTR(False)
    s.setRTS(True)
    time.sleep(0.1)
    s.setRTS(False)
    time.sleep(0.5)

    # 如果有命令要发送，等 3 秒设备启动后发送
    if send_cmd:
        time.sleep(3)
        s.write((send_cmd + '\r\n').encode('utf-8'))
        print(f'[SENT] {send_cmd}', flush=True)

    deadline = time.time() + duration
    while time.time() < deadline:
        line = s.readline()
        if line:
            txt = line.decode('utf-8', errors='replace').rstrip()
            print(txt, flush=True)
    s.close()
except Exception as e:
    print(f'ERROR: {e}')
