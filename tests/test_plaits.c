// test_plaits.c - host tests for PLAITS: every model and every factory
// preset sounds, stays finite and in range, a patch maps as VCV's Macro
// Oscillator 2 does, and the filter and modulators do what they say.
//   make -C tests test
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pl_patch.h"
#include "pl_voice.h"

static int failures;
#define CHECK(cond, ...)                                        \
    do {                                                        \
        if (!(cond)) {                                          \
            failures++;                                         \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);       \
            printf(__VA_ARGS__);                                \
            printf("\n");                                       \
        }                                                       \
    } while (0)

static void *al(size_t n) { return calloc(1, n); }

// a second of notes (one each 0.25 s); the peak and whether it stayed finite
static float play(pl_voice_t *v, const pl_sound_t *s, bool *finite) {
    pl_patch_t p;
    pl_sound_patch(s, &p);
    float o[PL_BLOCK], a[PL_BLOCK], peak = 0;
    int nb = 44100 / PL_BLOCK;
    for (int b = 0; b < nb; b++) {
        int ph = b % 919;   // low, then high on the next chunk: a rising edge
        pl_mod_t m = {.note = (b / 919) * 2.0f, .trigger = ph == 1 ? 1.0f : 0.0f, .level = 1,
                      .trigger_patched = s->mode == PL_MODE_TRIG};
        pl_voice_render(v, &p, &m, o, a, PL_BLOCK);
        for (int i = 0; i < PL_BLOCK; i++) {
            if (!isfinite(o[i]) || !isfinite(a[i])) *finite = false;
            if (fabsf(o[i]) > peak) peak = fabsf(o[i]);
        }
    }
    return peak;
}

// the level of a sine of hz after the sound's filter, dB
static float through(const pl_sound_t *s, float hz) {
    pl_fx_t f;
    pl_fx_init(&f);
    float x[PL_BLOCK], sq = 0, in = 0, ph = 0;
    int nb = 44100 / 4 / PL_BLOCK;
    for (int b = 0; b < nb; b++) {
        for (int i = 0; i < PL_BLOCK; i++) {
            x[i] = 0.5f * sinf(ph);
            ph += 6.2831853f * hz / 44100.0f;
        }
        float k[PL_NPARAM], lvl;
        pl_fx_mods(&f, s, 60.0f, 0.0f, 0.0f, PL_BLOCK, k, &lvl);
        for (int i = 0; i < PL_BLOCK; i++) in += x[i] * x[i];
        pl_fx_filter(&f, s, k, 60.0f, 0.0f, x, PL_BLOCK);
        if (b > nb / 2)
            for (int i = 0; i < PL_BLOCK; i++) sq += x[i] * x[i];
    }
    return 10.0f * log10f(sq / (in / 2) + 1e-20f);
}

