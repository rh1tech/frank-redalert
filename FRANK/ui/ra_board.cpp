/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * FRANK/frank_board.h on the board.
 */

#include "frank_board.h"

#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"

extern "C" void __attribute__((noreturn)) platform_reboot(bool bootsel);

const char *Frank_Board_Label(void) { return RA_BOARD_LABEL; }
const char *Frank_Version(void) { return DX_VERSION; }

void Frank_Board_Clocks(unsigned *cpu, unsigned *psram, unsigned *flash)
{
    const unsigned sys = (unsigned)(clock_get_hz(clk_sys) / 1000000);
    const unsigned pd = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB;
    const unsigned fd = (qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB;
    *cpu = sys;
    *psram = pd ? sys / pd : 0;
    *flash = fd ? sys / fd : 0;
}

#include "ra_cfg.h"

const char *Frank_Sound_Output(void) { return Frank_Audio_Output() == RA_SOUND_I2S ? "I2S DAC" : "HDMI"; }

void Frank_Restart(void) { platform_reboot(false); }
