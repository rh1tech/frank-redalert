/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * PICOLIB's display interface (PICOLIB/driver/display.h) on the FRANK M2:
 * HDMI 640x480@60 from the HSTX (psx_video, core 1), 8-bit paletted from
 * the SRAM frame (platform/dx_video.c). The game's 640x400 screen is rows
 * 40..439 of it; the mouse cursor is laid over the scan-out (index 0 is
 * transparent), never drawn into the frame.
 */

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "display.h"
#include "dx_video.h"
extern "C" {
#include "psx_video.h"
}

#define GAME_W 640
#define GAME_H 400
#define GAME_TOP ((DX_H - GAME_H) / 2)

void pre_init_display() {}

/* core 0: the scan-out set up (palette, line callback); core 1 starts it */
void init_display()
{
    memset(dx_video_front(), 0, DX_W * DX_H);
    psxv_init();
    dx_video_init();
}

void init_display_core1()
{
    psxv_start();
}

extern "C" void platform_watchdog_feed(void);

/* the game draws straight into the scanned frame: nothing to hand over;
 * a frame shown is a sign of life for the boot guard's watchdog */
/* frame statistics for "fps" (FRANK/harness.cpp) */
static uint32_t fps_frames, fps_sum_us, fps_worst_us, fps_last_us;

void update_display(uint32_t time)
{
    (void)time;
    platform_watchdog_feed();
}

/* RA/conquer.cpp Main_Loop: one game frame */
void Frank_Frame(void)
{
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

void Frank_Blit_Begin(void) { blit_t0 = time_us_32(); }

void Frank_Blit_End(void)
{
    blit_us += time_us_32() - blit_t0;
    blits++;
    if (!dx_flk_on) {
        flk_have_prev = false;
        return;
    }
    const uint8_t *fb = dx_video_front();
    uint32_t bad = 0;
    for (int r = 0; r < DX_H; r++) {
        uint32_t f = dx_video_row_hash(fb + r * DX_W);
        uint32_t n = dx_flk_n[r];
        if (n > DX_FLK_SCANS) n = DX_FLK_SCANS;
        if (flk_have_prev)
            for (uint32_t j = 0; j < n; j++)
                if (dx_flk_scan[r][j] != f && dx_flk_scan[r][j] != flk_prev[r]) {
                    bad++;
                    flk_bucket[r / 32]++;
                    break;
                }
        dx_flk_n[r] = 0;
        flk_prev[r] = f;
    }
    if (flk_have_prev) {
        flk_checks++;
        if (bad) flk_bad_checks++;
        flk_bad_rows += bad;
    }
    flk_have_prev = true;
}

/* frames since the last call, their average and longest time */
void Frank_Audio_Report(void); // FRANK/audio_frank.cpp

void Frank_Fps_Report(void)
{
    Frank_Audio_Report();
    if (blits) {
        printf("BLIT %lu copies to the screen, %lu us each, %lu rows each\n", (unsigned long)blits,
               (unsigned long)(blit_us / blits), (unsigned long)(blit_rows / blits));
        blits = blit_us = blit_rows = 0;
    }
    if (dx_flk_on) {
        printf("FLICK %lu of %lu copies had rows shown half updated (%lu rows); by 32-row band:", (unsigned long)flk_bad_checks,
               (unsigned long)flk_checks, (unsigned long)flk_bad_rows);
        for (int i = 0; i < DX_H / 32; i++) printf(" %lu", (unsigned long)flk_bucket[i]);
        printf("\n");
        flk_checks = flk_bad_checks = flk_bad_rows = 0;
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
    dx_video_set_palette(&pal_rgba[0][0], 4);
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
    if (!cur_valid) {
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
