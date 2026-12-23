/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The welcome screen: from the board's start until the game's intro. In
 * the game's own look: its title page (TITLE.PCX) with the boot's lines,
 * the flash cache's progress and what is wrong (no card, no data) in its
 * fonts, inside the page's empty panel where the game later puts its main
 * menu. The art and the fonts come from the splash cache (ra_splash.h): a
 * copy kept in flash since the game last ran, so even "no card" is shown
 * this way. Only a board that has never run the game shows the plain
 * fallback (the 6x8 font, ra_ui.h) until the game's archives are open.
 *
 * The game's palettes are held back while the screen is up
 * (FRANK/display_frank.cpp): the loading sets a black one long before the
 * intro.
 */

#include "ra_welcome.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/stdlib.h"

#include "dx_video.h"
#include "ff.h"
#include "frank/storage.h"
#include "frank_board.h"
#include "ra_splash.h"
#include "ra_ui.h"

extern "C" void platform_watchdog_feed(void);
extern "C" int platform_console_poll(void (*on_char)(int ch), void (*on_cmd)(const char *line));
#ifdef RA_CDC_XFER
extern "C" int cdc_xfer_command(const char *line);
extern "C" int cdc_xfer_send_frame(const uint8_t *fb, const uint8_t (*pal)[4], int w, int h);
#endif
const uint8_t *ra_splash_location(void); /* ra_splash_store.cpp: the cache in flash */
const uint8_t (*Frank_Palette(void))[4]; /* FRANK/display_frank.cpp: the game's (held back while the welcome is up) */

#define LOG_LINES 10
#define LOG_CHARS 48

static bool active, art;
static char log_text[LOG_LINES][LOG_CHARS + 1];
static uint8_t log_colour[LOG_LINES];
static int log_n;
static const char *err_title, *err_hint1, *err_hint2;
static char prog_label[48];
static uint32_t prog_done, prog_total;
static uint32_t last_tick, last_bar;
static uint32_t shown_ms; /* when the title page went up */

/* the title page stays at least this long before the intro (on a warm
 * boot the loading behind it takes less) */
#define WELCOME_MIN_MS 5000

bool welcome_active(void) { return active; }

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

/* ======== the game's look: the title page ======== */

#define ART_Y 40   /* the page's 640x400 in the 640x480 frame */
#define PX0 172    /* the page's empty panel, in the frame */
#define PX1 469
#define PY0 186
#define PY1 400
#define PCX ((PX0 + PX1) / 2)

static uint8_t *art_buf;          /* the page as decoded (PSRAM): what text is drawn over */
static uint8_t art_pal[768];
static const uint8_t *f_grad, *f_8pt;
/* the fonts' 16 colours (SDLLIB/drawbuff.cpp Buffer_Print; the palette of
 * RA/dialog.cpp Simple_Text_Print: 1 the text, 2 and 3 its shadow, 4..15
 * the gradient fonts' ramp) */
static uint8_t x_text[16], x_dim[16], x_gold[16], x_red[16], x_redlo[16];
static uint8_t c_black, c_bar_edge, c_bar_fill, c_bar_hi, c_bar_bg;

static void xlat_make(uint8_t *x, uint32_t text, uint32_t top, uint32_t bottom)
{
    memset(x, 0, 16);
    x[1] = pal_nearest(art_pal, text);
    x[2] = x[3] = c_black;
    for (int i = 4; i < 16; i++) { /* the ramp: 15 at the top */
        const int t = 15 - i;      /* 0..11 */
        const int r = (int)(((top >> 16) & 255) * (11 - t) + ((bottom >> 16) & 255) * t) / 11;
        const int g = (int)(((top >> 8) & 255) * (11 - t) + ((bottom >> 8) & 255) * t) / 11;
        const int b = (int)((top & 255) * (11 - t) + (bottom & 255) * t) / 11;
        x[i] = pal_nearest(art_pal, (uint32_t)(r << 16 | g << 8 | b));
    }
}

