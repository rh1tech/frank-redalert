/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Smooth motion (smooth.cpp): what moves is drawn between the game's
 * steps too. The board only.
 */
#ifndef FRANK_SMOOTH_H
#define FRANK_SMOOTH_H

#include <stdint.h>

extern bool Frank_Smooth;       /* the setting (F12) */
extern int Frank_Smooth_Moving; /* how many are on their way */

void Frank_Smooth_Frame(int ticks);
void Frank_Smooth_Before(void);
void Frank_Smooth_After(void);
bool Frank_Smooth_Wait(void);
void Frank_Smooth_Drawn(uint32_t us);

#endif
