// pl_voice.h - a C face for one Plaits voice (Mutable Instruments' macro
// oscillator, as VCV Rack's Macro Oscillator 2), running at the Studio's
// 44.1 kHz. The DSP is Emilie Gillet's (MIT licence), in third_party/.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PL_ENGINES 16
#define PL_BLOCK 12   // frames a render call

// The panel: what VCV's knobs set
typedef struct {
    int engine;             // 0..15
    float note;             // MIDI note of the FREQ knob (60 = the centre)
    float harmonics, timbre, morph;          // 0..1
    float fm_amt, timbre_amt, morph_amt;     // -1..1: the attenuverters
    float decay, lpg_colour;                 // 0..1
} pl_patch_t;

// What's plugged in: the note played, and the trigger / level from it
typedef struct {
    float note;             // added to the patch's (semitones)
    float trigger;          // > 0.3: high
    float level;            // 0..1
    bool trigger_patched;   // a note triggers it (the LPG and the internal envelope play)
    bool level_patched;
} pl_mod_t;

typedef struct pl_voice pl_voice_t;

// alloc: where the voice and its 16 KB working buffer go (PSRAM on the Tulip)
pl_voice_t *pl_voice_new(void *(*alloc)(size_t bytes));
void pl_voice_free(pl_voice_t *v, void (*release)(void *));
// n <= PL_BLOCK frames of out and aux, -1..1
void pl_voice_render(pl_voice_t *v, const pl_patch_t *p, const pl_mod_t *m, float *out, float *aux, int n);
int pl_voice_engine(const pl_voice_t *v);   // the engine sounding

extern const char *const PL_ENGINE_NAMES[PL_ENGINES];   // short, for the buttons
extern const char *const PL_ENGINE_LONG[PL_ENGINES];    // VCV's descriptions

#ifdef __cplusplus
}
#endif
