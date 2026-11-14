# frank-redalert — the FRANK M2 board layer (from frank-diablo): clocks,
# PSRAM, the C heap, HDMI (psx_video), the USB CDC console, reboot/crash
# handling. PICOLIB's display and audio interfaces are implemented by
# display_frank.cpp / audio_frank.cpp (added to picolib).
# SPDX-License-Identifier: GPL-3.0-or-later

set(CPU_SPEED "504" CACHE STRING "CPU clock in MHz")
set(CPU_VOLTAGE "VREG_VOLTAGE_1_65" CACHE STRING "core voltage")
set(PERI_SPEED "168" CACHE STRING "clk_peri in MHz")
set(PSRAM_SPEED "168" CACHE STRING "PSRAM clock in MHz")
set(FLASH_SPEED "126" CACHE STRING "flash clock in MHz")
set(PSRAM_RXDELAY "6" CACHE STRING "PSRAM read sampling delay (measured on the M2 at 504/168 MHz, frank-diablo)")
set(FLASH_RXDELAY "5" CACHE STRING "flash read sampling delay (measured on the M2 at 504/126 MHz)")
option(USB_HID "native USB as the keyboard/mouse host (no console)" OFF)
# sound over HDMI (data islands) or from the M2's I2S DAC (GPIO 9-11,
# PICOLIB/driver/audio_i2s.cpp)
set(AUDIO "HDMI" CACHE STRING "Audio output: HDMI or I2S")
set_property(CACHE AUDIO PROPERTY STRINGS HDMI I2S)
if(NOT AUDIO STREQUAL "I2S" AND NOT AUDIO STREQUAL "HDMI")
    message(FATAL_ERROR "AUDIO must be HDMI or I2S")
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

add_library(franklib STATIC
    drivers/psram_init.c
    drivers/dlmalloc.c
    drivers/hdmi/psx_video.c
    drivers/hdmi/hstx_packet.c
    drivers/hdmi/hstx_data_island_queue.c
    platform/platform.c
    platform/dx_malloc.c
    platform/dx_video.c
    platform/frank_flash.c
    platform/dx_prof.c
)
# upstream defines WIN32 everywhere (top-level CMakeLists): not for these
target_compile_options(franklib PRIVATE -UWIN32)
# IRQ code must stay in SRAM: no copy loops turned into newlib calls
set_source_files_properties(platform/dx_video.c PROPERTIES COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")
set_source_files_properties(drivers/dlmalloc.c PROPERTIES COMPILE_DEFINITIONS
    "ONLY_MSPACES=1;HAVE_MMAP=0;HAVE_MORECORE=0;NO_MALLOC_STATS=1;USE_LOCKS=0;ABORT_ON_ASSERT_FAILURE=0;MALLOC_FAILURE_ACTION=;LACKS_SYS_MMAN_H=1;LACKS_UNISTD_H=1;LACKS_SYS_PARAM_H=1"
)
target_include_directories(franklib PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/drivers
    ${CMAKE_CURRENT_LIST_DIR}/drivers/hdmi
    ${CMAKE_CURRENT_LIST_DIR}/platform
    ${CMAKE_CURRENT_LIST_DIR}/../PICOLIB/driver/fatfs
    ${CMAKE_CURRENT_LIST_DIR}/../PICOLIB/driver
)
if(USB_HID)
    set(DX_CONSOLE_USB 0)
else()
    set(DX_CONSOLE_USB 1)
endif()
target_compile_definitions(franklib PUBLIC
    FRANK_M2=1
    CPU_CLOCK_MHZ=${CPU_SPEED}
    CPU_VOLTAGE=${CPU_VOLTAGE}
    PERI_CLOCK_MHZ=${PERI_SPEED}
    PSRAM_MAX_FREQ_MHZ=${PSRAM_SPEED}
    FLASH_MAX_FREQ_MHZ=${FLASH_SPEED}
    PSRAM_RXDELAY=${PSRAM_RXDELAY}
    FLASH_RXDELAY=${FLASH_RXDELAY}
    PSXV_PIN_BASE=12
    HSTX_AUDIO_SRC_DIV=2
    DX_VERSION="${RA_VERSION}"
    DX_CONSOLE_USB=${DX_CONSOLE_USB}
    $<$<BOOL:${USB_HID}>:FRANK_USB_HID=1>
    $<$<STREQUAL:${AUDIO},I2S>:FRANK_AUDIO_I2S=1>
)
target_link_libraries(franklib PUBLIC
    pico_stdlib pico_multicore hardware_clocks hardware_vreg hardware_watchdog
    hardware_dma hardware_irq hardware_gpio hardware_pio hardware_flash)
if(NOT USB_HID)
    target_sources(franklib PRIVATE platform/usbhid_stub.c platform/cdc_xfer.c)
    target_link_libraries(franklib PUBLIC pico_stdio_usb)
    target_compile_definitions(franklib PUBLIC PICO_STDIO_USB_STDOUT_TIMEOUT_US=100000
        PICO_STDIO_USB_CONNECT_WAIT_TIMEOUT_MS=0)
endif()

# the firmware image: our linker script (SRAM drawing code, PSRAM globals)
function(frank_firmware_setup target)
    pico_set_linker_script(${target} ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/memmap_redalert.ld)
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/memmap_redalert.ld)
    target_compile_definitions(${target} PRIVATE PICO_MALLOC_PANIC=0)
    target_link_options(${target} PRIVATE
        -Wl,--no-enum-size-warning
        -Wl,--wrap=panic
        -Wl,--defsym=__dx_fcache_offset=0x200000
        -Wl,--print-memory-usage
    )
    if(USB_HID)
        pico_enable_stdio_usb(${target} 0)
    else()
        pico_enable_stdio_usb(${target} 1)
    endif()
    pico_enable_stdio_uart(${target} 0)
    pico_add_extra_outputs(${target})
endfunction()
