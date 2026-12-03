/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The game's side of the welcome screen (RA/init.cpp Init_Game): once its
 * bootstrap archives are open, the title art and the fonts go to the
 * splash cache (FRANK/frank_board.h), and the welcome screen takes them up
 * for the rest of the loading.
 */

#include "function.h"
#include "frank_board.h"

static const char *const splash_files[] = {"TITLE.PCX", "12METFNT.FNT", "8POINT.FNT", "GRAD6FNT.FNT"};
#define NSPLASH (int)(sizeof(splash_files) / sizeof(splash_files[0]))

void Frank_Title_Hook(void)
{
    Frank_Splash_File f[NSPLASH];
    char *buf[NSPLASH] = {};
    int n = 0;
    for (int i = 0; i < NSPLASH; i++) {
        CCFileClass file(splash_files[i]);
        const long size = file.Is_Available() ? file.Size() : 0;
        if (size <= 0) continue;
        buf[i] = new char[size];
        if (!buf[i] || file.Read(buf[i], size) != size) continue;
        f[n].name = splash_files[i];
        f[n].data = buf[i];
        f[n].size = (unsigned long)size;
        n++;
    }
    if (n == NSPLASH) Frank_Splash_Store(f, n);
    for (int i = 0; i < NSPLASH; i++) delete[] buf[i];
    Frank_Welcome_Title();
}
