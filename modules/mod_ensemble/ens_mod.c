// ens_mod.c - ENSEMBLE as a Studio module (role: SYNTH): the 4ms Ensemble
// Oscillator as a polyphonic synth, with two LFOs, a modulation envelope,
// a 6-slot modulation matrix and AMY's reverb. Notes from MIDI IN on its
// channel (and the mod wheel, CC 1) or a sequencer track routed to it.
//
// Three pages: OSC (the module's panel), MOD (the modulators and the
// matrix) and AMP / FX (the envelope, level, reverb and MIDI channel).
// Notes are queued (any task) and started at the top of the next block.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "cJSON.h"
#include "en_synth.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mod_ensemble.h"
#include "studio/widgets.h"

#define ACCENT 0xb48cff
#define MODC   SW_CYAN
#define AMPC   SW_ORANGE
#define DIM    SW_DIM

static en_engine_t *s_eng;           // in PSRAM
static bool s_ok;                     // the engine got its memory
static QueueHandle_t s_q;
static en_patch_t s_patch;            // the UI's copy
static volatile uint32_t s_ver;
static uint32_t s_seen;
static volatile int s_wheel = -1;     // CC 1, 0..127 (-1: none new)
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static int s_midi_ch = 1;             // 0 omni, 1..16, -1 off

#define EN_USER_MAX 48
#define EN_NAME_MAX 16
typedef struct {
    char name[EN_NAME_MAX + 1];
    en_patch_t p;
} en_user_t;
static en_user_t *s_user;
static int s_nuser;
static int s_preset;
static char s_name[EN_NAME_MAX + 1] = "Init";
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
        s_wheel = m[2];   // one word: the audio task picks it up
        return;
    } else if (st == 0xB0 && (m[1] == 123 || m[1] == 120)) {
        n.type = TN_ALL_OFF;
    } else {
        return;
    }
    note_in(&n);
}

// --- audio -------------------------------------------------------------------------------------

static void render(float *l, float *r, const studio_block_t *b) {
    if (!s_ok) return;
    if (s_ver != s_seen) {
        taskENTER_CRITICAL(&s_mux);
        s_seen = s_ver;
        s_eng->p = s_patch;
        taskEXIT_CRITICAL(&s_mux);
    }
    int w = s_wheel;
    if (w >= 0) {
        s_wheel = -1;
        en_wheel(s_eng, w / 127.0f);
    }
    tnote_t n;
    while (s_q && xQueueReceive(s_q, &n, 0) == pdTRUE) {
        if (n.type == TN_ON)
            en_note_on(s_eng, n.src, n.key, n.cents / 100.0f, n.vel / 127.0f);
        else if (n.type == TN_OFF)
            en_note_off(s_eng, n.src, n.key);
        else
            en_all_off(s_eng, n.src == 0xFF ? -1 : n.src);
    }
    en_render(s_eng, l, r, b->n);
}

static void enable(bool on, int64_t now) {
    tnote_t off = {.type = TN_ALL_OFF, .src = 0xFF};
    if (!on) note_in(&off);
}

// --- files ---------------------------------------------------------------------------------------

static bool en_dir(char *out, int len) {
    const char *root = studio_files_root();
    if (!root) return false;
    snprintf(out, len, "%s/ensemble", root);
    mkdir(out, 0777);
    return true;
}

static void file_path(char *out, int len, const char *name) {
    const char *root = studio_files_root();
    snprintf(out, len, "%s/ensemble/%s", root ? root : "/nonexistent", name);
}

static int name_index(const char *s, const char *const *names, int n) {
    for (int i = 0; i < n; i++)
        if (!strcmp(s, names[i])) return i;
    return -1;
}