static bool art_start(void)
{
    if (!splash_open(ra_splash_location())) return false;
    uint32_t size;
    const uint8_t *pcx = splash_file("TITLE.PCX", &size);
    f_grad = splash_file("GRAD6FNT.FNT", NULL);
    f_8pt = splash_file("8POINT.FNT", NULL);
    if (!pcx || !f_grad || !f_8pt) return false;
    if (!art_buf) art_buf = (uint8_t *)malloc(DX_W * 400);
    if (!art_buf || !pcx_decode(pcx, size, art_buf, DX_W, DX_W, 400, art_pal)) return false;
    c_black = pal_nearest(art_pal, 0x000000);
    xlat_make(x_text, 0xE6E2C4, 0, 0);
    xlat_make(x_dim, 0x8C887C, 0, 0);
    xlat_make(x_gold, 0xF8E070, 0xFFF4B0, 0xC06818);
    xlat_make(x_red, 0xFF4030, 0xFFA890, 0xA00C04);
    xlat_make(x_redlo, 0x901008, 0xC04030, 0x500402);
    c_bar_edge = pal_nearest(art_pal, 0xE02818);
    c_bar_fill = pal_nearest(art_pal, 0xB01008);
    c_bar_hi = pal_nearest(art_pal, 0xFF5838);
    c_bar_bg = pal_nearest(art_pal, 0x200404);
    return true;
}

/* the page put back over [x0, x1) x [y0, y1) of the frame (the black above
 * and under it as it is) */
static void art_restore(int x0, int y0, int x1, int y1)
{
    uint8_t *fb = dx_video_front();
    for (int y = y0; y < y1; y++) {
        if (y < ART_Y || y >= ART_Y + 400) memset(fb + y * DX_W + x0, 0, (size_t)(x1 - x0));
        else memcpy(fb + y * DX_W + x0, art_buf + (y - ART_Y) * DX_W + x0, (size_t)(x1 - x0));
    }
}

static int text(const uint8_t *font, int xspace, int x, int y, const char *s, const uint8_t *x16)
{
    return fnt_draw(dx_video_front(), DX_W, DX_W, DX_H, font, xspace, x, y, s, x16);
}

static void text_c(const uint8_t *font, int xspace, int cx, int y, const char *s, const uint8_t *x16)
{
    text(font, xspace, cx - fnt_width(font, xspace, s) / 2, y, s, x16);
}

/* the gradient font twice the size: the error's title */
static void text_big_c(int cx, int y, const char *s, const uint8_t *x16)
{
    static uint8_t tmp[20 * 300];
    const int w = fnt_width(f_grad, 0, s);
    if (w > 300) return;
    memset(tmp, 0, sizeof(tmp));
    fnt_draw(tmp, 300, 300, 20, f_grad, 0, 0, 0, s, x16);
    uint8_t *fb = dx_video_front();
    const int x0 = cx - w;
    for (int r = 0; r < 20; r++)
        for (int c = 0; c < w; c++) {
            const uint8_t v = tmp[r * 300 + c];
            if (!v) continue;
            for (int dy = 0; dy < 2; dy++)
                for (int dx = 0; dx < 2; dx++) {
                    const int px = x0 + 2 * c + dx, py = y + 2 * r + dy;
                    if ((unsigned)px < DX_W && (unsigned)py < DX_H) fb[py * DX_W + px] = v;
                }
        }
}

static const uint8_t *log_xlat(int c)
{
    switch (c) {
    case WELCOME_DIM: return x_dim;
    case WELCOME_GOLD: return x_gold;
    case WELCOME_RED: return x_red;
    default: return x_text;
    }
}

#define LINE_H 14
#define LOG_Y (PY0 + 30)
#define BAR_Y (PY1 - 26)
#define ERR_BLINK_MS 600

static bool blink_on(void) { return (now_ms() / ERR_BLINK_MS) & 1; }

static void art_error_title(void)
{
    art_restore(PX0, PY0 + 20, PX1, PY0 + 60);
    text_big_c(PCX, PY0 + 22, err_title, blink_on() ? x_red : x_redlo);
}

