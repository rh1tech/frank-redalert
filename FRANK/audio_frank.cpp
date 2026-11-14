/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * PICOLIB's audio driver interface (PICOLIB/driver/audio.h) on the FRANK
 * M2, sound over HDMI: the game's mix (audio_callback, PICOLIB/audio.cpp:
 * 22050 Hz mono) is pulled by a timer on core 0 into an SRAM ring, kept
 * AHEAD samples past the playback; the HSTX interrupt on core 1 takes one
 * sample per audio frame (the data islands interpolate 22050 to 44100,
 * HSTX_AUDIO_SRC_DIV=2) and never waits on PSRAM. The AUDIO=I2S build uses
 * upstream's PICOLIB/driver/audio_i2s.cpp instead (the DAC); only the
 * report is here then.
 */

#include "pico/stdlib.h"
#include "hardware/sync.h"

#include <stdio.h>

#include "driver/audio.h"

#ifdef FRANK_AUDIO_I2S
void Frank_Audio_Report(void) { printf("AUDIO I2S DAC\n"); }
#else
extern "C" {
#include "hstx_data_island_queue.h"
}

#define RING 2048   /* samples, power of 2: 93 ms */
#define AHEAD 1024  /* mixed ahead of the playback: 46 ms */
#define CHUNK 256

static int16_t ring[RING];
static volatile uint32_t play_pos; /* the next sample out (core 1) */
static volatile uint32_t mix_pos;  /* samples before it are in the ring */
static repeating_timer_t timer;
static bool started;
static volatile uint32_t underruns; /* samples asked for and not there (silence) */

/* core 1, the HSTX interrupt: the next frame (stereo), or silence */
static uint32_t __not_in_flash_func(hdmi_source)(void)
{
    uint32_t p = play_pos;
    if ((int32_t)(mix_pos - p) <= 0) {
        underruns++;
        return 0;
    }
    play_pos = p + 1;
    uint16_t s = (uint16_t)ring[p & (RING - 1)];
    return s | (uint32_t)s << 16;
}

/* core 0, a timer: the ring topped up from the game's mix */
static bool pump(repeating_timer_t *t)
{
    (void)t;
    uint32_t p = play_pos, m = mix_pos;
    if ((int32_t)(m - p) < 0) m = p; /* ran dry: from now on */
    while ((int32_t)(p + AHEAD - m) >= CHUNK) {
        int16_t buf[CHUNK];
        audio_callback(buf, CHUNK);
        for (int i = 0; i < CHUNK; i++) ring[(m + i) & (RING - 1)] = buf[i];
        m += CHUNK;
        __dmb();
        mix_pos = m;
    }
    return true;
}

void init_audio()
{
    if (started) return;
    started = true;
    play_pos = mix_pos = 0;
    add_repeating_timer_ms(-4, pump, NULL, &timer);
    hstx_di_queue_set_audio_source(hdmi_source);
}

bool audio_available() { return true; }

/* "fps": the sound output since the last call */
void Frank_Audio_Report(void)
{
    static uint32_t last_play, last_under;
    uint32_t p = play_pos, u = underruns;
    printf("AUDIO %lu samples played, %lu underruns (silence), %ld mixed ahead\n", (unsigned long)(p - last_play),
           (unsigned long)(u - last_under), (long)(int32_t)(mix_pos - p));
    last_play = p;
    last_under = u;
}
#endif