static cJSON *patch_json(const en_patch_t *p) {
    cJSON *o = cJSON_CreateObject();
    for (int i = 0; i < EN_NPARAM; i++)   // 4 places: 0.15, not 0.15000000596
        cJSON_AddNumberToObject(o, EN_PARAMS[i].key, round(p->v[i] * 10000.0) / 10000.0);
    cJSON_AddStringToObject(o, "scale_mode", EN_SCALE_MODE_NAMES[p->scale_mode % 3]);
    cJSON_AddStringToObject(o, "fm_mode", EN_FM_MODE_NAMES[p->fm_mode % 3]);
    cJSON_AddStringToObject(o, "twist_mode", EN_TWIST_NAMES[p->twist_mode % 3]);
    cJSON_AddStringToObject(o, "warp_mode", EN_WARP_NAMES[p->warp_mode % 3]);
    cJSON_AddNumberToObject(o, "stereo", p->stereo_mode);
    cJSON_AddBoolToObject(o, "freeze", p->freeze);
    cJSON_AddNumberToObject(o, "voices", p->voices);
    cJSON_AddNumberToObject(o, "pairs", p->pairs);
    cJSON_AddStringToObject(o, "lfo1_shape", EN_SHAPE_NAMES[p->lfo_shape[0] % EN_NSHAPE]);
    cJSON_AddStringToObject(o, "lfo2_shape", EN_SHAPE_NAMES[p->lfo_shape[1] % EN_NSHAPE]);
    cJSON *m = cJSON_AddArrayToObject(o, "mod");
    for (int s = 0; s < EN_SLOTS; s++) {
        cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "src", EN_SRC_NAMES[p->slot[s].src % EN_NSRC]);
        cJSON_AddStringToObject(e, "dst", EN_DST_NAMES[p->slot[s].dst % EN_NDST]);
        cJSON_AddNumberToObject(e, "amt", round(p->slot[s].amt * 10000.0) / 10000.0);
        cJSON_AddItemToArray(m, e);
    }
    return o;
}

static void str_to(const cJSON *o, const char *key, const char *const *names, int n, uint8_t *out) {
    const cJSON *x = cJSON_GetObjectItem(o, key);
    int i = cJSON_IsString(x) ? name_index(x->valuestring, names, n) : -1;
    if (i >= 0) *out = (uint8_t)i;
}

static void int_to(const cJSON *o, const char *key, int lo, int hi, uint8_t *out) {
    const cJSON *x = cJSON_GetObjectItem(o, key);
    if (cJSON_IsNumber(x) && x->valueint >= lo && x->valueint <= hi) *out = (uint8_t)x->valueint;
}

// keys a file doesn't have keep what's there
static void patch_from(const cJSON *o, en_patch_t *p) {
    if (!o) return;
    for (int i = 0; i < EN_NPARAM; i++) {
        const cJSON *x = cJSON_GetObjectItem(o, EN_PARAMS[i].key);
        if (cJSON_IsNumber(x)) p->v[i] = x->valuedouble < 0 ? 0 : (x->valuedouble > 1 ? 1 : x->valuedouble);
    }
    str_to(o, "scale_mode", EN_SCALE_MODE_NAMES, 3, &p->scale_mode);
    str_to(o, "fm_mode", EN_FM_MODE_NAMES, 3, &p->fm_mode);
    str_to(o, "twist_mode", EN_TWIST_NAMES, 3, &p->twist_mode);
    str_to(o, "warp_mode", EN_WARP_NAMES, 3, &p->warp_mode);
    str_to(o, "lfo1_shape", EN_SHAPE_NAMES, EN_NSHAPE, &p->lfo_shape[0]);
    str_to(o, "lfo2_shape", EN_SHAPE_NAMES, EN_NSHAPE, &p->lfo_shape[1]);
    int_to(o, "stereo", 0, 2, &p->stereo_mode);
    int_to(o, "voices", 1, EN_VOICES_MAX, &p->voices);
    int_to(o, "pairs", 1, EN_MAX_PAIRS, &p->pairs);
    const cJSON *x = cJSON_GetObjectItem(o, "freeze");
    if (cJSON_IsBool(x)) p->freeze = cJSON_IsTrue(x);
    const cJSON *m = cJSON_GetObjectItem(o, "mod"), *e;
    int s = 0;
    cJSON_ArrayForEach(e, m) {
        if (s >= EN_SLOTS) break;
        str_to(e, "src", EN_SRC_NAMES, EN_NSRC, &p->slot[s].src);
        str_to(e, "dst", EN_DST_NAMES, EN_NDST, &p->slot[s].dst);
        const cJSON *a = cJSON_GetObjectItem(e, "amt");
        if (cJSON_IsNumber(a)) p->slot[s].amt = a->valuedouble < 0 ? 0 : (a->valuedouble > 1 ? 1 : a->valuedouble);
        s++;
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
    char path[72];
    if (!en_dir(path, sizeof path)) return;
    file_path(path, sizeof path, "ensemble.json");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "midi_ch", s_midi_ch);
    cJSON_AddStringToObject(o, "name", s_name);
    cJSON_AddItemToObject(o, "patch", patch_json(&s_patch));
    write_json(path, o);
    cJSON_Delete(o);
}

