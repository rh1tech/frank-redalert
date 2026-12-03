/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The splash cache's reading and drawing (ra_splash.h): no Pico SDK here,
 * so the desktop can draw the same screens (the harness's renders).
 */

#include "ra_splash.h"

#include <string.h>

static const splash_header_t *hdr;

static uint32_t sum_of(const uint8_t *p, uint32_t n)
{
    uint32_t s = 0;
    for (uint32_t i = 0; i < n; i++) s = (s << 5) + s + p[i]; /* djb2 */
    return s;
}

uint32_t splash_build(uint8_t *out, uint32_t cap, const char *const *names, const void *const *data,
                      const uint32_t *sizes, int n)
{
    if (n > SPLASH_MAX || cap < sizeof(splash_header_t)) return 0;
    splash_header_t *h = (splash_header_t *)out;
    memset(h, 0, sizeof(*h));
    memcpy(h->magic, SPLASH_MAGIC, 8);
    h->count = (uint32_t)n;
    uint32_t at = sizeof(*h);
    for (int i = 0; i < n; i++) {
        at = (at + 3) & ~3u;
        if (at + sizes[i] > cap) return 0;
        strncpy(h->file[i].name, names[i], sizeof(h->file[i].name) - 1);
        h->file[i].offset = at;
        h->file[i].size = sizes[i];
        memcpy(out + at, data[i], sizes[i]);
        at += sizes[i];
    }
    for (uint32_t i = sizeof(*h); i < ((at + 3) & ~3u); i++)
        if (i >= at) out[i] = 0;
    at = (at + 3) & ~3u;
    h->total = at;
    h->sum = sum_of(out + sizeof(*h), at - sizeof(*h));
    return at;
}

bool splash_open(const uint8_t *blob)
{
    hdr = NULL;
    const splash_header_t *h = (const splash_header_t *)blob;
    if (memcmp(h->magic, SPLASH_MAGIC, 8) || h->count == 0 || h->count > SPLASH_MAX) return false;
    if (h->total <= sizeof(*h) || h->total > 1024 * 1024) return false;
    if (sum_of(blob + sizeof(*h), h->total - sizeof(*h)) != h->sum) return false;
    hdr = h;
    return true;
}

bool splash_ready(void) { return hdr != NULL; }

const uint8_t *splash_file(const char *name, uint32_t *size)
{
    if (!hdr) return NULL;
    for (uint32_t i = 0; i < hdr->count; i++)
        if (!strncmp(hdr->file[i].name, name, sizeof(hdr->file[i].name))) {
            if (size) *size = hdr->file[i].size;
            return (const uint8_t *)hdr + hdr->file[i].offset;
        }
    return NULL;
}

/* ---- PCX: 8 bits, one plane, RLE, the palette after a 0x0C at the end ---- */

bool pcx_decode(const uint8_t *pcx, uint32_t size, uint8_t *dst, int pitch, int w, int h, uint8_t *pal)
{
    if (size < 128 + 769 || pcx[0] != 0x0A || pcx[2] != 1 || pcx[3] != 8 || pcx[65] != 1) return false;
    const int pw = (pcx[8] | pcx[9] << 8) - (pcx[4] | pcx[5] << 8) + 1;
    const int ph = (pcx[10] | pcx[11] << 8) - (pcx[6] | pcx[7] << 8) + 1;
    const int bpl = pcx[66] | pcx[67] << 8;
    if (pcx[size - 769] != 0x0C) return false;
    memcpy(pal, pcx + size - 768, 768);
    const uint8_t *p = pcx + 128, *end = pcx + size - 769;
    for (int y = 0; y < ph; y++) {
        int x = 0;
        while (x < bpl && p < end) {
            uint8_t b = *p++, n = 1;
            if ((b & 0xC0) == 0xC0) {
                n = b & 0x3F;
                if (p >= end) break;
                b = *p++;
            }
            for (; n; n--, x++)
                if (x < pw && x < w && y < h) dst[y * pitch + x] = b;
        }
    }
    return true;
}

/* ---- Westwood fonts (SDLLIB/include/font.h) ---- */

#define FONTINFOBLOCK 4
#define FONTOFFSETBLOCK 6
#define FONTWIDTHBLOCK 8
#define FONTHEIGHTBLOCK 12
#define FONTINFOMAXHEIGHT 4

static inline uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

int fnt_height(const uint8_t *font) { return font[u16(font + FONTINFOBLOCK) + FONTINFOMAXHEIGHT]; }

int fnt_width(const uint8_t *font, int xspace, const char *s)
{
    const uint8_t *wb = font + u16(font + FONTWIDTHBLOCK);
    int w = 0;
    for (; *s; s++) w += wb[(uint8_t)*s] + xspace;
    return w;
}

int fnt_draw(uint8_t *dst, int pitch, int w, int h, const uint8_t *font, int xspace, int x, int y, const char *s,
             const uint8_t xlat[16])
{
    const uint8_t *wb = font + u16(font + FONTWIDTHBLOCK);
    const uint8_t *ob = font + u16(font + FONTOFFSETBLOCK);
    const uint8_t *hb = font + u16(font + FONTHEIGHTBLOCK);
    for (; *s; s++) {
        const uint8_t ch = (uint8_t)*s;
        const int cw = wb[ch];
        const uint8_t *data = font + u16(ob + ch * 2);
        const int top = hb[ch * 2], rows = hb[ch * 2 + 1];
        const int bpr = (cw + 1) / 2;
        for (int r = 0; r < rows; r++) {
            const int py = y + top + r;
            for (int c = 0; c < cw; c++) {
                const uint8_t b = data[r * bpr + c / 2];
                const uint8_t v = xlat[(c & 1) ? b >> 4 : b & 15];
                const int px = x + c;
                if (v && (unsigned)px < (unsigned)w && (unsigned)py < (unsigned)h) dst[py * pitch + px] = v;
            }
        }
        x += cw + xspace;
    }
    return x;
}

uint8_t pal_nearest(const uint8_t *pal, uint32_t rgb)
{
    const int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    int best = 1, bd = 1 << 30;
    for (int i = 1; i < 256; i++) { /* 0 is "transparent" to the renderer */
        const int dr = pal[i * 3] - r, dg = pal[i * 3 + 1] - g, db = pal[i * 3 + 2] - b;
        const int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (d < bd) bd = d, best = i;
    }
    return (uint8_t)best;
}