static void art_progress(void)
{
    art_restore(PX0, BAR_Y - 16, PX1, BAR_Y + 14);
    if (!prog_total || prog_done >= prog_total || err_title) return;
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)((uint64_t)prog_done * 100 / prog_total));
    text(f_8pt, -1, PX0 + 8, BAR_Y - 15, prog_label, x_text);
    const int tw = fnt_width(f_8pt, -1, pct);
    text(f_8pt, -1, PX1 - 8 - tw, BAR_Y - 15, pct, x_gold);
    /* a bar in the game's dialog red: an edge, a dark well, the fill lit on top */
    uint8_t *fb = dx_video_front();
    const int x0 = PX0 + 8, x1 = PX1 - 8, y0 = BAR_Y, y1 = BAR_Y + 10;
    const int fill = (int)((uint64_t)(x1 - x0 - 2) * prog_done / prog_total);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            const bool edge = y == y0 || y == y1 - 1 || x == x0 || x == x1 - 1;
            const bool in = x - x0 - 1 < fill;
            fb[y * DX_W + x] = edge ? c_bar_edge : in ? (y == y0 + 1 ? c_bar_hi : c_bar_fill) : c_bar_bg;
        }
}

static void art_panel(void)
{
    art_restore(PX0, PY0, PX1, PY1);
    if (err_title) {
        art_error_title();
        const int y = PY0 + 74;
        if (err_hint1) text_c(f_8pt, -1, PCX, y, err_hint1, x_text);
        if (err_hint2) text_c(f_8pt, -1, PCX, y + LINE_H, err_hint2, x_text);
        text_c(f_8pt, -1, PCX, y + 3 * LINE_H, "The board looks again every few seconds.", x_dim);
        return;
    }
    char cap[48];
    snprintf(cap, sizeof(cap), "frank-redalert %s", Frank_Version());
    text_c(f_grad, 0, PCX, PY0 + 2, cap, x_gold);
    const int max = (BAR_Y - 18 - LOG_Y) / LINE_H;
    const int first = log_n > max ? log_n - max : 0;
    for (int i = first; i < log_n; i++)
        text(f_8pt, -1, PX0 + 8, LOG_Y + (i - first) * LINE_H, log_text[i % LOG_LINES],
             log_xlat(log_colour[i % LOG_LINES]));
    art_progress();
}

static void art_footer(void)
{
    char buf[96];
    unsigned cpu, psram, flash;
    Frank_Board_Clocks(&cpu, &psram, &flash);
    if (cpu)
        snprintf(buf, sizeof(buf), "%s  -  CPU %u MHz  -  PSRAM %u MHz  -  FLASH %u MHz", Frank_Board_Label(), cpu,
                 psram, flash);
    else
        snprintf(buf, sizeof(buf), "%s", Frank_Board_Label());
    art_restore(0, ART_Y + 400, DX_W, DX_H);
    text_c(f_8pt, -1, DX_W / 2, ART_Y + 404, buf, x_dim);
    text_c(f_8pt, -1, DX_W / 2, ART_Y + 420, "F12: settings  -  Port (c) 2026 Mikhail Matveev  -  github.com/rh1tech/frank-redalert",
           x_dim);
}

static void art_all(void)
{
    if (!shown_ms) shown_ms = now_ms();
    art_restore(0, 0, DX_W, DX_H);
    art_panel();
    art_footer();
    dx_video_set_palette(art_pal, 3);
}

/* ======== the plain fallback: no splash cache yet (the first boot) ======== */

#define PL_PANEL_Y0 70
#define PL_PANEL_Y1 190
#define PL_BAR_Y 196

static void plain_panel(void)
{
    ui_fill(16, PL_PANEL_Y0, UI_W - 32, PL_PANEL_Y1 - PL_PANEL_Y0, U_WELL);
    ui_bevel(16, PL_PANEL_Y0, UI_W - 32, PL_PANEL_Y1 - PL_PANEL_Y0, false, U_LT, U_DK);
    if (err_title) {
        ui_text_center(0, UI_W, PL_PANEL_Y0 + 14, err_title, U_SEL_LT);
        if (err_hint1) ui_text_center(0, UI_W, PL_PANEL_Y0 + 34, err_hint1, U_TEXT);
        if (err_hint2) ui_text_center(0, UI_W, PL_PANEL_Y0 + 45, err_hint2, U_TEXT);
        ui_text_center(0, UI_W, PL_PANEL_Y0 + 64, "The board looks again every few seconds.", U_DIM);
        return;
    }
    static const uint8_t col[] = {U_TEXT, U_DIM, U_GOLD, U_SEL_LT};
    const int max = (PL_PANEL_Y1 - PL_PANEL_Y0 - 8) / 10;
    const int first = log_n > max ? log_n - max : 0;
    for (int i = first; i < log_n; i++)
        ui_text(22, PL_PANEL_Y0 + 5 + (i - first) * 10, log_text[i % LOG_LINES], col[log_colour[i % LOG_LINES] & 3]);
}

