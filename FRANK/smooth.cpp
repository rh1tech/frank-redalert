/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Smooth motion. The game's logic moves everything about 20 times a second
 * (at the default game speed) and draws once after each step; the board then
 * waits out most of the step. Here the wait draws too: whatever moved in
 * the step is shown on its way from where it was to where it is, once per
 * refresh of the screen, so it glides at up to 60 frames a second.
 *
 * Only the drawing knows. The objects' own coordinates, the order things
 * happen in, the saved games and the network game are as without it: the
 * step is taken as before, and what is shown trails it by less than one
 * step. Hooks: RA/conquer.cpp Main_Loop and Sync_Delay, RA/object.cpp
 * Render_Coord.
 */

#include "function.h"
#include "smooth.h"

#ifdef FRANK_RA_BOARD
#include "dx_video.h"
#include "pico/time.h"

#define MAX_SEEN 512  /* what may move in or near the view, before a step */
#define MAX_MOVE 192  /* what did */
#define TICK_US 16000 /* one count of the game's FrameTimer, as it runs */
#define NEAR 0x0600   /* leptons around the view: 6 cells */

typedef struct {
    ObjectClass *o;
    COORDINATE prev;
} seen_t;

typedef struct {
    ObjectClass *o;
    COORDINATE prev, now; /* before and after the step */
    COORDINATE shown;     /* where it was last drawn */
    bool done;            /* flagged for this frame */
    short dx, dy;         /* from now back to shown, leptons: added to what is drawn */
} move_t;

static seen_t seen[MAX_SEEN];
static int nseen;
static move_t moving[MAX_MOVE];
static AnimClass *anims[64]; /* fires and smoke riding on something */
static int nanims;
static uint8_t slot[256]; /* by the object's address: 1 + the first in moving[] to look at */

bool Frank_Smooth = true;
int Frank_Smooth_Moving;

static uint32_t t_step, t_period, t_cost;
static uint32_t last_vsync;
static uint32_t st_n, st_us, st_moving, st_logic, st_frames, st_t, st_show, st_ai; /* for "fps" */

static inline unsigned hash(const void *p) { return ((uintptr_t)p >> 3 ^ (uintptr_t)p >> 11) & 255; }

static const move_t *find(const ObjectClass *o)
{
    const int i = slot[hash(o)];
    if (!i) return NULL;
    for (int k = i - 1; k < Frank_Smooth_Moving; k++)
        if (moving[k].o == o) return &moving[k];
    return NULL;
}

/* where to draw it (RA/object.cpp ObjectClass::Render_Coord) */
COORDINATE Frank_Smooth_Coord(const ObjectClass *o, COORDINATE c)
{
    const move_t *m;
    if (o->What_Am_I() == RTTI_ANIM) {
        const TARGET t = ((const AnimClass *)o)->xObject;
        if (t == TARGET_NONE) return c;
        m = find(As_Object(t));
    } else {
        m = find(o);
    }
    return m ? XY_Coord(Coord_X(c) + m->dx, Coord_Y(c) + m->dy) : c;
}

static bool in_view(COORDINATE c)
{
    const int x = (int)Coord_X(c) - (int)Coord_X(Map.TacticalCoord) + NEAR;
    const int y = (int)Coord_Y(c) - (int)Coord_Y(Map.TacticalCoord) + NEAR;
    return x >= 0 && y >= 0 && x <= Map.TacLeptonWidth + 2 * NEAR && y <= Map.TacLeptonHeight + 2 * NEAR;
}

/* the cells it covers now flagged, with everything else in them, by the
 * game's own lists */
static void refresh(ObjectClass *o)
{
    const CELL cell = Coord_Cell(o->Center_Coord());
    if (o->What_Am_I() == RTTI_BULLET) {
        /* the game's list is the cell it is in, and between two cells it
         * is over both; one in the air is drawn above that */
        const int up = Lepton_To_Pixel(o->Height);
        Map.Refresh_Cells(cell, Coord_Spillage_List(o->Coord, Rect(-13, -13 - up, 26, 26 + up), false));
        return;
    }
    Map.Refresh_Cells(cell, o->Overlap_List(false));
    Map.Refresh_Cells(cell, o->Overlap_List(true));
    if (o->What_Am_I() != RTTI_ANIM) Map.Refresh_Cells(cell, o->Occupy_List());
}

static void refresh_at(ObjectClass *o, COORDINATE c)
{
    const COORDINATE keep = o->Coord;
    o->Coord = c;
    refresh(o);
    for (int i = 0; i < nanims; i++)
        if (As_Object(anims[i]->xObject) == o) refresh(anims[i]);
    o->Coord = keep;
}

/* everything that moves shown at phase/256 of its step */
static void show(int phase)
{
    for (int i = 0; i < Frank_Smooth_Moving; i++) {
        move_t *m = &moving[i];
        const int bx = (int)Coord_X(m->prev) - (int)Coord_X(m->now), by = (int)Coord_Y(m->prev) - (int)Coord_Y(m->now);
        m->dx = (short)(bx * (256 - phase) / 256);
        m->dy = (short)(by * (256 - phase) / 256);
        m->done = false;
    }
    /* one that is not a pixel further stays as it is, unless its neighbours
     * have it drawn again (its shadow would fall twice on the cells they
     * did not flag): those come to light as the others are flagged */
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < Frank_Smooth_Moving; i++) {
            move_t *m = &moving[i];
            ObjectClass *o = m->o;
            if (m->done) continue;
            const COORDINATE at = XY_Coord(Coord_X(m->now) + m->dx, Coord_Y(m->now) + m->dy);
            if (Lepton_To_Pixel(Coord_X(at)) == Lepton_To_Pixel(Coord_X(m->shown)) &&
                Lepton_To_Pixel(Coord_Y(at)) == Lepton_To_Pixel(Coord_Y(m->shown)) && !o->IsToDisplay)
                continue;
            m->done = more = true;
            refresh_at(o, m->shown);
            refresh_at(o, at);
            o->IsToDisplay = true;
            Map.Flag_To_Redraw(false);
            m->shown = at;
        }
    }
}

