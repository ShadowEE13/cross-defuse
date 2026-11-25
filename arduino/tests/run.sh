#!/usr/bin/env bash
# 在電腦上測韌體（不需要 Arduino 板子）：需要 g++（Linux、WSL、或 Windows 的 MSYS2）。
# 用法：在 repo 根目錄執行  bash arduino/tests/run.sh
# 同一份測試編兩次：Mega 腳位（最終版）和 Uno 腳位，兩個都要全過。
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
FW=../bomb_firmware
for board in mega uno; do
  defs=""
  if [ "$board" = mega ]; then defs="-DARDUINO_AVR_MEGA2560"; fi
  g++ -std=gnu++11 -Wall -Wextra -Werror $defs -I mock -I "$FW" \
    test_firmware.cpp "$FW"/*.cpp \
    -o "build/test_firmware_$board"
  echo "== $board"
  "./build/test_firmware_$board"
done
