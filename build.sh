#!/usr/bin/env bash
# 终末地集成工业辅助系统 BETA 3.0.0 —— Linux 下交叉构建脚本（llvm-mingw）
# 作者：大卫在塔卫二养鳄鱼 · 该软件为开源项目
set -euo pipefail
cd "$(dirname "$0")"
CROSS_PREFIX="${CROSS_PREFIX:-x86_64-w64-mingw32-}"
CC="${CC:-${CROSS_PREFIX}gcc}"
CXX="${CXX:-${CROSS_PREFIX}g++}"
WINDRES="${WINDRES:-${CROSS_PREFIX}windres}"

mkdir -p build
"$CC" -std=c11 -O2 -Wall -Wextra -finput-charset=UTF-8 -c src/core_c.c -o build/core_c.o
"$CXX" -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src/app.cpp -o build/app.o
"$CXX" -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src/ocr_winrt.cpp -o build/ocr_winrt.o
"$CXX" -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src/ui.cpp -o build/ui.o
"$CXX" -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src/items_data.cpp -o build/items_data.o
"$CXX" -std=c++17 -O2 -Wall -Wextra -municode -DUNICODE -D_UNICODE -finput-charset=UTF-8 -c src/main.cpp -o build/main.o
(cd src && "$WINDRES" --codepage=65001 resource.rc -O coff -o ../build/resource.o)
"$CXX" -municode -mwindows -static -s -o AutoPickup-BETA3.0.0.exe \
  build/main.o build/app.o build/ocr_winrt.o build/core_c.o build/ui.o build/items_data.o build/resource.o \
  -lcomctl32 -lwinmm -lgdiplus -lshell32 -ladvapi32 -lole32 -luuid -lruntimeobject -luser32 -lgdi32 -ldwmapi -ldwmapi
echo "构建完成：AutoPickup-BETA3.0.0.exe"