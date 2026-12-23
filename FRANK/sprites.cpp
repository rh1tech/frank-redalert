/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The sprite cache. The game unpacks a shape (LCW, then XOR deltas over
 * it) every time it is drawn, and then looks at every pixel of its
 * rectangle, most of them transparent. Here a frame is unpacked once and
 * kept as runs of the pixels there are, the units' shadow apart, in the
 * PSRAM arena no one else uses (1 MB, dx_malloc.c). When it is full it is
 * started over.
 *
 * RA/conquer.cpp CC_Draw_Shape asks Frank_Sprite_Draw first; what it does
 * not do (the predator effect, rotated and scaled shapes, very large ones)
 * goes the game's way. The pixels are the same either way
 * ("sprites check" on the console draws both and compares).
 *
 * This file's code is in SRAM (memmap_redalert.ld).
 */

#include "function.h"

#ifdef FRANK_RA_BOARD
#include "dx_platform.h"
#include "pico.h"

void Frank_Dirty_Rect(void *viewport, int x, int y, int w, int h); /* FRANK/dirty.cpp */

#define SHADOW LTGREEN      /* the index of the units' and buildings' shadow */
#define ARENA (1000 * 1024) /* of the arena's 1024 KB */
#define MAX_PIXELS 24000    /* larger ones are not kept */
#define NHASH 2048          /* a power of two */

/* a frame: this, then a 16-bit offset for each row, from the start; a row
 * is runs of {skip, count, pixels...}, {skip, 0x80 | count} for shadow, the
 * end at {0, 0} */
typedef struct {
    const void *data;
    uint32_t sum; /* what was at data: another shape may be loaded there later */
    uint16_t frame;
    int16_t next; /* in the hash chain, in 16-byte units: see at() */
    uint8_t w, h;
    uint16_t size16;
} sprite_t;

static uint8_t *arena;
static uint32_t used;
static uint16_t *table; /* arena offset / 16 + 1 */
static bool off_;
bool Frank_Sprites = true; /* "sprites off" on the console */
uint32_t Frank_Sprite_Stats[4]; /* drawn, unpacked, the game's way, started over */

/* the shapes in PSRAM may have gone (a theatre loaded: RA/display.cpp) */
void Frank_Sprites_Forget(void)
{
    used = 0;
    if (table) memset(table, 0, NHASH * sizeof(*table));
}

static bool start(void)
{
    if (off_) return false;
    arena = (uint8_t *)dx_persist_malloc(ARENA);
    table = (uint16_t *)calloc(NHASH, sizeof(*table));
    off_ = !arena || !table;
    if (off_) arena = NULL;
    return !off_;
}

static inline uint32_t checksum(const void *data, int frame)
{
    const uint32_t *h = (const uint32_t *)data; /* the header, and the frame's offsets */
    const uint32_t *o = (const uint32_t *)((const uint8_t *)data + 14 + frame * 8);
    struct __attribute__((packed)) u { uint32_t v; };
    return h[0] ^ h[1] * 3 ^ h[2] * 5 ^ ((const u *)o)->v * 7 ^ ((const u *)(o + 1))->v * 11;
}

/* unpacked and packed again as runs; NULL: not one for the cache */
static sprite_t *__in_flash() make(const void *data, int frame, int w, int h, uint32_t hash, uint32_t sum)
{
    if (w > 255 || h > 255 || w * h > MAX_PIXELS) return NULL;
    const uint8_t *px = (const uint8_t *)Build_Frame(data, (unsigned short)frame, _ShapeBuffer);
    if (!px) return NULL;
    /* the worst case: every other pixel, 3 bytes each */
    const uint32_t worst = sizeof(sprite_t) + h * 2 + h * (w * 3 / 2 + 6);
    if (used + worst > ARENA) {
        Frank_Sprites_Forget();
        Frank_Sprite_Stats[3]++;
    }
    sprite_t *s = (sprite_t *)(arena + used);
    s->data = data;
    s->sum = sum;
    s->frame = (uint16_t)frame;
    s->next = (int16_t)table[hash];
    s->w = (uint8_t)w;
    s->h = (uint8_t)h;
    uint16_t *rows = (uint16_t *)(s + 1);
    uint8_t *d = (uint8_t *)(rows + h);
    for (int y = 0; y < h; y++, px += w) {
        rows[y] = (uint16_t)(d - (uint8_t *)s);
        for (int x = 0, from = 0; x < w;) {
            if (!px[x]) {
                x++;
                continue;
            }
            const bool sh = px[x] == SHADOW;
            int n = 1;
            while (x + n < w && n < 127 && px[x + n] && (px[x + n] == SHADOW) == sh) n++;
            *d++ = (uint8_t)(x - from);
            *d++ = (uint8_t)(sh ? 0x80 | n : n);
            if (!sh) {
                memcpy(d, px + x, (size_t)n);
                d += n;
            }
            x += n;
            from = x;
        }
        *d++ = 0;
        *d++ = 0;
    }
    if (d - (uint8_t *)s > 65535) return NULL; /* the offsets would not hold it */
    table[hash] = (uint16_t)(used / 16 + 1);
    used = (used + (uint32_t)(d - (uint8_t *)s) + 15) & ~15u;
    Frank_Sprite_Stats[1]++;
    return s;
}

