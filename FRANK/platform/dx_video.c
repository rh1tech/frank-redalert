/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350 (from frank-diablo)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Video (from frank-quake2's q2_video.c): one 640x480 8-bit frame in SRAM,
 * shown 1:1 at 640x480@60. There is no scanout loop: the line callback, in
 * the HSTX DMA IRQ on core 1, turns the next row into a BGR555 line through
 * the palette (640 lookups) into one of a few line buffers. Palette changes
 * are latched at vsync. Everything the IRQ touches is in SRAM: the HSTX
 * path must never wait on flash or PSRAM.
 *
 * The Waveshare PiZero (Z0), whose HDMI pins the HSTX does not reach: the
 * PIO driver (hdmi_pio.c) in its 640x480 mode takes the rows as they are, as
 * palette indices, and turns them into TMDS symbols itself (on_row).
 */

#include "dx_video.h"

#include "hardware/dma.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "dx_pio.h"
#if DX_PIO
#include "hdmi_pio.h"
#else
#include "psx_video.h"
#endif

#define NSLOT 4 /* line buffers: the DMA reads a slot up to two lines after the callback */

static uint8_t fb[DX_W * DX_H] __attribute__((aligned(4)));
#if !DX_PIO
static uint16_t pal[3][256] __attribute__((aligned(4)));
static uint32_t line_buf[NSLOT][DX_W / 2];
#endif

/* the cursor, overlaid at scan-out (dx_video_set_cursor): never missing
 * from a frame, whatever the game is drawing meanwhile */
static dx_cursor_t cursor_slot[2];
static dx_cursor_t *volatile cursor_cur;
static int cursor_next;

#if !DX_PIO
static volatile int pal_front;
static volatile int pal_pending = -1;
#endif
static volatile uint32_t cur_line;

volatile uint32_t dx_vsync_count;

static void __not_in_flash_func(on_vsync)(void) {
#if DX_PIO
    cur_line = DX_H;    /* (no rows are asked for in the blank) */
#else
    if (pal_pending >= 0) {
        pal_front = pal_pending;
        pal_pending = -1;
    }
#endif
    dx_vsync_count++;
}

/* The picture scanned out: the SRAM frame, or a front buffer in PSRAM
 * (dx_video_set_scanout) the finished frames are copied to, so a frame is
 * never seen half drawn. PSRAM cannot be read while the flash is written
 * (they share the QSPI bus): dx_video_hold_psram() makes the scan-out use
 * the SRAM frame meanwhile, core 1 acknowledging from its next line on. */
static const uint8_t *volatile scanout;
static volatile uint32_t hold_req, hold_ack;

/* The PSRAM rows come in by DMA, one line ahead, into SRAM: reading them
 * with the CPU (uncached, 640 bytes at about 47 MB/s) took 14 of the 32 us
 * of a line, time core 1 now spends drawing. */
static int fetch_ch = -1;
static uint32_t stage_buf[2][DX_W / 4];
static volatile bool fetched_ok; /* stage_buf[next & 1] holds the next line */

static inline void __not_in_flash_func(fetch_line)(uint32_t row) {
    dma_channel_hw_t *c = &dma_hw->ch[fetch_ch];
    c->read_addr = (uintptr_t)(scanout + row * DX_W);
    c->write_addr = (uintptr_t)stage_buf[row & 1];
    c->al1_transfer_count_trig = DX_W / 4;
}

/* the flicker check (plat_frank.c "flick"): the rows' hashes as scanned
 * since the last flip */
volatile bool dx_flk_on;
#if DX_PIO
__attribute__((section(".psram_bss.dx_flk"))) /* (short of SRAM; not written during flash writes) */
#endif
uint32_t dx_flk_scan[DX_H][DX_FLK_SCANS]; /* SRAM: core 1 writes them during flash writes too */
volatile uint8_t dx_flk_n[DX_H];

uint32_t __not_in_flash_func(dx_video_row_hash)(const uint8_t *row) {
    const uint32_t *w = (const uint32_t *)row;
    uint32_t h = 2166136261u;
    for (int i = 0; i < DX_W / 4; i++) h = (h ^ w[i]) * 16777619u;
    return h;
}

/* row out_line of the picture */
static inline const uint32_t *__not_in_flash_func(row_source)(uint32_t out_line, uint32_t req) {
    const uint32_t *src;
    if (req || !scanout || fetch_ch < 0) {
        /* the SRAM frame (or the CPU reads the PSRAM: no DMA channel) */
        if (fetch_ch >= 0) dma_channel_wait_for_finish_blocking((uint)fetch_ch);
        hold_ack = req;
        fetched_ok = false;
        const uint8_t *base = (req || !scanout) ? fb : scanout;
        src = (const uint32_t *)(base + out_line * DX_W);
    } else {
        hold_ack = req;
        if (fetched_ok) {
            dma_channel_wait_for_finish_blocking((uint)fetch_ch);
            src = stage_buf[out_line & 1];
        } else {
            src = (const uint32_t *)(scanout + out_line * DX_W); /* the pipe is starting */
        }
        /* the next line (after the last, the first: the vertical blank is
         * longer than one line) */
        fetch_line(out_line + 1 < DX_H ? out_line + 1 : 0);
        fetched_ok = true;
    }
    return src;
}

#if DX_PIO
/* the driver has turned the row into symbols by its return: one copy is enough */
static const uint8_t *__not_in_flash_func(on_row)(uint32_t row) {
    static uint32_t with_cursor[DX_W / 4];
    const uint32_t req = hold_req;
    const uint32_t *src = row_source(row, req);
    cur_line = row;
    if (dx_flk_on && !req) {
        uint32_t h = 2166136261u;
        for (int i = 0; i < DX_W / 4; i++) h = (h ^ src[i]) * 16777619u;
        const uint32_t n = dx_flk_n[row];
        bool seen = false;
        for (uint32_t j = 0; j < n; j++) seen = seen || dx_flk_scan[row][j] == h;
        if (!seen && n < DX_FLK_SCANS) {
            dx_flk_scan[row][n] = h;
            dx_flk_n[row] = (uint8_t)(n + 1);
        }
    }
    const dx_cursor_t *c = cursor_cur;
    if (!c || row - (uint32_t)c->y >= c->h) return (const uint8_t *)src;
    for (int i = 0; i < DX_W / 4; i++) with_cursor[i] = src[i];
    const uint32_t y = row - (uint32_t)c->y;
    const uint8_t *px = c->pixels + y * c->w, *mask = c->mask + y * ((c->w + 7u) >> 3);
    uint8_t *d = (uint8_t *)with_cursor;
    for (int i = 0; i < c->w; i++) {
        const int x = c->x + i;
        if ((unsigned)x < DX_W && (mask[i >> 3] >> (i & 7) & 1)) d[x] = px[i];
    }
    return d;
}

/* the driver's memory for 640x480 */
void *frank_video_hires_memory(size_t n) {
    static uint8_t mem[27168] __attribute__((aligned(16)));
    return n <= sizeof mem ? mem : NULL;
}

uint32_t psxv_beam_line(void) { return cur_line; }
#else
static void __not_in_flash_func(on_line)(uint32_t out_line, psxv_line_t *line) {
    uint32_t *dst = line_buf[out_line & (NSLOT - 1)];
    const uint32_t req = hold_req;
    const uint32_t *src = row_source(out_line, req);
    const uint16_t *p = pal[pal_front];
    cur_line = out_line;
    if (!dx_flk_on || req) { /* the check's table is in PSRAM: not while the flash is written */
        for (int i = 0; i < DX_W / 4; i++) {
            uint32_t s = src[i];
            dst[2 * i] = p[s & 0xff] | (uint32_t)p[(s >> 8) & 0xff] << 16;
            dst[2 * i + 1] = p[(s >> 16) & 0xff] | (uint32_t)p[s >> 24] << 16;
        }
    } else {
        /* the flicker check: what this row showed, as a hash */
        uint32_t h = 2166136261u;
        for (int i = 0; i < DX_W / 4; i++) {
            uint32_t s = src[i];
            h = (h ^ s) * 16777619u;
            dst[2 * i] = p[s & 0xff] | (uint32_t)p[(s >> 8) & 0xff] << 16;
            dst[2 * i + 1] = p[(s >> 16) & 0xff] | (uint32_t)p[s >> 24] << 16;
        }
        if (out_line < DX_H) {
            uint32_t n = dx_flk_n[out_line];
            bool seen = false;
            for (uint32_t j = 0; j < n; j++) seen = seen || dx_flk_scan[out_line][j] == h;
            if (!seen && n < DX_FLK_SCANS) {
                dx_flk_scan[out_line][n] = h;
                dx_flk_n[out_line] = (uint8_t)(n + 1);
            }
        }
    }
    const dx_cursor_t *c = cursor_cur;
    if (c && out_line - (uint32_t)c->y < c->h) {
        uint32_t row = out_line - (uint32_t)c->y;
        const uint8_t *px = c->pixels + row * c->w;
        const uint8_t *mask = c->mask + row * ((c->w + 7u) >> 3);
        uint16_t *d16 = (uint16_t *)dst;
        int x0 = c->x;
        for (int i = 0; i < c->w; i++) {
            int x = x0 + i;
            if ((unsigned)x < DX_W && (mask[i >> 3] >> (i & 7) & 1)) d16[x] = p[px[i]];
        }
    }
    line->pixels = (const uint16_t *)dst;
    line->mode = PSXV_LINE_NATIVE;
}
#endif

/* the next cursor (NULL: none), shown from the next line on; its buffers
 * must stay unchanged while shown (the caller alternates two) */
void dx_video_set_cursor(const dx_cursor_t *c) {
    if (!c) {
        cursor_cur = NULL;
        return;
    }
    dx_cursor_t *slot = &cursor_slot[cursor_next];
    *slot = *c;
    __dmb();
    cursor_cur = slot;
    cursor_next ^= 1;
}

const dx_cursor_t *dx_video_cursor(void) { return cursor_cur; }

void dx_video_init(void) {
#if DX_PIO
    hdmi_pio_set_row_callback(on_row);
    if (!hdmi_pio_set_hires(true)) panic("no 640x480");
#else
    psxv_set_line_callback(on_line);
#endif
    psxv_set_vsync_callback(on_vsync);
}

uint8_t *dx_video_front(void) { return fb; }

void dx_video_set_scanout(const uint8_t *front) {
    if (front && fetch_ch < 0) {
        int ch = dma_claim_unused_channel(false);
        if (ch >= 0) {
            dma_channel_config c = dma_channel_get_default_config((uint)ch);
            channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
            channel_config_set_read_increment(&c, true);
            channel_config_set_write_increment(&c, true);
            dma_channel_configure((uint)ch, &c, stage_buf[0], front, DX_W / 4, false);
            fetch_ch = ch;
        }
    }
    fetched_ok = false;
    scanout = front;
}

/* the scan-out off / back on the PSRAM (flash writes); waits for core 1 */
void __not_in_flash_func(dx_video_hold_psram)(bool hold) {
    hold_req = hold ? 1u : 0u;
    if (!hold || !scanout) return;
    uint32_t t0 = time_us_32();
    while (hold_ack != 1u && time_us_32() - t0 < 200) tight_loop_contents();
}

uint32_t dx_video_scanline(void) { return cur_line; }

void dx_video_wait_vsync(void) {
    uint32_t n = dx_vsync_count;
    while (dx_vsync_count == n) tight_loop_contents();
}

/* three buffers: one shown, one pending for the next vertical blank, one
 * written; a newer palette replaces the pending one (no waiting for the
 * blank: the game cycles colours every frame) */
void dx_video_set_palette(const uint8_t *rgb, int stride) {
#if DX_PIO
    hdmi_pio_load_palette(rgb, stride);     /* (waits for the blank if one is pending: a frame at most) */
    hdmi_pio_show_palette();
#else
    int f = pal_front, p = pal_pending, n = 0;
    while (n == f || n == p) n++;
    for (int i = 0; i < 256; i++, rgb += stride)
        pal[n][i] = (uint16_t)((rgb[2] >> 3) << 10 | (rgb[1] >> 3) << 5 | rgb[0] >> 3);
    __dmb();
    pal_pending = n;
#endif
}
