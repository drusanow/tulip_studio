// pl_patch.c - see pl_patch.h.
#include "pl_patch.h"

#include <stdio.h>

const char *const PL_ENGINE_NAMES[PL_ENGINES] = {
    "VA",    "WAVESHAPE", "FM",   "FORMANT", "HARMONIC", "WAVETABLE", "CHORDS", "SPEECH",
    "SWARM", "NOISE",     "DUST", "STRING",  "MODAL",    "BASS DRUM", "SNARE",  "HI-HAT",
};

const char *const PL_ENGINE_LONG[PL_ENGINES] = {
    "Pair of classic waveforms",   "Waveshaping oscillator",     "Two operator FM",
    "Granular formant oscillator", "Harmonic oscillator",        "Wavetable oscillator",
    "Chords",                      "Vowel and speech synthesis", "Granular cloud",
    "Filtered noise",              "Particle noise",             "Inharmonic string modeling",
    "Modal resonator",             "Analog bass drum",           "Analog snare drum",
    "Analog hi-hat",
};

const pl_param_info_t PL_PARAMS[PL_NPARAM] = {
    [PP_FREQ] = {"freq", "FREQUENCY", 0.5f},
    [PP_HARM] = {"harmonics", "HARMONICS", 0.5f},
    [PP_TIMBRE] = {"timbre", "TIMBRE", 0.5f},
    [PP_MORPH] = {"morph", "MORPH", 0.5f},
    [PP_TIMBRE_AMT] = {"timbre_amt", "TIMBRE MOD", 0.5f},
    [PP_FM_AMT] = {"fm_amt", "FM", 0.5f},
    [PP_MORPH_AMT] = {"morph_amt", "MORPH MOD", 0.5f},
    [PP_COLOUR] = {"lpg_colour", "LPG COLOUR", 0.5f},
    [PP_DECAY] = {"lpg_decay", "LPG DECAY", 0.5f},
    [PP_LEVEL] = {"level", "LEVEL", 0.7f},
    [PP_AUX] = {"aux", "OUT / AUX", 0.0f},
    [PP_VEL] = {"velocity", "VELOCITY", 0.6f},
};

void pl_sound_default(pl_sound_t *s) {
    for (int i = 0; i < PL_NPARAM; i++) s->v[i] = PL_PARAMS[i].def;
    s->engine = 0;
    s->mode = PL_MODE_TRIG;
}

static float bipolar(float v) { return v * 2.0f - 1.0f; }

void pl_param_text(const pl_sound_t *s, int i, char *out, int len) {
    float v = s->v[i];
    switch (i) {
    case PP_FREQ: {
        int st = (int)(bipolar(v) * 48.0f + (v >= 0.5f ? 0.5f : -0.5f));   // semitones
        if (st == 0)
            snprintf(out, len, "0");
        else if (st % 12 == 0)
            snprintf(out, len, "%+d oct", st / 12);
        else
            snprintf(out, len, "%+d st", st);
        break;
    }
    case PP_TIMBRE_AMT:
    case PP_FM_AMT:
    case PP_MORPH_AMT: {
        int pc = (int)(bipolar(v) * 100.0f + (v >= 0.5f ? 0.5f : -0.5f));
        snprintf(out, len, pc ? "%+d%%" : "0", pc);
        break;
    }
    case PP_AUX:
        if (v < 0.01f)
            snprintf(out, len, "OUT");
        else if (v > 0.99f)
            snprintf(out, len, "AUX");
        else
            snprintf(out, len, "%d%% AUX", (int)(v * 100.0f + 0.5f));
        break;
    default:
        snprintf(out, len, "%d%%", (int)(v * 100.0f + 0.5f));
        break;
    }
}

void pl_sound_patch(const pl_sound_t *s, pl_patch_t *p) {
    p->engine = s->engine % PL_ENGINES;
    p->note = 60.0f + bipolar(s->v[PP_FREQ]) * 48.0f;   // as VCV: 60 + FREQ x 12
    p->harmonics = s->v[PP_HARM];
    p->timbre = s->v[PP_TIMBRE];
    p->morph = s->v[PP_MORPH];
    p->timbre_amt = bipolar(s->v[PP_TIMBRE_AMT]);
    p->fm_amt = bipolar(s->v[PP_FM_AMT]);
    p->morph_amt = bipolar(s->v[PP_MORPH_AMT]);
    p->lpg_colour = s->v[PP_COLOUR];
    p->decay = s->v[PP_DECAY];
}

// --- factory presets ---------------------------------------------------------------------
// {freq, harm, timbre, morph, timbre_amt, fm_amt, morph_amt, colour, decay, level, aux, vel}
// (the amounts: 0.5 is none). FREQ 0.5 plays the key; 0.375 an octave down.

#define S(e, m, ...) {.v = {__VA_ARGS__}, .engine = (e), .mode = (m)}
#define T PL_MODE_TRIG
#define G PL_MODE_GATE

