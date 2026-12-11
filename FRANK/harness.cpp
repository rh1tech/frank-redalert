/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The board's input and harness, polled from Pico_Input_Update
 * (PICOLIB/input.cpp): frank-sdk's keyboard and mouse (USB host, PS/2:
 * whatever the board and the build have; keys are HID usages, as the
 * game's are), and the console (USB CDC or UART, the board's) with its
 * commands, as "~C command~":
 *   key NAME [down|up|tap]   escape, return, space, tab, backspace, delete,
 *                            left/right/up/down, f1..f12, ctrl, shift, alt,
 *                            a..z, 0..9
 *   mouse X Y                move to X, Y (game pixels, 640x400)
 *   click X Y [l|r]          a button pressed and released there
 *   fps                      frames since the last "fps": average, worst,
 *                            the screen copies, the flicker check
 *   flick on|off             the exact flicker check (row hashes)
 *   dirty [off]              the rows each caller marked for the copy
 *                            since the last "dirty" (and go on counting)
 *   prof SECONDS             PC samples of core 0 (FRANK/tools/prof.py)
 *   settings                 F12: the board's settings dialog (in a mission)
 *   shot -                   the frame and palette over the console
 *                            (FRANK/tools/console.py shot; get, put, ls,
 *                            mkdir too: the USB console builds without a
 *                            USB host, RA_CDC_XFER)
 * Other "~X~" commands (~BOOT~, ~RST~, ~C help~...) are frank-sdk's.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "dx_video.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "ui/ra_cfg.h"

extern "C" int platform_console_poll(void (*on_char)(int ch), void (*on_cmd)(const char *line));
#ifdef RA_CDC_XFER
extern "C" int cdc_xfer_command(const char *line);
extern "C" int cdc_xfer_send_frame(const uint8_t *fb, const uint8_t (*pal)[4], int w, int h);
#else
static int cdc_xfer_command(const char *) { return 0; }
#endif
extern "C" void dx_prof_start(int seconds); // platform/dx_prof.c
extern "C" void dx_prof_poll(void);
const uint8_t (*Frank_Palette(void))[4]; // FRANK/display_frank.cpp
void Frank_Fps_Report(void);
int Frank_Game_Command(const char *line); // FRANK/ra_cmds.cpp (the game's own)
void update_key_state(uint8_t code, bool state);       // PICOLIB/input.cpp
void update_mouse_state(int8_t x, int8_t y, bool left, bool right);
void Frank_Mouse_Pos(int *x, int *y);                  // PICOLIB/input.cpp

/* the game's key codes are USB HID usages (SDLLIB/include/keyboard.h) */
static int key_code(const char *name)
{
    static const struct {
        const char *name;
        int code;
    } named[] = {
        {"return", 40}, {"enter", 40}, {"escape", 41}, {"esc", 41}, {"backspace", 42}, {"tab", 43}, {"space", 44},
        {"delete", 76}, {"right", 79}, {"left", 80}, {"down", 81}, {"up", 82}, {"home", 74}, {"end", 77},
        {"pageup", 75}, {"pagedown", 78}, {"ctrl", 224}, {"shift", 225}, {"alt", 226},
    };
    for (auto &n : named)
        if (!strcmp(name, n.name)) return n.code;
    if (name[0] >= 'a' && name[0] <= 'z' && !name[1]) return 4 + (name[0] - 'a');
    if (name[0] >= '1' && name[0] <= '9' && !name[1]) return 30 + (name[0] - '1');
    if (name[0] == '0' && !name[1]) return 39;
    if (name[0] == 'f' && name[1] >= '1' && name[1] <= '9') {
        int n = atoi(name + 1);
        if (n >= 1 && n <= 12) return 58 + n - 1;
    }
    return -1;
}

/* the mouse's buttons as the game last got them; PICOLIB moves the mouse
 * by deltas */
static bool left_down, right_down;

static void move_to(int x, int y)
{
    int mx, my;
    Frank_Mouse_Pos(&mx, &my);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > DISPLAY_WIDTH - 1) x = DISPLAY_WIDTH - 1;
    if (y > DISPLAY_HEIGHT - 1) y = DISPLAY_HEIGHT - 1;
    while (mx != x || my != y) {
        int dx = x - mx, dy = y - my;
        dx = dx > 127 ? 127 : dx < -127 ? -127 : dx;
        dy = dy > 127 ? 127 : dy < -127 ? -127 : dy;
        update_mouse_state((int8_t)dx, (int8_t)dy, left_down, right_down);
        mx += dx;
        my += dy;
    }
}

#define HID_F12 0x45

