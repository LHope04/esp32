"""不触发复位，纯监听串口，输出写到文件"""
import serial, time, sys

port = sys.argv[1] if len(sys.argv) > 1 else 'COM14'
duration = float(sys.argv[2]) if len(sys.argv) > 2 else 20
outfile = sys.argv[3] if len(sys.argv) > 3 else None

lines = []
try:
    s = serial.Serial(port, 115200, timeout=0.1)
    # 不设置 DTR/RTS，不复位
    deadline = time.time() + duration
    while time.time() < deadline:
        line = s.readline()
        if line:
            txt = line.decode('utf-8', errors='replace').rstrip()
            print(txt, flush=True)
            lines.append(txt)
    s.close()
except Exception as e:
    print(f'ERROR: {e}')

if outfile:
    with open(outfile, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