/* does this ghost table change only the shadow? The last two are remembered */
static bool shadow_only(const uint8_t *g)
{
    static const uint8_t *seen[2];
    static uint32_t sums[2];
    static bool only[2];
    static int turn;
    const uint32_t sum = *(const uint32_t *)g ^ *(const uint32_t *)(g + SHADOW) * 3 ^ *(const uint32_t *)(g + 128) * 5;
    for (int i = 0; i < 2; i++)
        if (seen[i] == g && sums[i] == sum) return only[i];
    bool yes = true;
    for (int i = 1; i < 256; i++)
        if (i != SHADOW && g[i] != 0xFF) yes = false;
    turn ^= 1;
    seen[turn] = g;
    sums[turn] = sum;
    only[turn] = yes;
    return yes;
}

struct __attribute__((packed)) Word { uint32_t v; };

static inline void run_plain(uint8_t *d, const uint8_t *s, int n)
{
    for (; n >= 4; n -= 4, d += 4, s += 4) ((Word *)d)->v = ((const Word *)s)->v;
    while (n-- > 0) *d++ = *s++;
}

static inline void run_remap(uint8_t *d, const uint8_t *s, int n, const uint8_t *map)
{
    for (; n >= 4; n -= 4, d += 4, s += 4) {
        const uint32_t v = ((const Word *)s)->v;
        ((Word *)d)->v = map[v & 255] | map[v >> 8 & 255] << 8 | map[v >> 16 & 255] << 16 | (uint32_t)map[v >> 24] << 24;
    }
    while (n-- > 0) *d++ = map[*s++];
}

/* any ghost table: each pixel asked */
static inline void run_ghost(uint8_t *d, const uint8_t *s, int n, const uint8_t *map, const uint8_t *g)
{
    while (n-- > 0) {
        uint8_t p = *s++;
        const uint8_t t = g[p];
        if (t != 0xFF) p = g[256 + (t << 8 | *d)];
        *d++ = map ? map[p] : p;
    }
}

static bool draw(const void *data, int frame, int x, int y, int w, int h, GraphicViewPortClass &dest, int flags,
                       const void *fading, const void *ghost)
{
    if (!Frank_Sprites || (flags & (SHAPE_PREDATOR | SHAPE_PARTIAL)) || (!arena && !start())) {
        Frank_Sprite_Stats[2]++;
        return false;
    }
    const uint32_t hash = ((uintptr_t)data >> 2 ^ (uintptr_t)data >> 13 ^ (uint32_t)frame * 37) & (NHASH - 1);
    const uint32_t sum = checksum(data, frame);
    sprite_t *s = NULL;
    for (uint32_t i = table[hash]; i; i = (uint16_t)s->next) {
        s = (sprite_t *)(arena + (i - 1) * 16);
        if (s->data == data && s->frame == frame && s->sum == sum) goto found;
    }
    s = make(data, frame, w, h, hash, sum);
    if (!s) {
        Frank_Sprite_Stats[2]++;
        return false;
    }
found:
    Frank_Sprite_Stats[0]++;
    if (flags & SHAPE_CENTER) {
        x -= w / 2;
        y -= h / 2;
    }
    const int dw = dest.Get_Width(), dh = dest.Get_Height();
    int y0 = y < 0 ? -y : 0, y1 = y + h > dh ? dh - y : h;
    if (y0 >= y1 || x >= dw || x + w <= 0) return true;
    Frank_Dirty_Rect(&dest, x, y + y0, w, y1 - y0);

    const uint8_t *map = flags & SHAPE_FADING ? (const uint8_t *)fading : NULL;
    const uint8_t *g = flags & SHAPE_GHOST ? (const uint8_t *)ghost : NULL;
    const bool simple = !g || shadow_only(g);
    /* what the shadow does to what is under it; without one it is a colour */
    const uint8_t *shade = g && g[SHADOW] != 0xFF ? g + 256 + (g[SHADOW] << 8) : NULL;
    const uint8_t shcol = map ? map[SHADOW] : SHADOW;
    const int pitch = dest.Get_XAdd() + dw + dest.Get_Pitch();
    uint8_t *line = (uint8_t *)dest.Get_Offset() + (y + y0) * pitch + x;
    const uint16_t *rows = (const uint16_t *)(s + 1);
    const bool inside = x >= 0 && x + w <= dw;
    for (int r = y0; r < y1; r++, line += pitch) {
        const uint8_t *p = (const uint8_t *)s + rows[r];
        uint8_t *d = line;
        int at = x;
        for (;;) {
            const int skip = p[0], c = p[1];
            if (!c) break;
            p += 2;
            d += skip;
            at += skip;
            int n = c & 0x7F, cut = 0; /* of its left */
            uint8_t *dd = d;
            int m = n;
            if (!inside) {
                if (at < 0) cut = -at;
                if (at + n > dw) m = dw - at;
                m -= cut;
                dd += cut;
            }
            if (c & 0x80) {
                if (m > 0) {
                    if (!shade) memset(dd, shcol, (size_t)m);
                    else if (map) for (int i = 0; i < m; i++) dd[i] = map[shade[dd[i]]];
                    else for (int i = 0; i < m; i++) dd[i] = shade[dd[i]];
                }
            } else {
                if (m > 0) {
                    if (!simple) run_ghost(dd, p + cut, m, map, g);
                    else if (map) run_remap(dd, p + cut, m, map);
                    else run_plain(dd, p + cut, m);
                }
                p += n;
            }
            d += n;
            at += n;
        }
    }
    return true;
}

