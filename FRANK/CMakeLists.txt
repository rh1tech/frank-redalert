# frank-redalert — the board layer on frank-sdk (FRANK/board.cmake picked
# the board): the C heap, the screen (dx_video.c on frank-sdk's psx_video),
# sound, input, the flash writes, the console's commands. PICOLIB's display
# and audio interfaces are display_frank.cpp / audio_frank.cpp (added to
# picolib, PICOLIB/CMakeLists.txt).
# SPDX-License-Identifier: GPL-3.0-or-later

if(NOT FRANK_VIDEO_OUT STREQUAL "hdmi" OR NOT FRANK_HDMI_BACKEND MATCHES "^(hstx|pio)$")
    message(FATAL_ERROR "frank-redalert: HDMI over HSTX or PIO only (640x480 lines from psx_video or hdmi_pio)")
endif()

# the firmware version, "A.BB", from version.txt ("A B"; release.sh)
file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/../version.txt RA_VERSION_LINE LIMIT_COUNT 1)
string(REGEX MATCH "^([0-9]+) +([0-9]+)" _ "${RA_VERSION_LINE}")
math(EXPR RA_VERSION_MINOR "${CMAKE_MATCH_2}" OUTPUT_FORMAT DECIMAL)
if(RA_VERSION_MINOR LESS 10)
    set(RA_VERSION "${CMAKE_MATCH_1}.0${RA_VERSION_MINOR}")