static void plain_progress(void)
{
    ui_fill(16, PL_BAR_Y, UI_W - 32, 10, U_BG);
    if (prog_total && prog_done < prog_total) {
        char pct[8];
        snprintf(pct, sizeof(pct), "%u%%", (unsigned)((uint64_t)prog_done * 100 / prog_total));
        ui_text_n(16, PL_BAR_Y + 1, prog_label, 26, U_TEXT);
        const int bx0 = 180, bx1 = UI_W - 16 - 30;
        ui_fill(bx0, PL_BAR_Y, bx1 - bx0, 9, U_WELL);
        ui_bevel(bx0, PL_BAR_Y, bx1 - bx0, 9, false, U_LT, U_DK);
        ui_fill(bx0 + 1, PL_BAR_Y + 1, (int)((uint64_t)(bx1 - bx0 - 2) * prog_done / prog_total), 7, U_SEL);
        ui_text_right(UI_W - 16, PL_BAR_Y + 1, pct, U_GOLD);
    }
}

static void plain_all(void)
{
    char buf[64];
    ui_clear(U_BG);
    ui_text_center(0, UI_W, 24, "COMMAND & CONQUER", U_DIM);
    ui_text_center(0, UI_W, 38, "R E D   A L E R T", U_SEL_LT);
    snprintf(buf, sizeof(buf), "frank-redalert %s for RP2350", Frank_Version());
    ui_text_center(0, UI_W, 52, buf, U_GOLD);
    plain_panel();
    plain_progress();
    unsigned cpu, psram, flash;
    Frank_Board_Clocks(&cpu, &psram, &flash);
    snprintf(buf, sizeof(buf), "%s  CPU %u  PSRAM %u  FLASH %u MHz", Frank_Board_Label(), cpu, psram, flash);
    ui_text_center(0, UI_W, 214, buf, U_DIM);
    ui_text_center(0, UI_W, 225, "github.com/rh1tech/frank-redalert", U_DIM);
    static uint8_t pal[256][4];
    for (int i = 0; i < 16; i++) {
        pal[UI_PAL_FIRST + i][0] = (uint8_t)(ui_rgb[i] >> 16);
        pal[UI_PAL_FIRST + i][1] = (uint8_t)(ui_rgb[i] >> 8);
        pal[UI_PAL_FIRST + i][2] = (uint8_t)ui_rgb[i];
    }
    dx_video_set_palette(&pal[0][0], 4);
    ui_present();
}

/* ======== the screen ======== */

static void redraw_panel(void)
{
    if (art) {
        art_panel();
    } else {
        plain_panel();
        ui_present_rows(PL_PANEL_Y0, PL_PANEL_Y1);
    }
}

void welcome_init(void)
{
    active = true;
    art = art_start();
    if (art) art_all();
    else if (ui_begin()) plain_all();
}

/* the game's archives are open: the art may be there now (the first boot
 * stored it a moment ago), and the loading cleared the screen */
void Frank_Welcome_Title(void)
{
    if (!active) return;
    if (!art && art_start()) {
        art = true;
        ui_end();
    }
    if (art) art_all();
    else plain_all();
}

static void boot_cmd(const char *line);

/* the intro starts: the title page first stays its minimum time (the
 * console answered meanwhile: "shot" takes the welcome screen) */
void Frank_Welcome_End(void)
{
    while (active && art && now_ms() - shown_ms < WELCOME_MIN_MS) {
        platform_watchdog_feed();
        platform_console_poll(NULL, boot_cmd);
        welcome_tick();
        sleep_ms(10);
    }
    welcome_end();
}

