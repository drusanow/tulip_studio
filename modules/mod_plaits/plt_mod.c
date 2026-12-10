// plt_mod.c - PLAITS as a Studio module (role: SYNTH): Mutable
// Instruments' Plaits macro oscillator, laid out like VCV's Macro
// Oscillator 2. One voice; notes from MIDI IN on its channel or a
// sequencer track routed to it.
//
// A note sets the pitch (V/OCT) and, in TRIG mode, fires the TRIGGER
// input, so the low-pass gate pings and the attenuverters set how far the
// envelope moves TIMBRE, FREQ and MORPH, as on the module. In GATE mode
// nothing is patched into TRIGGER: the oscillator drones while a key is
// held.
//
// After the voice: a drive and filter with its own envelope (FILTER page),
// and two LFOs, a mod envelope and a 6-slot matrix that move the panel's
// knobs and the filter (MOD page). The filter is OFF and the matrix empty in
// the factory presets: those sound as the module does.
//
// Notes are queued (any task) and played at the top of the next audio
// block.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mod_plaits.h"
#include "pl_patch.h"
#include "pl_voice.h"
#include "studio/widgets.h"

#define ACCENT 0xc8ff00
#define DIM    SW_DIM

static pl_voice_t *s_voice;
static QueueHandle_t s_q;
static pl_sound_t s_snd;             // the UI's copy
static volatile uint32_t s_ver;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static int s_midi_ch = 1;            // 0 omni, 1..16, -1 off
static volatile float s_wheel;       // CC 1, 0..1

// the audio task's state
static struct {
    uint32_t seen;
    pl_sound_t snd;
    pl_patch_t patch;
    pl_fx_t fx;
    struct { uint8_t src, key; float note, vel; } held[8];
    int nheld;
    float note, vel;
    bool trig, gate;
    float gain;
    uint32_t idle;                   // blocks since the last note
} A;

// The preset list: the factory ones, then yours (/files/plaits/presets.json).
#define PL_USER_MAX 48
#define PL_NAME_MAX 16
typedef struct {
    char name[PL_NAME_MAX + 1];
    pl_sound_t s;
} pl_user_t;
static pl_user_t *s_user;
static int s_nuser;
static int s_preset;
static char s_name[PL_NAME_MAX + 1] = "Init";
static bool s_dirty;
static int64_t s_dirty_at;

// --- notes ------------------------------------------------------------------------------------

static void note_in(const tnote_t *n) {
    if (s_q) xQueueSend(s_q, n, 0);
}

static void midi_in(const uint8_t *m, int len, int64_t t) {
    int ch = (m[0] & 15) + 1;
    if (s_midi_ch < 0 || (s_midi_ch && s_midi_ch != ch) || len < 3) return;
    uint8_t st = m[0] & 0xF0;
    tnote_t n = {.src = (uint8_t)(0x80 | (ch - 1)), .key = m[1], .cents = m[1] * 100, .t = t};
    if (st == 0x90 && m[2]) {
        n.type = TN_ON;
        n.vel = m[2];
    } else if (st == 0x80 || st == 0x90) {
        n.type = TN_OFF;
    } else if (st == 0xB0 && m[1] == 1) {
        s_wheel = m[2] / 127.0f;   // the mod wheel: a source on the MOD page
        return;
    } else if (st == 0xB0 && (m[1] == 123 || m[1] == 120)) {
        n.type = TN_ALL_OFF;
    } else {
        return;
    }
    note_in(&n);
}

// --- audio -------------------------------------------------------------------------------------

static void held_remove(int i) {
    for (int k = i; k < A.nheld - 1; k++) A.held[k] = A.held[k + 1];
    A.nheld--;
}

// the last key still held plays (legato: no new trigger)
static void held_changed(void) {
    if (A.nheld) {
        A.note = A.held[A.nheld - 1].note;
        A.vel = A.held[A.nheld - 1].vel;
    } else {
        if (A.gate) pl_fx_gate_off(&A.fx);
        A.gate = false;
    }
}

static void take_note(const tnote_t *n) {
    if (n->type == TN_ON) {
        for (int i = 0; i < A.nheld; i++)
            if (A.held[i].src == n->src && A.held[i].key == n->key) held_remove(i--);
        if (A.nheld == 8) held_remove(0);
        A.held[A.nheld].src = n->src;
        A.held[A.nheld].key = n->key;
        A.held[A.nheld].note = n->cents / 100.0f;
        A.held[A.nheld].vel = n->vel / 127.0f;
        A.nheld++;
        A.note = n->cents / 100.0f;
        A.vel = n->vel / 127.0f;
        A.trig = A.gate = true;
        A.idle = 0;
        pl_fx_note_on(&A.fx);
    } else if (n->type == TN_OFF) {
        for (int i = 0; i < A.nheld; i++)
            if (A.held[i].src == n->src && A.held[i].key == n->key) {
                held_remove(i);
                held_changed();
                break;
            }
    } else {
        for (int i = 0; i < A.nheld; i++)
            if (n->src == 0xFF || A.held[i].src == n->src) held_remove(i--);
        held_changed();
    }
}

