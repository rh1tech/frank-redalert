#!/bin/bash
#
# frank-redalert — Command & Conquer: Red Alert for RP2350 (FRANK boards)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: ./build.sh [BOARD] [hid] [-DOPTION=...] | host
#   BOARD    M2 NA NB FZ FN TW OL AF (default M2; frank-sdk's board files)
#   default: the board's console (the USB CDC console on the native USB,
#            the UART on TW), the keyboard and mouse on PS/2 or PIO-USB
#            where the board has them
#   hid:     USB is the keyboard/mouse host (release): the native port on
#            M2 (no console), NA, NB, TW, OL (the UART console); FZ, FN, AF
#            are the same either way (the console on the native port, the
#            host on PIO-USB)
#   host:    the SDL2 desktop build (rasdl) in build/host instead
# Clocks are the board file's (frank-sdk boards/<board>.yaml; M2: CPU 504
# MHz, PSRAM 168 MHz, flash 126 MHz); -DFRANK_CPU_MHZ=... etc. override.
# The sound's output (HDMI or the board's DAC) is chosen in the game (F12).
# Build dir: build/<board>[-hid]. Incremental; CLEAN=1 starts over.
# Output: <build dir>/RA/<board>_frank-redalert.uf2
# FRANK_SDK may point at another frank-sdk checkout (default: ./frank-sdk).

set -e
cd "$(dirname "$0")"

BOARD=M2
HID=OFF
SUFFIX=""
OPTS=()
for a in "$@"; do
    case "$a" in
        hid) HID=ON; SUFFIX="$SUFFIX-hid" ;;
        -D*) OPTS+=("$a") ;;
        -h|--help) sed -n 8,24p "$0"; exit 0 ;;
        host)
            [ -n "$CLEAN" ] && rm -rf build/host
            mkdir -p build
            cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo > build/host.cmake.log 2>&1 \
                || { cat build/host.cmake.log; exit 1; }
            exec ninja -C build/host rasdl ;;
        m2|M2|na|NA|nb|NB|fz|FZ|fn|FN|tw|TW|ol|OL|af|AF) BOARD=$(echo "$a" | tr a-z A-Z) ;;
        *) echo "unknown option $a (./build.sh -h)"; exit 1 ;;
    esac
done

[ -f frank-sdk/cmake/board.cmake ] || [ -n "$FRANK_SDK" ] || git submodule update --init frank-sdk
# The shell may export a stale PICO_SDK_PATH; use it only if it exists.
if [ -z "$PICO_SDK_PATH" ] || [ ! -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ]; then
    export PICO_SDK_PATH="$HOME/pico/pico-sdk"
fi

DIR=build/$(echo "$BOARD" | tr A-Z a-z)$SUFFIX
[ -n "$CLEAN" ] && rm -rf "$DIR"
mkdir -p build
echo "Building frank-redalert: $BOARD USB_HID=$HID -> $DIR"
cmake -S . -B "$DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPICO_SDK_PATH="$PICO_SDK_PATH" \
    -DFRANK_BOARD="$BOARD" -DUSB_HID=$HID \
    ${FRANK_SDK:+-DFRANK_SDK_PATH=$FRANK_SDK} ${OPTS[@]+"${OPTS[@]}"} > "$DIR.cmake.log" 2>&1 \
    || { tail -30 "$DIR.cmake.log"; exit 1; }
grep "frank-redalert [0-9]\|frank-sdk: board" "$DIR.cmake.log" | sed 's/^-- /  /'
rc=0
ninja -C "$DIR" ${TARGET:-frank-redalert} > "$DIR.build.log" 2>&1 || rc=$?
grep -E "error:|FLASH:|RAM:|PSRAM:|FAILED|undefined|overflow" "$DIR.build.log" | cut -c1-300 | head -40 || true
[ $rc -eq 0 ] && ls -1 "$DIR"/RA/*_frank-redalert.uf2
exit $rc
