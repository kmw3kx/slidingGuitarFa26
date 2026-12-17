@echo off
setlocal
rem Default action is build. Explicit arguments are forwarded to idf.py.
rem Example: build_combined.cmd -p COM3 flash monitor
set "IDF_PATH=C:\esp\v6.1.1\esp-idf"
set "IDF_TOOLS_PATH=C:\Espressif\tools"
set "IDF_PYTHON_ENV_PATH=C:\Espressif\tools\python\v6.1.1\venv"
set "ESP_IDF_VERSION=6.1"
set "IDF_VERSION=6.1.1"
set "PYTHONUTF8=1"
set "IDF_COMPONENT_LOCAL_STORAGE_URL=file://C:\Espressif\tools"
set "ESP_ROM_ELF_DIR=C:\Espressif\tools\esp-rom-elfs\20260528"
set "ESP_CLANG_LIBS_PATH=C:\Espressif\tools\esp-clang-libs\esp-21.1.3_20260408\esp-clang\lib"
set "IDF_CCACHE_ENABLE=1"
set "PATH=C:\Espressif\tools\ccache\4.12.1\ccache-4.12.1-windows-x86_64;C:\Espressif\tools\cmake\4.0.3\bin;C:\Espressif\tools\ninja\1.12.1;C:\Espressif\tools\xtensa-esp-elf\esp-15.2.0_20251204\xtensa-esp-elf\bin;C:\Espressif\tools\riscv32-esp-elf\esp-15.2.0_20251204\riscv32-esp-elf\bin;C:\Espressif\tools\esp32ulp-elf\2.38_20240113\esp32ulp-elf\bin;C:\Espressif\tools\python\v6.1.1\venv\Scripts;C:\Program Files\Git\cmd;%PATH%"
set "BUILD_ROOT=%~dp0"
set "PATH=C:\Espressif\tools\xtensa-esp-elf-gdb\17.1_20260402\xtensa-esp-elf-gdb\bin;%PATH%"
if not "%BUILD_ROOT: =%"=="%BUILD_ROOT%" (
  echo ESP-IDF needs a project path without spaces. Run this launcher from the prepared combined firmware folder.
  exit /b 2
)
if not exist "%IDF_PYTHON_ENV_PATH%\Scripts\python.exe" (
  echo The ESP-IDF 6.1.1 Python environment was not found at the configured path.
  exit /b 2
)
cd /d "%~dp0"
if "%~1"=="" (
  "%IDF_PYTHON_ENV_PATH%\Scripts\python.exe" "%IDF_PATH%\tools\idf.py" build
) else (
  "%IDF_PYTHON_ENV_PATH%\Scripts\python.exe" "%IDF_PATH%\tools\idf.py" %*
)
exit /b %ERRORLEVEL%
