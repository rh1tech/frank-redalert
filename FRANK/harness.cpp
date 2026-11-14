/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The board's harness, on the USB CDC console (the console build: the
 * native USB is not a host there). Polled from Pico_Input_Update
 * (PICOLIB/input.cpp). Commands, as "~C command~":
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
 *   shot -                   the frame and palette over the console
 *                            (FRANK/tools/console.py shot)
 * Other "~X~" commands (~BOOT~, ~RST~) are the platform's (platform.c).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "dx_video.h"

extern "C" int platform_console_poll(void (*on_char)(int ch), void (*on_cmd)(const char *line));
extern "C" int cdc_xfer_command(const char *line);
extern "C" void dx_prof_start(int seconds); // platform/dx_prof.c
extern "C" void dx_prof_poll(void);
extern "C" int cdc_xfer_send_frame(const uint8_t *fb, const uint8_t (*pal)[4], int w, int h);
const uint8_t (*Frank_Palette(void))[4]; // FRANK/display_frank.cpp
void Frank_Fps_Report(void);
int Frank_Game_Command(const char *line); // FRANK/ra_cmds.cpp (the game's own)
void update_key_state(uint8_t code, bool state);       // PICOLIB/input.cpp
void update_mouse_state(int8_t x, int8_t y, bool left, bool right);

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

/* where the harness thinks the mouse is; PICOLIB moves it by deltas */
static int mx, my;
static bool left_down, right_down;

static void move_to(int x, int y)
{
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
    } else if (!strncmp(line, "shot", 4)) {
        cdc_xfer_send_frame(dx_video_front(), Frank_Palette(), DX_W, DX_H);
    } else if (sscanf(line, "prof %d", &x) == 1) {
        dx_prof_start(x);
    } else if (!strncmp(line, "flick", 5)) {
        dx_flk_on = strstr(line, "off") == NULL;
        printf("OK flick %d\n", dx_flk_on);
    } else if (!strcmp(line, "fps")) {
        Frank_Fps_Report();
    } else if (!strcmp(line, "where")) {
        printf("WHERE mouse %d %d\n", mx, my);
    } else if (!strncmp(line, "dirty", 5)) {
        extern void Frank_Dirty_Report(bool on);
        Frank_Dirty_Report(strstr(line, "off") == NULL);
    } else if (!Frank_Game_Command(line)) {
        printf("ERR %s\n", line);
    }
}

extern "C" void platform_watchdog_feed(void);

extern "C" void platform_boot_ok(void);

/* the game's input poll (often, in every wait loop too): the console, and
 * the boot guard's watchdog fed; ten seconds of it make the boot good */
void Frank_Console_Poll(void)
{
    static uint32_t polls;
    platform_watchdog_feed();
    dx_prof_poll();
    if (++polls == 2000) platform_boot_ok();
    platform_console_poll(nullptr, on_cmd);
}
