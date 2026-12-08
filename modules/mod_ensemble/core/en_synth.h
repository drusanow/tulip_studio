// en_synth.h - ENSEMBLE: a polyphonic synth built on the 4ms Ensemble
// Oscillator. Each voice is an ensemble of oscillator pairs (en_osc.h)
// whose lowest pair plays the key; ROOT, SPREAD and the scale lay the
// others out above it. Around it: an amp envelope per voice, two LFOs, a
// modulation envelope, a 6-slot modulation matrix and AMY's reverb.
//
// The controls are 0..1 as on the screen; en_synth maps them as the
// module's firmware maps its knobs (control.hh). Pure C, host-tested.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "en_osc.h"

#define EN_SR 44100.0f
#define EN_VOICES_MAX 6
// How many oscillator pairs all voices may use together: what the Tulip's
// CPU can afford, where the module runs 16.
#define EN_PAIR_BUDGET 12

enum {
    // the module's knobs
    EP_ROOT = 0, EP_PITCH, EP_SPREAD, EP_DETUNE, EP_BALANCE, EP_FM, EP_TWIST, EP_WARP, EP_SCALE,
    EP_XFADE,                       // the BALANCE knob's second function: how pairs glide between notes
    // the voice
    EP_ATTACK, EP_DECAY, EP_SUSTAIN, EP_RELEASE, EP_VEL, EP_LEVEL,
    // the modulators
    EP_LFO1_RATE, EP_LFO2_RATE, EP_MENV_ATTACK, EP_MENV_DECAY,
    // the reverb
    EP_REV_MIX, EP_REV_SIZE, EP_REV_TONE,
    EN_NPARAM
};

// the modulation matrix
enum { ES_NONE, ES_LFO1, ES_LFO2, ES_MENV, ES_VELOCITY, ES_WHEEL, ES_RANDOM, ES_KEY, EN_NSRC };
enum {
    ED_PITCH, ED_ROOT, ED_SPREAD, ED_DETUNE, ED_BALANCE, ED_FM, ED_TWIST, ED_WARP, ED_LEVEL, EN_NDST
};
enum { EL_SINE, EL_TRIANGLE, EL_SAW, EL_SQUARE, EL_SH, EN_NSHAPE };
#define EN_SLOTS 6

typedef struct {
    uint8_t src, dst;
    float amt;                      // 0..1 on screen, 0.5 = none (-100%..+100%)
} en_slot_t;

typedef struct {
    float v[EN_NPARAM];             // 0..1 each
    uint8_t scale_mode, fm_mode, twist_mode, warp_mode, stereo_mode, freeze_mode;
    bool freeze;
    uint8_t voices;                 // 1..EN_VOICES_MAX
    uint8_t pairs;                  // per voice, 1..16 (limited by the budget)
    uint8_t lfo_shape[2];
    en_slot_t slot[EN_SLOTS];
} en_patch_t;

typedef struct {
    const char *key, *label;
    float def;
} en_param_info_t;

extern const en_param_info_t EN_PARAMS[EN_NPARAM];
extern const char *const EN_SRC_NAMES[EN_NSRC];
extern const char *const EN_DST_NAMES[EN_NDST];
extern const char *const EN_SHAPE_NAMES[EN_NSHAPE];
extern const char *const EN_SCALE_MODE_NAMES[3];
extern const char *const EN_FM_MODE_NAMES[3];
extern const char *const EN_TWIST_NAMES[3];
extern const char *const EN_WARP_NAMES[3];
extern const char *const EN_SPLIT_NAMES[3];

void en_patch_default(en_patch_t *p);
void en_param_text(const en_patch_t *p, int i, char *out, int len);
// the pairs each voice gets: what the patch asks, within the budget
int en_pairs_per_voice(const en_patch_t *p);
int en_scale_index(const en_patch_t *p);   // 0..9

// The factory presets: fills out with preset i, returns its name.
extern const int EN_NPRESETS;
const char *en_preset(int i, en_patch_t *out);

// --- engine (audio task) ---------------------------------------------------------------

typedef struct {
    en_osc_t *osc;
    bool on, active;                // key held; sounding (release included)
    uint8_t src, key;
    uint32_t age;
    float note, vel, rnd;
    float env;  uint8_t est;        // amp envelope: 0 attack 1 decay/sustain 2 release
    float menv; uint8_t mst;        // mod envelope: 0 attack 1 decay 2 done
} en_voice_t;

typedef struct {
    en_patch_t p;
    en_voice_t v[EN_VOICES_MAX];
    int nvoices;                    // voices with an ensemble (memory)
    uint32_t clock;
    float lfo_ph[2], lfo_sh[2], lfo_val[2];
    uint32_t seed;
    float wheel;                    // CC 1, 0..1
    void *rev;                      // sp_reverb_t (NULL: no memory for it)
    float tl[64], tr[64], dl[64], dr[64];
} en_engine_t;

// alloc: PSRAM wanted (the tables, the voices and the reverb). False if
// even one voice couldn't be made.
bool en_init(en_engine_t *e, void *(*alloc)(size_t bytes));
void en_note_on(en_engine_t *e, uint8_t src, uint8_t key, float note, float vel);
void en_note_off(en_engine_t *e, uint8_t src, uint8_t key);
void en_all_off(en_engine_t *e, int src);   // src < 0: everyone
void en_wheel(en_engine_t *e, float v);     // 0..1
// Adds n frames (a multiple of EN_BLOCK, <= 64) into l / r.
void en_render(en_engine_t *e, float *l, float *r, int n);
int en_active_voices(const en_engine_t *e);
