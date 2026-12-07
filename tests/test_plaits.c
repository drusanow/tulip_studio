// test_plaits.c - host tests for PLAITS: every model and every factory
// preset sounds, stays finite and in range, and a patch maps as VCV's
// Macro Oscillator 2 does.   make -C tests test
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

int main(void) {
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
        float pk = play(v, &PL_PRESETS[i].s, &fin);
        CHECK(fin, "%s: not finite", PL_PRESETS[i].name);
        CHECK(pk > 0.02f && pk <= 1.01f, "%s: peak %g", PL_PRESETS[i].name, pk);
        for (int k = 0; k < PL_NPARAM; k++)
            CHECK(PL_PRESETS[i].s.v[k] >= 0 && PL_PRESETS[i].s.v[k] <= 1, "%s: param %d", PL_PRESETS[i].name, k);
    }
    pl_voice_free(v, free);
    printf("plaits: %d models, %d presets, %s\n", PL_ENGINES, PL_NPRESETS, failures ? "FAILED" : "ok");
    return failures != 0;
}