static void render(float *l, float *r, const studio_block_t *b) {
    if (!s_voice) return;
    if (s_ver != A.seen) {
        taskENTER_CRITICAL(&s_mux);
        A.seen = s_ver;
        A.snd = s_snd;
        taskEXIT_CRITICAL(&s_mux);
    }
    tnote_t n;
    while (s_q && xQueueReceive(s_q, &n, 0) == pdTRUE) take_note(&n);

    const pl_sound_t *s = &A.snd;
    bool trig_mode = s->mode == PL_MODE_TRIG;
    // nothing to hear: a gate that's shut, or a ping long gone (8 s). Skip
    // the work.
    if (A.gain < 1e-4f && (trig_mode ? A.idle > 8 * 919 : !A.gate)) {
        A.gain = 0;
        A.idle++;
        return;
    }
    A.idle++;
    float velgain = 1.0f - s->v[PP_VEL] * (1.0f - A.vel);
    float target = trig_mode || A.gate ? velgain : 0.0f;
    float o[PL_BLOCK], x[PL_BLOCK], kn[PL_NPARAM], mlvl;
    for (int at = 0; at < b->n; at += PL_BLOCK) {
        int k = b->n - at < PL_BLOCK ? b->n - at : PL_BLOCK;
        // the modulators move the knobs, once a chunk
        pl_fx_mods(&A.fx, s, A.note, A.vel, s_wheel, k, kn, &mlvl);
        pl_knobs_patch(s, kn, &A.patch);
        float aux = kn[PP_AUX], lvl = kn[PP_LEVEL] * kn[PP_LEVEL] * 1.4f * mlvl;
        pl_mod_t m = {
            .note = A.note - 60.0f,
            .trigger = A.trig ? 1.0f : 0.0f,
            .level = 1.0f,
            .trigger_patched = trig_mode,
            .level_patched = false,
        };
        A.trig = false;   // high for one chunk: a rising edge
        pl_voice_render(s_voice, &A.patch, &m, o, x, k);
        for (int i = 0; i < k; i++) o[i] += (x[i] - o[i]) * aux;
        pl_fx_filter(&A.fx, s, kn, A.note, A.vel, o, k);
        // a short ramp to the level: no clicks on a gate or a velocity change
        float g = A.gain, dg = (target - g) * (1.0f / 64.0f);
        for (int i = 0; i < k; i++) {
            float v = o[i] * g * lvl;
            g += dg;
            l[at + i] += v;
            r[at + i] += v;
        }
        A.gain = g;
    }
}

// closed in Studio: let go of everything
static void enable(bool on, int64_t now) {
    tnote_t off = {.type = TN_ALL_OFF, .src = 0xFF};
    if (!on) note_in(&off);
}

// --- files ---------------------------------------------------------------------------------------

static bool pl_dir(char *out, int len) {
    const char *root = studio_files_root();
    if (!root) return false;
    snprintf(out, len, "%s/plaits", root);
    mkdir(out, 0777);
    return true;
}

static void file_path(char *out, int len, const char *name) {
    const char *root = studio_files_root();
    snprintf(out, len, "%s/plaits/%s", root ? root : "/nonexistent", name);
}

static cJSON *sound_json(const pl_sound_t *s) {
    cJSON *p = cJSON_CreateObject();
    cJSON_AddNumberToObject(p, "engine", s->engine);
    cJSON_AddStringToObject(p, "mode", s->mode == PL_MODE_GATE ? "gate" : "trig");
    for (int i = 0; i < PL_NPARAM; i++)   // 4 places: 0.15, not 0.15000000596
        cJSON_AddNumberToObject(p, PL_PARAMS[i].key, round(s->v[i] * 10000.0) / 10000.0);
    cJSON_AddStringToObject(p, "filter", PL_FILTER_NAMES[s->filter % PL_NFILTER]);
    cJSON_AddStringToObject(p, "lfo1_shape", PL_SHAPE_NAMES[s->lfo_shape[0] % PL_NSHAPE]);
    cJSON_AddStringToObject(p, "lfo2_shape", PL_SHAPE_NAMES[s->lfo_shape[1] % PL_NSHAPE]);
    cJSON *m = cJSON_AddArrayToObject(p, "mod");
    for (int i = 0; i < PL_SLOTS; i++) {
        const pl_slot_t *sl = &s->slot[i];
        cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "src", PL_SRC_NAMES[sl->src % PL_NSRC]);
        cJSON_AddStringToObject(e, "dst", PL_DST_NAMES[sl->dst % PL_NDST]);
        cJSON_AddNumberToObject(e, "amt", round(sl->amt * 10000.0) / 10000.0);
        cJSON_AddItemToArray(m, e);
    }
    return p;
}

// a name from a list, by its text; -1 if it isn't one
static int name_index(const cJSON *x, const char *const *names, int n) {
    if (!cJSON_IsString(x)) return -1;
    for (int i = 0; i < n; i++)
        if (!strcmp(x->valuestring, names[i])) return i;
    return -1;
}

