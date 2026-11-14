/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The dirty rows of the hidden page. Red Alert draws a frame into the
 * hidden page (PSRAM) and copies the whole page (640x400, 4.3 ms of PSRAM
 * reads) to the screen (RA/gscreen.cpp Blit_Display). The drawing
 * primitives (SDLLIB) mark the rows they write here, in 8-row bands; the
 * copy then moves only the runs of bands marked since the last one. A full copy now and then (and
 * on a full redraw) covers anything written past the primitives.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "gbuffer.h"

#define BAND 8

static uint8_t *hid_base;  /* the hidden page's first row */
static int hid_pitch, hid_rows;
static uint64_t dirty;     /* bit b: rows [b * BAND, b * BAND + BAND) */
static int next_band;      /* where Frank_Dirty_Next goes on */

/* "dirty": the rows each caller marks (diagnostic), counted per copy */
static bool who_on;
static struct { void *pc; uint32_t rows, calls; } who[16];
static uint32_t who_copies;
static uint32_t stale_rows, stale_copies, stale_y; /* Frank_Dirty_Verify */

static void Who(void *pc, int rows)
{
    for (auto &w : who)
        if (w.pc == pc || !w.pc) {
            w.pc = pc;
            w.rows += rows;
            w.calls++;
            return;
        }
}

void Frank_Dirty_Report(bool on)
{
    for (auto &w : who)
        if (w.pc && who_copies)
            printf("DIRTY %p: %lu rows in %lu calls per copy\n", w.pc, (unsigned long)(w.rows / who_copies),
                   (unsigned long)(w.calls / who_copies));
    printf("DIRTY %lu copies, %lu left stale rows (%lu rows, last from row %lu)\n", (unsigned long)who_copies,
           (unsigned long)stale_copies, (unsigned long)stale_rows, (unsigned long)stale_y);
    stale_rows = stale_copies = stale_y = 0;
    memset(who, 0, sizeof(who));
    who_copies = 0;
    who_on = on;
}

/* the hidden page's geometry (from the copy) */
void Frank_Dirty_Page(uint8_t *base, int pitch, int rows)
{
    hid_base = base;
    hid_pitch = pitch;
    hid_rows = rows > 64 * BAND ? 64 * BAND : rows;
    next_band = 0;
    if (who_on) who_copies++;
}

/* rows [y, y + h) of the view port written */
void Frank_Dirty(void *viewport, int y, int h)
{
    if (!hid_base || h <= 0) return;
    GraphicViewPortClass *vp = (GraphicViewPortClass *)viewport;
    int pitch = vp->Get_XAdd() + vp->Get_Width() + vp->Get_Pitch();
    if (pitch != hid_pitch) return;
    intptr_t off = vp->Get_Offset() - hid_base;
    if (off < 0 || off >= (intptr_t)hid_pitch * hid_rows) return; /* another buffer */
    int r0 = (int)(off / hid_pitch) + y, r1 = r0 + h;
    if (r0 < 0) r0 = 0;
    if (r1 > hid_rows) r1 = hid_rows;
    if (r1 <= r0) return;
    if (who_on) Who(__builtin_return_address(0), r1 - r0);
    int b0 = r0 / BAND, b1 = (r1 - 1) / BAND;
    dirty |= (b1 - b0 == 63 ? ~0ull : ((2ull << (b1 - b0)) - 1)) << b0;
}

/* the next run of dirty rows, [*y0, *y1), cleared; false: no more */
bool Frank_Dirty_Next(int *y0, int *y1)
{
    while (next_band < 64 && !(dirty >> next_band & 1)) next_band++;
    if (next_band >= 64) return false;
    int b = next_band;
    while (next_band < 64 && (dirty >> next_band & 1)) dirty &= ~(1ull << next_band++);
    *y0 = b * BAND;
    *y1 = next_band * BAND > hid_rows ? hid_rows : next_band * BAND;
    return *y1 > *y0;
}

/* with "dirty" on: the rows of the screen that differ from the hidden
 * page after a partial copy (drawn past the marks: shown stale until the
 * next full copy) */
void Frank_Dirty_Verify(const uint8_t *seen, int seen_pitch, int width)
{
    if (!who_on || !hid_base) return;
    uint32_t bad = 0;
    for (int r = 0; r < hid_rows; r++)
        if (memcmp(hid_base + r * hid_pitch, seen + r * seen_pitch, width)) {
            if (!bad) stale_y = r;
            bad++;
        }
    stale_rows += bad;
    if (bad) stale_copies++;
}

/* everything clean (after a full copy) */
void Frank_Dirty_Clear(void) { dirty = 0; }
