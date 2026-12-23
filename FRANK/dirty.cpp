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
#define COL 32

static uint8_t *hid_base;  /* the hidden page's first row */
static int hid_pitch, hid_rows;
/* for each BAND rows, a bit for each COL pixels of them */
static uint32_t dirty[64];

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
    if (who_on) who_copies++;
}

/* [x, x + w) of the rows [y, y + h) of the view port written */
void Frank_Dirty_Rect(void *viewport, int x, int y, int w, int h)
{
    if (!hid_base || h <= 0) return;
    GraphicViewPortClass *vp = (GraphicViewPortClass *)viewport;
    int pitch = vp->Get_XAdd() + vp->Get_Width() + vp->Get_Pitch();
    if (pitch != hid_pitch) return;
    intptr_t off = vp->Get_Offset() - hid_base;
    if (off < 0 || off >= (intptr_t)hid_pitch * hid_rows) return; /* another buffer */
    int r0 = (int)(off / hid_pitch) + y, r1 = r0 + h;
    int c0 = (int)(off % hid_pitch) + x, c1 = c0 + w;
    if (r0 < 0) r0 = 0;
    if (r1 > hid_rows) r1 = hid_rows;
    if (c0 < 0) c0 = 0;
    if (c1 > hid_pitch) c1 = hid_pitch;
    if (r1 <= r0 || c1 <= c0) return;
    if (who_on) Who(__builtin_return_address(0), r1 - r0);
    c0 /= COL;
    c1 = (c1 - 1) / COL;
    if (c1 > 31) c1 = 31;
    const uint32_t m = (c1 - c0 == 31 ? ~0u : (2u << (c1 - c0)) - 1) << c0;
    for (int b = r0 / BAND; b <= (r1 - 1) / BAND; b++) dirty[b] |= m;
}

/* the rows' whole width */
void Frank_Dirty(void *viewport, int y, int h) { Frank_Dirty_Rect(viewport, -4096, y, 8192, h); }

/* the columns of row y to copy, a bit for each COL pixels */
uint32_t Frank_Dirty_Row(int y) { return dirty[y / BAND]; }
int Frank_Dirty_Col(void) { return COL; }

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
void Frank_Dirty_Clear(void) { memset(dirty, 0, sizeof(dirty)); }
