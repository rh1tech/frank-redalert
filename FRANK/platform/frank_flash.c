/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Flash writes (PICOLIB's MIX cache, PICOLIB/flash_cache.cpp): the SDK's
 * flash_range_* leave the QMI at its slow boot timing; ours (126 MHz, set
 * at boot by platform.c) is put back afterwards, as in frank-diablo's
 * dx_fcache.c. Interrupts off meanwhile (with PIO-USB its SOFs go on from
 * SRAM, so the keyboard and mouse stay connected: frank-sdk); core 1 (the
 * HDMI line interrupt) runs from SRAM and reads only SRAM. Named ra_flash_*:
 * frank-sdk has a frank_flash_erase/program of its own, with another
 * argument, and the linker does not notice the difference.
 */

#include "frank_flash.h"

#include "frank/input.h"
#include "hardware/flash.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"
#include "hardware/xip_cache.h"

static void __no_inline_not_in_flash_func(flash_op)(uint32_t offs, const uint8_t *data, size_t size) {
    uint32_t timing = qmi_hw->m[0].timing, rcmd = qmi_hw->m[0].rcmd, rfmt = qmi_hw->m[0].rfmt;
    uint32_t s = frank_input_flash_begin();
    xip_cache_clean_all();
    if (data)
        flash_range_program(offs, data, size);
    else
        flash_range_erase(offs, size);
    qmi_hw->m[0].timing = timing;
    qmi_hw->m[0].rcmd = rcmd;
    qmi_hw->m[0].rfmt = rfmt;
    __dsb();
    __isb();
    frank_input_flash_end(s);
}

void ra_flash_erase(uint32_t offs, size_t size) { flash_op(offs, NULL, size); }
void ra_flash_program(uint32_t offs, const uint8_t *data, size_t size) { flash_op(offs, data, size); }
