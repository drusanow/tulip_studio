/*
 * TXR 02: the LXR-02 sound engine (third_party/lxr) behind a small API.
 *
 * Six voices on seven tracks (DRUM 1-3, SNARE, CYMBAL, CLOSED HAT, OPEN HAT)
 * and the FX bus, worked out in 64-frame blocks as on the LXR-02, at 44.1 kHz.
 *
 * Threads: txr_engine_render() runs on the audio task and is the only code
 * that touches the engine. The UI and the sequencer hand it work through a
 * lock-free queue (txr_engine_param(), txr_engine_kit(), txr_engine_trigger()).
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TXR_TRACKS      7
#define TXR_VOICES      6
#define TXR_KIT_PARAMS  247     // END_OF_SOUND_PARAMETERS: a kit's values
#define TXR_ENGINE_BLOCK 64     // the LXR's block (EGs and LFOs step per block)

/* Sets up the engine; big buffers come from alloc (PSRAM is fine). Loads the
 * LXR's init kit. Returns 0 on success. Not real-time. */
int txr_engine_init(void *(*alloc)(size_t));

/* Adds n frames to l / r (any n). Audio task. */
void txr_engine_render(float *l, float *r, int n);

/* One step for a track: velocity 1..127, MIDI note (60 plays the kit pitch),
 * and up to two parameter locks: a kit parameter (0..TXR_KIT_PARAMS-1) or
 * TXR_NO_LOCK, and its 0..127 value. A lock holds until the track's next hit. */
#define TXR_NO_LOCK 0xff
typedef struct {
    uint8_t track, vel, note;
    uint8_t p1, v1, p2, v2;
    bool timed;     // play at frame `at` (txr_engine_frame() + offset), else asap
    uint32_t at;
} txr_hit_t;
void txr_engine_trigger(const txr_hit_t *h);

/* Frames rendered so far: a hit for frame f of the block being rendered is
 * timed at txr_engine_frame() + f. It starts with the 64-frame block nearest
 * to it, as the LXR's hits start with a block. Audio task. */
uint32_t txr_engine_frame(void);

/* Sets one kit parameter (0..TXR_KIT_PARAMS-1) to a raw 0..127 value. */
void txr_engine_param(uint16_t idx, uint8_t val);

/* Loads a whole kit (TXR_KIT_PARAMS raw values). */
void txr_engine_kit(const uint8_t *kit);

/* Tempo for the LFOs' sync setting. */
void txr_engine_set_bpm(float bpm);

/* The LXR's init kit, as raw kit values. */
extern const uint8_t *const txr_init_kit;     // TXR_KIT_PARAMS values, set by txr_engine_init()

/* Peak level per voice since the last call (0..1), for the UI's meters. */
void txr_engine_levels(float out[TXR_VOICES]);

/* Profiling: the CPU cycles spent since the last call, per voice (0..5),
 * the FX bus and the rest (events, LFOs, envelopes); returns the engine
 * blocks (64 frames) they cover. Not thread safe: a rough figure. On the PC
 * the cycles are 0. */
enum { TXR_PROF_FX = 6, TXR_PROF_REST = 7, TXR_PROF_N = 8 };
uint32_t txr_engine_prof(uint32_t out[TXR_PROF_N]);
bool txr_engine_voice_awake(int v);   /* computed in the last block (0..5) */
