/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * PICOLIB's display interface (PICOLIB/driver/display.h) on the FRANK
 * boards: HDMI 640x480@60 from the HSTX (frank-sdk's psx_video, core 1; Z0: hdmi_pio),
 * 8-bit paletted from the SRAM frame (platform/dx_video.c). The game's
 * 640x400 screen is rows 40..439 of it; the mouse cursor is laid over the scan-out (index 0 is
 * transparent), never drawn into the frame.
 */

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "display.h"
#include "dx_video.h"
#include "frank/platform.h"
#include "ui/font6x8.h"
#include "ui/ra_welcome.h"
#include "dx_pio.h"
extern "C" {
#if DX_PIO
#include "hdmi_pio.h"
uint32_t psxv_beam_line(void); // platform/dx_video.c
#else
#include "psx_video.h"
#endif
}

#define GAME_W 640
#define GAME_H 400
#define GAME_TOP ((DX_H - GAME_H) / 2)

const uint8_t (*Frank_Palette(void))[4];

void pre_init_display() {}

/* core 0: the scan-out set up (palette, line callback); core 1 starts it */
void init_display()
{
    memset(dx_video_front(), 0, DX_W * DX_H);
    psxv_init();
#if !DX_PIO /* (hdmi_pio: 640x480 and 44.1 kHz) */
    psxv_set_mode(DX_W, DX_H);         /* frank-sdk's default is 800x600 */
    psxv_set_audio_sample_rate(44100); /* FRANK/audio_frank.cpp: the 22050 Hz mix, each sample twice */
#endif
    dx_video_init();
}

void init_display_core1()
{
    psxv_start();
}

extern "C" void platform_watchdog_feed(void);
extern "C" void platform_boot_ok(void);

/* the game's input poll (often, in every wait loop too: PICOLIB/input.cpp):
 * the boot guard's watchdog fed, frank-sdk's stall watcher told the game
 * goes on; ten seconds of it make the boot good */
void Frank_Input_Alive(void)
{
    static uint32_t polls;
    platform_watchdog_feed();
    frank_crumb_tick();
    if (++polls == 2000) platform_boot_ok();
}

/* frame statistics for "fps" (FRANK/harness.cpp) */
static uint32_t fps_frames, fps_sum_us, fps_worst_us, fps_last_us;

/* the game draws straight into the scanned frame: nothing to hand over;
 * a frame shown is a sign of life for the boot guard's watchdog */
void update_display(uint32_t time)
{
    (void)time;
    platform_watchdog_feed();
}

/* RA/conquer.cpp Main_Loop: one game frame */
void Frank_Frame(void)
{
    frank_crumb(1, 0); /* the game's frame loop: a hang here ends in safe mode (frank-sdk) */
    uint32_t now = time_us_32();
    if (fps_last_us) {
        uint32_t dt = now - fps_last_us;
        fps_frames++;
        fps_sum_us += dt;
        if (dt > fps_worst_us) fps_worst_us = dt;
    }
    fps_last_us = now;
}

/* RA/gscreen.cpp Blit_Display: the hidden page copied to the screen. The
 * copy is timed; with "flick on" every row the scan showed since the last
 * copy must be that row before or after it: anything else was shown half
 * updated (from frank-diablo's check, counted per 32-row band) */
static uint32_t blit_t0, blit_us, blits, blit_rows;

void Frank_Blit_Rows(int rows) { blit_rows += rows; }
static uint32_t flk_prev[DX_H];
static bool flk_have_prev;
static uint32_t flk_checks, flk_bad_checks, flk_bad_rows, flk_bucket[DX_H / 32];
static volatile bool flk_shook;   /* a screen shake since the last check */
static uint32_t flk_shake_checks; /* checks over a shake (not counted) */

/* RA/conquer.cpp Shake_The_Screen: the game jolts the screen by 2 pixels
 * with copies of its own (big explosions); the next check covers them */
void Frank_Shake(void) { flk_shook = true; }

void Frank_Blit_Begin(void) { blit_t0 = time_us_32(); }

/* the frames shown in the last second (the F12 setting), in the black
 * above the game: over nothing of its own */
bool Frank_Show_Fps;

static void fps_counter(void)
{
    static uint32_t t0, n;
    static bool on;
    n++;
    const uint32_t now = time_us_32(), dt = now - t0;
    if (dt < 1000000u && on == Frank_Show_Fps) return;
    const bool text = Frank_Show_Fps && on;
    char s[12];
    snprintf(s, sizeof(s), "%3lu FPS", (unsigned long)((n * 1000000ull + dt / 2) / dt));
    t0 = now;
    n = 0;
    if (!Frank_Show_Fps && !on) return;
    on = Frank_Show_Fps;
    /* the lightest of the game's colours as they are now */
    const uint8_t(*pal)[4] = Frank_Palette();
    int best = 0;
    for (int i = 1; i < 256; i++)
        if (pal[i][0] + pal[i][1] + pal[i][2] > pal[best][0] + pal[best][1] + pal[best][2]) best = i;
    const int w = 7 * 12, x0 = DX_W - 12 - w, y0 = 12;
    for (int y = 0; y < 16; y++) {
        uint8_t *d = dx_video_front() + (y0 + y) * DX_W + x0;
        memset(d, 0, w);
        for (int i = 0; text && s[i]; i++) {
            const uint8_t g = font6x8[s[i] - 32][y >> 1];
            for (int b = 0; b < 12; b++)
                if (g & (0x80 >> (b >> 1))) d[i * 12 + b] = (uint8_t)best;
        }
    }
}

void Frank_Blit_End(void)
{
    fps_counter();
    blit_us += time_us_32() - blit_t0;
    blits++;
    if (!dx_flk_on) {
        flk_have_prev = false;
        return;
    }
    const uint8_t *fb = dx_video_front();
    uint32_t bad = 0, band[DX_H / 32] = {};
    for (int r = 0; r < DX_H; r++) {
        uint32_t f = dx_video_row_hash(fb + r * DX_W);
        uint32_t n = dx_flk_n[r];
        if (n > DX_FLK_SCANS) n = DX_FLK_SCANS;
        if (flk_have_prev)
            for (uint32_t j = 0; j < n; j++)
                if (dx_flk_scan[r][j] != f && dx_flk_scan[r][j] != flk_prev[r]) {
                    bad++;
                    band[r / 32]++;
                    break;
                }
        dx_flk_n[r] = 0;
        flk_prev[r] = f;
    }
    if (flk_have_prev && flk_shook) {
        flk_shake_checks++;
    } else if (flk_have_prev) {
        flk_checks++;
        if (bad) flk_bad_checks++;
        flk_bad_rows += bad;
        for (int i = 0; i < DX_H / 32; i++) flk_bucket[i] += band[i];
    }
    flk_shook = false;
    flk_have_prev = true;
}

/* RA/gscreen.cpp Blit_Display: rows [y0, y1) of the hidden page copied to
 * the screen without the scan ever showing a row half copied. A row takes
 * ~10 us to copy, a scan line 31.7 us: started just ahead of the scan, the
 * copy stays ahead of it; the rows above the scan go last (it has passed
 * them). Each row still waits while the scan is on it or about to be (an
 * interrupt can hold the copy back long enough for the scan to catch up). */
#define BEAM_AHEAD 4 /* rows ahead of the scan where the copy starts */
static uint32_t beam_waits; /* rows that waited, for "fps" */

static inline void copy_row(const uint8_t *src, uint8_t *dst, int width, int line)
{
    uint32_t b;
    bool waited = false;
    if (line >= 0 && line < DX_H)
        while ((b = psxv_beam_line()) == (uint32_t)line || b + 1 == (uint32_t)line) waited = true;
    beam_waits += waited;
    memcpy(dst, src, width);
}

void Frank_Copy_Rows(const uint8_t *src, int src_pitch, uint8_t *dst, int dst_pitch, int width, int y0, int y1)
{
    if (y1 <= y0) return;
    int line0 = (int)((dst - dx_video_front()) / DX_W); /* the screen line of row 0 */
    int split = (int)psxv_beam_line() - line0 + BEAM_AHEAD; /* the first row ahead of the scan */
    if (split <= y0 || split >= y1) split = y0;              /* the scan is not in the rows */
    for (int y = split; y < y1; y++) copy_row(src + y * src_pitch, dst + y * dst_pitch, width, line0 + y);
    for (int y = y0; y < split; y++) copy_row(src + y * src_pitch, dst + y * dst_pitch, width, line0 + y);
}

/* the same for what was drawn since the last copy (FRANK/dirty.cpp) */
uint32_t Frank_Dirty_Row(int y);
int Frank_Dirty_Col(void);

static bool copy_marked(const uint8_t *src, uint8_t *dst, int line, uint32_t m)
{
    if (!m) return false;
    uint32_t b;
    bool waited = false;
    if (line >= 0 && line < DX_H)
        while ((b = psxv_beam_line()) == (uint32_t)line || b + 1 == (uint32_t)line) waited = true;
    beam_waits += waited;
    const int col = Frank_Dirty_Col();
    while (m) {
        const int c0 = __builtin_ctz(m), n = __builtin_ctz(~(m >> c0));
        memcpy(dst + c0 * col, src + c0 * col, (size_t)(n * col));
        m &= ~(((1u << n) - 1) << c0); /* 20 columns: n is never 32 */
        blit_rows += (uint32_t)n;
    }
    return true;
}

static uint32_t blit_part; /* sums of columns, for "fps" */

void Frank_Copy_Dirty(const uint8_t *src, int src_pitch, uint8_t *dst, int dst_pitch, int rows)
{
    const uint32_t before = blit_rows;
    const int line0 = (int)((dst - dx_video_front()) / DX_W);
    int y0 = 0, y1 = rows;
    while (y0 < y1 && !Frank_Dirty_Row(y0)) y0++;
    while (y1 > y0 && !Frank_Dirty_Row(y1 - 1)) y1--;
    int split = (int)psxv_beam_line() - line0 + BEAM_AHEAD;
    if (split <= y0 || split >= y1) split = y0;
    for (int y = split; y < y1; y++) copy_marked(src + y * src_pitch, dst + y * dst_pitch, line0 + y, Frank_Dirty_Row(y));
    for (int y = y0; y < split; y++) copy_marked(src + y * src_pitch, dst + y * dst_pitch, line0 + y, Frank_Dirty_Row(y));
    blit_part += blit_rows - before; /* columns: 20 to a row */
    blit_rows = before + blit_part / 20;
    blit_part %= 20;
}

/* frames since the last call, their average and longest time */
void Frank_Audio_Report(void); // FRANK/audio_frank.cpp

void Frank_Fps_Report(void)
{
    Frank_Audio_Report();
    extern void Frank_Smooth_Report(void); // FRANK/smooth.cpp
    Frank_Smooth_Report();
    if (blits) {
        printf("BLIT %lu copies to the screen, %lu us each, %lu rows each, %lu rows waited for the scan\n", (unsigned long)blits,
               (unsigned long)(blit_us / blits), (unsigned long)(blit_rows / blits), (unsigned long)beam_waits);
        blits = blit_us = blit_rows = beam_waits = 0;
    }
    if (dx_flk_on) {
        printf("FLICK %lu of %lu copies had rows shown half updated (%lu rows); by 32-row band:", (unsigned long)flk_bad_checks,
               (unsigned long)flk_checks, (unsigned long)flk_bad_rows);
        for (int i = 0; i < DX_H / 32; i++) printf(" %lu", (unsigned long)flk_bucket[i]);
        printf("; %lu more over screen shakes (not checked)\n", (unsigned long)flk_shake_checks);
        flk_checks = flk_bad_checks = flk_bad_rows = flk_shake_checks = 0;
        memset(flk_bucket, 0, sizeof(flk_bucket));
    }
    if (!fps_frames) {
        printf("FPS no frames\n");
        return;
    }
    uint32_t avg = fps_sum_us / fps_frames;
    /* the game's own count of the 1/60 s ticks left over at the end of its
     * frames (RA/conquer.cpp Sync_Delay): the headroom at this game speed */
    extern long SpareTicks;
    static long spare_last;
    long spare = SpareTicks - spare_last;
    spare_last = SpareTicks;
    printf("FPS %lu frames: %lu us/frame (%lu.%lu fps), worst %lu us; spare %ld ms/frame\n", (unsigned long)fps_frames,
           (unsigned long)avg, (unsigned long)(10000000u / avg / 10), (unsigned long)(10000000u / avg % 10),
           (unsigned long)fps_worst_us, spare * 1000 / 60 / (long)fps_frames);
    fps_frames = fps_sum_us = fps_worst_us = 0;
}

bool display_render_needed() { return true; }

uint8_t *get_framebuffer() { return dx_video_front() + GAME_TOP * DX_W; }

/* the game's palette: 6-bit RGB */
static uint8_t pal_rgba[256][4]; /* also for "shot" (FRANK/harness.cpp) */

void set_screen_palette(const uint8_t *colours, int num_cols)
{
    for (int i = 0; i < num_cols && i < 256; i++)
        for (int c = 0; c < 3; c++)
            pal_rgba[i][c] = (uint8_t)(colours[i * 3 + c] << 2 | colours[i * 3 + c] >> 4);
    /* held back while the welcome screen is up (FRANK/ui/ra_welcome.cpp
     * puts the game's on at its end) */
    if (!welcome_active()) dx_video_set_palette(&pal_rgba[0][0], 4);
}

const uint8_t (*Frank_Palette(void))[4] { return pal_rgba; }

/* the cursor: pixels, and a mask of the non-zero ones, in two buffer pairs
 * (the scan-out reads one while the other is written) */
#define CURSOR_MAX_W 64
#define CURSOR_MAX_H 64
static uint8_t cur_pix[2][CURSOR_MAX_W * CURSOR_MAX_H];
static uint8_t cur_mask[2][CURSOR_MAX_W / 8 * CURSOR_MAX_H];
static int cur_buf, cur_w, cur_h, cur_x, cur_y = -1000;
static bool cur_valid;

static void cursor_show()
{
    if (!cur_valid || welcome_active()) { /* not over the welcome screen */
        dx_video_set_cursor(NULL);
        return;
    }
    dx_cursor_t c = {cur_pix[cur_buf], cur_mask[cur_buf], (int16_t)cur_x, (int16_t)(cur_y + GAME_TOP), (uint16_t)cur_w,
                     (uint16_t)cur_h};
    dx_video_set_cursor(&c);
}

void display_set_cursor(uint8_t *data, int w, int h)
{
    if (w > CURSOR_MAX_W) w = CURSOR_MAX_W;
    if (h > CURSOR_MAX_H) h = CURSOR_MAX_H;
    int b = cur_buf ^ 1;
    const int pitch = (w + 7) / 8;
    memset(cur_mask[b], 0, sizeof(cur_mask[b]));
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t v = data[y * w + x];
            cur_pix[b][y * w + x] = v;
            if (v) cur_mask[b][y * pitch + x / 8] |= (uint8_t)(1 << (x & 7));
        }
    cur_buf = b;
    cur_w = w;
    cur_h = h;
    cur_valid = w > 0 && h > 0;
    cursor_show();
}

void display_set_cursor_pos(int x, int y)
{
    cur_x = x;
    cur_y = y;
    cursor_show();
}
