/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The board's own settings (the F12 dialog, FRANK/ra_dialogs.cpp), in
 * /CnCRA/frank-redalert.ini on the SD card: what the game's options do not
 * have. The game's own stay in REDALERT.INI.
 */
#ifndef RA_CFG_H
#define RA_CFG_H

#define RA_CFG_PATH "/CnCRA/frank-redalert.ini"

/* the sound's output (FRANK/audio_frank.cpp) */
enum { RA_SOUND_HDMI = 0, RA_SOUND_I2S = 1 };

typedef struct {
    int sound_out;    /* RA_SOUND_*: HDMI, or the board's DAC or codec */
    int volume;       /* 0..16, 16: as the game mixes it */
    int mouse_speed;  /* tenths: 10 is the mouse's own counts */
    int mouse_invert; /* up and down swapped: on, so the pointer follows the hand */
    int mouse_swap;   /* the left and right buttons swapped */
    int shake;        /* the game's screen shake on big explosions */
    int smooth;       /* what moves drawn between the game's steps too (FRANK/smooth.cpp) */
    int show_fps;     /* the frames shown a second, above the game */
} ra_cfg_t;

extern ra_cfg_t ra_cfg;

/* read it (the defaults where it has no value, or there is no file) */
void ra_cfg_load(void);
/* false: the card could not be written */
bool ra_cfg_save(void);

/* FRANK/audio_frank.cpp: the output from now on, the one in use, whether
 * the board has a DAC or codec at all */
void Frank_Audio_Set_Output(int o);
int Frank_Audio_Output(void);
/* From the input poll: after DEL at power-on (DVI), the sound off HDMI */
void Frank_Audio_Dvi_Check(void);
bool Frank_Audio_Has_I2S(void);
/* the values into the game (the screen shake) */
void ra_cfg_apply(void);

#endif
