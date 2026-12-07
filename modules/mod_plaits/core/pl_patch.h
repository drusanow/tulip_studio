// pl_patch.h - PLAITS's sound: the Macro Oscillator 2 panel as numbers,
// the factory presets, and how a patch becomes the engine's settings.
// Pure C: tested on the PC.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "pl_voice.h"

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
    PL_NPARAM
};

enum { PL_MODE_TRIG = 0, PL_MODE_GATE = 1 };

typedef struct {
    float v[PL_NPARAM];
    uint8_t engine;   // 0..15
    uint8_t mode;     // PL_MODE_TRIG: each note pings the LPG (the TRIGGER input patched)
                      // PL_MODE_GATE: sounds while a key is held (no trigger: a drone)
} pl_sound_t;

typedef struct {
    const char *key, *label;
    float def;
} pl_param_info_t;

extern const pl_param_info_t PL_PARAMS[PL_NPARAM];

void pl_sound_default(pl_sound_t *s);
void pl_param_text(const pl_sound_t *s, int i, char *out, int len);
// the engine's settings for this sound (note: the played note, semitones)
void pl_sound_patch(const pl_sound_t *s, pl_patch_t *p);

typedef struct {
    const char *name;
    pl_sound_t s;
} pl_preset_t;
extern const pl_preset_t PL_PRESETS[];
extern const int PL_NPRESETS;
