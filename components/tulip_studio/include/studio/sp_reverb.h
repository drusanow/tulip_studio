// sp_reverb.h - AMY's stereo reverb, for any app: the Stautner-Puckette
// 4-line feedback network (after Pd's rev2~) with AMY's 6 early-reflection
// stages in front, the same delay lengths, liveness, crossover and damping.
// It is what reverb="level,liveness,damping,xover" does on the Tulip and the
// AMYboard, so the sketches' settings sound the same here.
//
// Header-only and plain C: it compiles into the app's own (noflash) DSP
// object. The lines are int16 (+-4 full scale), 55 KB an instance: allocate
// them in PSRAM (sp_reverb_bytes()).
#pragma once

#include <stdint.h>
#include <string.h>

// AMY's delays, in samples at 44.1 kHz: 4 reverb lines, 6 early reflections
static const int SP_LEN[10] = {2586, 3062, 3286, 3798, 3319, 1920, 1138, 855, 722, 602};
#define SP_TOTAL (2586 + 3062 + 3286 + 3798 + 3319 + 1920 + 1138 + 855 + 722 + 602)
#define SP_SCALE 8192.0f

typedef struct {
    int16_t *line[10];
    int pos[10];
    float f[4];                 // the loop's low-pass states
    float coef, gain, live;     // from sp_reverb_set()
} sp_reverb_t;

static inline unsigned sp_reverb_bytes(void) { return SP_TOTAL * sizeof(int16_t); }

// mem: sp_reverb_bytes() of it, owned by the caller
static inline void sp_reverb_init(sp_reverb_t *r, void *mem) {
    memset(r, 0, sizeof *r);
    int16_t *p = (int16_t *)mem;
    memset(p, 0, sp_reverb_bytes());
    for (int i = 0; i < 10; i++) {
        r->line[i] = p;
        p += SP_LEN[i];
    }
    r->coef = 6.2832f * 3000.0f / 44100.0f;
    r->gain = 0.5f;
    r->live = 0.85f;
}

static inline void sp_reverb_clear(sp_reverb_t *r) {
    if (r->line[0]) memset(r->line[0], 0, sp_reverb_bytes());
    r->f[0] = r->f[1] = r->f[2] = r->f[3] = 0;
}

// liveness 0..1 (how much goes round again: longer), damping 0..1 (how much
// darker each pass is above the crossover), crossover in Hz (AMY: 3000)
static inline void sp_reverb_set(sp_reverb_t *r, float liveness, float damping, float xover_hz) {
    float c = 6.2832f * xover_hz / 44100.0f;
    r->coef = c > 1 ? 1 : (c < 0 ? 0 : c);
    r->gain = 1.0f - damping;
    r->live = liveness;
}

static inline float sp_rd(const sp_reverb_t *r, int k) { return r->line[k][r->pos[k]] * (1.0f / SP_SCALE); }
static inline void sp_wr(sp_reverb_t *r, int k, float x) {
    x *= SP_SCALE;
    r->line[k][r->pos[k]] = (int16_t)(x > 32767 ? 32767 : (x < -32768 ? -32768 : x));
    if (++r->pos[k] >= SP_LEN[k]) r->pos[k] = 0;
}
// AMY's LPF(): smooth, cross-fade with the dry by gain, scale by liveness / 2
static inline float sp_lpf(sp_reverb_t *r, int k, float x) {
    r->f[k] += r->coef * (x - r->f[k]);
    return 0.5f * r->live * (r->f[k] + r->gain * (x - r->f[k]));
}

// Adds the wet signal (times level) into out_l / out_r. in_r may be NULL
// (mono in).
static inline void sp_reverb_run(sp_reverb_t *r, const float *in_l, const float *in_r, float *out_l,
                                 float *out_r, int n, float level) {
    for (int i = 0; i < n; i++) {
        float il = in_l[i], ir = in_r ? in_r[i] : il;
        // early reflections: 6 stages, each sum / difference with a delay
        float ra = 0.0625f * ir, la = 0.0625f * il, d;
        for (int k = 4; k < 9; k++) {
            d = sp_rd(r, k);
            sp_wr(r, k, la);
            la = ra - d;
            ra += d;
        }
        d = sp_rd(r, 9);
        sp_wr(r, 9, la);
        la = d;
        // the reverb lines, through the Hadamard matrix
        float d1 = sp_lpf(r, 0, sp_rd(r, 0)) + ra;
        float d2 = sp_lpf(r, 1, sp_rd(r, 1)) + la;
        float d3 = sp_lpf(r, 2, sp_rd(r, 2));
        float d4 = sp_lpf(r, 3, sp_rd(r, 3));
        out_r[i] += level * d1;
        out_l[i] += level * d2;
        sp_wr(r, 0, d1 + d2 + d3 + d4);
        sp_wr(r, 1, d1 - d2 + d3 - d4);
        sp_wr(r, 2, d1 + d2 - d3 - d4);
        sp_wr(r, 3, d1 - d2 - d3 + d4);
    }
}
