// pl_fx.c - PLAITS's filter and modulators (see pl_patch.h): two LFOs, a mod
// envelope, the filter envelope, a 6-slot matrix and a drive + state-variable
// filter after the oscillator. The modulators run once per chunk of the
// voice (12 frames); the filter per frame, its coefficients per chunk.
#include <math.h>
#include <string.h>

#include "pl_patch.h"

static float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

// 2^x, about 0.01% off: enough for envelopes, LFO rates and the cutoff
static float fexp2(float x) {
    if (x < -126.0f) return 0.0f;
    int i = (int)x;
    if (x < (float)i) i--;   // floor
    float fr = x - (float)i;
    float m = 1.0f + fr * (0.6951786f + fr * (0.2261712f + fr * 0.0786225f));
    union { float f; int32_t u; } v = {.f = m};
    v.u = (int32_t)((uint32_t)v.u + ((uint32_t)i << 23));
    return v.f;
}

// sine of a phase 0..1, about 0.1% off
static float fsin1(float ph) {
    float x = ph * 2.0f - 1.0f;
    float y = 4.0f * (x - x * (x < 0 ? -x : x));
    y = 0.225f * (y * (y < 0 ? -y : y) - y) + y;
    return -y;
}

float pl_env_time(float k) { return 0.001f * fexp2(k * 13.2877f); }
float pl_lfo_hz(float k) { return 0.02f * fexp2(k * 9.9658f); }

static float rnd01(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return (float)(*s >> 8) * (1.0f / 16777216.0f);
}

void pl_fx_init(pl_fx_t *f) {
    memset(f, 0, sizeof *f);
    f->seed = 0x1234567u;
    f->mst = 1;
    f->fst = 2;
}

void pl_fx_note_on(pl_fx_t *f) {
    f->mst = 0;
    f->menv = 0.0f;
    f->fst = 0;   // from where it is: no click on a fast retrigger
    f->rnd = rnd01(&f->seed);
}

void pl_fx_gate_off(pl_fx_t *f) { f->fst = 2; }

static void lfos(pl_fx_t *f, const pl_sound_t *s, int n) {
    for (int i = 0; i < 2; i++) {
        float ph = f->lfo_ph[i] + pl_lfo_hz(s->v[i ? PP_LFO2_RATE : PP_LFO1_RATE]) * (float)n / PL_SR;
        if (ph >= 1.0f) {
            ph -= (float)(int)ph;
            f->lfo_sh[i] = rnd01(&f->seed) * 2.0f - 1.0f;
        }
        f->lfo_ph[i] = ph;
        float v;
        switch (s->lfo_shape[i]) {
        case PLF_TRI: v = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f; break;
        case PLF_SAW: v = ph * 2.0f - 1.0f; break;
        case PLF_SQUARE: v = ph < 0.5f ? 1.0f : -1.0f; break;
        case PLF_SH: v = f->lfo_sh[i]; break;
        default: v = fsin1(ph); break;
        }
        f->lfo[i] = v;
    }
}

// an exponential stage's factor for n frames (about 3 time constants in t)
static float stage_k(float t, int n) { return fexp2(-1.4427f * (float)n / (t * 0.3f * PL_SR)); }

static void envs(pl_fx_t *f, const pl_sound_t *s, int n) {
    if (f->mst == 0) {
        f->menv += (float)n / (pl_env_time(s->v[PP_MENV_A]) * PL_SR);
        if (f->menv >= 1.0f) {
            f->menv = 1.0f;
            f->mst = 1;
        }
    } else {
        f->menv *= stage_k(pl_env_time(s->v[PP_MENV_D]), n);
    }
    float sus = s->v[PP_FS];
    if (f->fst == 0) {
        f->fenv += (float)n / (pl_env_time(s->v[PP_FA]) * PL_SR);
        if (f->fenv >= 1.0f) {
            f->fenv = 1.0f;
            f->fst = 1;
        }
    } else if (f->fst == 1) {
        f->fenv = sus + (f->fenv - sus) * stage_k(pl_env_time(s->v[PP_FD]), n);
    } else {
        f->fenv *= stage_k(pl_env_time(s->v[PP_FR]), n);
    }
}

static const uint8_t DST_KNOB[PL_NDST] = {
    [PD_PITCH] = PP_FREQ,     [PD_HARM] = PP_HARM,     [PD_TIMBRE] = PP_TIMBRE, [PD_MORPH] = PP_MORPH,
    [PD_COLOUR] = PP_COLOUR,  [PD_DECAY] = PP_DECAY,   [PD_CUTOFF] = PP_CUTOFF, [PD_RESO] = PP_RESO,
    [PD_DRIVE] = PP_DRIVE,
};

