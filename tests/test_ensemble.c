// test_ensemble.c - host tests for ENSEMBLE: every preset and every
// twist / warp / scale mode sounds, stays finite and in range; voices
// steal and release; the budget holds; the modulation matrix moves things.
//   make -C tests test
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "en_synth.h"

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

// seconds of audio: the peak, and whether it stayed finite
static float run(en_engine_t *e, float secs, bool *finite) {
    float l[48], r[48], peak = 0;
    for (int b = 0; b < (int)(secs * 44100 / 48); b++) {
        memset(l, 0, sizeof l);
        memset(r, 0, sizeof r);
        en_render(e, l, r, 48);
        for (int i = 0; i < 48; i++) {
            if (!isfinite(l[i]) || !isfinite(r[i])) *finite = false;
            if (fabsf(l[i]) > peak) peak = fabsf(l[i]);
            if (fabsf(r[i]) > peak) peak = fabsf(r[i]);
        }
    }
    return peak;
}

static void chord(en_engine_t *e, int n) {
    static const int notes[] = {48, 55, 60, 64, 67, 71};
    for (int i = 0; i < n; i++) en_note_on(e, 0, notes[i], notes[i], 0.8f);
}

int main(void) {
    static en_engine_t e;
    CHECK(en_init(&e, al), "init");
    CHECK(e.nvoices == EN_VOICES_MAX && e.rev, "voices %d, reverb %p", e.nvoices, e.rev);

    // the budget
    en_patch_t p;
    en_patch_default(&p);
    p.voices = 6, p.pairs = 16;
    CHECK(en_pairs_per_voice(&p) == EN_PAIR_BUDGET / 6, "6 voices: %d pairs", en_pairs_per_voice(&p));
    p.voices = 1;
    CHECK(en_pairs_per_voice(&p) == EN_PAIR_BUDGET, "1 voice: %d pairs", en_pairs_per_voice(&p));

    // silent until played; then sounds; then dies away after the release
    bool fin = true;
    CHECK(run(&e, 0.2f, &fin) == 0.0f, "silent at start");
    chord(&e, 4);
    CHECK(en_active_voices(&e) == 4, "4 voices: %d", en_active_voices(&e));
    float pk = run(&e, 1.0f, &fin);
    CHECK(pk > 0.05f && pk < 1.5f && fin, "chord: peak %g", pk);
    en_note_on(&e, 0, 72, 72, 1.0f);   // a 5th note steals one
    CHECK(en_active_voices(&e) == 4, "stolen: %d", en_active_voices(&e));
    en_all_off(&e, -1);
    run(&e, 8.0f, &fin);
    CHECK(en_active_voices(&e) == 0, "released: %d", en_active_voices(&e));

    // every twist x warp x scale mode
    for (int t = 0; t < 3; t++)
        for (int w = 0; w < 3; w++)
            for (int s = 0; s < 3; s++) {
                en_patch_default(&e.p);
                e.p.twist_mode = t, e.p.warp_mode = w, e.p.scale_mode = s;
                e.p.v[EP_TWIST] = 0.6f, e.p.v[EP_WARP] = 0.6f, e.p.v[EP_FM] = 0.4f;
                fin = true;
                chord(&e, 3);
                pk = run(&e, 0.5f, &fin);
                CHECK(fin && pk > 0.02f && pk < 1.5f, "%s %s %s: peak %g", EN_TWIST_NAMES[t], EN_WARP_NAMES[w],
                      EN_SCALE_MODE_NAMES[s], pk);
                en_all_off(&e, -1);
                run(&e, 6.0f, &fin);
            }

    // every preset, with all the voices it has
    for (int i = 0; i < EN_NPRESETS; i++) {
        const char *name = en_preset(i, &e.p);
        fin = true;
        chord(&e, e.p.voices < 4 ? e.p.voices : 4);
        en_wheel(&e, 0.7f);
        pk = run(&e, 1.5f, &fin);
        CHECK(fin && pk > 0.02f && pk < 1.5f, "%s: peak %g", name, pk);
        en_all_off(&e, -1);
        run(&e, 10.0f, &fin);
        CHECK(en_active_voices(&e) == 0, "%s: still %d voices", name, en_active_voices(&e));
        char t[32];
        for (int k = 0; k < EN_NPARAM; k++) en_param_text(&e.p, k, t, sizeof t);
    }

    // a modulation slot moves the sound: a slow LFO 1 on WARP makes the
    // brightness (zero crossings per 50 ms) swing; without it, it holds
    float swing[2];
    for (int k = 0; k < 2; k++) {
        en_patch_default(&e.p);
        e.p.warp_mode = EN_WARP_CHEBY;
        e.p.v[EP_REV_MIX] = 0;
        e.p.v[EP_LFO1_RATE] = 0.5f;   // 0.6 Hz
        e.p.slot[0] = (en_slot_t){k ? ES_LFO1 : ES_NONE, ED_WARP, 1.0f};
        en_note_on(&e, 0, 48, 48, 1.0f);
        fin = true;
        run(&e, 0.3f, &fin);
        int lo = 1 << 30, hi = 0;
        float l[48], r[48], last = 0;
        for (int w = 0; w < 40; w++) {
            int zc = 0;
            for (int b = 0; b < 46; b++) {
                memset(l, 0, sizeof l);
                memset(r, 0, sizeof r);
                en_render(&e, l, r, 48);
                for (int i = 0; i < 48; i++) {
                    if ((l[i] < 0) != (last < 0)) zc++;
                    last = l[i];
                }
            }
            if (zc < lo) lo = zc;
            if (zc > hi) hi = zc;
        }
        swing[k] = (float)(hi - lo) / (float)(hi > 0 ? hi : 1);
        en_all_off(&e, -1);
        run(&e, 6.0f, &fin);
    }
    CHECK(swing[1] > swing[0] + 0.2f, "LFO on WARP: brightness swing %g, without %g", swing[1], swing[0]);

    printf("ensemble: %d presets, 27 modes, voices, budget %d pairs, matrix: %s\n", EN_NPRESETS,
           EN_PAIR_BUDGET, failures ? "FAILED" : "ok");
    return failures != 0;
}