// keys a file doesn't have keep what's there
static void sound_from(const cJSON *p, pl_sound_t *s) {
    for (int i = 0; i < PL_NPARAM; i++) {
        const cJSON *x = cJSON_GetObjectItem(p, PL_PARAMS[i].key);
        if (cJSON_IsNumber(x)) s->v[i] = x->valuedouble < 0 ? 0 : (x->valuedouble > 1 ? 1 : x->valuedouble);
    }
    const cJSON *x = cJSON_GetObjectItem(p, "engine");
    if (cJSON_IsNumber(x) && x->valueint >= 0 && x->valueint < PL_ENGINES) s->engine = x->valueint;
    x = cJSON_GetObjectItem(p, "mode");
    if (cJSON_IsString(x)) s->mode = strcmp(x->valuestring, "gate") ? PL_MODE_TRIG : PL_MODE_GATE;
    int k = name_index(cJSON_GetObjectItem(p, "filter"), PL_FILTER_NAMES, PL_NFILTER);
    if (k >= 0) s->filter = (uint8_t)k;
    for (int i = 0; i < 2; i++) {
        k = name_index(cJSON_GetObjectItem(p, i ? "lfo2_shape" : "lfo1_shape"), PL_SHAPE_NAMES, PL_NSHAPE);
        if (k >= 0) s->lfo_shape[i] = (uint8_t)k;
    }
    const cJSON *m = cJSON_GetObjectItem(p, "mod");
    for (int i = 0; i < PL_SLOTS && cJSON_IsArray(m); i++) {
        const cJSON *e = cJSON_GetArrayItem(m, i);
        if (!e) break;
        int sr = name_index(cJSON_GetObjectItem(e, "src"), PL_SRC_NAMES, PL_NSRC);
        int ds = name_index(cJSON_GetObjectItem(e, "dst"), PL_DST_NAMES, PL_NDST);
        const cJSON *a = cJSON_GetObjectItem(e, "amt");
        if (sr >= 0) s->slot[i].src = (uint8_t)sr;
        if (ds >= 0) s->slot[i].dst = (uint8_t)ds;
        if (cJSON_IsNumber(a)) s->slot[i].amt = a->valuedouble < 0 ? 0 : (a->valuedouble > 1 ? 1 : a->valuedouble);
    }
}

static cJSON *read_json(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = n > 0 && n < 256 * 1024 ? malloc(n + 1) : NULL;
    cJSON *o = NULL;
    if (buf && fread(buf, 1, n, f) == (size_t)n) {
        buf[n] = 0;
        o = cJSON_Parse(buf);
    }
    free(buf);
    fclose(f);
    return o;
}

static bool write_json(const char *path, const cJSON *o) {
    char *txt = cJSON_PrintUnformatted(o);
    FILE *f = txt ? fopen(path, "w") : NULL;
    bool ok = f && fputs(txt, f) >= 0;
    if (f) ok = fclose(f) == 0 && ok;
    cJSON_free(txt);
    return ok;
}

static void save_now(void) {
    char path[64];
    if (!pl_dir(path, sizeof path)) return;
    file_path(path, sizeof path, "plaits.json");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "midi_ch", s_midi_ch);
    cJSON_AddStringToObject(o, "name", s_name);
    cJSON_AddItemToObject(o, "sound", sound_json(&s_snd));
    write_json(path, o);
    cJSON_Delete(o);
}

// --- your presets -----------------------------------------------------------------------------

static void user_load(void) {
    if (!s_user) s_user = calloc(PL_USER_MAX, sizeof *s_user);
    s_nuser = 0;
    if (!s_user) return;
    char path[64];
    file_path(path, sizeof path, "presets.json");
    cJSON *o = read_json(path);
    const cJSON *e;
    cJSON_ArrayForEach(e, o) {
        const cJSON *n = cJSON_GetObjectItem(e, "name");
        if (!cJSON_IsString(n) || s_nuser >= PL_USER_MAX) continue;
        pl_user_t *u = &s_user[s_nuser++];
        snprintf(u->name, sizeof u->name, "%s", n->valuestring);
        pl_sound_default(&u->s);
        sound_from(cJSON_GetObjectItem(e, "sound"), &u->s);
    }
    cJSON_Delete(o);
}

static bool user_write(void) {
    char path[64];
    if (!pl_dir(path, sizeof path)) return false;
    file_path(path, sizeof path, "presets.json");
    cJSON *o = cJSON_CreateArray();
    for (int i = 0; i < s_nuser; i++) {
        cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "name", s_user[i].name);
        cJSON_AddItemToObject(e, "sound", sound_json(&s_user[i].s));
        cJSON_AddItemToArray(o, e);
    }
    bool ok = write_json(path, o);
    cJSON_Delete(o);
    return ok;
}

static int npresets(void) { return PL_NPRESETS + s_nuser; }
static bool is_user(int i) { return i >= PL_NPRESETS && i < npresets(); }
static const char *preset_name(int i) {
    return i < PL_NPRESETS ? PL_PRESETS[i].name : s_user[i - PL_NPRESETS].name;
}
static int find_preset(const char *name) {
    for (int i = npresets() - 1; i >= 0; i--)   // yours first
        if (!strcmp(preset_name(i), name)) return i;
    return -1;
}

static void load(void) {
    pl_sound_default(&s_snd);
    user_load();
    char path[64];
    file_path(path, sizeof path, "plaits.json");
    cJSON *o = read_json(path);
    if (!o) return;
    const cJSON *v = cJSON_GetObjectItem(o, "midi_ch");
    if (cJSON_IsNumber(v) && v->valueint >= -1 && v->valueint <= 16) s_midi_ch = v->valueint;
    v = cJSON_GetObjectItem(o, "name");
    if (cJSON_IsString(v)) snprintf(s_name, sizeof s_name, "%s", v->valuestring);
    int i = find_preset(s_name);
    s_preset = i < 0 ? 0 : i;
    sound_from(cJSON_GetObjectItem(o, "sound"), &s_snd);
    cJSON_Delete(o);
}

