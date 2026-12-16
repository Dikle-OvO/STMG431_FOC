#!/bin/bash
# FOC_Test build script (STM32G431, CMake + Ninja + Arm GNU GCC)
# Usage: ./build.sh [Debug|Release]  (default: Debug)
set -e

CONFIG="${1:-Debug}"

cmake --preset "$CONFIG"
cmake --build --preset "$CONFIG"

arm-none-eabi-objcopy -O ihex "build/$CONFIG/FOC_Test.elf" "build/$CONFIG/C2208_G431.hex"

echo "Build OK: build/$CONFIG/FOC_Test.elf, build/$CONFIG/C2208_G431.hex"
