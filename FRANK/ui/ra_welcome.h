/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The welcome screen (ra_welcome.cpp): from the board's start to the
 * game's first palette, in the 640x480 frame the game draws into later.
 */
#ifndef RA_WELCOME_H
#define RA_WELCOME_H

#include <stdint.h>

/* the log's colours */
enum { WELCOME_TEXT, WELCOME_DIM, WELCOME_GOLD, WELCOME_RED };

/* The screen and its palette (the scan-out runs). */
void welcome_init(void);
bool welcome_active(void);
/* A line of the boot log (also printed on the console). */
void welcome_log(int colour, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* An error in place of the log (what is wrong, what to do; the hints may
 * be NULL), kept until welcome_error_clear(). */
void welcome_error(const char *title, const char *hint1, const char *hint2);
void welcome_error_clear(void);
/* A progress bar under the log ("Copying MAIN.MIX to flash", 0..total);
 * done >= total takes it away. Redrawn at most 10 times a second. */
void welcome_progress(const char *label, uint32_t done, uint32_t total);
/* The alarm's glow (a palette pulse): from every wait of the boot. */
void welcome_tick(void);
/* The game's first palette: the frame cleared for it, the screen gone. */
void welcome_end(void);

/* The boot's waits for the card and the game's data on it (the error
 * screens meanwhile): returns once /CnCRA/REDALERT.MIX and MAIN.MIX are
 * there. */
void welcome_wait_for_data(void);

#endif
