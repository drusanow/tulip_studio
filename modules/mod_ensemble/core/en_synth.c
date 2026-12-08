// en_synth.c - see en_synth.h.
#include "en_synth.h"

#include <stdio.h>
#include <string.h>

#include "studio/sp_reverb.h"

const en_param_info_t EN_PARAMS[EN_NPARAM] = {
    [EP_ROOT] = {"root", "ROOT", 0.0f},
    [EP_PITCH] = {"pitch", "PITCH", 0.5f},
    [EP_SPREAD] = {"spread", "SPREAD", 0.375f},
    [EP_DETUNE] = {"detune", "DETUNE", 0.0f},
    [EP_BALANCE] = {"balance", "BALANCE", 0.5f},
    [EP_FM] = {"cross_fm", "CROSS FM", 0.0f},
    [EP_TWIST] = {"twist", "TWIST", 0.0f},
    [EP_WARP] = {"warp", "WARP", 0.0f},
    [EP_SCALE] = {"scale", "SCALE", 0.333f},
    [EP_XFADE] = {"xfade", "NOTE GLIDE", 0.866f},
    [EP_ATTACK] = {"attack", "ATTACK", 0.15f},
    [EP_DECAY] = {"decay", "DECAY", 0.5f},
    [EP_SUSTAIN] = {"sustain", "SUSTAIN", 0.8f},
    [EP_RELEASE] = {"release", "RELEASE", 0.45f},
    [EP_VEL] = {"velocity", "VELOCITY", 0.5f},
    [EP_LEVEL] = {"level", "LEVEL", 0.7f},
    [EP_LFO1_RATE] = {"lfo1_rate", "LFO 1 RATE", 0.35f},
    [EP_LFO2_RATE] = {"lfo2_rate", "LFO 2 RATE", 0.2f},
    [EP_MENV_ATTACK] = {"menv_attack", "MOD ENV ATTACK", 0.1f},
    [EP_MENV_DECAY] = {"menv_decay", "MOD ENV DECAY", 0.5f},
    [EP_REV_MIX] = {"rev_mix", "REVERB", 0.25f},
    [EP_REV_SIZE] = {"rev_size", "SIZE", 0.6f},
    [EP_REV_TONE] = {"rev_tone", "DAMPING", 0.5f},
};

const char *const EN_SRC_NAMES[EN_NSRC] = {"-", "LFO 1", "LFO 2", "MOD ENV", "VELOCITY", "WHEEL", "RANDOM", "KEY"};
const char *const EN_DST_NAMES[EN_NDST] = {"PITCH", "ROOT", "SPREAD", "DETUNE", "BALANCE",
                                           "CROSS FM", "TWIST", "WARP", "LEVEL"};
const char *const EN_SHAPE_NAMES[EN_NSHAPE] = {"SINE", "TRI", "SAW", "SQUARE", "S+H"};
const char *const EN_SCALE_MODE_NAMES[3] = {"12TET", "OCTAVE", "FREE"};
const char *const EN_FM_MODE_NAMES[3] = {"UP", "ALL", "DOWN"};
const char *const EN_TWIST_NAMES[3] = {"FEEDBACK", "PULSAR", "CRUSH"};
const char *const EN_WARP_NAMES[3] = {"FOLD", "CHEBY", "SEGMENT"};
const char *const EN_SPLIT_NAMES[3] = {"ALTERNATE", "LOW / HIGH", "LOWEST / REST"};

// the firmware's 30 scales (quantizer.hh), by mode and slot
static const char *const SCALE_NAMES[3][EN_NSCALES] = {
    {"octaves", "fifths", "major triad", "minor triad", "minor 4 notes", "0 3 5 10",
     "0 1 5 8", "circle of fifths", "0 3 5 7", "all semitones"},
    {"harmonics 2-3", "harmonics 4-7", "harmonics 8-15", "odd harmonics", "pythagorean 3",
     "pythagorean 5", "just 4", "just 6", "5-TET", "7-TET"},
    {"fifths spiral", "whole tone", "MLT 2", "MLT 3", "MLT 4", "Bohlen-Pierce", "B-P major",
     "B-P minor", "Carlos alpha", "Carlos beta"},
};