static void on_cmd(const char *line)
{
    char a[32] = "", b[16] = "";
    int x, y;
    if (cdc_xfer_command(line)) return; /* get/put/ls/shot over the console */
    if (sscanf(line, "key %31s %15s", a, b) >= 1) {
        int k = key_code(a);
        if (k < 0) {
            printf("ERR key %s\n", a);
            return;
        }
        if (strcmp(b, "up")) update_key_state((uint8_t)k, true);
        if (strcmp(b, "down")) update_key_state((uint8_t)k, false);
        printf("OK\n");
    } else if (sscanf(line, "mouse %d %d", &x, &y) == 2) {
        move_to(x, y);
        printf("OK\n");
    } else if (sscanf(line, "click %d %d %15s", &x, &y, b) >= 2) {
        move_to(x, y);
        bool right = b[0] == 'r';
        (right ? right_down : left_down) = true;
        update_mouse_state(0, 0, left_down, right_down);
        (right ? right_down : left_down) = false;
        update_mouse_state(0, 0, left_down, right_down);
        printf("OK\n");
#ifdef RA_CDC_XFER
    } else if (!strncmp(line, "shot", 4)) {
        cdc_xfer_send_frame(dx_video_front(), Frank_Palette(), DX_W, DX_H);
#endif
    } else if (!strncmp(line, "flick", 5)) {
        dx_flk_on = strstr(line, "off") == NULL;
        printf("OK flick %d\n", dx_flk_on);
    } else if (!strcmp(line, "settings")) {
        update_key_state(HID_F12, true); /* the game opens it (RA/conquer.cpp Keyboard_Process) */
        update_key_state(HID_F12, false);
        printf("OK settings\n");
    } else if (!strcmp(line, "fps")) {
        Frank_Fps_Report();
    } else if (!strcmp(line, "where")) {
        Frank_Mouse_Pos(&x, &y);
        printf("WHERE mouse %d %d\n", x, y);
    } else if (!strncmp(line, "dirty", 5)) {
        extern void Frank_Dirty_Report(bool on);
        Frank_Dirty_Report(strstr(line, "off") == NULL);
    } else if (!Frank_Game_Command(line)) {
        printf("ERR %s\n", line);
    }
}

void Frank_Input_Alive(void); // FRANK/display_frank.cpp

extern "C" void Frank_Cache_Report(void); // FRANK/flash_cache_frank.cpp

/* "prof SECONDS": ours (FRANK/tools/prof.py), in place of frank-sdk's */
static void cmd_prof(const char *args)
{
    dx_prof_start(atoi(args));
}

/* Pico_Input_Init: frank-sdk's USB host, PS/2 */
void Frank_Input_Init(void)
{
    frank_input_init();
    frank_console_add("prof", cmd_prof, "SECONDS sample core 0's PC (FRANK/tools/prof.py)");
    frank_console_add("cache", [](const char *) { Frank_Cache_Report(); }, "the MIX cache's entries, each CRC checked");
}

/* the keyboard and the mouse into the game (F12: the board's settings,
 * FRANK/ra_dialogs.cpp) */
static void input_poll(void)
{
    frank_input_poll();
    Frank_Audio_Dvi_Check(); /* DEL at power-on: the sound off HDMI */
    frank_key_t ev;
    while (frank_input_key(&ev)) update_key_state(ev.key, ev.down);
    int dx, dy, wheel;
    uint8_t buttons;
    if (frank_input_mouse(&dx, &dy, &wheel, &buttons)) {
        /* the settings: the speed in tenths (the fractions kept), up and
         * down swapped, the buttons swapped */
        static int rx, ry;
        if (ra_cfg.mouse_invert) dy = -dy;
        rx += dx * ra_cfg.mouse_speed;
        ry += dy * ra_cfg.mouse_speed;
        dx = rx / 10;
        dy = ry / 10;
        rx -= dx * 10;
        ry -= dy * 10;
        if (ra_cfg.mouse_swap) buttons = (uint8_t)((buttons & ~3u) | (buttons & 1) << 1 | (buttons & 2) >> 1);
        const bool l = buttons & 1, r = buttons & 2;
        do { /* PICOLIB takes 8-bit steps */
            const int sx = dx > 127 ? 127 : dx < -127 ? -127 : dx;
            const int sy = dy > 127 ? 127 : dy < -127 ? -127 : dy;
            update_mouse_state((int8_t)sx, (int8_t)sy, l, r);
            dx -= sx;
            dy -= sy;
        } while (dx || dy);
        left_down = l;
        right_down = r;
    }
}

/* the game's input poll (often, in every wait loop too): the keyboard, the
 * mouse, the console */
void Frank_Console_Poll(void)
{
    Frank_Input_Alive();
    input_poll();
    dx_prof_poll();
    platform_console_poll(nullptr, on_cmd);
}