const pl_preset_t PL_PRESETS[] = {
    {"Init", S(0, T, .5f, .5f, .5f, .5f, .5f, .5f, .5f, .5f, .5f, .7f, 0, .6f)},
    {"Soft Saw", S(0, T, .5f, .30f, .25f, .75f, .65f, .5f, .5f, .65f, .55f, .7f, 0, .6f)},
    {"Detuned Pad", S(0, G, .5f, .56f, .40f, .90f, .5f, .5f, .5f, .5f, .5f, .6f, 0, .4f)},
    {"Sync Lead", S(0, G, .5f, .70f, .80f, .35f, .5f, .5f, .5f, .5f, .5f, .6f, 0, .5f)},
    {"Fold Lead", S(1, T, .5f, .35f, .45f, .60f, .75f, .5f, .5f, .75f, .60f, .65f, 0, .6f)},
    {"Chip Bass", S(1, T, .375f, .10f, .20f, .20f, .60f, .5f, .5f, .40f, .40f, .75f, 0, .6f)},
    {"FM Bell", S(2, T, .5f, .62f, .55f, .30f, .70f, .5f, .5f, .80f, .80f, .65f, 0, .7f)},
    {"FM Bass", S(2, T, .375f, .25f, .60f, .15f, .80f, .5f, .5f, .30f, .45f, .75f, 0, .6f)},
    {"Formant Voice", S(3, G, .5f, .40f, .55f, .45f, .5f, .5f, .5f, .5f, .5f, .6f, 0, .5f)},
    {"Organ", S(4, G, .5f, .62f, .40f, .30f, .5f, .5f, .5f, .5f, .5f, .55f, 0, .3f)},
    {"Glass Keys", S(4, T, .5f, .80f, .70f, .70f, .70f, .5f, .5f, .90f, .65f, .6f, 0, .7f)},
    {"Table Sweep", S(5, T, .5f, .30f, .20f, .50f, .85f, .5f, .5f, .60f, .70f, .6f, 0, .6f)},
    {"Chord Stab", S(6, T, .5f, .40f, .55f, .70f, .5f, .5f, .5f, .70f, .45f, .6f, 0, .6f)},
    {"String Chords", S(6, G, .5f, .30f, .45f, .55f, .5f, .5f, .5f, .5f, .5f, .55f, 0, .3f)},
    {"Talker", S(7, T, .5f, .55f, .30f, .50f, .5f, .5f, .65f, .80f, .70f, .7f, 0, .5f)},
    {"Robot Choir", S(7, G, .5f, .20f, .60f, .20f, .5f, .5f, .5f, .5f, .5f, .6f, 0, .4f)},
    {"Swarm Pad", S(8, G, .5f, .60f, .30f, .60f, .5f, .5f, .5f, .5f, .5f, .55f, 0, .4f)},
    {"Wind", S(9, G, .5f, .50f, .70f, .80f, .5f, .5f, .5f, .5f, .5f, .55f, 0, .3f)},
    {"Rain", S(10, G, .5f, .70f, .40f, .30f, .5f, .5f, .5f, .5f, .5f, .6f, 0, .3f)},
    {"Pluck", S(11, T, .5f, .40f, .50f, .60f, .5f, .5f, .5f, .50f, .50f, .75f, 0, .7f)},
    {"Sitar", S(11, T, .5f, .75f, .70f, .80f, .5f, .5f, .5f, .50f, .50f, .75f, 0, .7f)},
    {"Marimba", S(12, T, .5f, .30f, .40f, .40f, .5f, .5f, .5f, .50f, .50f, .75f, 0, .7f)},
    {"Kalimba", S(12, T, .5f, .55f, .65f, .55f, .5f, .5f, .5f, .50f, .50f, .75f, 0, .7f)},
    {"Kick", S(13, T, .25f, .35f, .45f, .40f, .5f, .5f, .5f, .50f, .50f, .85f, 0, .6f)},
    {"Boom", S(13, T, .25f, .20f, .30f, .85f, .5f, .5f, .5f, .50f, .50f, .85f, 0, .6f)},
    {"Snare", S(14, T, .5f, .50f, .50f, .40f, .5f, .5f, .5f, .50f, .50f, .75f, 0, .6f)},
    {"Noise Snare", S(14, T, .5f, .80f, .70f, .55f, .5f, .5f, .5f, .50f, .50f, .75f, 0, .6f)},
    {"Closed Hat", S(15, T, .5f, .50f, .60f, .20f, .5f, .5f, .5f, .50f, .50f, .7f, 0, .6f)},
    {"Open Hat", S(15, T, .5f, .50f, .60f, .75f, .5f, .5f, .5f, .50f, .50f, .7f, 0, .6f)},
};
const int PL_NPRESETS = sizeof PL_PRESETS / sizeof PL_PRESETS[0];
