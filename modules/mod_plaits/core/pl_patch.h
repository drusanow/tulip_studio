// pl_patch.h - PLAITS's sound: the Macro Oscillator 2 panel as numbers,
// the factory presets, and how a patch becomes the engine's settings.
// Pure C: tested on the PC.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "pl_voice.h"

#define PL_SR 44100.0f   // what the voice runs at (plaits/dsp/dsp.h)

// every control is 0..1 on the screen; the text says what it means
enum {
    PP_FREQ = 0,     // -4..+4 octaves around the played note
    PP_HARM, PP_TIMBRE, PP_MORPH,
    PP_TIMBRE_AMT,   // the attenuverters, -1..+1 (0.5 = 0): how far the
    PP_FM_AMT,       // envelope moves TIMBRE, FREQ and MORPH on each note
    PP_MORPH_AMT,
    PP_COLOUR,       // the low-pass gate: LPG colour (VCA .. VCF)
    PP_DECAY,        // and its decay
    PP_LEVEL,        // output level
    PP_AUX,          // OUT .. AUX: which output you hear
    PP_VEL,          // how much velocity sets the level
    PL_NPANEL,       // (the module's panel ends here: the factory presets set these)
    // FILTER: after the oscillator, before the level
    PP_CUTOFF = PL_NPANEL,   // 20 Hz .. 20 kHz
    PP_RESO,
    PP_FENV,         // the filter envelope's amount, -8..+8 octaves (0.5 = 0)
    PP_FKBD,         // the cutoff follows the key, -100..+100% (0.5 = 0)
    PP_FVEL,         // velocity opens the cutoff, up to 4 octaves
    PP_DRIVE,        // into the filter
    PP_FA, PP_FD, PP_FS, PP_FR,   // the filter envelope (ADSR)
    // MOD
    PP_LFO1_RATE, PP_LFO2_RATE,   // 0.02 .. 20 Hz
    PP_MENV_A, PP_MENV_D,         // the mod envelope: attack, decay, once per note
    PL_NPARAM
};

enum { PL_MODE_TRIG = 0, PL_MODE_GATE = 1 };
enum { PF_OFF, PF_LP12, PF_LP24, PF_BP, PF_HP, PF_NOTCH, PL_NFILTER };

// the modulation matrix: a source moves a destination by an amount
enum { PS_NONE, PS_LFO1, PS_LFO2, PS_MENV, PS_FENV, PS_VELOCITY, PS_WHEEL, PS_RANDOM, PS_KEY, PL_NSRC };
enum {
    PD_PITCH, PD_HARM, PD_TIMBRE, PD_MORPH, PD_COLOUR, PD_DECAY, PD_CUTOFF, PD_RESO, PD_DRIVE,
    PD_LEVEL, PL_NDST
};
enum { PLF_SINE, PLF_TRI, PLF_SAW, PLF_SQUARE, PLF_SH, PL_NSHAPE };
#define PL_SLOTS 6

typedef struct {
    uint8_t src, dst;
    float amt;        // 0..1 on screen, 0.5 = none (-100%..+100%)
} pl_slot_t;

typedef struct {
    float v[PL_NPARAM];
    uint8_t engine;   // 0..15
    uint8_t mode;     // PL_MODE_TRIG: each note pings the LPG (the TRIGGER input patched)
                      // PL_MODE_GATE: sounds while a key is held (no trigger: a drone)
    uint8_t filter;   // PF_*: OFF is the module as it is
    uint8_t lfo_shape[2];
    pl_slot_t slot[PL_SLOTS];
} pl_sound_t;

typedef struct {
    const char *key, *label;
    float def;
} pl_param_info_t;

extern const pl_param_info_t PL_PARAMS[PL_NPARAM];
extern const char *const PL_FILTER_NAMES[PL_NFILTER];
extern const char *const PL_SRC_NAMES[PL_NSRC];
extern const char *const PL_DST_NAMES[PL_NDST];
extern const char *const PL_SHAPE_NAMES[PL_NSHAPE];

void pl_sound_default(pl_sound_t *s);
void pl_param_text(const pl_sound_t *s, int i, char *out, int len);
// the engine's settings for this sound (note: the played note, semitones)
void pl_sound_patch(const pl_sound_t *s, pl_patch_t *p);

// seconds of an envelope stage for a knob, 1 ms .. 10 s; an LFO's Hz, 0.02 .. 20
float pl_env_time(float k);
float pl_lfo_hz(float k);

typedef struct {
    const char *name;
    pl_sound_t s;
} pl_preset_t;
extern const pl_preset_t PL_PRESETS[];
extern const int PL_NPRESETS;
// Factory preset i: its panel, with the filter off and no modulation
void pl_preset(int i, pl_sound_t *out);

// --- the filter and the modulation (audio task) ---------------------------------------

typedef struct {
    float lfo_ph[2], lfo_sh[2], lfo[2];
    uint32_t seed;
    float menv; uint8_t mst;          // attack-decay: 0 attack 1 decay
    float fenv; uint8_t fst;          // ADSR: 0 attack 1 decay/sustain 2 release
    float rnd;                        // per note, 0..1
    float s1[2], s2[2];               // the filter: two SVF stages
} pl_fx_t;

void pl_fx_init(pl_fx_t *f);
void pl_fx_note_on(pl_fx_t *f);       // the envelopes start again
void pl_fx_gate_off(pl_fx_t *f);      // the filter envelope lets go
// Runs the modulators on by n frames and puts the panel, modulated, in k
// (PL_NPARAM knobs, 0..1) and the level's factor in *lvl. note: MIDI note
// played; vel, wheel 0..1.
void pl_fx_mods(pl_fx_t *f, const pl_sound_t *s, float note, float vel, float wheel, int n, float *k,
                float *lvl);
// The engine's settings from the knobs k (pl_sound_patch, modulated)
void pl_knobs_patch(const pl_sound_t *s, const float *k, pl_patch_t *p);
// Drive and filter n frames in place (nothing when the filter is OFF)
void pl_fx_filter(pl_fx_t *f, const pl_sound_t *s, const float *k, float note, float vel, float *x, int n);
// The filter's cutoff (Hz) for the knobs and key, without the envelope: for the graph
float pl_cutoff_hz(const float *k, float note, float vel, float fenv);
