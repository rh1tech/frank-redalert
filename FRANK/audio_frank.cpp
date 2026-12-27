/*
 * frank-redalert — Command & Conquer: Red Alert for RP2350
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * PICOLIB's audio driver interface (PICOLIB/driver/audio.h) on frank-sdk.
 * The game's mix (audio_callback, PICOLIB/audio.cpp: 22050 Hz mono) is
 * pulled by a timer on core 0, CHUNK samples at a time, and played at
 * 44.1 kHz: each sample, and the midpoint from the one before. Two outputs,
 * one at a time, chosen while the game runs (the Board Settings dialog,
 * FRANK/ui/ra_cfg.h sound_out):
 *   HDMI: into an SRAM ring kept AHEAD samples past the playback; the HSTX
 *   interrupt on core 1 takes two samples for each data island's four
 *   frames (psx_video's audio source) and never waits on PSRAM. Silence
 *   while the other output plays.
 *   I2S: frank-sdk's frank_audio, the board's DAC or codec (TDA1387,
 *   PCM5102A, TLV320DAC3100, ES8311: the board file's), started the first
 *   time it is chosen; its DMA interrupt on core 0 drains frank_audio's
 *   ring, which plays silence while HDMI is chosen.
 */

#include "pico/stdlib.h"
#include "hardware/sync.h"

#include <stdio.h>

#include "driver/audio.h"
#include "frank/audio.h"
#include "frank/video.h"
#include "ui/ra_cfg.h"

#include "dx_pio.h"
extern "C" {
#if DX_PIO
#include "hdmi_pio.h"
#else
#include "hstx_data_island_queue.h"
#endif
}

#define RATE_OUT 44100 /* the game's 22050 Hz, each sample twice */
#define CHUNK 256      /* the game's samples per pull */

static repeating_timer_t timer;
static bool started, i2s_up;
static volatile int out = RA_SOUND_HDMI;

/* the midpoint of two samples */
static inline int16_t __not_in_flash_func(mid)(int16_t a, int16_t b) { return (int16_t)(((int)a + b) >> 1); }
static inline uint32_t __not_in_flash_func(stereo)(int16_t s) { return (uint16_t)s | (uint32_t)(uint16_t)s << 16; }

/* the game's mix at the settings' volume (FRANK/ui/ra_cfg.h: 0..16) */
static void mix(int16_t *buf, int n)
{
    audio_callback(buf, n);
    const int v = ra_cfg.volume;
    if (v < 16)
        for (int i = 0; i < n; i++) buf[i] = (int16_t)(buf[i] * v / 16);
}

/* ---- HDMI ---- */

#define RING 2048   /* samples, power of 2: 93 ms */
#define AHEAD 1024  /* mixed ahead of the playback: 46 ms */

static int16_t ring[RING];
static volatile uint32_t play_pos; /* the next sample out (core 1) */
static volatile uint32_t mix_pos;  /* samples before it are in the ring */
static volatile uint32_t underruns; /* samples asked for and not there (silence) */

/* core 1, the HSTX interrupt: the next sample, or silence */
static inline int16_t __not_in_flash_func(next_sample)(void)
{
    uint32_t p = play_pos;
    if ((int32_t)(mix_pos - p) <= 0) {
        underruns++;
        return 0;
    }
    play_pos = p + 1;
    return ring[p & (RING - 1)];
}

/* core 1, the HSTX interrupt: a data island's four 44.1 kHz frames from two
 * of the game's samples (each one, and the midpoint from the one before) */
#if DX_PIO
/* one frame a packet: hdmi_pio makes the four of it */
static uint32_t __not_in_flash_func(hdmi_source)(void)
{
    if (out != RA_SOUND_HDMI) return 0;
    const int16_t a = next_sample(), b = next_sample();
    return stereo(mid(a, b));
}
#else
static void __not_in_flash_func(hdmi_source)(uint32_t frames[4])
{
    static int16_t last;
    if (out != RA_SOUND_HDMI) {
        frames[0] = frames[1] = frames[2] = frames[3] = 0;
        last = 0;
        return;
    }
    const int16_t a = next_sample(), b = next_sample();
    frames[0] = stereo(mid(last, a));
    frames[1] = stereo(a);
    frames[2] = stereo(mid(a, b));
    frames[3] = stereo(b);
    last = b;
}
#endif