static void changed(void) {
    taskENTER_CRITICAL(&s_mux);
    s_ver++;
    taskEXIT_CRITICAL(&s_mux);
    s_dirty = true;
    s_dirty_at = studio_now_us();
}

// --- UI ---------------------------------------------------------------------------------------------

static struct {
    sw_slider_t *sl[PL_NPARAM], *amt[PL_SLOTS];
    lv_obj_t *model_b[PL_ENGINES], *mode_b[2], *filt_b[PL_NFILTER], *shape_b[2][PL_NSHAPE];
    lv_obj_t *src_l[PL_SLOTS], *dst_l[PL_SLOTS];
    lv_obj_t *tab[3], *page[3];
    lv_obj_t *preset_lbl, *ch_lbl, *del_b, *msg, *long_lbl;
    lv_obj_t *resp, *envl;   // the filter's response and its envelope, drawn
    lv_obj_t *keys[25];
    int cur;
    bool del_armed;
    bool built;
} U;

static float get_p(void *ud) { return s_snd.v[(intptr_t)ud]; }
static void draw_filter(void);
static void set_p(void *ud, float v) {
    int i = (int)(intptr_t)ud;
    s_snd.v[i] = v;
    changed();
    if (i >= PP_CUTOFF && i <= PP_FR) draw_filter();
}
static void text_p(void *ud, char *b, int n) { pl_param_text(&s_snd, (int)(intptr_t)ud, b, n); }
static const sw_slider_ops_t OPS = {get_p, set_p, text_p};

// a slot's amount: -100..+100%
static float get_a(void *ud) { return s_snd.slot[(intptr_t)ud].amt; }
static void set_a(void *ud, float v) {
    s_snd.slot[(intptr_t)ud].amt = v;
    changed();
}
static void text_a(void *ud, char *b, int n) {
    int pc = (int)((s_snd.slot[(intptr_t)ud].amt * 2.0f - 1.0f) * 100.0f + (s_snd.slot[(intptr_t)ud].amt >= 0.5f ? 0.5f : -0.5f));
    snprintf(b, n, pc ? "%+d%%" : "0", pc);
}
static const sw_slider_ops_t AOPS = {get_a, set_a, text_a};

// --- the FILTER page's pictures ---------------------------------------------------------------

#define RESP_W 496
#define RESP_H 124
#define RESP_N 64
static lv_point_precise_t s_resp_pts[RESP_N], s_env_pts[6];

// the filter's response (the analogue SVF it models) at the knobs' cutoff,
// for C4 at full velocity: 20 Hz .. 20 kHz across, +18 .. -42 dB down
static void draw_filter(void) {
    if (!U.resp) return;
    const pl_sound_t *s = &s_snd;
    float fc = pl_cutoff_hz(s->v, 60.0f, 1.0f, 0.0f), res = s->v[PP_RESO];
    for (int i = 0; i < RESP_N; i++) {
        float f = 20.0f * powf(1000.0f, (float)i / (RESP_N - 1));
        float w = f / fc, db = 0.0f;
        int st = s->filter == PF_LP24 ? 2 : 1;
        for (int k = 0; k < st && s->filter != PF_OFF; k++) {
            float q = st == 2 ? (k == 0 ? 1.848f : 0.765f * (1.0f - 0.97f * res)) : 2.0f - 1.96f * res;
            // H(jw) of s^2 + q s + 1: |den|^2 = (1 - w^2)^2 + (q w)^2
            float den = (1.0f - w * w) * (1.0f - w * w) + q * q * w * w, num;
            switch (s->filter) {
            case PF_BP: num = q * q * w * w; break;   // shown at unity peak
            case PF_HP: num = w * w * w * w; break;
            case PF_NOTCH: num = (1.0f - w * w) * (1.0f - w * w); break;
            default: num = 1.0f; break;
            }
            db += 10.0f * log10f((num + 1e-12f) / (den + 1e-12f));
        }
        float y = (18.0f - db) / 60.0f * RESP_H;
        s_resp_pts[i].x = (float)i * (RESP_W - 4) / (RESP_N - 1) + 2;
        s_resp_pts[i].y = y < 1 ? 1 : (y > RESP_H - 2 ? RESP_H - 2 : y);
    }
    lv_line_set_points(U.resp, s_resp_pts, RESP_N);
    // the envelope: attack, decay to sustain, held, release - on a time
    // axis that fits them all
    float a = pl_env_time(s->v[PP_FA]), d = pl_env_time(s->v[PP_FD]), r = pl_env_time(s->v[PP_FR]);
    float hold = (a + d + r) * 0.4f + 0.05f, tot = a + d + hold + r, W = RESP_W - 8, H = RESP_H - 8;
    float sus = s->v[PP_FS];
    float xs[6] = {0, a, a + d, a + d + hold, tot, tot};
    float ys[6] = {0, 1, sus, sus, 0, 0};
    for (int i = 0; i < 5; i++) {
        s_env_pts[i].x = 4 + xs[i] / tot * W;
        s_env_pts[i].y = 4 + (1.0f - ys[i]) * H;
    }
    lv_line_set_points(U.envl, s_env_pts, 5);
}