// --- presets: the factory ones, then yours (/files/ensemble/presets.json) ---------------------

static void user_load(void) {
    if (!s_user) s_user = heap_caps_calloc(EN_USER_MAX, sizeof *s_user, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_user) s_user = calloc(EN_USER_MAX, sizeof *s_user);
    s_nuser = 0;
    if (!s_user) return;
    char path[72];
    file_path(path, sizeof path, "presets.json");
    cJSON *o = read_json(path);
    const cJSON *e;
    cJSON_ArrayForEach(e, o) {
        const cJSON *n = cJSON_GetObjectItem(e, "name");
        if (!cJSON_IsString(n) || s_nuser >= EN_USER_MAX) continue;
        en_user_t *u = &s_user[s_nuser++];
        snprintf(u->name, sizeof u->name, "%s", n->valuestring);
        en_patch_default(&u->p);
        patch_from(cJSON_GetObjectItem(e, "patch"), &u->p);
    }
    cJSON_Delete(o);
}

static bool user_write(void) {
    char path[72];
    if (!en_dir(path, sizeof path)) return false;
    file_path(path, sizeof path, "presets.json");
    cJSON *o = cJSON_CreateArray();
    for (int i = 0; i < s_nuser; i++) {
        cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "name", s_user[i].name);
        cJSON_AddItemToObject(e, "patch", patch_json(&s_user[i].p));
        cJSON_AddItemToArray(o, e);
    }
    bool ok = write_json(path, o);
    cJSON_Delete(o);
    return ok;
}

static int npresets(void) { return EN_NPRESETS + s_nuser; }
static bool is_user(int i) { return i >= EN_NPRESETS && i < npresets(); }
static const char *preset_name(int i) {
    static en_patch_t scratch;
    return i < EN_NPRESETS ? en_preset(i, &scratch) : s_user[i - EN_NPRESETS].name;
}
static int find_preset(const char *name) {
    for (int i = npresets() - 1; i >= 0; i--)   // yours first
        if (!strcmp(preset_name(i), name)) return i;
    return -1;
}

