/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * /CnCRA/frank-redalert.ini (ra_cfg.h): one "key=value" a line. The
 * desktop build (the harness, FRANK/host/) keeps it in its own directory.
 */

#include "ra_cfg.h"

#include <stdio.h>
#include <string.h>

#ifdef FRANK_RA_BOARD
#include "ff.h"
#endif

ra_cfg_t ra_cfg = {
    1,  /* sound_out: the board's DAC (HDMI on a board with none): plain DVI */
    16, /* volume */
    10, /* mouse_speed */
    1,  /* mouse_invert */
    0,  /* mouse_swap */
    0,  /* shake */
    1,  /* smooth */
    0,  /* show_fps */
};

static const struct {
    const char *key;
    int *var;
    int lo, hi;
} fields[] = {
    {"sound_output", &ra_cfg.sound_out, 0, 1}, /* 0 HDMI, 1 the board's DAC */
    {"volume", &ra_cfg.volume, 0, 16},
    {"mouse_speed", &ra_cfg.mouse_speed, 2, 40},
    {"mouse_invert", &ra_cfg.mouse_invert, 0, 1},
    {"mouse_swap", &ra_cfg.mouse_swap, 0, 1},
    {"screen_shake", &ra_cfg.shake, 0, 1},
    {"smooth_motion", &ra_cfg.smooth, 0, 1},
    {"show_fps", &ra_cfg.show_fps, 0, 1},
};
#define NFIELDS (int)(sizeof(fields) / sizeof(fields[0]))

#ifdef FRANK_RA_BOARD
extern bool Frank_Screen_Shake; /* FRANK/ra_cmds.cpp */
extern bool Frank_Smooth;       /* FRANK/smooth.cpp */
extern bool Frank_Show_Fps;     /* FRANK/display_frank.cpp */

void ra_cfg_apply(void)
{
    Frank_Screen_Shake = ra_cfg.shake != 0;
    Frank_Smooth = ra_cfg.smooth != 0;
    Frank_Show_Fps = ra_cfg.show_fps != 0;
}

/* the whole file, or false */
static bool read_all(char *text, int n)
{
    FIL f;
    if (f_open(&f, RA_CFG_PATH, FA_READ) != FR_OK) return false;
    UINT got = 0;
    f_read(&f, text, (UINT)n - 1, &got);
    f_close(&f);
    text[got] = 0;
    return true;
}

static bool write_all(const char *text, int n)
{
    FIL f;
    if (f_open(&f, RA_CFG_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    UINT w = 0;
    const FRESULT r = f_write(&f, text, (UINT)n, &w);
    return f_close(&f) == FR_OK && r == FR_OK && w == (UINT)n;
}
#else
void ra_cfg_apply(void) {}

static bool read_all(char *text, int n)
{
    FILE *f = fopen("frank-redalert.ini", "r");
    if (!f) return false;
    const size_t got = fread(text, 1, (size_t)n - 1, f);
    fclose(f);
    text[got] = 0;
    return true;
}

static bool write_all(const char *text, int n)
{
    FILE *f = fopen("frank-redalert.ini", "w");
    if (!f) return false;
    const bool ok = fwrite(text, 1, (size_t)n, f) == (size_t)n;
    return fclose(f) == 0 && ok;
}
#endif

void ra_cfg_load(void)
{
    char text[512];
    if (read_all(text, sizeof(text))) {
        for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
            char key[24];
            int v;
            if (sscanf(line, " %23[^= ] = %d", key, &v) != 2) continue;
            for (int i = 0; i < NFIELDS; i++)
                if (!strcmp(key, fields[i].key))
                    *fields[i].var = v < fields[i].lo ? fields[i].lo : v > fields[i].hi ? fields[i].hi : v;
        }
    }
    ra_cfg_apply();
    printf("settings: sound %s, volume %d, mouse speed %d.%d%s%s, screen shake %s, smooth motion %s\n", ra_cfg.sound_out ? "I2S" : "HDMI",
           ra_cfg.volume, ra_cfg.mouse_speed / 10,
           ra_cfg.mouse_speed % 10, ra_cfg.mouse_invert ? ", inverted" : "", ra_cfg.mouse_swap ? ", buttons swapped" : "",
           ra_cfg.shake ? "on" : "off", ra_cfg.smooth ? "on" : "off");
}

bool ra_cfg_save(void)
{
    char text[512];
    int n = snprintf(text, sizeof(text), "; frank-redalert: the board's settings (F12 in the game)\n");
    for (int i = 0; i < NFIELDS; i++)
        n += snprintf(text + n, sizeof(text) - (size_t)n, "%s=%d\n", fields[i].key, *fields[i].var);
    return write_all(text, n);
}