static void hdmi_pump(void)
{
    uint32_t p = play_pos, m = mix_pos;
    if ((int32_t)(m - p) < 0) m = p; /* ran dry: from now on */
    while ((int32_t)(p + AHEAD - m) >= CHUNK) {
        int16_t buf[CHUNK];
        mix(buf, CHUNK);
        for (int i = 0; i < CHUNK; i++) ring[(m + i) & (RING - 1)] = buf[i];
        m += CHUNK;
        __dmb();
        mix_pos = m;
    }
}

/* ---- I2S (frank_audio) ---- */

static uint32_t i2s_frames; /* written, for the report */

static void i2s_pump(void)
{
    static int16_t last;
    while (frank_audio_free() >= 2 * CHUNK) {
        int16_t in[CHUNK];
        uint32_t frames[2 * CHUNK];
        mix(in, CHUNK);
        for (int i = 0; i < CHUNK; i++) {
            frames[2 * i] = stereo(mid(last, in[i]));
            frames[2 * i + 1] = stereo(in[i]);
            last = in[i];
        }
        i2s_frames += frank_audio_write(frames, 2 * CHUNK);
    }
}

/* core 0, a timer: the output in use topped up from the game's mix */
static bool pump(repeating_timer_t *t)
{
    (void)t;
    if (out == RA_SOUND_I2S) i2s_pump();
    else hdmi_pump();
    return true;
}

/* ---- the choice ---- */

bool Frank_Audio_Has_I2S(void) { return frank_audio_available(FRANK_AUDIO_I2S); }

/* HDMI or the board's DAC from now on (core 0: the game thread) */
void Frank_Audio_Set_Output(int o)
{
    if (o == RA_SOUND_I2S && !Frank_Audio_Has_I2S()) o = RA_SOUND_HDMI;
    if (o == RA_SOUND_I2S && !i2s_up) {
        if (frank_audio_init(FRANK_AUDIO_I2S, RATE_OUT) < 0) {
            printf("audio: the I2S output does not start\n");
            o = RA_SOUND_HDMI;
        } else {
            i2s_up = true;
            printf("audio: %s at %d Hz\n", frank_audio_name(), RATE_OUT);
        }
    }
    if (o == RA_SOUND_HDMI) mix_pos = play_pos; /* the ring from now */
    __dmb();
    out = o;
    /* the HDMI link only while the sound goes to it, else plain DVI, which
     * every monitor shows (frank-sdk; DEL at power-on keeps it DVI) */
    frank_video_set_dvi(o != RA_SOUND_HDMI);
    printf("audio: output %s\n", o == RA_SOUND_I2S ? "I2S" : "HDMI");
}

/* DEL held at power-on (frank-sdk: plain DVI this boot, no HDMI sound): the
 * sound to the board's DAC, saved, so the next boots start in DVI too */
void Frank_Audio_Dvi_Check(void)
{
    static bool done;
    if (done || !frank_video_dvi_forced()) return;
    done = true;
    if (ra_cfg.sound_out != RA_SOUND_HDMI || !Frank_Audio_Has_I2S()) return;
    ra_cfg.sound_out = RA_SOUND_I2S;
    if (started) Frank_Audio_Set_Output(RA_SOUND_I2S);
    ra_cfg_save();
    printf("audio: DEL at power-on: the board's DAC, saved\n");
}

int Frank_Audio_Output(void) { return out; }

void init_audio()
{
    if (started) return;
    started = true;
    play_pos = mix_pos = 0;
#if DX_PIO
    hdmi_pio_set_audio_source(hdmi_source);
#else
    hstx_di_queue_set_audio_source(hdmi_source);
#endif
    Frank_Audio_Set_Output(ra_cfg.sound_out);
    add_repeating_timer_ms(-4, pump, NULL, &timer);
}

bool audio_available() { return true; }

/* "fps": the sound output since the last call */
void Frank_Audio_Report(void)
{
    static uint32_t last_play, last_under, last_i2s, last_i2s_played;
    if (out == RA_SOUND_I2S) {
        const uint32_t p = frank_audio_consumed(), w = i2s_frames;
        printf("AUDIO %s: %lu frames played (44.1 kHz), %lu written, %u free in the ring\n", frank_audio_name(),
               (unsigned long)(p - last_i2s_played), (unsigned long)(w - last_i2s), frank_audio_free());
        last_i2s_played = p;
        last_i2s = w;
        return;
    }
    const uint32_t p = play_pos, u = underruns;
    printf("AUDIO HDMI: %lu samples played, %lu underruns (silence), %ld mixed ahead\n", (unsigned long)(p - last_play),
           (unsigned long)(u - last_under), (long)(int32_t)(mix_pos - p));
    last_play = p;
    last_under = u;
}
