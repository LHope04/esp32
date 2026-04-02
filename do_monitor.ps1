$env:MSYSTEM = ""
$env:MSYS = ""
$env:IDF_PATH = "C:\Espressif\frameworks\esp-idf-v5.5.4"
$env:IDF_TOOLS_PATH = "C:\Espressif"
$env:PATH = "C:\Espressif\tools\cmake\3.30.2\bin;C:\Espressif\tools\ninja\1.12.1;C:\Espressif\tools\riscv32-esp-elf\esp-14.2.0_20241119\riscv32-esp-elf\bin;C:\Espressif\python_env\idf5.5_py3.11_env\Scripts;" + $env:PATH

# 用 pyserial 直接读串口 5 秒，输出到文件
$python = "C:\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe"
$script = @"
import serial, time, sys
port = 'COM14'
baud = 115200
out = []
try:
    s = serial.Serial(port, baud, timeout=0.1)
    deadline = time.time() + 8
    while time.time() < deadline:
        line = s.readline()
        if line:
            txt = line.decode('utf-8', errors='replace').rstrip()
            print(txt, flush=True)
    s.close()
except Exception as e:
    print(f'ERROR: {e}')
"@

& $python -c $script 2>&1
