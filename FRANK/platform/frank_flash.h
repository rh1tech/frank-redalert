/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* flash_range_erase / flash_range_program, the fast flash timing kept */
void frank_flash_erase(uint32_t offs, size_t size);
void frank_flash_program(uint32_t offs, const uint8_t *data, size_t size);
#ifdef __cplusplus
}
#endif