void welcome_tick(void)
{
    if (!active || !art || !err_title) return;
    const uint32_t now = now_ms();
    if (now / ERR_BLINK_MS == last_tick / ERR_BLINK_MS) return;
    last_tick = now;
    art_error_title();
}

void welcome_log(int colour, const char *fmt, ...)
{
    char line[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    printf("%s\n", line);
    if (!active) return;
    snprintf(log_text[log_n % LOG_LINES], LOG_CHARS + 1, "%s", line);
    log_colour[log_n % LOG_LINES] = (uint8_t)colour;
    log_n++;
    if (!err_title) redraw_panel();
}

void welcome_error(const char *title, const char *hint1, const char *hint2)
{
    printf("%s: %s %s\n", title, hint1 ? hint1 : "", hint2 ? hint2 : "");
    if (!active) return;
    err_title = title;
    err_hint1 = hint1;
    err_hint2 = hint2;
    redraw_panel();
}

void welcome_error_clear(void)
{
    if (!err_title) return;
    err_title = NULL;
    if (active) redraw_panel();
}

/* ======== after the welcome: the game's own screens ========
 * The game caches more archives into flash behind its "Please Stand By"
 * (Init_Bulk_Data) and the first time a map's theatre is loaded: a bar under
 * that text, in the splash cache's font and the colours nearest to them in
 * the game's palette, the frame's rows under it put back when it is done. */

#define OV_X0 190
#define OV_X1 450
#define OV_Y 306 /* the frame: under the title page's "Please Stand By" */
#define OV_H 30

static uint8_t *ov_save;
static uint8_t ov_text[16], ov_gold[16], ov_edge, ov_fill, ov_hi, ov_bg;
static const uint8_t *ov_font;

static void overlay_progress(const char *label, uint32_t done, uint32_t total)
{
    uint8_t *fb = dx_video_front();
    if (done >= total) { /* done: the screen as it was */
        if (ov_save) {
            memcpy(fb + OV_Y * DX_W, ov_save, (size_t)OV_H * DX_W);
            free(ov_save);
            ov_save = NULL;
        }
        return;
    }
    if (!ov_save) {
        if (!splash_ready() && !splash_open(ra_splash_location())) return;
        ov_font = splash_file("8POINT.FNT", NULL);
        if (!ov_font) return;
        ov_save = (uint8_t *)malloc((size_t)OV_H * DX_W);
        if (!ov_save) return;
        memcpy(ov_save, fb + OV_Y * DX_W, (size_t)OV_H * DX_W);
        /* the game's palette as it is now */
        static uint8_t pal[768];
        const uint8_t (*g)[4] = Frank_Palette();
        for (int i = 0; i < 256; i++) memcpy(pal + 3 * i, g[i], 3);
        memset(ov_text, 0, 16);
        memset(ov_gold, 0, 16);
        ov_text[1] = pal_nearest(pal, 0xE6E2C4);
        ov_gold[1] = pal_nearest(pal, 0xF8E070);
        ov_text[2] = ov_text[3] = ov_gold[2] = ov_gold[3] = pal_nearest(pal, 0x000000);
        ov_edge = pal_nearest(pal, 0xE02818);
        ov_fill = pal_nearest(pal, 0xB01008);
        ov_hi = pal_nearest(pal, 0xFF5838);
        ov_bg = pal_nearest(pal, 0x200404);
    }
    memcpy(fb + OV_Y * DX_W, ov_save, (size_t)OV_H * DX_W);
    char pct[8];
    snprintf(pct, sizeof(pct), "%u%%", (unsigned)((uint64_t)done * 100 / total));
    fnt_draw(fb, DX_W, DX_W, DX_H, ov_font, -1, OV_X0, OV_Y, label, ov_text);
    fnt_draw(fb, DX_W, DX_W, DX_H, ov_font, -1, OV_X1 - fnt_width(ov_font, -1, pct), OV_Y, pct, ov_gold);
    const int y0 = OV_Y + 16, y1 = y0 + 10;
    const int fill = (int)((uint64_t)(OV_X1 - OV_X0 - 2) * done / total);
    for (int y = y0; y < y1; y++)
        for (int x = OV_X0; x < OV_X1; x++) {
            const bool edge = y == y0 || y == y1 - 1 || x == OV_X0 || x == OV_X1 - 1;
            fb[y * DX_W + x] = edge ? ov_edge : x - OV_X0 - 1 < fill ? (y == y0 + 1 ? ov_hi : ov_fill) : ov_bg;
        }
}

void welcome_progress(const char *label, uint32_t done, uint32_t total)
{
    if (!active) {
        const uint32_t now = now_ms();
        if (done < total && ov_save && now - last_bar < 100) return;
        last_bar = now;
        overlay_progress(label, done, total);
        return;
    }
    const uint32_t now = now_ms();
    const bool end = done >= total;
    if (!end && now - last_bar < 100) return;
    last_bar = now;
    snprintf(prog_label, sizeof(prog_label), "%s", label);
    prog_done = done;
    prog_total = total;
    if (art) {
        art_progress();
    } else {
        plain_progress();
        ui_present_rows(PL_BAR_Y, PL_BAR_Y + 10);
    }
}


void welcome_end(void)
{
    if (!active) return;
    active = false;
    memset(dx_video_front(), 0, DX_W * DX_H);
    dx_video_set_palette(&Frank_Palette()[0][0], 4);
    ui_end();
    free(art_buf);
    art_buf = NULL;
}

/* ======== the boot's waits ======== */

/* the console while the game is not up yet: files over it (to put the
 * game's data on the card) */
static void boot_cmd(const char *line)
{
#ifdef RA_CDC_XFER
    if (cdc_xfer_command(line)) return;
    if (!strncmp(line, "shot", 4) && art) { /* the welcome screen, exactly */
        static uint8_t pal[256][4];
        for (int i = 0; i < 256; i++) memcpy(pal[i], art_pal + 3 * i, 3);
        cdc_xfer_send_frame(dx_video_front(), pal, DX_W, DX_H);
        return;
    }
#endif
    printf("ERR %s (the game is not running yet)\n", line);
}

static bool have(const char *path, FSIZE_t *size)
{
    FILINFO fi;
    if (f_stat(path, &fi) != FR_OK) return false;
    *size = fi.fsize;
    return true;
}

void welcome_wait_for_data(void)
{
    static const char *const files[] = {"/CnCRA/REDALERT.MIX", "/CnCRA/MAIN.MIX"};
    FSIZE_t size[2] = {0, 0};
    for (bool first = true;; first = false) {
        const bool card = frank_sd_mount() == FR_OK;
        const bool data = card && have(files[0], &size[0]) && have(files[1], &size[1]);
        if (data) break;
        if (!card)
            welcome_error("NO SD CARD", "Insert a FAT32 or exFAT microSD card",
                          "with REDALERT.MIX and MAIN.MIX in /CnCRA/");
        else
            welcome_error("NO GAME DATA", "Copy REDALERT.MIX and MAIN.MIX from",
                          "a Red Alert CD to /CnCRA/ on the card");
        if (first) welcome_log(WELCOME_RED, card ? "SD card: no game data in /CnCRA/" : "SD card: none");
        for (int i = 0; i < 100; i++) {
            platform_watchdog_feed();
            platform_console_poll(NULL, boot_cmd);
            welcome_tick();
            sleep_ms(10);
        }
    }
    welcome_error_clear();
    welcome_log(WELCOME_TEXT, "SD card (%s): game data found", frank_sd_driver());
    welcome_log(WELCOME_DIM, "  REDALERT.MIX %lu KB, MAIN.MIX %lu KB", (unsigned long)(size[0] / 1024),
                (unsigned long)(size[1] / 1024));
}

/* FRANK/flash_cache_frank.cpp: an archive copied into the flash cache (the
 * first boot, a map's theatre the first time): a line in the welcome's log
 * and its bar, or the bar over the game's own screen once the welcome is
 * gone */
void Frank_Cache_Progress(const char *what, uint32_t done, uint32_t total)
{
    static const char *last;
    if (what != last && done == 0)
        welcome_log(WELCOME_TEXT, "Copying %s to flash (%lu KB)", what, (unsigned long)(total / 1024));
    last = what;
    char label[48];
    snprintf(label, sizeof(label), "Copying %s to flash", what);
    welcome_progress(label, done, total);
}