void en_patch_default(en_patch_t *p) {
    memset(p, 0, sizeof *p);
    for (int i = 0; i < EN_NPARAM; i++) p->v[i] = EN_PARAMS[i].def;
    p->scale_mode = EN_SCALE_12TET;
    p->fm_mode = EN_FM_ALL;
    p->twist_mode = EN_TWIST_FEEDBACK;
    p->warp_mode = EN_WARP_FOLD;
    p->stereo_mode = EN_SPLIT_ALTERNATE;
    p->freeze_mode = EN_SPLIT_LOW_HIGH;
    p->voices = 4;
    p->pairs = 3;
    p->lfo_shape[0] = EL_SINE;
    p->lfo_shape[1] = EL_TRIANGLE;
    for (int s = 0; s < EN_SLOTS; s++) p->slot[s] = (en_slot_t){ES_NONE, ED_TWIST, 0.5f};
}

int en_pairs_per_voice(const en_patch_t *p) {
    int v = p->voices < 1 ? 1 : (p->voices > EN_VOICES_MAX ? EN_VOICES_MAX : p->voices);
    int most = EN_PAIR_BUDGET / v;
    int n = p->pairs < 1 ? 1 : p->pairs;
    if (n > most) n = most;
    if (n > EN_MAX_PAIRS) n = EN_MAX_PAIRS;
    return n < 1 ? 1 : n;
}

int en_scale_index(const en_patch_t *p) {
    int g = (int)(p->v[EP_SCALE] * 9.0f + 0.5f);
    return g < 0 ? 0 : (g > 9 ? 9 : g);
}

// --- maths without libm (the render path) -------------------------------------------------

static float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

// 2^x, about 0.01% off: enough for envelope, LFO and balance curves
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
    float x = ph * 2.0f - 1.0f;              // -1..1 for 0..1
    float y = 4.0f * (x - x * (x < 0 ? -x : x));
    y = 0.225f * (y * (y < 0 ? -y : y) - y) + y;
    return -y;
}

// the firmware's "avoid CV noise near 0"
static float crop(float k) { return k < 0.01f ? 0.0f : (k - 0.01f) * (1.0f / 0.99f); }

// seconds of an envelope stage: 1 ms .. 10 s
static float env_time(float k) { return 0.001f * fexp2(k * 13.2877f); }
static float lfo_hz(float k) { return 0.02f * fexp2(k * 9.9658f); }   // 0.02 .. 20 Hz

// --- the knobs as the firmware maps them (control.hh) ---------------------------------------

static void map_params(const en_patch_t *p, const float *k, float note, int pairs, en_osc_params_t *o) {
    o->root = k[EP_ROOT] * 36.0f;                           // up to 3 octaves up the scale
    o->pitch = note + (k[EP_PITCH] - 0.5f) * 72.0f;         // the module's +-3 octaves
    o->spread = k[EP_SPREAD] * (10.0f / 16.0f) * 12.0f;
    float d = k[EP_DETUNE];
    o->detune = d * d * d * d * (10.0f / 16.0f);
    float b = k[EP_BALANCE] * 2.0f - 1.0f;
    o->balance = fexp2(b * b * b * 4.0f);                   // 1/16 .. 16
    float c = k[EP_XFADE];
    o->crossfade = (1.0f - c * c) * 0.5f;
    float fm = crop(k[EP_FM]) * 6.0f / (float)pairs;
    o->fm_mode = p->fm_mode;
    o->fm = fm * (p->fm_mode == EN_FM_UP ? 6.0f : p->fm_mode == EN_FM_ALL ? 0.9f : 4.0f);
    float t = crop(k[EP_TWIST]);
    o->twist_mode = p->twist_mode;
    o->twist = p->twist_mode == EN_TWIST_FEEDBACK ? t * t * 0.7f
               : p->twist_mode == EN_TWIST_PULSAR ? fexp2(t * t * 6.0f)
                                                  : t * t * 0.5f;
    float w = crop(k[EP_WARP]);
    o->warp_mode = p->warp_mode;
    o->warp = p->warp_mode == EN_WARP_FOLD ? w * w * 0.9f + 0.004f : w;
    o->scale_mode = p->scale_mode;
    int g = (int)(k[EP_SCALE] * 9.0f + 0.5f);
    o->scale = g < 0 ? 0 : (g > 9 ? 9 : g);
    o->pairs = pairs;
    o->stereo_mode = p->stereo_mode;
    o->freeze = p->freeze;
    o->freeze_mode = p->freeze_mode;
}