static void load(void) {
    en_patch_default(&s_patch);
    user_load();
    char path[72];
    file_path(path, sizeof path, "ensemble.json");
    cJSON *o = read_json(path);
    if (!o) return;
    const cJSON *v = cJSON_GetObjectItem(o, "midi_ch");
    if (cJSON_IsNumber(v) && v->valueint >= -1 && v->valueint <= 16) s_midi_ch = v->valueint;
    v = cJSON_GetObjectItem(o, "name");
    if (cJSON_IsString(v)) snprintf(s_name, sizeof s_name, "%s", v->valuestring);
    int i = find_preset(s_name);
    s_preset = i < 0 ? 0 : i;
    patch_from(cJSON_GetObjectItem(o, "patch"), &s_patch);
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

#define NPAGE 3
#define UD_SLOT 100   // a slider's ud: a parameter, or UD_SLOT + a matrix slot's amount

static struct {
    lv_obj_t *page[NPAGE], *page_b[NPAGE];
    sw_slider_t *sl[EN_NPARAM], *amt[EN_SLOTS];
    lv_obj_t *smode_b[3], *fm_b[3], *tw_b[3], *wa_b[3], *st_b[3], *freeze_b;
    lv_obj_t *shape_b[2][EN_NSHAPE];
    lv_obj_t *src_lbl[EN_SLOTS], *dst_lbl[EN_SLOTS];
    lv_obj_t *voices_lbl, *pairs_lbl, *budget_lbl;
    lv_obj_t *preset_lbl, *ch_lbl, *del_b, *msg;
    lv_obj_t *keys[25];
    bool del_armed, built;
} U;

static float get_p(void *ud) {
    int i = (int)(intptr_t)ud;
    return i >= UD_SLOT ? s_patch.slot[i - UD_SLOT].amt : s_patch.v[i];
}
static void set_p(void *ud, float v) {
    int i = (int)(intptr_t)ud;
    if (i >= UD_SLOT)
        s_patch.slot[i - UD_SLOT].amt = v;
    else
        s_patch.v[i] = v;
    changed();
}
static void text_p(void *ud, char *b, int n) {
    int i = (int)(intptr_t)ud;
    if (i >= UD_SLOT) {
        int pc = (int)((s_patch.slot[i - UD_SLOT].amt * 2.0f - 1.0f) * 100.0f + (s_patch.slot[i - UD_SLOT].amt >= 0.5f ? 0.5f : -0.5f));
        snprintf(b, n, pc ? "%+d%%" : "0", pc);
    } else {
        en_param_text(&s_patch, i, b, n);
    }
}
static const sw_slider_ops_t OPS = {get_p, set_p, text_p};

static void refresh_switches(void) {
    for (int i = 0; i < 3; i++) {
        sw_btn_set(U.smode_b[i], s_patch.scale_mode == i);
        sw_btn_set(U.fm_b[i], s_patch.fm_mode == i);
        sw_btn_set(U.tw_b[i], s_patch.twist_mode == i);
        sw_btn_set(U.wa_b[i], s_patch.warp_mode == i);
        sw_btn_set(U.st_b[i], s_patch.stereo_mode == i);
    }
    sw_btn_set(U.freeze_b, s_patch.freeze);
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < EN_NSHAPE; i++) sw_btn_set(U.shape_b[k][i], s_patch.lfo_shape[k] == i);
    for (int s = 0; s < EN_SLOTS; s++) {
        lv_label_set_text(U.src_lbl[s], EN_SRC_NAMES[s_patch.slot[s].src % EN_NSRC]);
        lv_label_set_text(U.dst_lbl[s], EN_DST_NAMES[s_patch.slot[s].dst % EN_NDST]);
        lv_obj_set_style_text_color(U.dst_lbl[s], sw_c(s_patch.slot[s].src == ES_NONE ? DIM : SW_TEXT), 0);
    }
    char t[48];
    snprintf(t, sizeof t, "%d", s_patch.voices);
    lv_label_set_text(U.voices_lbl, t);
    int per = en_pairs_per_voice(&s_patch);
    snprintf(t, sizeof t, "%d", per);
    lv_label_set_text(U.pairs_lbl, t);
    snprintf(t, sizeof t, "%d x %d = %d of %d pairs%s", s_patch.voices, per, s_patch.voices * per,
             EN_PAIR_BUDGET, per < s_patch.pairs ? " (fewer: the budget)" : "");
    lv_label_set_text(U.budget_lbl, t);
    sw_slider_refresh(U.sl[EP_SCALE]);   // its text names the mode's scale
}

