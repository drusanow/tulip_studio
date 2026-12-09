// txr_app.h - TXR 02's state, shared by the module glue (txr_mod.c,
// txr_audio.c) and its UI (ui/).
//
// Ownership, as in Drumster9: the UI (core 0) owns g_txr and edits it with
// single-field writes; the audio task reads the patterns as it plays them.
// Anything that replaces several fields at once (a project, a Studio patch)
// holds the player off with txr_hold() first. The engine is only touched by
// the audio task: the UI and MIDI send it work with txr_send_*().
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/txr_engine.h"
#include "core/txr_file.h"
#include "core/txr_seq.h"
#include "studio/studio.h"

#ifdef __cplusplus
extern "C" {
#endif

extern txr_proj_t g_txr;                // kit, patterns (PSRAM), chain, pattern shown
extern volatile int8_t g_txr_next;      // the pattern queued, -1 none (the audio takes it)

typedef struct {
    volatile int8_t step[TXR_TRACKS];   // the step each track is on, -1 stopped
    volatile bool playing;
    volatile uint8_t chain_pos;
    volatile uint32_t swaps;            // bumps when the player moves to another pattern
    volatile uint32_t hit_ms[TXR_TRACKS];
    volatile int load_pct;
    volatile bool ok;                   // the engine started
} txr_status_t;
extern txr_status_t g_txrs;

typedef struct {
    int8_t midi_ch;     // notes in: 0 omni, 1..16, -1 off
} txr_settings_t;
extern txr_settings_t g_txrset;

// MIDI notes that play the tracks (GM drum notes)
extern const uint8_t TXR_GM_NOTE[TXR_TRACKS];

// The audio side (txr_audio.c).
void txr_audio_init(void);
void txr_send_param(uint8_t idx, uint8_t val);   // the kit changed: the engine follows
void txr_send_kit(void);                         // the whole kit
void txr_trigger(int track, uint8_t vel);        // play a track now
void txr_hold(bool on);   // on: the player stops reading g_txr (until off; then it restarts)
void txr_audio_render(float *l, float *r, const studio_block_t *b);
void txr_audio_enable(bool on);

// The state changed: kept in /files/txr02/state.txr a moment later.
void txr_changed(void);
void txr_settings_save(void);

// The project was replaced (a project, a Studio patch): the UI redraws.
extern volatile uint32_t g_txr_reload;

// --- projects: /files/txr02/projects/<name>.txr --------------------------------
#define TXR_MAX_PROJECTS 32
int txr_proj_count(void);              // (re)reads the folder
const char *txr_proj_name(int i);
int txr_proj_find(const char *name);
bool txr_proj_save(const char *name);  // new, or over the one with that name
bool txr_proj_load(int i);
bool txr_proj_delete(int i);
void txr_proj_new(void);               // a blank project, the init kit
extern char g_txr_proj_cur[TXR_NAME + 1];   // the one loaded / saved last

// --- your kits: /files/txr02/kits/<name>.kit (the factory ones are core/txr_kits.c)
#define TXR_MAX_KITS 24
int txr_ukit_count(void);              // (re)reads the folder
const char *txr_ukit_name(int i);
int txr_ukit_find(const char *name);
bool txr_ukit_save(const char *name);  // the kit as it is now; new, or over the one with that name
bool txr_ukit_load(int i);
bool txr_ukit_delete(int i);
void txr_kit_use(const uint8_t *kit, const char *name);   // the kit playing becomes this one

#ifdef __cplusplus
}
#endif
