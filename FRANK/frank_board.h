/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the game's own screens (FRANK/ra_dialogs.cpp: the title page at
 * boot, the F12 settings dialog) show of the board, and what they do to
 * it: FRANK/ui/ra_board.cpp on the board, FRANK/host/host_board.cpp in
 * the desktop build.
 */
#ifndef FRANK_BOARD_H
#define FRANK_BOARD_H

#ifdef __cplusplus
extern "C" {
#endif

const char *Frank_Board_Label(void);  /* "FRANK M2" */
const char *Frank_Version(void);      /* "1.00" */
/* MHz; 0 where there is none (the desktop) */
void Frank_Board_Clocks(unsigned *cpu, unsigned *psram, unsigned *flash);
const char *Frank_Sound_Output(void); /* "HDMI", "I2S DAC" */
void Frank_Restart(void);
/* The splash cache (FRANK/ui/ra_splash.cpp): the game's title art and
 * fonts, kept in flash for the welcome and error screens of later boots
 * (no card needed for them). Stored if they differ from what is there. */
typedef struct {
    const char *name; /* "TITLE.PCX", "12METFNT.FNT", ... */
    const void *data;
    unsigned long size;
} Frank_Splash_File;
void Frank_Splash_Store(const Frank_Splash_File *files, int n);
/* the game's assets are up (after Init_CDROM_Access): the welcome screen
 * from the splash cache, until the intro starts */
void Frank_Welcome_Title(void);
/* the intro starts: the game's screens from here */
void Frank_Welcome_End(void);


#ifdef __cplusplus
}
#endif

#endif
