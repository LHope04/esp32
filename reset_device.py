"""通过 USB JTAG 串口触发 ESP32 硬件复位"""
import serial, time, sys
port = sys.argv[1] if len(sys.argv) > 1 else 'COM14'
with serial.Serial(port, 115200, timeout=1) as s:
    s.setDTR(False); s.setRTS(True); time.sleep(0.1)
    s.setRTS(False)
    print(f"Reset sent to {port}")
    time.sleep(1)
    for _ in range(20):
        line = s.readline()
        if line: print(line.decode('utf-8', errors='replace').rstrip())