else()
    set(RA_VERSION "${CMAKE_MATCH_1}.${RA_VERSION_MINOR}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../version.txt)

# the board's name on the welcome screen and in the settings
set(RA_BOARD_LABEL_M2 "FRANK M2")
set(RA_BOARD_LABEL_NA "FRANK Next")
set(RA_BOARD_LABEL_NB "FRANK Next B")
set(RA_BOARD_LABEL_FZ "FRANK Z0")
set(RA_BOARD_LABEL_FN "FRANK Nano")
set(RA_BOARD_LABEL_TW "Tailwind PC3")
set(RA_BOARD_LABEL_OL "Olimex RP2350pc")
set(RA_BOARD_LABEL_AF "Fruit Jam")
set(RA_BOARD_LABEL_Z0 "RP2350-PiZero")

# The flash after the firmware: the splash cache (the game's title art and
# fonts for the welcome screen, FRANK/ui/ra_splash_store.cpp) at 1.75 MB,
# 256 KB, then the MIX cache (PICOLIB/flash_cache.cpp) from 2 MB up. The
# firmware must end below the first (memmap_redalert.ld checks).
set(RA_SPLASH_OFFSET "0x1C0000")
set(RA_SPLASH_SIZE "0x40000")
set(RA_FCACHE_OFFSET "${RA_SPLASH_OFFSET}" CACHE INTERNAL "")

# files and the screen over the console (FRANK/tools/console.py get / put /
# shot): the SDK's own stdio_usb, i.e. the USB console with no USB host
# beside it
set(RA_CDC_XFER OFF)
if(FRANK_CONSOLE STREQUAL "usb" AND FRANK_USB_HOST STREQUAL "none")
    set(RA_CDC_XFER ON)
endif()

# frank_audio: the board's DAC or codec, the sound output the settings can
# switch to (FRANK/audio_frank.cpp); HDMI's sound is psx_video's
set(RA_FRANK_LIBS frank_platform frank_video frank_storage frank_input frank_audio)
# for ra_firmware_setup(), called from RA/
set(RA_FRANK_LIBS ${RA_FRANK_LIBS} CACHE INTERNAL "")

# frank-sdk's libraries are INTERFACE ones with sources, linked into the
# firmware only: here their headers and definitions (their sources would be
# built twice)
add_library(ra_platform STATIC
    platform/platform.c
    platform/dx_malloc.c
    platform/dx_video.c
    platform/frank_flash.c
    platform/dx_prof.c
    ui/ra_splash.cpp
    ui/ra_splash_store.cpp
)
# upstream defines WIN32 everywhere (top-level CMakeLists): not for these
target_compile_options(ra_platform PRIVATE -UWIN32)
# IRQ code must stay in SRAM: no copy loops turned into newlib calls
set_source_files_properties(platform/dx_video.c PROPERTIES COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")
target_include_directories(ra_platform PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/platform
    ${CMAKE_CURRENT_LIST_DIR}/ui
)
foreach(_l ${RA_FRANK_LIBS})
    target_include_directories(ra_platform PUBLIC $<TARGET_PROPERTY:${_l},INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(ra_platform PUBLIC $<TARGET_PROPERTY:${_l},INTERFACE_COMPILE_DEFINITIONS>)
endforeach()
target_compile_definitions(ra_platform PUBLIC
    FRANK_RA_BOARD=1              # the FRANK boards' code (#ifdef FRANK_RA_BOARD)
    RA_SPLASH_OFFSET=${RA_SPLASH_OFFSET}
    RA_SPLASH_SIZE=${RA_SPLASH_SIZE}
    RA_BOARD="${FRANK_BOARD}"
    RA_BOARD_LABEL="${RA_BOARD_LABEL_${FRANK_BOARD}}"
    DX_VERSION="${RA_VERSION}"
    FRANK_OWN_HEAP=1              # the heap is platform/dx_malloc.c (the MIX cache's frees)
    FRANK_CORE1_STACK=4096        # core 1 runs the scan-out's interrupt only
    FRANK_VIDEO_NO_HIRES=1        # the screen is psx_video's, not frank_video's frame
    PSXV_MAX_W=640                # 640x480 only: psx_video's blank line no wider
    FRANK_CONSOLE_LINE=160        # the console's longest line ("~C put PATH SIZE~")
    $<$<BOOL:${RA_CDC_XFER}>:RA_CDC_XFER=1>
)
target_link_libraries(ra_platform PUBLIC
    pico_stdlib pico_multicore hardware_clocks hardware_dma hardware_irq hardware_flash hardware_xip_cache)
if(RA_CDC_XFER)
    target_sources(ra_platform PRIVATE platform/cdc_xfer.c)
    target_include_directories(ra_platform PRIVATE $<TARGET_PROPERTY:pico_stdio_usb,INTERFACE_INCLUDE_DIRECTORIES>)
    # the USB console is the SDK's stdio_usb (frank-sdk: a console with no
    # USB host): a closed CDC port is skipped, an open one stalls printf
    # 100 ms at most; the host is waited for by frank_init() (3 s)
    target_compile_definitions(ra_platform PUBLIC PICO_STDIO_USB_STDOUT_TIMEOUT_US=100000
        PICO_STDIO_USB_CONNECT_WAIT_TIMEOUT_MS=0)
endif()

# ra_firmware_setup(target): frank-sdk's platform and drivers, the console,
# the image named <board>_frank-redalert.uf2 (frank_firmware), and our
# linker script (the drawing code in SRAM, the game's globals in PSRAM)
function(ra_firmware_setup target)
    target_link_libraries(${target} ${RA_FRANK_LIBS})
    frank_firmware(${target} NAME ${target})
    # frank-sdk's sources are built in the target: not with upstream's WIN32
    # (dlmalloc would take its Windows path)
    set(_srcs "")
    foreach(_l ${RA_FRANK_LIBS})
        get_target_property(_s ${_l} INTERFACE_SOURCES)
        if(_s)
            list(APPEND _srcs ${_s})
        endif()
    endforeach()
    list(APPEND _srcs ${FRANK_SDK_DIR}/drivers/input/usbhid/usb_console.c)
    set_source_files_properties(${_srcs} TARGET_DIRECTORY ${target} PROPERTIES COMPILE_OPTIONS -UWIN32)
    set(_ld ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/memmap_redalert.ld)
    pico_set_linker_script(${target} ${_ld})
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${_ld})
    target_compile_definitions(${target} PRIVATE PICO_MALLOC_PANIC=0)
    target_link_options(${target} PRIVATE
        -Wl,--no-enum-size-warning
        -Wl,--defsym=__dx_fcache_offset=${RA_FCACHE_OFFSET}
    )
endfunction()

message(STATUS "frank-redalert ${RA_VERSION} for ${FRANK_BOARD}: console ${FRANK_CONSOLE}, USB host ${FRANK_USB_HOST}, files over the console ${RA_CDC_XFER}")
