# frank-redalert — the board, before the Pico SDK (included by the top-level
# CMakeLists.txt when FRANK_BOARD is set). The board code is frank-sdk's
# (the frank-sdk submodule): clocks, PSRAM, the console, recovery, HDMI
# (psx_video), sound, the microSD and USB/PS2 input.
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.19)

# The boards (frank-sdk board files): HDMI over HSTX (the 640x480 frame
# scanned out by psx_video), 16 MB of flash (the MIX cache takes 13.7 MB
# of it), 8 MB of PSRAM.
#   M2  FRANK M2: TDA1387 I2S DAC, USB host on the native port, PS/2
#   NA  FRANK Next rev A, NB rev B (the master): TLV320 codec, USB hub on
#       the native port, the microSD on SDIO
#   FZ  FRANK Z0: TLV320 codec, USB host on PIO-USB
#   FN  FRANK Nano: no DAC (sound on HDMI), USB host on PIO-USB
#   TW  UKTailwind Pico Computer 3: PCM5102A I2S DAC, USB hub, PS/2
#   OL  Olimex RP2350pc: ES8311 codec, USB hub on the native port
#   AF  Adafruit Fruit Jam: TLV320 codec, USB host on PIO-USB
#   Z0  Waveshare RP2350-PiZero: HDMI from the PIO (the HSTX does not reach
#       its pins), an I2S module, USB hosts on both ports
set(RA_BOARDS M2 NA NB FZ FN TW OL AF Z0)
set(FRANK_BOARD "M2" CACHE STRING "Board: ${RA_BOARDS}")
string(TOUPPER "${FRANK_BOARD}" FRANK_BOARD)
if(NOT FRANK_BOARD IN_LIST RA_BOARDS)
    message(FATAL_ERROR "frank-redalert: FRANK_BOARD must be one of ${RA_BOARDS}")
endif()

# USB_HID=OFF (default, development): the board's own console (the USB CDC
# console on the native port, the UART on TW), the keyboard and mouse on
# PS/2 or PIO-USB where the board has them. USB_HID=ON (release): where the
# native port is the only USB host (M2, NA, NB, TW, OL) it is the
# keyboard/mouse host, with no console on the M2 (its UART0 pins are the
# PS/2 mouse) and the UART on NA, NB, TW, OL. FZ, FN, AF are the same
# either way: the console on the native port, the host on PIO-USB.
option(USB_HID "USB is the keyboard/mouse host (release builds)" OFF)
if(USB_HID AND FRANK_BOARD MATCHES "^(M2|NA|NB|TW|OL)$")
    if(NOT DEFINED FRANK_CONSOLE)
        if(FRANK_BOARD STREQUAL "M2")
            set(FRANK_CONSOLE none CACHE STRING "Console: usb, uart or none")
        else()
            set(FRANK_CONSOLE uart CACHE STRING "Console: usb, uart or none")
        endif()
    endif()
    if(NOT DEFINED FRANK_USB_HOST)
        set(FRANK_USB_HOST native CACHE STRING "USB host: native, pio or none")
    endif()
endif()

# Z0: both USB ports are hosts in a release; else the native one is the console
if(FRANK_BOARD STREQUAL "Z0")
    if(NOT DEFINED FRANK_CONSOLE)
        if(USB_HID)
            set(FRANK_CONSOLE none CACHE STRING "Console: usb, uart or none")
        else()
            set(FRANK_CONSOLE usb CACHE STRING "Console: usb, uart or none")
        endif()
    endif()
    if(NOT DEFINED FRANK_USB_HOST)
        if(USB_HID)
            set(FRANK_USB_HOST both CACHE STRING "USB host: native, pio, both or none")
        else()
            set(FRANK_USB_HOST pio CACHE STRING "USB host: native, pio, both or none")
        endif()
    endif()
endif()

# frank-sdk: the submodule, or a checkout next to it while both change
set(FRANK_SDK_PATH "${CMAKE_CURRENT_LIST_DIR}/../frank-sdk" CACHE PATH "frank-sdk checkout")
get_filename_component(FRANK_SDK_PATH "${FRANK_SDK_PATH}" ABSOLUTE)
if(NOT EXISTS ${FRANK_SDK_PATH}/cmake/board.cmake)
    message(FATAL_ERROR "frank-redalert: no frank-sdk at ${FRANK_SDK_PATH} (git submodule update --init)")
endif()
include(${FRANK_SDK_PATH}/cmake/board.cmake)
include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)
