/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The firmware screens' drawing (after frank-idtech1's fui_gfx.c), the
 * doubling into the HDMI frame (ra_ui.h).
 */

#include "ra_ui.h"

#include <stdlib.h>
#include <string.h>

#include "dx_video.h"
#include "font6x8.h"

/* Red Alert's look: dark steel, Soviet red, gold values */
const uint32_t ui_rgb[16] = {
    0x0A0A0C, /* background */
    0x2C2C32, /* body: dark steel */
    0x141418, /* recessed wells */
    0x8C8C98, /* bevel light */
    0x040405, /* bevel dark */
    0xD8D8D8, /* text */
    0x7C7C88, /* dim text */
    0xFFFFFF,
    0xB40A0A, /* selection: Soviet red */
    0x5A0E0C, /* selection, unfocused */
    0xF0C030, /* gold */
    0xE02818, 0xA01208, 0x580804, /* title bar, top to bottom */
    0x6C6C78, /* slider knob */
    0xF05A3C, /* selection bevel light */
};

static uint8_t *buf; /* UI_W x UI_H, PSRAM */

bool ui_begin(void)
{
    if (!buf) buf = (uint8_t *)malloc(UI_W * UI_H);
    if (buf) memset(buf, 0, UI_W * UI_H);
    return buf != NULL;
}

void ui_end(void)
{
    free(buf);
    buf = NULL;
}

bool ui_active(void) { return buf != NULL; }

void ui_fill(int x, int y, int w, int h, uint8_t c)
{
    if (!buf) return;
    if (x < 0) w += x, x = 0;
    if (y < 0) h += y, y = 0;
    if (x + w > UI_W) w = UI_W - x;
    if (y + h > UI_H) h = UI_H - y;
    if (w <= 0 || h <= 0) return;
    for (int r = 0; r < h; r++) memset(buf + (y + r) * UI_W + x, c, (size_t)w);
}

void ui_clear(uint8_t c) { ui_fill(0, 0, UI_W, UI_H, c); }

void ui_px(int x, int y, uint8_t c)
{
    if (buf && (unsigned)x < UI_W && (unsigned)y < UI_H) buf[y * UI_W + x] = c;
}

static const uint8_t *glyph(char ch)
{
    unsigned i = (unsigned char)ch;
    return font6x8[(i >= 32 && i < 32 + FONT6X8_GLYPHS) ? i - 32 : '?' - 32];
}

int ui_text_n(int x, int y, const char *s, int max_chars, uint8_t c)
{
    for (int n = 0; *s && n < max_chars; s++, n++, x += UI_FONT_W) {
        const uint8_t *g = glyph(*s);
        for (int r = 0; r < UI_FONT_H; r++)
            for (int b = 0; b < UI_FONT_W; b++)
                if (g[r] & (0x80 >> b)) ui_px(x + b, y + r, c);
    }
    return x;
}

int ui_text(int x, int y, const char *s, uint8_t c) { return ui_text_n(x, y, s, 1 << 30, c); }

int ui_text_w(const char *s) { return (int)strlen(s) * UI_FONT_W; }

void ui_text_center(int x0, int x1, int y, const char *s, uint8_t c)
{
    ui_text((x0 + x1 - ui_text_w(s)) / 2, y, s, c);
}

void ui_text_right(int x1, int y, const char *s, uint8_t c) { ui_text(x1 - ui_text_w(s), y, s, c); }

static int big(int x, int y, const char *s, int scale, uint8_t c, bool ramp)
{
    for (; *s; s++, x += UI_FONT_W * scale) {
        const uint8_t *g = glyph(*s);
        for (int r = 0; r < UI_FONT_H; r++)
            for (int b = 0; b < UI_FONT_W; b++)
                if (g[r] & (0x80 >> b)) ui_fill(x + b * scale, y + r * scale, scale, scale, ramp ? (uint8_t)(c + r) : c);
    }
    return x;
}

int ui_text_big(int x, int y, const char *s, int scale, uint8_t ramp) { return big(x, y, s, scale, ramp, true); }
int ui_text_big_c(int x, int y, const char *s, int scale, uint8_t c) { return big(x, y, s, scale, c, false); }
int ui_text_big_w(const char *s, int scale) { return (int)strlen(s) * UI_FONT_W * scale; }

void ui_bevel(int x, int y, int w, int h, bool raised, uint8_t lt, uint8_t dk)
{
    const uint8_t a = raised ? lt : dk, b = raised ? dk : lt;
    ui_fill(x, y, w, 1, a);
    ui_fill(x, y, 1, h, a);
    ui_fill(x, y + h - 1, w, 1, b);
    ui_fill(x + w - 1, y, 1, h, b);
}

void ui_present_rows(int y0, int y1)
{
    if (!buf) return;
    if (y0 < 0) y0 = 0;
    if (y1 > UI_H) y1 = UI_H;
    uint8_t *fb = dx_video_front();
    for (int y = y0; y < y1; y++) {
        const uint8_t *s = buf + y * UI_W;
        uint16_t *d0 = (uint16_t *)(fb + 2 * y * DX_W), *d1 = (uint16_t *)(fb + (2 * y + 1) * DX_W);
        for (int x = 0; x < UI_W; x++) {
            const uint8_t v = s[x];
            if (v) d0[x] = d1[x] = (uint16_t)(v | v << 8);
        }
    }
}
