/*
 * TXR 02: the SOUND page's parameters, laid out as the LXR-02's menu pages
 * (each voice: OSC AMP MOD FM TRANSIENT FILTER LFO MIX, and the FX page),
 * with their ranges and the names of their values. Pure C.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stdint.h>

#define TXR_PAGES       8       // a voice's pages
#define TXR_PAGE_PARAMS 8
#define TXR_UI_VOICES   7       // the six voices and FX

enum {  // how a value shows
    PK_NONE, PK_NUM, PK_PM60, PK_PM63, PK_MENU, PK_ONOFF, PK_VOICE, PK_VELDEST,
    PK_LFODEST, PK_PCT,
};
enum {  // value lists
    M_WAVE, M_TRANS, M_FILTER, M_LFOWAVE, M_SYNC, M_RETRIG, M_MIXFM, M_OUT, M_OUTFX,
    M_FX, M_DIST, M_RATIO, M_DELAY, M_COUNT
};

typedef struct {
    uint8_t idx;        // kit parameter
    uint8_t kind;       // PK_*
    uint8_t menu;       // M_* for PK_MENU
    const char *label;
} txr_pdef_t;

typedef struct {
    const char *name;
    txr_pdef_t p[TXR_PAGE_PARAMS];
} txr_page_t;

extern const char *const txr_voice_names[TXR_UI_VOICES];   // DRUM 1 .. HIHAT, FX
extern const char *const txr_track_names[7];               // ... CL HAT, OP HAT
extern const char *const txr_page_names[TXR_PAGES];

/* A voice's page (voice 6: FX, one page, depending on the FX type). NULL
 * name: the voice has no such page (the snare has no FM). */
const txr_page_t *txr_page(int voice, int page, const uint8_t *kit);

/* A parameter as slider positions: how many, where the kit's value sits,
 * and the raw value at a position (target lists and the LFO voice aren't
 * 0..n). */
int txr_param_steps(const txr_pdef_t *d, const uint8_t *kit);
int txr_param_pos(const txr_pdef_t *d, const uint8_t *kit);
uint8_t txr_param_value_at(const txr_pdef_t *d, const uint8_t *kit, int pos);
void txr_param_text(const txr_pdef_t *d, const uint8_t *kit, char *buf, int n);
int txr_menu_count(int menu);
const char *txr_menu_name(int menu, int v);

/* The mod targets a voice's velocity / an LFO may pick: indexes into the
 * LXR's modTargets[] for voice v (0..5), "off" first. */
int txr_targets(int voice, uint8_t *out, int max);
const char *txr_target_name(uint8_t mod_target);   // "Filter freq" ...

/* Parameter locks: the kit parameters a step may lock on a track, with names. */
int txr_lock_params(int track, uint8_t *out, int max);
const char *txr_param_name(uint8_t idx);           // a short name for any kit param
void txr_param_def(uint8_t idx, txr_pdef_t *d);    // how any kit param shows
int txr_param_redraws(uint8_t idx);         // the page changes with it (FX type, LFO voice)
int txr_param_lfo_target(uint8_t idx);      // an LFO's voice: that LFO's target param, else -1
