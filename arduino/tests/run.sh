#!/usr/bin/env bash
# 在電腦上測韌體（不需要 Arduino 板子）：需要 g++（Linux、WSL、或 Windows 的 MSYS2）。
# 用法：在 repo 根目錄執行  bash arduino/tests/run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
FW=../bomb_firmware
g++ -std=gnu++11 -Wall -Wextra -Werror -I mock -I "$FW" \
  test_firmware.cpp "$FW/protocol.cpp" "$FW/game_state.cpp" "$FW/input.cpp" "$FW/modules.cpp" \
  -o build/test_firmware
./build/test_firmware