void pl_fx_mods(pl_fx_t *f, const pl_sound_t *s, float note, float vel, float wheel, int n, float *k,
                float *lvl) {
    lfos(f, s, n);
    envs(f, s, n);
    memcpy(k, s->v, sizeof s->v);
    *lvl = 1.0f;
    float src[PL_NSRC] = {0};
    src[PS_LFO1] = f->lfo[0];
    src[PS_LFO2] = f->lfo[1];
    src[PS_MENV] = f->menv;
    src[PS_FENV] = f->fenv;
    src[PS_VELOCITY] = vel;
    src[PS_WHEEL] = wheel;
    src[PS_RANDOM] = f->rnd;
    float key = (note - 60.0f) * (1.0f / 48.0f);
    src[PS_KEY] = key < -1.0f ? -1.0f : (key > 1.0f ? 1.0f : key);
    bool any = false;
    for (int i = 0; i < PL_SLOTS; i++) {
        const pl_slot_t *sl = &s->slot[i];
        if (sl->src == PS_NONE || sl->src >= PL_NSRC || sl->dst >= PL_NDST) continue;
        float m = src[sl->src] * (sl->amt * 2.0f - 1.0f);
        any = true;
        if (sl->dst == PD_LEVEL)
            *lvl += m;
        else if (sl->dst == PD_PITCH)
            k[PP_FREQ] += m * (12.0f / 96.0f);   // full amount: an octave (FREQ spans 8)
        else
            k[DST_KNOB[sl->dst]] += m;
    }
    if (!any) return;
    for (int i = 0; i < PL_NPARAM; i++) k[i] = clamp01(k[i]);
    *lvl = *lvl < 0.0f ? 0.0f : (*lvl > 2.0f ? 2.0f : *lvl);
}

float pl_cutoff_hz(const float *k, float note, float vel, float fenv) {
    float oct = k[PP_CUTOFF] * 10.0f                           // 20 Hz .. 20 kHz
                + fenv * (k[PP_FENV] * 2.0f - 1.0f) * 8.0f     // the envelope, +-8 octaves
                + (k[PP_FKBD] * 2.0f - 1.0f) * (note - 60.0f) * (1.0f / 12.0f)   // -100..+100%
                + k[PP_FVEL] * vel * 4.0f;
    float hz = 20.0f * fexp2(oct);
    return hz < 10.0f ? 10.0f : (hz > 0.45f * PL_SR ? 0.45f * PL_SR : hz);
}

// a soft clip: tanh's shape, 1 at 3 and over
static float sat(float x) {
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

void pl_fx_filter(pl_fx_t *f, const pl_sound_t *s, const float *k, float note, float vel, float *x, int n) {
    if (s->filter == PF_OFF || s->filter >= PL_NFILTER) return;
    float d = k[PP_DRIVE];
    if (d > 0.002f) {
        float g = 1.0f + d * d * 15.0f, norm = 1.0f / sat(g);
        for (int i = 0; i < n; i++) x[i] = sat(x[i] * g) * norm;
    }
    // Simper's trapezoidal SVF; LP24 is two, Butterworth-spaced, the
    // resonance on the second
    float hz = pl_cutoff_hz(k, note, vel, f->fenv);
    float g = tanf(3.14159265f * hz / PL_SR);
    float res = k[PP_RESO];
    float kq = 2.0f - 1.96f * res;
    int stages = s->filter == PF_LP24 ? 2 : 1;
    for (int st = 0; st < stages; st++) {
        float q = stages == 2 ? (st == 0 ? 1.848f : 0.765f * (1.0f - 0.97f * res)) : kq;
        float a1 = 1.0f / (1.0f + g * (g + q)), a2 = g * a1, a3 = g * a2;
        float c1 = f->s1[st], c2 = f->s2[st];
        for (int i = 0; i < n; i++) {
            float v0 = x[i], v3 = v0 - c2;
            float v1 = a1 * c1 + a2 * v3;
            float v2 = c2 + a2 * c1 + a3 * v3;
            c1 = 2.0f * v1 - c1;
            c2 = 2.0f * v2 - c2;
            switch (s->filter) {
            case PF_BP: x[i] = q * v1; break;   // unity at the peak
            case PF_HP: x[i] = v0 - q * v1 - v2; break;
            case PF_NOTCH: x[i] = v0 - q * v1; break;
            default: x[i] = v2; break;
            }
        }
        // (denormals: a silent filter decays to tiny values; flush them)
        f->s1[st] = fabsf(c1) < 1e-15f ? 0.0f : c1;
        f->s2[st] = fabsf(c2) < 1e-15f ? 0.0f : c2;
    }
}
