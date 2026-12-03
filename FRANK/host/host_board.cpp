/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * FRANK/frank_board.h in the desktop build (SDLLIB): the same screens, for
 * trying them with the harness (FRANK/host/host_script.cpp).
 */

#include "frank_board.h"

#include <stdio.h>
#include <stdlib.h>

const char *Frank_Board_Label(void) { return "Desktop"; }
const char *Frank_Version(void) { return "host"; }

void Frank_Board_Clocks(unsigned *cpu, unsigned *psram, unsigned *flash) { *cpu = *psram = *flash = 0; }

const char *Frank_Sound_Output(void) { return "SDL"; }

/* the sound's output: the desktop has SDL's only */
void Frank_Audio_Set_Output(int o) { (void)o; }
int Frank_Audio_Output(void) { return 0; }
bool Frank_Audio_Has_I2S(void) { return false; }

void Frank_Restart(void)
{
    printf("restart asked for: the desktop build quits\n");
    exit(0);
}

/* the desktop: the splash cache as a file, for trying the welcome screen's
 * drawing (FRANK/ui/ra_splash.cpp) on the host */
void Frank_Splash_Store(const Frank_Splash_File *files, int n)
{
    FILE *f = fopen("splash.bin", "wb");
    if (!f) return;
    for (int i = 0; i < n; i++) {
        char name[16] = {};
        snprintf(name, sizeof(name), "%s", files[i].name);
        const unsigned long size = files[i].size;
        fwrite(name, 1, 16, f);
        fwrite(&size, 4, 1, f);
        fwrite(files[i].data, 1, size, f);
        printf("splash: %s %lu bytes\n", files[i].name, size);
    }
    fclose(f);
}

void Frank_Welcome_Title(void) {}
void Frank_Welcome_End(void) {}
