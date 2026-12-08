// en_osc.h - one ensemble: the 4ms Ensemble Oscillator's bank of up to 16
// oscillator pairs, tuned to a scale by ROOT, PITCH and SPREAD, chained by
// cross-FM and shaped by TWIST and WARP. A C API around the firmware's DSP
// (third_party/enosc, BSD-2, Matthias Puech and Dan Green).
//
// The values are in the firmware's own units (control.hh maps the knobs to
// them; en_synth.c does that here).
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EN_MAX_PAIRS 16    // per ensemble (the hardware's 16)
#define EN_BLOCK 8         // frames per DSP block
#define EN_NSCALES 10      // per scale mode

enum { EN_SCALE_12TET, EN_SCALE_OCTAVE, EN_SCALE_FREE };       // as the firmware's ScaleMode
enum { EN_TWIST_FEEDBACK, EN_TWIST_PULSAR, EN_TWIST_CRUSH };    // TwistMode
enum { EN_WARP_FOLD, EN_WARP_CHEBY, EN_WARP_SEGMENT };          // WarpMode
enum { EN_FM_UP, EN_FM_ALL, EN_FM_DOWN };                       // ModulationMode ONE, TWO, THREE
enum { EN_SPLIT_ALTERNATE, EN_SPLIT_LOW_HIGH, EN_SPLIT_LOWEST_REST };

typedef struct {
    float root;           // semitones up the scale, >= 0
    float pitch;          // MIDI note of the lowest oscillator, before ROOT
    float spread;         // semitones (of scale) between oscillators
    float detune;         // semitones
    float balance;        // 1/16..16: the amplitude ratio from one pair to the next
    float crossfade;      // 0..0.5: how pairs glide between scale notes
    float fm;             // cross-FM amount
    int fm_mode;
    float twist;
    int twist_mode;
    float warp;
    int warp_mode;
    int scale_mode, scale;   // EN_SCALE_*, 0..9
    int pairs;               // 1..16
    int stereo_mode;         // which pairs go left / right
    bool freeze;             // hold the pairs' pitches (those freeze_mode picks)
    int freeze_mode;
} en_osc_params_t;

typedef struct en_osc en_osc_t;

// The shared tables (about 55 KB) and the scales. Once, before the first
// en_osc_new; alloc may give PSRAM. False if memory ran out.
bool en_osc_tables(void *(*alloc)(size_t bytes));
en_osc_t *en_osc_new(void *(*alloc)(size_t bytes));
void en_osc_free(en_osc_t *o, void (*release)(void *));
// Writes n frames (a multiple of EN_BLOCK) of the ensemble's two outputs,
// each about -1..1.
void en_osc_render(en_osc_t *o, const en_osc_params_t *p, float *l, float *r, int n);

#ifdef __cplusplus
}
#endif