static void test_fx(void) {
    pl_sound_t s;
    pl_sound_default(&s);
    CHECK(s.filter == PF_OFF, "the filter starts OFF");
    CHECK(fabsf(through(&s, 5000)) < 0.2f, "OFF passes: %g dB", through(&s, 5000));
    s.filter = PF_LP12;
    s.v[PP_CUTOFF] = 0.48f;   // ~550 Hz
    s.v[PP_RESO] = 0;
    char t[24];
    pl_param_text(&s, PP_CUTOFF, t, sizeof t);
    CHECK(!strcmp(t, "557 Hz"), "cutoff text %s", t);
    float lo = through(&s, 100), hi = through(&s, 8000);
    CHECK(lo > -1.5f && hi < -30.0f, "LP12: 100 Hz %g dB, 8 kHz %g dB", lo, hi);
    s.filter = PF_LP24;
    float hi24 = through(&s, 8000);
    CHECK(hi24 < hi - 20.0f, "LP24 steeper: %g vs %g dB", hi24, hi);
    s.filter = PF_HP;
    CHECK(through(&s, 100) < -20.0f && through(&s, 8000) > -1.0f, "HP");
    s.filter = PF_BP;
    CHECK(through(&s, 557) > -1.5f && through(&s, 8000) < -15.0f, "BP");
    s.filter = PF_NOTCH;
    CHECK(through(&s, 557) < -20.0f && through(&s, 8000) > -1.0f, "NOTCH");
    // full resonance, full drive, a loud low note: finite and bounded
    s.filter = PF_LP24;
    s.v[PP_RESO] = 1;
    s.v[PP_DRIVE] = 1;
    float r = through(&s, 557);
    CHECK(isfinite(r) && r < 40.0f, "resonant LP24: %g dB", r);

    // the matrix: nothing in it leaves the knobs alone
    pl_sound_default(&s);
    pl_fx_t f;
    pl_fx_init(&f);
    float k[PL_NPARAM], lvl;
    pl_fx_mods(&f, &s, 60, 1, 0, PL_BLOCK, k, &lvl);
    CHECK(!memcmp(k, s.v, sizeof k) && lvl == 1.0f, "no modulation: the knobs as they are");
    // LFO 1 -> TIMBRE +100%: swings it, within 0..1
    s.slot[0] = (pl_slot_t){PS_LFO1, PD_TIMBRE, 1.0f};
    s.v[PP_LFO1_RATE] = 0.7f;   // ~2.5 Hz
    float mn = 1, mx = 0;
    for (int b = 0; b < 44100 / PL_BLOCK; b++) {
        pl_fx_mods(&f, &s, 60, 1, 0, PL_BLOCK, k, &lvl);
        mn = fminf(mn, k[PP_TIMBRE]);
        mx = fmaxf(mx, k[PP_TIMBRE]);
    }
    CHECK(mn == 0.0f && mx == 1.0f, "LFO -> TIMBRE swings %g..%g", mn, mx);
    // VELOCITY -> PITCH +100%: an octave on the FREQ knob
    s.slot[0] = (pl_slot_t){PS_VELOCITY, PD_PITCH, 1.0f};
    pl_fx_mods(&f, &s, 60, 1, 0, PL_BLOCK, k, &lvl);
    pl_patch_t p;
    pl_knobs_patch(&s, k, &p);
    CHECK(fabsf(p.note - 72.0f) < 0.01f, "velocity -> pitch: note %g", p.note);
    // WHEEL -> LEVEL -100%: silent at full wheel
    s.slot[1] = (pl_slot_t){PS_WHEEL, PD_LEVEL, 0.0f};
    pl_fx_mods(&f, &s, 60, 1, 1, PL_BLOCK, k, &lvl);
    CHECK(lvl == 0.0f, "wheel -> level: %g", lvl);

    // the filter envelope: up on a note, to sustain, down after the key
    pl_sound_default(&s);
    s.v[PP_FA] = 0;   // 1 ms
    pl_fx_init(&f);
    pl_fx_note_on(&f);
    for (int b = 0; b < 44100 / PL_BLOCK; b++) pl_fx_mods(&f, &s, 60, 1, 0, PL_BLOCK, k, &lvl);
    CHECK(fabsf(f.fenv - s.v[PP_FS]) < 0.01f, "sustains at %g: %g", s.v[PP_FS], f.fenv);
    pl_fx_gate_off(&f);
    for (int b = 0; b < 44100 * 3 / PL_BLOCK; b++) pl_fx_mods(&f, &s, 60, 1, 0, PL_BLOCK, k, &lvl);
    CHECK(f.fenv < 0.01f, "released: %g", f.fenv);
    printf("plaits: filter (5 types, drive, envelope) and modulation %s\n", failures ? "FAILED" : "ok");
}

int main(void) {
    test_fx();
    pl_voice_t *v = pl_voice_new(al);
    CHECK(v, "voice");
    if (!v) return 1;

    // the mapping
    pl_sound_t s;
    pl_sound_default(&s);
    pl_patch_t p;
    pl_sound_patch(&s, &p);
    CHECK(p.note == 60 && p.fm_amt == 0 && p.timbre_amt == 0 && p.harmonics == 0.5f, "default patch");
    s.v[PP_FREQ] = 0.375f;
    s.v[PP_FM_AMT] = 1;
    pl_sound_patch(&s, &p);
    CHECK(p.note == 48 && p.fm_amt == 1, "freq -1 oct, fm +1: %g %g", p.note, p.fm_amt);
    char t[24];
    pl_param_text(&s, PP_FREQ, t, sizeof t);
    CHECK(!strcmp(t, "-1 oct"), "freq text %s", t);

    // every model
    for (int e = 0; e < PL_ENGINES; e++) {
        pl_sound_default(&s);
        s.engine = e;
        bool fin = true;
        float pk = play(v, &s, &fin);
        CHECK(fin, "%s: not finite", PL_ENGINE_NAMES[e]);
        CHECK(pk > 0.02f && pk <= 1.01f, "%s: peak %g", PL_ENGINE_NAMES[e], pk);
        CHECK(pl_voice_engine(v) == e, "%s: plays %d", PL_ENGINE_NAMES[e], pl_voice_engine(v));
    }
    // every factory preset
    for (int i = 0; i < PL_NPRESETS; i++) {
        bool fin = true;
        pl_sound_t ps;
        pl_preset(i, &ps);
        CHECK(ps.filter == PF_OFF && ps.slot[0].src == PS_NONE && ps.v[PP_CUTOFF] == PL_PARAMS[PP_CUTOFF].def,
              "%s: filter off, no modulation", PL_PRESETS[i].name);
        float pk = play(v, &ps, &fin);
        CHECK(fin, "%s: not finite", PL_PRESETS[i].name);
        CHECK(pk > 0.02f && pk <= 1.01f, "%s: peak %g", PL_PRESETS[i].name, pk);
        for (int k = 0; k < PL_NPANEL; k++)
            CHECK(PL_PRESETS[i].s.v[k] >= 0 && PL_PRESETS[i].s.v[k] <= 1, "%s: param %d", PL_PRESETS[i].name, k);
    }
    pl_voice_free(v, free);
    printf("plaits: %d models, %d presets, %s\n", PL_ENGINES, PL_NPRESETS, failures ? "FAILED" : "ok");
    return failures != 0;
}
