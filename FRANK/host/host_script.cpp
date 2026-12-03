/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The host build's harness (SDLLIB): RA_SCRIPT=file plays lines of
 * "MS COMMAND" (MS from the start, or "+MS" after the previous step):
 *   key NAME [down|up|tap]   an SDL key (SDL_GetKeyFromName names)
 *   mouse X Y                move to X, Y (game pixels)
 *   click X Y [l|r]          press and release a button there
 *   shot FILE.ppm            the game's 8-bit screen, as a PPM
 *   quit
 * Run from the SDL event loop (SDLLIB/window.cpp).
 */

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *script;
static bool opened, done;
static char line[256];
static Uint32 due, last;
static SDL_Surface *screen; /* the visible page's 8-bit surface */

void Frank_Host_Set_Screen(void *surface) { screen = (SDL_Surface *)surface; }

static bool read_next(void)
{
    while (fgets(line, sizeof(line), script)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == 0) continue;
        bool rel = *p == '+';
        Uint32 ms = (Uint32)strtoul(rel ? p + 1 : p, &p, 10);
        while (*p == ' ') p++;
        memmove(line, p, strlen(p) + 1);
        line[strcspn(line, "\r\n")] = 0;
        due = rel ? last + ms : ms;
        return true;
    }
    return false;
}

static void push_key(SDL_Keycode k, bool down)
{
    SDL_Event e = {};
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.key.keysym.sym = k;
    e.key.keysym.scancode = SDL_GetScancodeFromKey(k);
    SDL_PushEvent(&e);
}

static void push_motion(int x, int y)
{
    SDL_Event e = {};
    e.type = SDL_MOUSEMOTION;
    e.motion.x = x;
    e.motion.y = y;
    SDL_WarpMouseInWindow(NULL, x, y);
    SDL_PushEvent(&e);
}

static void push_button(int x, int y, int b, bool down)
{
    SDL_Event e = {};
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.button = (Uint8)b;
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.button.clicks = 1;
    e.button.x = x;
    e.button.y = y;
    SDL_PushEvent(&e);
}

static void save_shot(const char *path)
{
    if (!screen) {
        printf("ERR no screen\n");
        return;
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        printf("ERR %s\n", path);
        return;
    }
    SDL_LockSurface(screen);
    const SDL_Color *pal = screen->format->palette->colors;
    fprintf(f, "P6\n%d %d\n255\n", screen->w, screen->h);
    for (int y = 0; y < screen->h; y++) {
        const Uint8 *row = (const Uint8 *)screen->pixels + y * screen->pitch;
        for (int x = 0; x < screen->w; x++) {
            const SDL_Color c = pal[row[x]];
            fputc(c.r, f);
            fputc(c.g, f);
            fputc(c.b, f);
        }
    }
    SDL_UnlockSurface(screen);
    fclose(f);
    printf("saved %s\n", path);
}

static void run(const char *cmd)
{
    char a[256] = "", b[16] = "";
    int x, y;
    printf("[%6u ms] %s\n", SDL_GetTicks(), cmd);
    if (sscanf(cmd, "key %255s %15s", a, b) >= 1) {
        SDL_Keycode k = SDL_GetKeyFromName(a);
        if (k == SDLK_UNKNOWN) {
            printf("ERR key %s\n", a);
            return;
        }
        if (strcmp(b, "up")) push_key(k, true);
        if (strcmp(b, "down")) push_key(k, false);
    } else if (sscanf(cmd, "mouse %d %d", &x, &y) == 2) {
        push_motion(x, y);
    } else if (sscanf(cmd, "click %d %d %15s", &x, &y, b) >= 2) {
        int btn = b[0] == 'r' ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
        push_motion(x, y);
        push_button(x, y, btn, true);
        push_button(x, y, btn, false);
    } else if (sscanf(cmd, "shot %255s", a) == 1) {
        save_shot(a);
    } else if (!strcmp(cmd, "quit")) {
        exit(0);
    } else {
        extern int Frank_Game_Command(const char *line); /* FRANK/ra_cmds.cpp: the game's own (cell, stamp, ...) */
        if (!Frank_Game_Command(cmd)) printf("ERR %s\n", cmd);
    }
    fflush(stdout);
}

extern bool GameInFocus; /* RA/globals.cpp: the game pauses without it */

void Frank_Host_Script_Poll(void)
{
    if (!opened) {
        opened = true;
        const char *path = getenv("RA_SCRIPT");
        if (path) script = fopen(path, "r");
        done = !script || !read_next();
    }
    if (script) GameInFocus = true; /* scripted runs: the window may be behind others */
    while (!done && SDL_GetTicks() >= due) {
        last = due;
        run(line);
        done = !read_next();
    }
}
