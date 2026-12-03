/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350 (from frank-diablo,
 * from frank-msx)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * 6x8 bitmap font, ASCII 32..126: the top 6 bits of each row (font6x8.c).
 */
#ifndef FONT6X8_H
#define FONT6X8_H

#include <stdint.h>

#define FONT6X8_GLYPHS 95

#ifdef __cplusplus
extern "C" {
#endif
extern const uint8_t font6x8[FONT6X8_GLYPHS][8];
#ifdef __cplusplus
}
#endif

#endif
