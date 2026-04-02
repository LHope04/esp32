$env:MSYSTEM = ""
$env:MSYS = ""
$env:IDF_PATH = "C:\Espressif\frameworks\esp-idf-v5.5.4"
$env:IDF_TOOLS_PATH = "C:\Espressif"
$env:PATH = "C:\Espressif\tools\cmake\3.30.2\bin;C:\Espressif\tools\ninja\1.12.1;C:\Espressif\tools\riscv32-esp-elf\esp-14.2.0_20241119\riscv32-esp-elf\bin;C:\Espressif\python_env\idf5.5_py3.11_env\Scripts;" + $env:PATH

$python = "C:\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe"
$idf = "C:\Espressif\frameworks\esp-idf-v5.5.4\tools\idf.py"

& $python $idf --project-dir "C:\Users\q7591\Documents\GitHub\esp32" -p COM14 flash 2>&1
