/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The splash cache (ra_splash.cpp): the game's title art (TITLE.PCX) and
 * fonts (Westwood .FNT), copied from its archives once the game has opened
 * them, so the welcome and error screens of later boots look like the game
 * with no card in the slot. Plus what draws them: a PCX decoder and a
 * .FNT text renderer (the format of SDLLIB/drawbuff.cpp's Buffer_Print).
 */
#ifndef RA_SPLASH_H
#define RA_SPLASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the cache's layout: a header, then the files, each 4-byte aligned */
#define SPLASH_MAGIC "RASPLSH1"
#define SPLASH_MAX 8
typedef struct {
    char magic[8];
    uint32_t count;
    uint32_t total; /* bytes, the header included */
    uint32_t sum;   /* of the bytes after the header */
    struct {
        char name[16];
        uint32_t offset; /* from the header's start */
        uint32_t size;
    } file[SPLASH_MAX];
} splash_header_t;

/* the cache's bytes for these files into out (cap bytes); returns its size,
 * 0 if it does not fit */
uint32_t splash_build(uint8_t *out, uint32_t cap, const char *const *names, const void *const *data,
                      const uint32_t *sizes, int n);

/* the cache at blob (flash on the board); false: none, or damaged */
bool splash_open(const uint8_t *blob);
bool splash_ready(void);
const uint8_t *splash_file(const char *name, uint32_t *size);

/* an 8-bit PCX into dst (w x h, pitch bytes a row) and its palette (768
 * bytes, 8-bit RGB); false: not one */
bool pcx_decode(const uint8_t *pcx, uint32_t size, uint8_t *dst, int pitch, int w, int h, uint8_t *pal);

/* .FNT text: each glyph's 4-bit pixels through xlat (0: transparent),
 * xspace pixels between glyphs (the game's: Simple_Text_Print) */
int fnt_height(const uint8_t *font);
int fnt_width(const uint8_t *font, int xspace, const char *s);
/* draws s with its top left at x, y into dst (w x h, pitch); returns the
 * end x */
int fnt_draw(uint8_t *dst, int pitch, int w, int h, const uint8_t *font, int xspace, int x, int y, const char *s,
             const uint8_t xlat[16]);

/* the nearest palette entry to an RGB colour */
uint8_t pal_nearest(const uint8_t *pal, uint32_t rgb);

#endif