/* "sprites check": every sprite drawn both ways, the pixels compared */
bool Frank_Sprite_Check;
uint32_t Frank_Sprite_Checked, Frank_Sprite_Wrong;

static bool check(const void *data, int frame, int x, int y, int w, int h, GraphicViewPortClass &dest, int flags,
                  const void *fading, const void *ghost)
{
    static uint8_t *before, *mine;
    if (!before) before = (uint8_t *)malloc(MAX_PIXELS);
    if (!mine) mine = (uint8_t *)malloc(MAX_PIXELS);
    int x0 = flags & SHAPE_CENTER ? x - w / 2 : x, y0 = flags & SHAPE_CENTER ? y - h / 2 : y;
    int x1 = MIN(x0 + w, dest.Get_Width()), y1 = MIN(y0 + h, dest.Get_Height());
    x0 = MAX(x0, 0);
    y0 = MAX(y0, 0);
    if (!before || !mine || x1 <= x0 || y1 <= y0 || w * h > MAX_PIXELS)
        return draw(data, frame, x, y, w, h, dest, flags, fading, ghost);
    const int pitch = dest.Get_XAdd() + dest.Get_Width() + dest.Get_Pitch(), n = x1 - x0;
    uint8_t *d = (uint8_t *)dest.Get_Offset() + y0 * pitch + x0;
    for (int r = 0; r < y1 - y0; r++) memcpy(before + r * n, d + r * pitch, n);
    if (!draw(data, frame, x, y, w, h, dest, flags, fading, ghost)) return false;
    for (int r = 0; r < y1 - y0; r++) {
        memcpy(mine + r * n, d + r * pitch, n);
        memcpy(d + r * pitch, before + r * n, n);
    }
    void *px = Build_Frame(data, (unsigned short)frame, _ShapeBuffer);
    flags |= SHAPE_TRANS;
    if ((flags & (SHAPE_GHOST | SHAPE_FADING)) == (SHAPE_GHOST | SHAPE_FADING))
        Buffer_Frame_To_Page(x, y, w, h, px, dest, flags, ghost, fading, 1, 0);
    else if (flags & SHAPE_FADING) Buffer_Frame_To_Page(x, y, w, h, px, dest, flags, fading, 1, 0);
    else Buffer_Frame_To_Page(x, y, w, h, px, dest, flags, ghost, 0);
    int bad = 0;
    for (int r = 0; r < y1 - y0; r++)
        for (int i = 0; i < n; i++) bad += mine[r * n + i] != d[r * pitch + i];
    Frank_Sprite_Checked++;
    if (bad && Frank_Sprite_Wrong++ < 5)
        printf("SPRITE WRONG: %d pixels of %p frame %d, %dx%d at %d,%d, flags %x\n", bad, data, frame, w, h, x, y, flags);
    return true;
}

/* true: drawn */
bool Frank_Sprite_Draw(const void *data, int frame, int x, int y, int w, int h, GraphicViewPortClass &dest, int flags,
                       const void *fading, const void *ghost)
{
    if (Frank_Sprite_Check) return check(data, frame, x, y, w, h, dest, flags, fading, ghost);
    return draw(data, frame, x, y, w, h, dest, flags, fading, ghost);
}
#endif
