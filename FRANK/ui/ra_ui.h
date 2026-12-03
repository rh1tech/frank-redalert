/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The welcome screen's plain fallback (ra_welcome.cpp: a board that has
 * never run the game has no splash cache yet), after frank-idtech1's fui:
 * drawn at 320x240 into a buffer of its own (PSRAM) and shown
 * pixel-doubled in the 640x480 HDMI frame (dx_video), so a change is never
 * seen half drawn. Index 0 in the buffer is "not drawn". Its colours are
 * palette entries 240..255.
 */
#ifndef RA_UI_H
#define RA_UI_H

#include <stdbool.h>
#include <stdint.h>

#define UI_W 320
#define UI_H 240
#define UI_FONT_W 6
#define UI_FONT_H 8

/* palette entries 240..255 */
enum {
    U_BG = 240, /* the welcome screen's background */
    U_BODY,     /* window body: Red Alert's dark steel */
    U_WELL,     /* recessed wells */
    U_LT,       /* bevel light */
    U_DK,       /* bevel dark, shadows */
    U_TEXT,
    U_DIM,
    U_WHITE,
    U_SEL,      /* selection: Soviet red */
    U_SEL_UNF,  /* selection, unfocused */
    U_GOLD,     /* values */
    U_TB1,      /* title bar, top to bottom */
    U_TB2,
    U_TB3,
    U_KNOB,     /* slider knob */
    U_SEL_LT,   /* selection bevel light */
};
#define UI_PAL_FIRST 240
extern const uint32_t ui_rgb[16];

/* the buffer: allocated by ui_begin (false: no memory), freed by ui_end */
bool ui_begin(void);
void ui_end(void);
bool ui_active(void);

void ui_clear(uint8_t c);
void ui_fill(int x, int y, int w, int h, uint8_t c);
void ui_px(int x, int y, uint8_t c);
int ui_text(int x, int y, const char *s, uint8_t c); /* returns the end x */
int ui_text_n(int x, int y, const char *s, int max_chars, uint8_t c);
int ui_text_w(const char *s);
void ui_text_center(int x0, int x1, int y, const char *s, uint8_t c);
void ui_text_right(int x1, int y, const char *s, uint8_t c);
/* scaled text, glyph row r in colour ramp + r (an 8-step ramp); returns
 * the end x */
int ui_text_big(int x, int y, const char *s, int scale, uint8_t ramp);
int ui_text_big_w(const char *s, int scale);
/* the same, one colour (outlines, shadows) */
int ui_text_big_c(int x, int y, const char *s, int scale, uint8_t c);
/* 1 px bevel: raised = lit edge top/left */
void ui_bevel(int x, int y, int w, int h, bool raised, uint8_t lt, uint8_t dk);

/* show rows [y0, y1) of the buffer (doubled) in the HDMI frame */
void ui_present_rows(int y0, int y1);
static inline void ui_present(void) { ui_present_rows(0, UI_H); }

#endif