void en_param_text(const en_patch_t *p, int i, char *out, int len) {
    float k = p->v[i];
    switch (i) {
    case EP_ROOT:
        snprintf(out, len, "+%.1f st", k * 36.0f);
        break;
    case EP_PITCH: {
        float st = (k - 0.5f) * 72.0f;
        snprintf(out, len, st > -0.05f && st < 0.05f ? "0" : "%+.1f st", st);
        break;
    }
    case EP_SPREAD:
        snprintf(out, len, "%.2f st", k * (10.0f / 16.0f) * 12.0f);
        break;
    case EP_DETUNE:
        snprintf(out, len, "%.0f ct", k * k * k * k * (10.0f / 16.0f) * 100.0f);
        break;
    case EP_BALANCE: {
        float b = k * 2.0f - 1.0f;
        float r = fexp2(b * b * b * 4.0f);
        if (r > 0.97f && r < 1.03f)
            snprintf(out, len, "even");
        else
            snprintf(out, len, r < 1.0f ? "low x%.1f" : "high x%.1f", r < 1.0f ? 1.0f / r : r);
        break;
    }
    case EP_SCALE: {
        int g = en_scale_index(p);
        snprintf(out, len, "%d %s", g + 1, SCALE_NAMES[p->scale_mode % 3][g]);
        break;
    }
    case EP_ATTACK:
    case EP_DECAY:
    case EP_RELEASE:
    case EP_MENV_ATTACK:
    case EP_MENV_DECAY: {
        float t = env_time(k);
        if (t < 1.0f)
            snprintf(out, len, "%.0f ms", t * 1000.0f);
        else
            snprintf(out, len, "%.1f s", t);
        break;
    }
    case EP_LFO1_RATE:
    case EP_LFO2_RATE: {
        float hz = lfo_hz(k);
        snprintf(out, len, hz < 1.0f ? "%.2f Hz" : "%.1f Hz", hz);
        break;
    }
    default:
        snprintf(out, len, "%d%%", (int)(k * 100.0f + 0.5f));
        break;
    }
}

// --- engine -------------------------------------------------------------------------------------

