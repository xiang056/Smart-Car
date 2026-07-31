@echo off
REM 編譯並執行 car_state 狀態機的 Unity 單元測試。
REM 需要一個能跑的 host 端 C compiler（gcc/clang/mingw 皆可），跟 STM32 的
REM arm-none-eabi 工具鏈無關，這裡測的是純邏輯、不含任何 HAL 呼叫。
REM
REM 用法：把下面 CC 換成你機器上真正可用的 compiler 路徑，然後直接執行本檔。

setlocal
set CC=gcc
set ROOT=%~dp0..
set OUT=%~dp0build_test_car_state.exe

"%CC%" -Wall -Wextra -std=c99 ^
  -I "%ROOT%\Core\Inc" -I "%~dp0vendor\unity" ^
  "%ROOT%\Core\Src\car_state.c" "%~dp0test_car_state.c" "%~dp0vendor\unity\unity.c" ^
  -o "%OUT%"

if errorlevel 1 (
    echo Build failed.
    exit /b 1
)

"%OUT%"
