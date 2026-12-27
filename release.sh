#!/bin/bash
#
# frank-redalert — Command & Conquer: Red Alert for RP2350 (FRANK boards)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Release firmware for every board:
#   ./release.sh [VERSION]      VERSION "A.BB" (default: version.txt, as it is)
# Output: release/<board>_frank-redalert_<MHz>_A_BB.uf2 for each board (m2
# na nb fz fn ol af), at 504 MHz only, which the
# game needs (BOARDS="M2 NA": only those). All are USB_HID builds (./build.sh BOARD hid): the
# keyboard and mouse on USB (the native port, or PIO-USB on FZ, FN, AF) and
# PS/2 where the board has it. 640x400 on 640x480 HDMI; the sound on HDMI
# or the board's DAC, as chosen in the game (F12). No game data is included: the player copies REDALERT.MIX and
# MAIN.MIX to /CnCRA/ on the SD card.
#
set -e
cd "$(dirname "$0")"
if [ -n "$1" ]; then
    MAJOR=${1%%.*}
    MINOR=$((10#${1#*.}))
    echo "$MAJOR $MINOR" > version.txt
fi
read -r MAJOR MINOR < version.txt
VER=$(printf "%d_%02d" "$MAJOR" "$MINOR")
mkdir -p release build
# three boards at a time
build_one() {
    b=$(echo $1 | tr A-Z a-z)
    CLEAN=1 ./build.sh $1 hid > "build/release-$b.log" 2>&1 || { echo "$1 FAILED (build/release-$b.log)"; exit 1; }
    cp "build/$b-hid/RA/${b}_frank-redalert.uf2" "release/${b}_frank-redalert_504_${VER}.uf2"
    echo "release/${b}_frank-redalert_504_${VER}.uf2"
}
export -f build_one
export VER
echo ${BOARDS:-M2 NA NB FZ FN OL AF Z0} | tr ' ' '\n' | xargs -P 3 -I{} bash -c 'build_one {}'