static void refresh_switches(void) {
    for (int e = 0; e < PL_ENGINES; e++) sw_btn_set(U.model_b[e], s_snd.engine == e);
    sw_btn_set(U.mode_b[0], s_snd.mode == PL_MODE_TRIG);
    sw_btn_set(U.mode_b[1], s_snd.mode == PL_MODE_GATE);
    lv_label_set_text(U.long_lbl, PL_ENGINE_LONG[s_snd.engine]);
    for (int f = 0; f < PL_NFILTER; f++) sw_btn_set(U.filt_b[f], s_snd.filter == f);
    for (int l = 0; l < 2; l++)
        for (int k = 0; k < PL_NSHAPE; k++) sw_btn_set(U.shape_b[l][k], s_snd.lfo_shape[l] == k);
    for (int i = 0; i < PL_SLOTS; i++) {
        bool on = s_snd.slot[i].src != PS_NONE;
        lv_label_set_text(U.src_l[i], PL_SRC_NAMES[s_snd.slot[i].src % PL_NSRC]);
        lv_label_set_text(U.dst_l[i], PL_DST_NAMES[s_snd.slot[i].dst % PL_NDST]);
        lv_obj_set_style_text_color(U.dst_l[i], sw_c(on ? SW_TEXT : DIM), 0);
    }
    draw_filter();
}

static void refresh_all(void) {
    for (int i = 0; i < PL_NPARAM; i++)
        if (U.sl[i]) sw_slider_refresh(U.sl[i]);
    for (int i = 0; i < PL_SLOTS; i++) sw_slider_refresh(U.amt[i]);
    refresh_switches();
    char nm[32];
    snprintf(nm, sizeof nm, "%s%s", is_user(s_preset) ? "* " : "", s_name);
    lv_label_set_text(U.preset_lbl, nm);
    char t[16];
    if (s_midi_ch == 0)
        snprintf(t, sizeof t, "OMNI");
    else if (s_midi_ch < 0)
        snprintf(t, sizeof t, "OFF");
    else
        snprintf(t, sizeof t, "CH %d", s_midi_ch);
    lv_label_set_text(U.ch_lbl, t);
}

static void model_cb(void *ud) {
    s_snd.engine = (uint8_t)(intptr_t)ud;
    changed();
    refresh_switches();
}

static void mode_cb(void *ud) {
    s_snd.mode = ud ? PL_MODE_GATE : PL_MODE_TRIG;
    changed();
    refresh_switches();
}

static void filt_cb(void *ud) {
    s_snd.filter = (uint8_t)(intptr_t)ud;
    changed();
    refresh_switches();
}

static void shape_cb(void *ud) {
    int l = (int)(intptr_t)ud >> 4, k = (int)(intptr_t)ud & 15;
    s_snd.lfo_shape[l] = (uint8_t)k;
    changed();
    refresh_switches();
}

// ud: slot << 2 | (dst ? 2 : 0) | (up ? 1 : 0)
static void slot_cb(void *ud) {
    int v = (int)(intptr_t)ud, i = v >> 2, d = (v & 1) ? 1 : -1;
    pl_slot_t *sl = &s_snd.slot[i];
    if (v & 2)
        sl->dst = (uint8_t)((sl->dst + d + PL_NDST) % PL_NDST);
    else
        sl->src = (uint8_t)((sl->src + d + PL_NSRC) % PL_NSRC);
    changed();
    refresh_switches();
}