static uint32_t rnd(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}
static float rnd_bi(uint32_t *s) { return (float)(rnd(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }

bool en_init(en_engine_t *e, void *(*alloc)(size_t)) {
    memset(e, 0, sizeof *e);
    en_patch_default(&e->p);
    e->seed = 0x2545F491u;
    if (!en_osc_tables(alloc)) return false;
    for (int i = 0; i < EN_VOICES_MAX; i++) {
        e->v[i].osc = en_osc_new(alloc);
        if (!e->v[i].osc) break;
        e->nvoices++;
    }
    sp_reverb_t *r = alloc(sizeof(sp_reverb_t));
    void *mem = r ? alloc(sp_reverb_bytes()) : NULL;
    if (r && mem) {
        sp_reverb_init(r, mem);
        e->rev = r;
    }
    return e->nvoices > 0;
}

static int voices_in_use(const en_engine_t *e) {
    int n = e->p.voices < 1 ? 1 : e->p.voices;
    return n < e->nvoices ? n : e->nvoices;
}

void en_note_on(en_engine_t *e, uint8_t src, uint8_t key, float note, float vel) {
    int nv = voices_in_use(e);
    if (!nv) return;
    int pick = -1;
    for (int i = 0; i < nv && pick < 0; i++)   // the same key again: retrigger it
        if (e->v[i].active && e->v[i].src == src && e->v[i].key == key) pick = i;
    for (int i = 0; i < nv && pick < 0; i++)
        if (!e->v[i].active) pick = i;
    uint32_t oldest = 0xFFFFFFFF;
    for (int i = 0; i < nv && pick < 0; i++)   // the oldest released one
        if (!e->v[i].on && e->v[i].age < oldest) oldest = e->v[i].age;
    for (int i = 0; i < nv && pick < 0; i++)
        if (!e->v[i].on && e->v[i].age == oldest) pick = i;
    oldest = 0xFFFFFFFF;
    for (int i = 0; i < nv; i++)
        if (pick < 0 && e->v[i].age < oldest) oldest = e->v[i].age;
    for (int i = 0; i < nv && pick < 0; i++)
        if (e->v[i].age == oldest) pick = i;
    en_voice_t *v = &e->v[pick];
    bool was = v->active;
    v->on = v->active = true;
    v->src = src;
    v->key = key;
    v->age = ++e->clock;
    v->note = note;
    v->vel = vel;
    v->rnd = rnd_bi(&e->seed);
    if (!was) v->env = 0.0f;   // a stolen voice glides from where it is
    v->est = 0;
    v->menv = 0.0f;
    v->mst = 0;
}

void en_note_off(en_engine_t *e, uint8_t src, uint8_t key) {
    for (int i = 0; i < e->nvoices; i++)
        if (e->v[i].on && e->v[i].src == src && e->v[i].key == key) {
            e->v[i].on = false;
            e->v[i].est = 2;
        }
}

void en_all_off(en_engine_t *e, int src) {
    for (int i = 0; i < e->nvoices; i++)
        if (e->v[i].on && (src < 0 || e->v[i].src == src)) {
            e->v[i].on = false;
            e->v[i].est = 2;
        }
}

void en_wheel(en_engine_t *e, float v) { e->wheel = clamp01(v); }

int en_active_voices(const en_engine_t *e) {
    int n = 0;
    for (int i = 0; i < e->nvoices; i++) n += e->v[i].active;
    return n;
}

static void lfos(en_engine_t *e, int n) {
    for (int k = 0; k < 2; k++) {
        float ph = e->lfo_ph[k] + lfo_hz(e->p.v[k ? EP_LFO2_RATE : EP_LFO1_RATE]) * (float)n / EN_SR;
        if (ph >= 1.0f) {
            ph -= (float)(int)ph;
            e->lfo_sh[k] = rnd_bi(&e->seed);
        }
        e->lfo_ph[k] = ph;
        float v;
        switch (e->p.lfo_shape[k]) {
        case EL_TRIANGLE: v = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f; break;
        case EL_SAW: v = ph * 2.0f - 1.0f; break;
        case EL_SQUARE: v = ph < 0.5f ? 1.0f : -1.0f; break;
        case EL_SH: v = e->lfo_sh[k]; break;
        default: v = fsin1(ph); break;
        }
        e->lfo_val[k] = v;
    }
}

static const uint8_t DST_PARAM[EN_NDST] = {
    [ED_PITCH] = EP_PITCH, [ED_ROOT] = EP_ROOT, [ED_SPREAD] = EP_SPREAD, [ED_DETUNE] = EP_DETUNE,
    [ED_BALANCE] = EP_BALANCE, [ED_FM] = EP_FM, [ED_TWIST] = EP_TWIST, [ED_WARP] = EP_WARP,
};

void en_render(en_engine_t *e, float *l, float *r, int n) {
    const en_patch_t *p = &e->p;
    if (n > 64) n = 64;
    n -= n % EN_BLOCK;
    lfos(e, n);
    memset(e->dl, 0, sizeof(float) * n);
    memset(e->dr, 0, sizeof(float) * n);
    int pairs = en_pairs_per_voice(p);
    float inv = 1.0f / EN_SR;
    // per-block envelope rates
    float a_inc = inv / env_time(p->v[EP_ATTACK]);
    float d_k = fexp2(-1.4427f * inv / (env_time(p->v[EP_DECAY]) * 0.3f));
    float r_k = fexp2(-1.4427f * inv / (env_time(p->v[EP_RELEASE]) * 0.3f));
    float sus = p->v[EP_SUSTAIN];
    float ma = (float)n / (env_time(p->v[EP_MENV_ATTACK]) * EN_SR);
    float md = fexp2(-1.4427f * (float)n / (env_time(p->v[EP_MENV_DECAY]) * 0.3f * EN_SR));
    bool any = false;

    for (int vi = 0; vi < e->nvoices; vi++) {
        en_voice_t *v = &e->v[vi];
        if (!v->active) continue;
        any = true;
        // the mod envelope: attack-decay, once per note
        if (v->mst == 0) {
            v->menv += ma;
            if (v->menv >= 1.0f) { v->menv = 1.0f; v->mst = 1; }
        } else {
            v->menv *= md;
        }
        float src[EN_NSRC] = {0};
        src[ES_LFO1] = e->lfo_val[0];
        src[ES_LFO2] = e->lfo_val[1];
        src[ES_MENV] = v->menv;
        src[ES_VELOCITY] = v->vel;
        src[ES_WHEEL] = e->wheel;
        src[ES_RANDOM] = v->rnd;
        float key = (v->note - 60.0f) * (1.0f / 48.0f);
        src[ES_KEY] = key < -1.0f ? -1.0f : (key > 1.0f ? 1.0f : key);
        float k[EN_NPARAM];
        memcpy(k, p->v, sizeof k);
        float lvl = 1.0f;
        for (int s = 0; s < EN_SLOTS; s++) {
            const en_slot_t *sl = &p->slot[s];
            if (sl->src == ES_NONE || sl->src >= EN_NSRC || sl->dst >= EN_NDST) continue;
            float m = src[sl->src] * (sl->amt * 2.0f - 1.0f);
            if (sl->dst == ED_LEVEL)
                lvl += m;
            else
                k[DST_PARAM[sl->dst]] += m;
        }
        for (int i = 0; i < EP_ATTACK; i++) k[i] = clamp01(k[i]);
        lvl = lvl < 0.0f ? 0.0f : (lvl > 2.0f ? 2.0f : lvl);
        en_osc_params_t op;
        map_params(p, k, v->note, pairs, &op);
        en_osc_render(v->osc, &op, e->tl, e->tr, n);

        float g = (1.0f - p->v[EP_VEL] * (1.0f - v->vel)) * lvl;
        float env = v->env;
        for (int i = 0; i < n; i++) {
            if (v->est == 0) {
                env += a_inc;
                if (env >= 1.0f) { env = 1.0f; v->est = 1; }
            } else if (v->est == 1) {
                env = sus + (env - sus) * d_k;
            } else {
                env *= r_k;
            }
            float a = env * g;
            e->dl[i] += e->tl[i] * a;
            e->dr[i] += e->tr[i] * a;
        }
        v->env = env;
        if (v->est == 2 && env < 1e-4f) v->active = false;
    }

    float lvl = p->v[EP_LEVEL] * p->v[EP_LEVEL] * 0.9f;
    float mix = p->v[EP_REV_MIX];
    float dry = lvl * (1.0f - mix * 0.5f);
    if (any) {
        for (int i = 0; i < n; i++) {
            l[i] += e->dl[i] * dry;
            r[i] += e->dr[i] * dry;
            e->dl[i] *= lvl;
            e->dr[i] *= lvl;
        }
    }
    if (e->rev && mix > 0.001f) {
        sp_reverb_t *rv = e->rev;
        sp_reverb_set(rv, 0.5f + p->v[EP_REV_SIZE] * 0.47f, p->v[EP_REV_TONE], 3000.0f);
        sp_reverb_run(rv, e->dl, e->dr, l, r, n, mix * 1.2f);
    }
}

// --- factory presets -----------------------------------------------------------------------------

// Each preset: the knobs it sets (the rest keep their defaults), its
// switches, voices and pairs, and up to 3 modulation slots.
typedef struct {
    const char *name;
    float kv[24];
    int nk;
    uint8_t sm, fm, tw, wa, voices, pairs;
    en_slot_t slot[3];
    uint8_t shape1, shape2;
} desc_t;

#define P(k, v) (float)(k), (v)
static const desc_t DESC[] = {
    {"Init", {0}, 0, EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 4, 3, {{0}}, EL_SINE, EL_TRIANGLE},
    {"Organ Fifths", {P(EP_SCALE, 1 / 9.0f), P(EP_SPREAD, 0.6f), P(EP_BALANCE, 0.35f), P(EP_ATTACK, 0.05f), P(EP_RELEASE, 0.35f), P(EP_REV_MIX, 0.2f)}, 6,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 4, 3, {{ES_LFO1, ED_DETUNE, 0.6f}}, EL_SINE, EL_TRIANGLE},
    {"Major Shimmer", {P(EP_SCALE, 2 / 9.0f), P(EP_SPREAD, 0.45f), P(EP_DETUNE, 0.35f), P(EP_BALANCE, 0.6f), P(EP_ATTACK, 0.45f), P(EP_RELEASE, 0.6f), P(EP_REV_MIX, 0.45f), P(EP_REV_SIZE, 0.8f)}, 8,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_CHEBY, 4, 3, {{ES_LFO1, ED_WARP, 0.62f}, {ES_LFO2, ED_SPREAD, 0.55f}}, EL_SINE, EL_TRIANGLE},
    {"Minor Pad", {P(EP_SCALE, 3 / 9.0f), P(EP_SPREAD, 0.5f), P(EP_DETUNE, 0.3f), P(EP_ATTACK, 0.6f), P(EP_RELEASE, 0.65f), P(EP_REV_MIX, 0.5f), P(EP_REV_SIZE, 0.85f), P(EP_WARP, 0.2f)}, 8,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_SEGMENT, 4, 3, {{ES_LFO2, ED_WARP, 0.6f}}, EL_SINE, EL_TRIANGLE},
    {"Harmonic Bell", {P(EP_SCALE, 2 / 9.0f), P(EP_SPREAD, 0.7f), P(EP_BALANCE, 0.3f), P(EP_ATTACK, 0.0f), P(EP_DECAY, 0.55f), P(EP_SUSTAIN, 0.0f), P(EP_RELEASE, 0.55f), P(EP_FM, 0.25f), P(EP_REV_MIX, 0.35f)}, 9,
     EN_SCALE_OCTAVE, EN_FM_UP, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 4, 3, {{ES_MENV, ED_FM, 0.75f}, {ES_VELOCITY, ED_TWIST, 0.65f}}, EL_SINE, EL_TRIANGLE},
    {"Odd Harmonics", {P(EP_SCALE, 3 / 9.0f), P(EP_SPREAD, 0.5f), P(EP_BALANCE, 0.4f), P(EP_TWIST, 0.35f), P(EP_REV_MIX, 0.25f)}, 5,
     EN_SCALE_OCTAVE, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 3, 4, {{ES_LFO1, ED_TWIST, 0.62f}}, EL_TRIANGLE, EL_SINE},
    {"Fold Lead", {P(EP_SCALE, 0.0f), P(EP_SPREAD, 0.4f), P(EP_DETUNE, 0.25f), P(EP_WARP, 0.45f), P(EP_ATTACK, 0.02f), P(EP_RELEASE, 0.3f), P(EP_REV_MIX, 0.15f)}, 7,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 2, 6, {{ES_MENV, ED_WARP, 0.75f}, {ES_LFO1, ED_PITCH, 0.503f}, {ES_WHEEL, ED_WARP, 0.8f}}, EL_SINE, EL_TRIANGLE},
    {"Pulsar Voice", {P(EP_SCALE, 1 / 9.0f), P(EP_SPREAD, 0.35f), P(EP_TWIST, 0.5f), P(EP_ATTACK, 0.2f), P(EP_RELEASE, 0.45f), P(EP_REV_MIX, 0.3f)}, 6,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_PULSAR, EN_WARP_FOLD, 4, 3, {{ES_LFO1, ED_TWIST, 0.65f}, {ES_KEY, ED_TWIST, 0.35f}}, EL_TRIANGLE, EL_SINE},
    {"Crushed Bass", {P(EP_PITCH, 0.5f - 12 / 72.0f), P(EP_SCALE, 0.0f), P(EP_SPREAD, 0.3f), P(EP_TWIST, 0.35f), P(EP_ATTACK, 0.0f), P(EP_DECAY, 0.45f), P(EP_SUSTAIN, 0.5f), P(EP_RELEASE, 0.2f), P(EP_REV_MIX, 0.05f)}, 9,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_CRUSH, EN_WARP_FOLD, 2, 4, {{ES_MENV, ED_TWIST, 0.7f}}, EL_SINE, EL_TRIANGLE},
    {"Cheby Keys", {P(EP_SCALE, 1 / 9.0f), P(EP_SPREAD, 0.45f), P(EP_WARP, 0.3f), P(EP_ATTACK, 0.0f), P(EP_DECAY, 0.5f), P(EP_SUSTAIN, 0.35f), P(EP_RELEASE, 0.4f), P(EP_REV_MIX, 0.25f)}, 8,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_CHEBY, 4, 3, {{ES_VELOCITY, ED_WARP, 0.7f}, {ES_MENV, ED_WARP, 0.62f}}, EL_SINE, EL_TRIANGLE},
    {"Segment Choir", {P(EP_SCALE, 3 / 9.0f), P(EP_SPREAD, 0.55f), P(EP_DETUNE, 0.4f), P(EP_WARP, 0.35f), P(EP_ATTACK, 0.55f), P(EP_RELEASE, 0.6f), P(EP_REV_MIX, 0.5f), P(EP_REV_SIZE, 0.8f)}, 8,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_SEGMENT, 4, 3, {{ES_LFO1, ED_WARP, 0.58f}, {ES_LFO2, ED_DETUNE, 0.58f}}, EL_SINE, EL_SINE},
    {"Cross FM Metal", {P(EP_SCALE, 7 / 9.0f), P(EP_SPREAD, 0.55f), P(EP_FM, 0.45f), P(EP_ATTACK, 0.0f), P(EP_DECAY, 0.6f), P(EP_SUSTAIN, 0.0f), P(EP_RELEASE, 0.6f), P(EP_REV_MIX, 0.35f)}, 8,
     EN_SCALE_12TET, EN_FM_UP, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 3, 4, {{ES_MENV, ED_FM, 0.7f}}, EL_SINE, EL_TRIANGLE},
    {"Bohlen-Pierce", {P(EP_SCALE, 5 / 9.0f), P(EP_SPREAD, 0.3f), P(EP_ATTACK, 0.35f), P(EP_RELEASE, 0.55f), P(EP_REV_MIX, 0.4f)}, 5,
     EN_SCALE_FREE, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_CHEBY, 4, 3, {{ES_LFO2, ED_ROOT, 0.55f}}, EL_SINE, EL_TRIANGLE},
    {"Whole Tone Drift", {P(EP_SCALE, 1 / 9.0f), P(EP_SPREAD, 0.3f), P(EP_DETUNE, 0.3f), P(EP_ATTACK, 0.6f), P(EP_RELEASE, 0.7f), P(EP_REV_MIX, 0.55f), P(EP_REV_SIZE, 0.9f)}, 7,
     EN_SCALE_FREE, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 4, 3, {{ES_LFO1, ED_ROOT, 0.56f}, {ES_LFO2, ED_SPREAD, 0.56f}}, EL_TRIANGLE, EL_SINE},
    {"Random Arp Pluck", {P(EP_SCALE, 2 / 9.0f), P(EP_SPREAD, 0.5f), P(EP_ATTACK, 0.0f), P(EP_DECAY, 0.4f), P(EP_SUSTAIN, 0.0f), P(EP_RELEASE, 0.4f), P(EP_REV_MIX, 0.35f)}, 7,
     EN_SCALE_12TET, EN_FM_ALL, EN_TWIST_FEEDBACK, EN_WARP_CHEBY, 6, 2, {{ES_RANDOM, ED_ROOT, 0.7f}, {ES_RANDOM, ED_WARP, 0.65f}}, EL_SINE, EL_TRIANGLE},
    {"Big Drone", {P(EP_PITCH, 0.5f - 12 / 72.0f), P(EP_SCALE, 1 / 9.0f), P(EP_SPREAD, 0.6f), P(EP_DETUNE, 0.45f), P(EP_FM, 0.15f), P(EP_ATTACK, 0.7f), P(EP_RELEASE, 0.8f), P(EP_REV_MIX, 0.5f), P(EP_REV_SIZE, 0.9f)}, 9,
     EN_SCALE_12TET, EN_FM_DOWN, EN_TWIST_FEEDBACK, EN_WARP_FOLD, 1, 12, {{ES_LFO1, ED_FM, 0.58f}, {ES_LFO2, ED_WARP, 0.6f}, {ES_WHEEL, ED_TWIST, 0.8f}}, EL_SINE, EL_TRIANGLE},
};

const int EN_NPRESETS = sizeof DESC / sizeof DESC[0];

const char *en_preset(int i, en_patch_t *out) {
    if (i < 0 || i >= EN_NPRESETS) i = 0;
    const desc_t *d = &DESC[i];
    en_patch_default(out);
    for (int k = 0; k < d->nk; k++) out->v[(int)d->kv[k * 2]] = d->kv[k * 2 + 1];
    out->scale_mode = d->sm;
    out->fm_mode = d->fm;
    out->twist_mode = d->tw;
    out->warp_mode = d->wa;
    out->voices = d->voices;
    out->pairs = d->pairs;
    out->lfo_shape[0] = d->shape1;
    out->lfo_shape[1] = d->shape2;
    for (int k = 0; k < 3; k++)
        if (d->slot[k].src != ES_NONE) out->slot[k] = d->slot[k];
    return d->name;
}
