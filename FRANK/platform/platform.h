/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350 (from frank-diablo) (from frank-castle)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Board bring-up, on frank-sdk (platform.c). */

#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* stdio, the console and the boot log (frank_init: the clocks and the PSRAM
 * are up since frank-sdk's constructor). Returns the clock in Hz. */
uint32_t platform_init_clocks(void);

/* The PSRAM's chip select (frank-sdk brought it up). */
unsigned platform_init_psram(void);

/* Mount the SD card. Returns the FatFs result (0 = FR_OK). */
int platform_mount_sd(void);

/* frank-sdk prints the previous boot's crash: nothing left to do. */
void platform_report_previous_crash(void);

/* DWT cycle counter, for profiling. */
void platform_cyccnt_enable(void);
static inline uint32_t platform_cyccnt(void) {
    return *(volatile uint32_t *)0xE0001004;
}

void __attribute__((noreturn)) platform_reboot(bool bootsel);
/* the boot got far enough (frank-sdk's boot guard) */
void platform_boot_ok(void);
void platform_watchdog_feed(void);

/* Every byte the console has, through frank-sdk's console protocol;
 * returns the last byte read or -1. Call often: a "~BOOT~" sent by a script
 * that then closes the port must not be lost. */
int platform_console_poll(void (*on_char)(int ch), void (*on_cmd)(const char *line));
/* a "~C LINE~" command came: letters stop being keys */
extern volatile bool platform_uart_scripted;

#ifdef __cplusplus
}
#endif

#endif /* PLATFORM_H */