static void forget(void)
{
    if (!Frank_Smooth_Moving) return;
    Frank_Smooth_Moving = 0;
    nanims = 0;
    memset(slot, 0, sizeof(slot));
}

/* the game's frame begins, before it draws: the last step's end */
void Frank_Smooth_Frame(int ticks)
{
    t_step = time_us_32();
    t_period = (uint32_t)ticks * TICK_US;
    for (int i = 0; i < Frank_Smooth_Moving; i++) /* gone meanwhile (a dialog, a loaded game) */
        if (!moving[i].o->IsActive || moving[i].o->IsInLimbo || moving[i].o->Coord != moving[i].now) {
            forget();
            Map.Flag_To_Redraw(true);
            return;
        }
    show(256);
    st_show += time_us_32() - t_step;
}

/* before the logic: where everything is */
void Frank_Smooth_Before(void)
{
    st_logic += time_us_32() - t_step; /* the step's own drawing */
    st_t = time_us_32();
    forget();
    nseen = 0;
    if (!Frank_Smooth || !t_period) return;
    for (int l = LAYER_FIRST; l < LAYER_COUNT; l++)
        for (int i = 0; i < DisplayClass::Layer[l].Count() && nseen < MAX_SEEN; i++) {
            ObjectClass *o = DisplayClass::Layer[l][i];
            if (!o->IsActive || (!o->Is_Foot() && o->What_Am_I() != RTTI_BULLET) || !in_view(o->Coord)) continue;
            seen[nseen].o = o;
            seen[nseen++].prev = o->Coord;
        }
}

/* after it: what moved, shown where it was for now */
void Frank_Smooth_After(void)
{
    st_ai += time_us_32() - st_t;
    st_frames++;
    for (int i = 0; i < nseen && Frank_Smooth_Moving < MAX_MOVE; i++) {
        ObjectClass *o = seen[i].o;
        if (!o->IsActive || o->IsInLimbo || !o->IsDown || o->Coord == seen[i].prev) continue;
        const int dx = (int)Coord_X(o->Coord) - (int)Coord_X(seen[i].prev), dy = (int)Coord_Y(o->Coord) - (int)Coord_Y(seen[i].prev);
        const int jump = o->What_Am_I() == RTTI_BULLET ? 0x0300 : 0x00C0; /* further is a jump (a new one in its place, a chronoshift) */
        if (ABS(dx) > jump || ABS(dy) > jump) continue;
        move_t *m = &moving[Frank_Smooth_Moving++];
        m->o = o;
        m->prev = m->shown = seen[i].prev;
        m->now = o->Coord;
        m->dx = (short)-dx;
        m->dy = (short)-dy;
        const unsigned h = hash(o);
        if (!slot[h]) slot[h] = (uint8_t)Frank_Smooth_Moving;
    }
    if (!Frank_Smooth_Moving) return;
    for (int i = 0; i < Anims.Count() && nanims < (int)(sizeof(anims) / sizeof(anims[0])); i++) {
        AnimClass *a = Anims.Ptr(i);
        if (a->IsActive && a->xObject != TARGET_NONE && find(As_Object(a->xObject))) anims[nanims++] = a;
    }
}

/* the wait for the next step (Sync_Delay): true when it is time to draw
 * once more, a new refresh of the screen with the time for it left */
bool Frank_Smooth_Wait(void)
{
    if (!Frank_Smooth) return true; /* as the game does: all the time */
    const uint32_t v = dx_vsync_count;
    if (v == last_vsync) return false;
    const uint32_t t = time_us_32() - t_step;
    last_vsync = v;
    if (t + t_cost >= t_period) { /* the next step comes first: it draws */
        t_cost -= t_cost / 8;     /* (one slow frame does not end this for good) */
        return false;
    }
    show((int)(t * 256u / t_period));
    return true;
}

/* "fps" on the console */
void Frank_Smooth_Report(void)
{
    if (st_n && st_frames)
        printf("SMOOTH %lu frames between %lu steps, %lu us each, %lu moving; a step: marked %lu, drawn %lu, logic %lu us\n", (unsigned long)st_n,
               (unsigned long)st_frames, (unsigned long)(st_us / st_n), (unsigned long)(st_moving / st_n),
               (unsigned long)(st_show / st_frames),
               (unsigned long)((st_logic - st_show) / st_frames), (unsigned long)(st_ai / st_frames));
    st_n = st_us = st_moving = st_logic = st_frames = st_show = st_ai = 0;
}

/* how long that took */
void Frank_Smooth_Drawn(uint32_t us)
{
    extern bool Frank_Trails; /* a check on the console: FRANK/ra_cmds.cpp */
    extern void Frank_Trails_Check(void);
    if (Frank_Trails) Frank_Trails_Check();
    t_cost = us > t_cost ? us : t_cost - (t_cost - us) / 8;
    st_n++;
    st_us += us;
    st_moving += (uint32_t)Frank_Smooth_Moving;
}
#endif
