@echo off
chcp 65001 >nul
rem 终末地集成工业辅助系统 BETA 3.0.0 —— 一键构建脚本（Windows + MinGW-w64）
rem 作者：大卫在塔卫二养鳄鱼 · 该软件为开源项目
rem 用法：在项目根目录打开 cmd / PowerShell，执行 build.cmd
rem 依赖：MinGW-w64（w64devkit / MSYS2 mingw64 / llvm-mingw 任一），需要 gcc、g++、windres。
rem 可选环境变量：CXX（默认 g++）、CC（默认 gcc）、WINDRES（默认 windres）。
setlocal enabledelayedexpansion
cd /d "%~dp0"

if "%CC%"=="" set CC=gcc
if "%CXX%"=="" set CXX=g++
if "%WINDRES%"=="" set WINDRES=windres

where %CXX% >nul 2>nul
if errorlevel 1 (
  echo [错误] 找不到 %CXX%，请把 MinGW-w64 的 bin 目录加入 PATH，或设置 CXX 环境变量。
  exit /b 1
)

if not exist build mkdir build

echo [1/5] 编译 C 核心 core_c.c
%CC% -std=c11 -O2 -Wall -Wextra -finput-charset=UTF-8 -c src\core_c.c -o build\core_c.o
if errorlevel 1 exit /b 1

echo [2/5] 编译 C++ 中间层与界面
%CXX% -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src\app.cpp -o build\app.o
if errorlevel 1 exit /b 1
%CXX% -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src\ocr_winrt.cpp -o build\ocr_winrt.o
if errorlevel 1 exit /b 1
%CXX% -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src\ui.cpp -o build\ui.o
if errorlevel 1 exit /b 1
%CXX% -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src\items_data.cpp -o build\items_data.o
if errorlevel 1 exit /b 1
%CXX% -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src\main.cpp -o build\main.o
if errorlevel 1 exit /b 1

echo [3/5] 编译资源（图标 / manifest / 版本信息）
pushd src
%WINDRES% --codepage=65001 resource.rc -O coff -o ..\build\resource.o
set WR_ERR=%errorlevel%
popd
if not "%WR_ERR%"=="0" exit /b 1

echo [4/5] 链接单文件 exe
%CXX% -municode -mwindows -static -s -o AutoPickup-BETA3.0.0.exe build\main.o build\app.o build\ocr_winrt.o build\core_c.o build\ui.o build\items_data.o build\resource.o -lcomctl32 -lwinmm -lgdiplus -lshell32 -ladvapi32 -lole32 -luuid -lruntimeobject -luser32 -lgdi32 -ldwmapi -ldwmapi
if errorlevel 1 exit /b 1

echo.
echo 构建完成：AutoPickup-BETA3.0.0.exe
echo 自检命令：AutoPickup-BETA3.0.0.exe --selftest
endlocal