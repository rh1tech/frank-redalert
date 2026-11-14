#!/bin/bash
#
# frank-redalert — Command & Conquer: Red Alert for RP2350 (FRANK M2)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Release firmware for the M2 board:
#   ./release.sh [VERSION]      VERSION "A.BB" (default: version.txt, as it is)
# Output: release/m2_frank-redalert_hdmi_A_BB.uf2 (sound over HDMI)
#         release/m2_frank-redalert_i2s_A_BB.uf2  (sound from the I2S DAC)
# Both are USB_HID builds: the native USB is the keyboard/mouse host (no
# console), 640x400. Clocks 504 / 168 / 126 MHz. No game data is included:
# the player copies REDALERT.MIX and MAIN.MIX to /CnCRA/ on the SD card.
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
mkdir -p release
for audio in hdmi i2s; do
    if [ $audio = i2s ]; then opts="hid i2s"; dir=build/m2-hid-i2s; else opts="hid"; dir=build/m2-hid; fi
    CLEAN=1 ./build.sh $opts
    cp "$dir/RA/frank-redalert.uf2" "release/m2_frank-redalert_${audio}_${VER}.uf2"
    echo "release/m2_frank-redalert_${audio}_${VER}.uf2"
done