static void tab_cb(void *ud) {
    U.cur = (int)(intptr_t)ud;
    for (int i = 0; i < 3; i++) {
        sw_btn_set(U.tab[i], i == U.cur);
        if (i == U.cur)
            lv_obj_remove_flag(U.page[i], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(U.page[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void say(const char *t) {
    if (U.msg) lv_label_set_text(U.msg, t);
}

static void del_disarm(void) {
    U.del_armed = false;
    sw_btn_text(U.del_b, "DEL");
    sw_btn_set(U.del_b, false);
}

static void preset_cb(void *ud) {
    del_disarm();
    s_preset = (s_preset + (int)(intptr_t)ud + npresets()) % npresets();
    if (is_user(s_preset))
        s_snd = s_user[s_preset - PL_NPRESETS].s;
    else
        pl_preset(s_preset, &s_snd);
    snprintf(s_name, sizeof s_name, "%s", preset_name(s_preset));
    changed();
    refresh_all();
    say(is_user(s_preset) ? "yours" : "factory");
}

// keep the sound as one of yours, under this name (replaces one of yours
// with the same name)
static void saved_as(const char *name, void *ud) {
    char nm[PL_NAME_MAX + 1];
    snprintf(nm, sizeof nm, "%s", name);
    int i = -1;
    for (int k = 0; k < s_nuser; k++)
        if (!strcmp(s_user[k].name, nm)) i = k;
    if (i < 0) {
        if (!s_user || s_nuser >= PL_USER_MAX) return say("full: delete one first");
        i = s_nuser++;
    }
    snprintf(s_user[i].name, sizeof s_user[i].name, "%s", nm);
    s_user[i].s = s_snd;
    bool ok = user_write();
    snprintf(s_name, sizeof s_name, "%s", nm);
    s_preset = PL_NPRESETS + i;
    s_dirty = true;
    s_dirty_at = studio_now_us();
    refresh_all();
    say(ok ? "saved" : "couldn't write the file");
}

static void save_as_cb(void *ud) {
    del_disarm();
    sw_text_entry("SAVE PLAITS PRESET", is_user(s_preset) ? s_name : "MY SOUND", PL_NAME_MAX, ACCENT,
                  saved_as, NULL);
}

// SAVE: over the one of yours you're on; from a factory one, a new name
static void save_cb(void *ud) {
    del_disarm();
    if (is_user(s_preset))
        saved_as(s_user[s_preset - PL_NPRESETS].name, NULL);
    else
        save_as_cb(NULL);
}

static void del_cb(void *ud) {
    if (!is_user(s_preset)) return say("factory: can't delete");
    if (!U.del_armed) {   // tap twice
        U.del_armed = true;
        sw_btn_text(U.del_b, "SURE?");
        sw_btn_set(U.del_b, true);
        return;
    }
    del_disarm();
    int i = s_preset - PL_NPRESETS;
    memmove(&s_user[i], &s_user[i + 1], (s_nuser - i - 1) * sizeof *s_user);
    s_nuser--;
    bool ok = user_write();
    s_preset = 0;   // the sound stays; it's just not one of yours any more
    refresh_all();
    say(ok ? "deleted" : "couldn't write the file");
}

static void ch_cb(void *ud) {
    int c = s_midi_ch + (int)(intptr_t)ud;
    s_midi_ch = c < -1 ? 16 : (c > 16 ? -1 : c);
    s_dirty = true;
    s_dirty_at = studio_now_us();
    refresh_all();
}

// the on-screen keys: C3..C5, for trying sounds without a keyboard
static void key_event(lv_event_t *e) {
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    tnote_t n = {.src = 0xF0, .key = (uint8_t)(48 + k), .cents = (48 + k) * 100, .vel = 100};
    n.type = lv_event_get_code(e) == LV_EVENT_PRESSED ? TN_ON : TN_OFF;
    note_in(&n);
}

static void section(lv_obj_t *s, const char *title, int x, int y) {
    sw_label(s, title, SW_F_LABEL, SW_ORANGE, x, y, 0, false);
}

static void slider(lv_obj_t *p, int id, int x, int y, int w, uint32_t c) {
    U.sl[id] = sw_slider(p, PL_PARAMS[id].label, x, y, w, 46, c, &OPS, (void *)(intptr_t)id);
}

static void row(lv_obj_t *s, const int *ids, int n, int y, uint32_t c) {
    for (int i = 0; i < n; i++) slider(s, ids[i], 12 + i * 252, y, 232, c);
}

// The pages sit between the header and the keys; their y runs from 0 there
#define PAGE_Y 57
#define PAGE_H (456 - PAGE_Y)

static void page_panel(lv_obj_t *p) {
    // the models: VCV's two buttons, as two banks of eight
    section(p, "MODEL", 12, 7);
    U.long_lbl = sw_label(p, "", SW_F_SMALL, SW_TEXT, 90, 11, 400, false);
    sw_label(p, "top: pitched    bottom: noise and drums", SW_F_SMALL, DIM, 700, 11, 0, false);
    for (int e = 0; e < PL_ENGINES; e++) {
        int bank = e / 8, i = e % 8;
        U.model_b[e] = sw_btn(p, PL_ENGINE_NAMES[e], 12 + i * 126, 31 + bank * 44, 120, 38,
                              bank ? SW_CYAN : ACCENT, model_cb, (void *)(intptr_t)e, SW_F_SMALL);
    }
    static const int osc[] = {PP_FREQ, PP_HARM, PP_TIMBRE, PP_MORPH};
    section(p, "OSCILLATOR", 12, 125);
    row(p, osc, 4, 143, ACCENT);
    static const int mod[] = {PP_TIMBRE_AMT, PP_FM_AMT, PP_MORPH_AMT, PP_VEL};
    section(p, "ENVELOPE AMOUNTS (TRIG)", 12, 195);
    row(p, mod, 4, 213, SW_CYAN);
    static const int out[] = {PP_COLOUR, PP_DECAY, PP_LEVEL, PP_AUX};
    section(p, "LOW-PASS GATE AND OUTPUT", 12, 265);
    row(p, out, 4, 283, SW_ORANGE);

    sw_label(p, "NOTES", SW_F_SMALL, DIM, 12, 353, 0, false);
    U.mode_b[0] = sw_btn(p, "TRIG", 70, 343, 96, 36, ACCENT, mode_cb, NULL, NULL);
    U.mode_b[1] = sw_btn(p, "GATE", 172, 343, 96, 36, ACCENT, mode_cb, (void *)1, NULL);
    sw_label(p, "TRIG: each note pings the gate.  GATE: sounds while a key is held.", SW_F_SMALL,
             DIM, 284, 353, 450, false);
    sw_label(p, "MIDI IN", SW_F_SMALL, DIM, 760, 353, 0, false);
    sw_btn(p, "-", 820, 343, 40, 36, ACCENT, ch_cb, (void *)-1, SW_F_MID);
    U.ch_lbl = sw_label(p, "", SW_F_MID, SW_TEXT, 862, 349, 106, true);
    sw_btn(p, "+", 970, 343, 40, 36, ACCENT, ch_cb, (void *)1, SW_F_MID);
}

static lv_obj_t *graph(lv_obj_t *p, int x, int y, lv_obj_t **line, uint32_t c) {
    lv_obj_t *g = sw_box(p, x, y, RESP_W, RESP_H, 0x101010, 4);
    *line = lv_line_create(g);
    lv_obj_set_style_line_width(*line, 2, 0);
    lv_obj_set_style_line_color(*line, sw_c(c), 0);
    return g;
}

#define C_FLT SW_ORANGE

static void page_filter(lv_obj_t *p) {
    section(p, "FILTER", 12, 7);
    sw_label(p, "after the oscillator, before LEVEL. OFF: as the module", SW_F_SMALL, DIM, 80, 9, 430, false);
    for (int f = 0; f < PL_NFILTER; f++)
        U.filt_b[f] = sw_btn(p, PL_FILTER_NAMES[f], 12 + f * 84, 29, 78, 36, C_FLT, filt_cb,
                             (void *)(intptr_t)f, NULL);
    lv_obj_t *g = graph(p, 12, 73, &U.resp, C_FLT);
    sw_box(g, 0, RESP_H * 18 / 60, RESP_W, 1, 0x303030, 0);   // 0 dB
    slider(p, PP_CUTOFF, 12, 205, 240, C_FLT);
    slider(p, PP_RESO, 268, 205, 240, C_FLT);
    slider(p, PP_FENV, 12, 257, 240, C_FLT);
    slider(p, PP_FKBD, 268, 257, 240, C_FLT);
    slider(p, PP_FVEL, 12, 309, 240, C_FLT);
    slider(p, PP_DRIVE, 268, 309, 240, C_FLT);

    sw_line(p, 518, 7, 1, 380);
    section(p, "FILTER ENVELOPE", 530, 7);
    sw_label(p, "starts with each note, lets go with the key", SW_F_SMALL, DIM, 690, 9, 320, false);
    graph(p, 530, 73, &U.envl, C_FLT);
    slider(p, PP_FA, 530, 205, 236, C_FLT);
    slider(p, PP_FD, 778, 205, 234, C_FLT);
    slider(p, PP_FS, 530, 257, 236, C_FLT);
    slider(p, PP_FR, 778, 257, 234, C_FLT);
    lv_obj_t *t = sw_label(p, "ENV AMT moves the cutoff up to 8 octaves either way; KBD TRACK makes "
                              "it follow the key. FILT ENV is also a source on the MOD page.",
                           SW_F_SMALL, DIM, 530, 315, 482, false);
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
}

#define C_MOD SW_CYAN

static void page_mod(lv_obj_t *p) {
    for (int l = 0; l < 2; l++) {
        int x = 12 + l * 506;
        slider(p, l ? PP_LFO2_RATE : PP_LFO1_RATE, x, 5, 482, C_MOD);
        for (int k = 0; k < PL_NSHAPE; k++)
            U.shape_b[l][k] = sw_btn(p, PL_SHAPE_NAMES[k], x + k * 98, 55, 92, 32, C_MOD, shape_cb,
                                     (void *)(intptr_t)(l << 4 | k), SW_F_SMALL);
    }
    slider(p, PP_MENV_A, 12, 93, 482, C_MOD);
    slider(p, PP_MENV_D, 518, 93, 482, C_MOD);
    sw_line(p, 0, 145, 1024, 1);
    section(p, "MODULATION", 12, 151);
    sw_label(p, "SOURCE", SW_F_SMALL, DIM, 150, 153, 0, false);
    sw_label(p, "DESTINATION", SW_F_SMALL, DIM, 290, 153, 0, false);
    sw_label(p, "AMOUNT: PITCH up to an octave, the rest the full knob", SW_F_SMALL, DIM, 452, 153, 560, false);
    for (int i = 0; i < PL_SLOTS; i++) {
        int y = 171 + i * 37;
        sw_btn(p, "<", 12, y + 2, 36, 32, C_MOD, slot_cb, (void *)(intptr_t)(i << 2), NULL);
        U.src_l[i] = sw_label(p, "", SW_F_LABEL, SW_TEXT, 50, y + 10, 120, true);
        sw_btn(p, ">", 172, y + 2, 36, 32, C_MOD, slot_cb, (void *)(intptr_t)(i << 2 | 1), NULL);
        sw_btn(p, "<", 220, y + 2, 36, 32, C_MOD, slot_cb, (void *)(intptr_t)(i << 2 | 2), NULL);
        U.dst_l[i] = sw_label(p, "", SW_F_LABEL, SW_TEXT, 258, y + 10, 140, true);
        sw_btn(p, ">", 400, y + 2, 36, 32, C_MOD, slot_cb, (void *)(intptr_t)(i << 2 | 3), NULL);
        char nm[12];
        snprintf(nm, sizeof nm, "SLOT %d", i + 1);
        U.amt[i] = sw_slider(p, nm, 452, y, 560, 36, C_MOD, &AOPS, (void *)(intptr_t)i);
    }
}

static void ui_create(lv_obj_t *s) {
    // header: the pages, the presets
    sw_label(s, "PLAITS", SW_F_BIG, SW_TEXT, 12, 8, 0, false);
    static const char *const TABS[3] = {"PANEL", "FILTER", "MOD"};
    static const int TX[3] = {128, 198, 274}, TW[3] = {66, 72, 56};
    for (int i = 0; i < 3; i++)
        U.tab[i] = sw_btn(s, TABS[i], TX[i], 8, TW[i], 40, 0xb26cff, tab_cb, (void *)(intptr_t)i, NULL);
    sw_btn(s, "<", 340, 8, 40, 40, ACCENT, preset_cb, (void *)-1, SW_F_MID);
    U.preset_lbl = sw_label(s, "", SW_F_LABEL, SW_TEXT, 382, 20, 130, true);
    lv_label_set_long_mode(U.preset_lbl, LV_LABEL_LONG_CLIP);
    sw_btn(s, ">", 514, 8, 40, 40, ACCENT, preset_cb, (void *)1, SW_F_MID);
    sw_btn(s, "SAVE", 562, 8, 62, 40, ACCENT, save_cb, NULL, NULL);
    sw_btn(s, "SAVE AS", 628, 8, 76, 40, ACCENT, save_as_cb, NULL, NULL);
    U.del_b = sw_btn(s, "DEL", 708, 8, 52, 40, SW_RED, del_cb, NULL, NULL);
    U.msg = sw_label(s, "", SW_F_SMALL, DIM, 770, 22, 150, false);
    lv_label_set_long_mode(U.msg, LV_LABEL_LONG_CLIP);
    studio_chrome(s);
    sw_line(s, 0, 56, 1024, 1);

    void (*make[3])(lv_obj_t *) = {page_panel, page_filter, page_mod};
    for (int i = 0; i < 3; i++) {
        U.page[i] = sw_box(s, 0, PAGE_Y, 1024, PAGE_H, -1, 0);
        make[i](U.page[i]);
    }
    tab_cb((void *)0);

    // two octaves of keys, under every page
    sw_line(s, 0, 456, 1024, 1);
    static const bool black[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
    int nw = 0;
    for (int k = 0; k < 25; k++)
        if (!black[k % 12]) nw++;
    int ww = (1024 - 24) / nw, wx, kh = 600 - 470 - 10;
    for (int pass = 0; pass < 2; pass++) {
        wx = 12;
        for (int k = 0; k < 25; k++) {
            bool b = black[k % 12];
            if (pass == 0 && !b)
                U.keys[k] = sw_btn(s, k == 0 ? "C3" : k == 12 ? "C4" : k == 24 ? "C5" : "", wx, 470,
                                   ww - 4, kh, ACCENT, NULL, NULL, SW_F_SMALL);
            if (pass == 1 && b) {
                U.keys[k] = sw_btn(s, "", wx - ww / 3, 470, ww * 2 / 3 - 2, kh * 6 / 10, ACCENT, NULL,
                                   NULL, NULL);
                lv_obj_set_style_bg_color(U.keys[k], sw_c(0x242424), 0);
            }
            if (!b) wx += ww;
        }
    }
    for (int k = 0; k < 25; k++) {
        lv_obj_add_event_cb(U.keys[k], key_event, LV_EVENT_PRESSED, (void *)(intptr_t)k);
        lv_obj_add_event_cb(U.keys[k], key_event, LV_EVENT_RELEASED, (void *)(intptr_t)k);
        lv_obj_add_event_cb(U.keys[k], key_event, LV_EVENT_PRESS_LOST, (void *)(intptr_t)k);
    }
    U.built = true;
    refresh_all();
}

static void ui_poll(bool visible) {
    if (s_dirty && studio_now_us() - s_dirty_at > 1500000) {
        s_dirty = false;
        save_now();
    }
}

static void *psram(size_t n) {
    void *p = heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : calloc(1, n);
}

static void init(void) {
    s_q = xQueueCreate(64, sizeof(tnote_t));
    load();
    A.snd = s_snd;
    pl_sound_patch(&A.snd, &A.patch);
    pl_fx_init(&A.fx);
    A.seen = s_ver;
    A.note = 60;
    s_voice = pl_voice_new(psram);   // ~21 KB, in PSRAM
}

static void midi_desc(char *b, int n) {
    if (s_midi_ch < 0)
        snprintf(b, n, "off (routed tracks only)");
    else if (s_midi_ch == 0)
        snprintf(b, n, "notes on every channel");
    else
        snprintf(b, n, "notes on ch %d", s_midi_ch);
}

// --- Studio patches ---------------------------------------------------------------------------

static cJSON *patch_save(void) {
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "name", s_name);
    cJSON_AddNumberToObject(o, "midi_ch", s_midi_ch);
    cJSON_AddItemToObject(o, "sound", sound_json(&s_snd));
    return o;
}

static void patch_load(const cJSON *o) {
    pl_sound_default(&s_snd);
    sound_from(cJSON_GetObjectItem(o, "sound"), &s_snd);
    const cJSON *v = cJSON_GetObjectItem(o, "midi_ch");
    if (cJSON_IsNumber(v) && v->valueint >= -1 && v->valueint <= 16) s_midi_ch = v->valueint;
    v = cJSON_GetObjectItem(o, "name");
    if (cJSON_IsString(v)) snprintf(s_name, sizeof s_name, "%s", v->valuestring);
    int i = find_preset(s_name);
    s_preset = i < 0 ? 0 : i;
    changed();
    if (U.built) refresh_all();
}

static bool busy(void) {
    if (s_dirty) {
        s_dirty = false;
        save_now();
    }
    return false;
}

tmod_t mod_plaits = {
    .name = "plaits",
    .title = "PLAITS",
    .blurb = "Mutable Instruments' Plaits macro oscillator, with filter and modulation",
    .role = TMOD_SYNTH,
    .flags = TMOD_F_AUDIO | TMOD_F_NOTES_IN,
    .init = init,
    .rt_enable = enable,
    .render = render,
    .note = note_in,
    .midi = midi_in,
    .midi_desc = midi_desc,
    .ui_create = ui_create,
    .ui_poll = ui_poll,
    .busy = busy,
    .patch_save = patch_save,
    .patch_load = patch_load,
};