static void refresh_all(void) {
    for (int i = 0; i < EN_NPARAM; i++)
        if (U.sl[i]) sw_slider_refresh(U.sl[i]);
    for (int s = 0; s < EN_SLOTS; s++) sw_slider_refresh(U.amt[s]);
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

// a switch: ud = (which << 8) | value
enum { SW_SMODE, SW_FM, SW_TWIST, SW_WARP, SW_STEREO, SW_SHAPE1, SW_SHAPE2 };
static void switch_cb(void *ud) {
    int w = (int)(intptr_t)ud >> 8, v = (int)(intptr_t)ud & 0xFF;
    uint8_t *t[] = {&s_patch.scale_mode, &s_patch.fm_mode, &s_patch.twist_mode, &s_patch.warp_mode,
                    &s_patch.stereo_mode, &s_patch.lfo_shape[0], &s_patch.lfo_shape[1]};
    *t[w] = (uint8_t)v;
    changed();
    refresh_switches();
}

static void freeze_cb(void *ud) {
    s_patch.freeze = !s_patch.freeze;
    changed();
    refresh_switches();
}

// VOICES / PAIRS: ud = (which << 8) | (step + 1)
static void count_cb(void *ud) {
    int w = (int)(intptr_t)ud >> 8, d = ((int)(intptr_t)ud & 0xFF) - 1;
    if (w == 0) {
        int v = s_patch.voices + d;
        s_patch.voices = (uint8_t)(v < 1 ? 1 : (v > EN_VOICES_MAX ? EN_VOICES_MAX : v));
    } else {
        int v = en_pairs_per_voice(&s_patch) + d;   // from what plays, not what was asked
        s_patch.pairs = (uint8_t)(v < 1 ? 1 : (v > EN_MAX_PAIRS ? EN_MAX_PAIRS : v));
    }
    changed();
    refresh_switches();
}

// the matrix: ud = (slot << 8) | (dst? << 4) | (step + 1)
static void slot_cb(void *ud) {
    int s = (int)(intptr_t)ud >> 8, dst = ((int)(intptr_t)ud >> 4) & 1, d = ((int)(intptr_t)ud & 0xF) - 1;
    en_slot_t *sl = &s_patch.slot[s];
    if (dst)
        sl->dst = (uint8_t)((sl->dst + d + EN_NDST) % EN_NDST);
    else
        sl->src = (uint8_t)((sl->src + d + EN_NSRC) % EN_NSRC);
    changed();
    refresh_switches();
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
        s_patch = s_user[s_preset - EN_NPRESETS].p;
    else
        en_preset(s_preset, &s_patch);
    snprintf(s_name, sizeof s_name, "%s", preset_name(s_preset));
    changed();
    refresh_all();
    say(is_user(s_preset) ? "yours" : "factory");
}

static void saved_as(const char *name, void *ud) {
    char nm[EN_NAME_MAX + 1];
    snprintf(nm, sizeof nm, "%s", name);
    int i = -1;
    for (int k = 0; k < s_nuser; k++)
        if (!strcmp(s_user[k].name, nm)) i = k;
    if (i < 0) {
        if (!s_user || s_nuser >= EN_USER_MAX) return say("full: delete one");
        i = s_nuser++;
    }
    snprintf(s_user[i].name, sizeof s_user[i].name, "%s", nm);
    s_user[i].p = s_patch;
    bool ok = user_write();
    snprintf(s_name, sizeof s_name, "%s", nm);
    s_preset = EN_NPRESETS + i;
    s_dirty = true;
    s_dirty_at = studio_now_us();
    refresh_all();
    say(ok ? "saved" : "couldn't write");
}

static void save_as_cb(void *ud) {
    del_disarm();
    sw_text_entry("SAVE ENSEMBLE PRESET", is_user(s_preset) ? s_name : "MY SOUND", EN_NAME_MAX, ACCENT,
                  saved_as, NULL);
}

static void save_cb(void *ud) {
    del_disarm();
    if (is_user(s_preset))
        saved_as(s_user[s_preset - EN_NPRESETS].name, NULL);
    else
        save_as_cb(NULL);
}

static void del_cb(void *ud) {
    if (!is_user(s_preset)) return say("factory");
    if (!U.del_armed) {   // tap twice
        U.del_armed = true;
        sw_btn_text(U.del_b, "SURE?");
        sw_btn_set(U.del_b, true);
        return;
    }
    del_disarm();
    int i = s_preset - EN_NPRESETS;
    memmove(&s_user[i], &s_user[i + 1], (s_nuser - i - 1) * sizeof *s_user);
    s_nuser--;
    bool ok = user_write();
    s_preset = 0;   // the sound stays; it's just not one of yours any more
    refresh_all();
    say(ok ? "deleted" : "couldn't write");
}

static void ch_cb(void *ud) {
    int c = s_midi_ch + (int)(intptr_t)ud;
    s_midi_ch = c < -1 ? 16 : (c > 16 ? -1 : c);
    s_dirty = true;
    s_dirty_at = studio_now_us();
    refresh_all();
}

static void page_cb(void *ud) {
    int pg = (int)(intptr_t)ud;
    for (int i = 0; i < NPAGE; i++) {
        sw_btn_set(U.page_b[i], i == pg);
        if (i == pg)
            lv_obj_remove_flag(U.page[i], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(U.page[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void key_event(lv_event_t *e) {
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    tnote_t n = {.src = 0xF0, .key = (uint8_t)(48 + k), .cents = (48 + k) * 100, .vel = 100};
    n.type = lv_event_get_code(e) == LV_EVENT_PRESSED ? TN_ON : TN_OFF;
    note_in(&n);
}

static void section(lv_obj_t *s, const char *title, int x, int y) {
    sw_label(s, title, SW_F_LABEL, SW_ORANGE, x, y, 0, false);
}

#define COL 252
#define SLW 232

static sw_slider_t *slider(lv_obj_t *s, int i, int x, int y, int w, uint32_t c) {
    return U.sl[i] = sw_slider(s, EN_PARAMS[i].label, x, y, w, 46, c, &OPS, (void *)(intptr_t)i);
}

static void switch_row(lv_obj_t *s, lv_obj_t **b, int which, const char *const *names, int n, int x, int y,
                       int w, uint32_t c) {
    for (int i = 0; i < n; i++)
        b[i] = sw_btn(s, names[i], x + i * (w + 4), y, w, 32, c, switch_cb, (void *)(intptr_t)((which << 8) | i),
                      SW_F_SMALL);
}

static void keys(lv_obj_t *s, int y) {
    static const bool black[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
    int nw = 0;
    for (int k = 0; k < 25; k++)
        if (!black[k % 12]) nw++;
    int ww = (1024 - 24) / nw, wx, kh = 600 - y - 10;
    for (int pass = 0; pass < 2; pass++) {
        wx = 12;
        for (int k = 0; k < 25; k++) {
            bool b = black[k % 12];
            if (pass == 0 && !b)
                U.keys[k] = sw_btn(s, k == 0 ? "C3" : k == 12 ? "C4" : k == 24 ? "C5" : "", wx, y, ww - 4, kh,
                                   ACCENT, NULL, NULL, SW_F_SMALL);
            if (pass == 1 && b) {
                U.keys[k] = sw_btn(s, "", wx - ww / 3, y, ww * 2 / 3 - 2, kh * 6 / 10, ACCENT, NULL, NULL, NULL);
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
}

// OSC: the module's panel, voices, and keys
static void page_osc(lv_obj_t *s) {
    section(s, "SCALE", 12, 66);
    switch_row(s, U.smode_b, SW_SMODE, EN_SCALE_MODE_NAMES, 3, 80, 62, 84, ACCENT);
    slider(s, EP_SCALE, 352, 58, 412, ACCENT);
    slider(s, EP_XFADE, 12 + 3 * COL, 58, SLW, ACCENT);

    slider(s, EP_ROOT, 12, 112, SLW, ACCENT);
    slider(s, EP_PITCH, 12 + COL, 112, SLW, ACCENT);
    slider(s, EP_SPREAD, 12 + 2 * COL, 112, SLW, ACCENT);
    slider(s, EP_DETUNE, 12 + 3 * COL, 112, SLW, ACCENT);
    slider(s, EP_BALANCE, 12, 166, SLW, SW_CYAN);
    slider(s, EP_FM, 12 + COL, 166, SLW, SW_CYAN);
    slider(s, EP_TWIST, 12 + 2 * COL, 166, SLW, SW_CYAN);
    slider(s, EP_WARP, 12 + 3 * COL, 166, SLW, SW_CYAN);
    U.freeze_b = sw_btn(s, "FREEZE", 12, 218, 112, 32, SW_CYAN, freeze_cb, NULL, SW_F_SMALL);
    switch_row(s, U.fm_b, SW_FM, EN_FM_MODE_NAMES, 3, 12 + COL, 218, 74, SW_CYAN);
    switch_row(s, U.tw_b, SW_TWIST, EN_TWIST_NAMES, 3, 12 + 2 * COL, 218, 74, SW_CYAN);
    switch_row(s, U.wa_b, SW_WARP, EN_WARP_NAMES, 3, 12 + 3 * COL, 218, 74, SW_CYAN);

    section(s, "VOICES", 12, 272);
    sw_btn(s, "-", 100, 264, 40, 36, ACCENT, count_cb, (void *)(intptr_t)0, SW_F_MID);
    U.voices_lbl = sw_label(s, "", SW_F_MID, SW_TEXT, 140, 272, 40, true);
    sw_btn(s, "+", 180, 264, 40, 36, ACCENT, count_cb, (void *)(intptr_t)2, SW_F_MID);
    section(s, "PAIRS", 240, 272);
    sw_btn(s, "-", 310, 264, 40, 36, ACCENT, count_cb, (void *)(intptr_t)(1 << 8), SW_F_MID);
    U.pairs_lbl = sw_label(s, "", SW_F_MID, SW_TEXT, 350, 272, 40, true);
    sw_btn(s, "+", 390, 264, 40, 36, ACCENT, count_cb, (void *)(intptr_t)((1 << 8) | 2), SW_F_MID);
    U.budget_lbl = sw_label(s, "", SW_F_SMALL, DIM, 446, 274, 0, false);
    sw_label(s, "STEREO", SW_F_SMALL, DIM, 12 + 3 * COL - 70, 274, 0, false);
    switch_row(s, U.st_b, SW_STEREO, (const char *const[]){"ALT", "LO / HI", "LOW / REST"}, 3, 12 + 3 * COL,
               266, 74, ACCENT);

    sw_line(s, 0, 314, 1024, 1);
    keys(s, 326);
}

// MOD: the LFOs, the mod envelope and the matrix
static void page_mod(lv_obj_t *s) {
    for (int k = 0; k < 2; k++) {
        int y = 62 + k * 54;
        slider(s, k ? EP_LFO2_RATE : EP_LFO1_RATE, 12, y, 400, MODC);
        for (int i = 0; i < EN_NSHAPE; i++)
            U.shape_b[k][i] = sw_btn(s, EN_SHAPE_NAMES[i], 432 + i * 80, y + 8, 76, 36, MODC, switch_cb,
                                     (void *)(intptr_t)(((SW_SHAPE1 + k) << 8) | i), SW_F_SMALL);
    }
    slider(s, EP_MENV_ATTACK, 12, 170, 400, MODC);
    slider(s, EP_MENV_DECAY, 432, 170, 396, MODC);

    sw_line(s, 0, 228, 1024, 1);
    section(s, "MODULATION", 12, 236);
    sw_label(s, "SOURCE", SW_F_SMALL, DIM, 60, 262, 0, false);
    sw_label(s, "DESTINATION", SW_F_SMALL, DIM, 344, 262, 0, false);
    sw_label(s, "AMOUNT", SW_F_SMALL, DIM, 600, 262, 0, false);
    for (int sl = 0; sl < EN_SLOTS; sl++) {
        int y = 282 + sl * 52;
        sw_btn(s, "<", 12, y + 4, 40, 40, MODC, slot_cb, (void *)(intptr_t)((sl << 8) | 0), SW_F_MID);
        U.src_lbl[sl] = sw_label(s, "", SW_F_LABEL, SW_TEXT, 56, y + 14, 176, true);
        sw_btn(s, ">", 236, y + 4, 40, 40, MODC, slot_cb, (void *)(intptr_t)((sl << 8) | 2), SW_F_MID);
        sw_btn(s, "<", 296, y + 4, 40, 40, MODC, slot_cb, (void *)(intptr_t)((sl << 8) | 0x10), SW_F_MID);
        U.dst_lbl[sl] = sw_label(s, "", SW_F_LABEL, SW_TEXT, 340, y + 14, 176, true);
        sw_btn(s, ">", 520, y + 4, 40, 40, MODC, slot_cb, (void *)(intptr_t)((sl << 8) | 0x12), SW_F_MID);
        char t[8];
        snprintf(t, sizeof t, "SLOT %d", sl + 1);
        U.amt[sl] = sw_slider(s, t, 600, y, 412, 46, MODC, &OPS, (void *)(intptr_t)(UD_SLOT + sl));
    }
}

// AMP / FX: the voice envelope and level, the reverb, MIDI
static void page_amp(lv_obj_t *s) {
    section(s, "AMP ENVELOPE", 12, 66);
    static const int env[] = {EP_ATTACK, EP_DECAY, EP_SUSTAIN, EP_RELEASE};
    for (int i = 0; i < 4; i++) slider(s, env[i], 12 + i * COL, 86, SLW, AMPC);
    slider(s, EP_VEL, 12, 140, SLW, AMPC);
    slider(s, EP_LEVEL, 12 + COL, 140, SLW, AMPC);

    section(s, "REVERB", 12, 208);
    slider(s, EP_REV_MIX, 12, 228, SLW, SW_CYAN);
    slider(s, EP_REV_SIZE, 12 + COL, 228, SLW, SW_CYAN);
    slider(s, EP_REV_TONE, 12 + 2 * COL, 228, SLW, SW_CYAN);

    section(s, "MIDI IN", 12, 306);
    sw_btn(s, "-", 100, 298, 40, 40, ACCENT, ch_cb, (void *)-1, SW_F_MID);
    U.ch_lbl = sw_label(s, "", SW_F_MID, SW_TEXT, 142, 306, 76, true);
    sw_btn(s, "+", 220, 298, 40, 40, ACCENT, ch_cb, (void *)1, SW_F_MID);
    sw_label(s, "notes, and the mod wheel (CC 1) as a modulation source", SW_F_SMALL, DIM, 280, 312, 0, false);

    char t[320];
    snprintf(t, sizeof t,
             "Each voice is an ensemble of oscillator pairs. The Tulip shares %d pairs between the "
             "voices:\nmore voices, fewer pairs each. A pair that's settled on a note costs one "
             "oscillator; gliding\nbetween notes (NOTE GLIDE, a moving ROOT or SPREAD) costs two.",
             EN_PAIR_BUDGET);
    sw_label(s, t, SW_F_SMALL, DIM, 12, 372, 0, false);
    sw_label(s, "DSP: 4ms Ensemble Oscillator firmware by Matthias Puech and Dan Green (BSD licence).",
             SW_F_SMALL, DIM, 12, 560, 0, false);
}

static void ui_create(lv_obj_t *s) {
    sw_label(s, "ENSEMBLE", SW_F_BIG, SW_TEXT, 12, 8, 0, false);
    static const char *const tabs[NPAGE] = {"OSC", "MOD", "AMP / FX"};
    static const int tw[NPAGE] = {60, 60, 92};
    int x = 186;
    for (int i = 0; i < NPAGE; i++) {
        U.page_b[i] = sw_btn(s, tabs[i], x, 8, tw[i], 40, ACCENT, page_cb, (void *)(intptr_t)i, NULL);
        x += tw[i] + 4;
    }
    sw_btn(s, "<", 420, 8, 40, 40, ACCENT, preset_cb, (void *)-1, SW_F_MID);
    U.preset_lbl = sw_label(s, "", SW_F_LABEL, SW_TEXT, 462, 20, 140, true);
    lv_label_set_long_mode(U.preset_lbl, LV_LABEL_LONG_CLIP);
    sw_btn(s, ">", 604, 8, 40, 40, ACCENT, preset_cb, (void *)1, SW_F_MID);
    sw_btn(s, "SAVE", 652, 8, 60, 40, ACCENT, save_cb, NULL, NULL);
    sw_btn(s, "SAVE AS", 716, 8, 76, 40, ACCENT, save_as_cb, NULL, NULL);
    U.del_b = sw_btn(s, "DEL", 796, 8, 52, 40, SW_RED, del_cb, NULL, NULL);
    U.msg = sw_label(s, "", SW_F_SMALL, DIM, 854, 22, 52, false);
    lv_label_set_long_mode(U.msg, LV_LABEL_LONG_CLIP);
    studio_chrome(s);
    sw_line(s, 0, 56, 1024, 1);

    for (int i = 0; i < NPAGE; i++) U.page[i] = sw_box(s, 0, 0, 1024, 600, -1, 0);
    page_osc(U.page[0]);
    page_mod(U.page[1]);
    page_amp(U.page[2]);
    if (!s_ok) sw_label(U.page[0], "not enough memory for the oscillators", SW_F_LABEL, SW_RED, 600, 66, 0, false);
    page_cb((void *)0);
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
    s_eng = psram(sizeof *s_eng);
    s_ok = s_eng && en_init(s_eng, psram);   // tables, 6 ensembles and the reverb, in PSRAM
    if (s_eng) s_eng->p = s_patch;
    s_seen = s_ver;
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
    cJSON_AddItemToObject(o, "patch", patch_json(&s_patch));
    return o;
}

static void patch_load(const cJSON *o) {
    en_patch_default(&s_patch);
    patch_from(cJSON_GetObjectItem(o, "patch"), &s_patch);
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

tmod_t mod_ensemble = {
    .name = "ensemble",
    .title = "ENSEMBLE",
    .blurb = "Polyphonic 4ms Ensemble Oscillator: scales, cross FM, modulators, reverb",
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
