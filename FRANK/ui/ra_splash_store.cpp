/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The splash cache in flash (ra_splash.h): RA_SPLASH_OFFSET, between the
 * firmware (memmap_redalert.ld checks it ends below) and the MIX cache
 * (PICOLIB/flash_cache.cpp, from 2 MB). Written when the game's title art
 * or fonts differ from what is there: the first boot, a new CD's data.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"

#include "frank_board.h"
#include "frank_flash.h"
#include "ra_splash.h"

const uint8_t *ra_splash_location(void) { return (const uint8_t *)(XIP_BASE + RA_SPLASH_OFFSET); }

void Frank_Splash_Store(const Frank_Splash_File *files, int n)
{
    if (n > SPLASH_MAX) return;
    const char *names[SPLASH_MAX];
    const void *data[SPLASH_MAX];
    uint32_t sizes[SPLASH_MAX];
    for (int i = 0; i < n; i++) {
        names[i] = files[i].name;
        data[i] = files[i].data;
        sizes[i] = (uint32_t)files[i].size;
    }
    uint8_t *blob = (uint8_t *)malloc(RA_SPLASH_SIZE);
    if (!blob) return;
    const uint32_t size = splash_build(blob, RA_SPLASH_SIZE, names, data, sizes, n);
    if (size && memcmp(ra_splash_location(), blob, size) != 0) {
        const uint32_t erase = (size + FLASH_SECTOR_SIZE - 1) & ~(uint32_t)(FLASH_SECTOR_SIZE - 1);
        memset(blob + size, 0xFF, erase - size);
        /* a sector at a time: interrupts are off only for one (USB, sound).
         * The data from SRAM, a page at a time: the blob is in PSRAM, which
         * shares the QSPI bus with the flash being written (reading it then
         * hangs the bus, as the first try on the M2 did) */
        static uint8_t page[FLASH_PAGE_SIZE];
        for (uint32_t at = 0; at < erase; at += FLASH_SECTOR_SIZE) {
            frank_flash_erase(RA_SPLASH_OFFSET + at, FLASH_SECTOR_SIZE);
            for (uint32_t p = at; p < at + FLASH_SECTOR_SIZE; p += FLASH_PAGE_SIZE) {
                memcpy(page, blob + p, FLASH_PAGE_SIZE);
                frank_flash_program(RA_SPLASH_OFFSET + p, page, FLASH_PAGE_SIZE);
            }
        }
        printf("splash: the title art and fonts kept in flash (%lu bytes)\n", (unsigned long)size);
    }
    free(blob);
}
