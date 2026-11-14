#!/bin/bash
#
# frank-redalert — Command & Conquer: Red Alert for RP2350 (FRANK M2)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: ./build.sh [hid] [i2s] | host
#   default: USB CDC console on the native USB (dev/debug), HDMI audio
#   hid:     native USB is the keyboard/mouse host (no console)
#   i2s:     sound from the I2S DAC instead of HDMI
#   host:    the SDL2 desktop build (rasdl) in build/host instead
# Clocks: CPU 504 MHz, PSRAM 168 MHz, flash 126 MHz (CPU=, PSRAM=, FLASH= override).
# Build dir: build/m2[-hid][-i2s]. Incremental; CLEAN=1 starts over.

set -e
cd "$(dirname "$0")"

HID=OFF
AUDIO=HDMI
SUFFIX=""
for a in "$@"; do
    case "$a" in
        hid) HID=ON; SUFFIX="$SUFFIX-hid" ;;
        i2s) AUDIO=I2S; SUFFIX="$SUFFIX-i2s" ;;
        host)
            [ -n "$CLEAN" ] && rm -rf build/host
            cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo > build/host.cmake.log 2>&1 \
                || { cat build/host.cmake.log; exit 1; }
            exec ninja -C build/host rasdl ;;
        *) echo "unknown option $a"; exit 1 ;;
    esac
done
CPU=${CPU:-504}
PSRAM=${PSRAM:-168}
FLASH=${FLASH:-126}

if [ -z "$PICO_SDK_PATH" ] || [ ! -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ]; then
    export PICO_SDK_PATH="$HOME/pico/pico-sdk"
fi

DIR=build/m2$SUFFIX
[ -n "$CLEAN" ] && rm -rf "$DIR"
mkdir -p build
echo "Building frank-redalert: M2 USB_HID=$HID audio=$AUDIO CPU=${CPU}MHz PSRAM=${PSRAM}MHz flash=${FLASH}MHz -> $DIR"
cmake -S . -B "$DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPICO_SDK_PATH="$PICO_SDK_PATH" \
    -DPICO_BOARD=frank_m2_rp2350b -DPICO_BOARD_HEADER_DIRS="$PWD/FRANK/boards" -DEXTRA_BOARD=frank_m2 \
    -DUSB_HID=$HID -DAUDIO=$AUDIO \
    -DCPU_SPEED=$CPU -DPSRAM_SPEED=$PSRAM -DFLASH_SPEED=$FLASH > "$DIR.cmake.log" 2>&1 \
    || { cat "$DIR.cmake.log"; exit 1; }
rc=0
ninja -C "$DIR" ${TARGET:-frank-redalert} > "$DIR.build.log" 2>&1 || rc=$?
grep -E "error:|FLASH:|RAM:|PSRAM:|FAILED|undefined" "$DIR.build.log" | cut -c1-300 | head -40 || true
[ $rc -eq 0 ] && echo "$DIR/RA/frank-redalert.uf2"
exit $rc
