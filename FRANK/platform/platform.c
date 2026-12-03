/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350 (from frank-diablo)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * The board's side of the port, on frank-sdk: its constructor brings the
 * voltage, the flash timing, the clock and the PSRAM up (once, at the final
 * clock) and copies and zeroes the PSRAM sections before any C++
 * constructor; its boot guard, crash capture, watchdog, console protocol
 * ("~BOOT~", "~RST~", "~VERB~", "~PROF~", "~C line~"), reboot, microSD and
 * input are what these calls are now. The names are the port's own, so the
 * rest of it is unchanged.
 */

#include "platform.h"

#include <stdio.h>

#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "hardware/clocks.h"
#include "hardware/structs/watchdog.h"

void __attribute__((noreturn)) platform_reboot(bool bootsel) {
    printf("REBOOT%s from %p on core %u\n", bootsel ? " (BOOTSEL)" : "", __builtin_return_address(0), get_core_num());
    frank_reboot_clean(bootsel);
}

/* the game thread polls the console (platform_console_poll); "~C line~"
 * lines that are not frank-sdk's own commands go to its on_cmd */
volatile bool platform_uart_scripted;

uint32_t platform_init_clocks(void) {
    static bool done;
    if (done) return clock_get_hz(clk_sys);
    done = true;
    frank_init("frank-redalert", DX_VERSION);
    /* the last boot ran out of memory (platform/dx_malloc.c keeps it) */
    if ((watchdog_hw->scratch[1] & 0xFFFF0000u) == 0x00AA0000u) {
        printf("*** the last boot ran out of memory: %lu bytes asked, PSRAM heap %lu KB used (peak %lu KB)\n",
               (unsigned long)watchdog_hw->scratch[2], (unsigned long)(watchdog_hw->scratch[1] & 0xFFFF),
               (unsigned long)watchdog_hw->scratch[3]);
        watchdog_hw->scratch[1] = 0;
    }
    return clock_get_hz(clk_sys);
}

/* frank_init() reported the PSRAM (and the previous boot's crash) */
unsigned platform_init_psram(void) { return frank_psram_cs(); }
void platform_report_previous_crash(void) {}

void platform_boot_ok(void) { frank_boot_ok(); }
void platform_watchdog_feed(void) { frank_watchdog_feed(); }

int platform_mount_sd(void) { return frank_sd_mount(); }

void platform_cyccnt_enable(void) { frank_cyccnt_enable(); }

int platform_console_poll(void (*on_char)(int ch), void (*on_cmd)(const char *line)) {
    const int last = frank_console_poll(on_char, on_cmd);
    if (frank_scripted) platform_uart_scripted = true; /* a "~C" command came: letters stop being keys */
    return last;
}

/* frank-redalert: the console up before the game's static initialisers
 * (their failures are seen then); frank-sdk's constructor (101) brought
 * the clocks and the PSRAM up before this one */
static void __attribute__((constructor(102))) frank_console_early(void) {
    platform_init_clocks();
}
