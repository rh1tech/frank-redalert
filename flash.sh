#!/bin/bash
#
# frank-redalert — Command & Conquer: Red Alert for RP2350 (from frank-diablo)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Flash a firmware with picotool, with nobody at the board (frank-ecat's
# flash.sh): a running frank-redalert (USB_HID=OFF build) is sent "~BOOT~" on
# its USB CDC console and reboots into BOOTSEL; then the image is loaded,
# verified and started.
#
# Usage: ./flash.sh [target] [build dir]   (default frank-redalert, build/m2/RA)
# Environment: CONSOLE=/dev/cu.usbmodemXXXX (default: the board's CDC ports)

set -u
cd "$(dirname "$0")"
TARGET=${1:-frank-redalert}
DIR=${2:-${BUILD_DIR:-build/m2/RA}}
UF2="$DIR/${TARGET}.uf2"
[ -f "$UF2" ] || { echo "no $UF2: run ./build.sh" >&2; exit 1; }

# "info" fails on a half-written image too, so the device answering is what counts
in_bootsel() { ! timeout 5 picotool info 2>&1 | grep -q "No accessible RP"; }

if ! in_bootsel; then
    ports=${CONSOLE:-$(python3 -c "import serial.tools.list_ports as l; print(' '.join(p.device for p in l.comports() if p.vid == 0x2E8A and p.pid != 0x000C))")}
    for port in $ports; do
        [ -e "$port" ] || continue
        timeout 3 python3 -c "import serial,time,sys; s=serial.Serial(sys.argv[1],115200,timeout=0.2); s.write(b'~BOOT~'); s.flush(); time.sleep(1.0)" "$port" 2>/dev/null
    done
    echo "waiting for BOOTSEL..."
    for _ in $(seq 1 60); do in_bootsel && break; sleep 2; done
fi
in_bootsel || { echo "the board is not in BOOTSEL" >&2; exit 1; }
timeout 240 picotool load -v -x "$UF2" 2>&1 | tr '\r' '\n' | grep -v "^Loading\|^Verifying\|^$" | tail -3
