// txr_mod.c - TXR 02 as a Studio module: the engine, MIDI notes in, files,
// projects and Studio patches. (The audio is txr_audio.c; the CV clock is
// the runtime's, as for every drum machine: see docs/APPS.md.)
//
// SPDX-License-Identifier: GPL-3.0-only
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_private/esp_clk.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mod_txr02.h"
#include "core/txr_kits.h"
#include "txr_app.h"
#include "ui/txr_ui.h"

static const char *TAG = "txr02";

txr_proj_t g_txr;
volatile int8_t g_txr_next = -1;
txr_status_t g_txrs;
txr_settings_t g_txrset = {.midi_ch = 10};
volatile uint32_t g_txr_reload;
char g_txr_proj_cur[TXR_NAME + 1];

// DRUM 1-3 as kick and toms, then snare, cymbal, closed and open hat
const uint8_t TXR_GM_NOTE[TXR_TRACKS] = {36, 45, 48, 38, 49, 42, 46};

// --- MIDI: notes on our channel play the tracks -----------------------------------------

static void midi_in(const uint8_t *m, int len, int64_t t) {
    (void)t;
    int ch = (m[0] & 15) + 1;
    int8_t want = g_txrset.midi_ch;
    if (want < 0 || (want && want != ch) || len < 3) return;
    if ((m[0] & 0xF0) != 0x90 || !m[2]) return;
    for (int k = 0; k < TXR_TRACKS; k++)
        if (m[1] == TXR_GM_NOTE[k]) txr_trigger(k, m[2]);
}

static void midi_desc(char *b, int n) {
    char ch[8];
    if (g_txrset.midi_ch < 0) {
        snprintf(b, n, "off");
        return;
    }
    if (g_txrset.midi_ch == 0)
        snprintf(ch, sizeof ch, "omni");
    else
        snprintf(ch, sizeof ch, "ch %d", g_txrset.midi_ch);
    snprintf(b, n, "%s: GM drum notes play the tracks (36 drum 1, 38 snare, 42 hat ...)", ch);
}

// --- files -------------------------------------------------------------------------------

static bool txr_path(char *out, int len, const char *name) {
    const char *root = studio_files_root();
    if (!root) return false;
    char d[64];
    snprintf(d, sizeof d, "%s/txr02", root);
    mkdir(d, 0777);
    snprintf(out, len, "%s/%s", d, name);
    return true;
}

static void *psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

// a file's bytes (PSRAM; free() them), or NULL
static uint8_t *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = sz > 0 && sz < 2 * 1024 * 1024 ? psram(sz) : NULL;
    if (buf && fread(buf, 1, sz, f) != (size_t)sz) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *n = buf ? (size_t)sz : 0;
    return buf;
}

// written in full before it replaces the old one
static bool write_file(const char *path, const void *d, size_t n) {
    char tmp[112];
    snprintf(tmp, sizeof tmp, "%s.part", path);
    FILE *f = fopen(tmp, "wb");
    bool ok = f && fwrite(d, 1, n, f) == n;
    if (f) ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(path);
        ok = rename(tmp, path) == 0;
    }
    return ok;
}

static bool save_proj(const char *path) {
    g_txr.bpm = studio_bpm_x100() / 100.0f;
    uint8_t *buf = psram(txr_proj_pack_max());
    size_t n = buf ? txr_proj_pack(&g_txr, buf, txr_proj_pack_max()) : 0;
    bool ok = n && write_file(path, buf, n);
    free(buf);
    return ok;
}

// a whole new project: the player holds off while it's replaced
static txr_pat_t *s_spare;   // the patterns a project is read into first (PSRAM)

static bool apply_bytes(const uint8_t *b, size_t n, bool tempo) {
    static txr_proj_t p;
    p.song.pats = s_spare;
    if (!s_spare || !txr_proj_unpack(&p, b, n, txr_init_kit)) return false;
    txr_hold(true);
    txr_pat_t *old = g_txr.song.pats;
    g_txr = p;          // the new patterns ...
    s_spare = old;      // ... and the old ones are next time's spare
    g_txr_next = -1;
    txr_hold(false);
    txr_send_kit();
    if (tempo && p.bpm >= 20 && studio_clock_src() == CLOCK_SRC_INT)
        studio_set_bpm_x100((int32_t)(p.bpm * 100 + 0.5f));
    g_txr_reload++;
    return true;
}

static void settings_load(void) {
    char path[96];
    size_t n;
    if (!txr_path(path, sizeof path, "settings.json")) return;
    uint8_t *b = read_file(path, &n);
    if (!b) return;
    char *txt = malloc(n + 1);
    if (txt) {
        memcpy(txt, b, n);
        txt[n] = 0;
        cJSON *o = cJSON_Parse(txt);
        const cJSON *v = cJSON_GetObjectItem(o, "midi_ch");
        if (cJSON_IsNumber(v) && v->valueint >= -1 && v->valueint <= 16) g_txrset.midi_ch = (int8_t)v->valueint;
        cJSON_Delete(o);
    }
    free(txt);
    free(b);
}

void txr_settings_save(void) {
    char path[96];
    if (!txr_path(path, sizeof path, "settings.json")) return;
    char t[32];
    int n = snprintf(t, sizeof t, "{\"midi_ch\":%d}", g_txrset.midi_ch);
    write_file(path, t, (size_t)n);
}

// the session, saved by itself a moment after the last change
static volatile bool s_dirty;
static int64_t s_dirty_at;

void txr_changed(void) {
    s_dirty = true;
    s_dirty_at = studio_now_us();
}

static void state_save(void) {
    s_dirty = false;
    char path[96];
    if (txr_path(path, sizeof path, "state.txr")) save_proj(path);
    if (txr_path(path, sizeof path, "state_name.txt")) write_file(path, g_txr_proj_cur, strlen(g_txr_proj_cur));
}

static void state_load(void) {
    char path[96];
    size_t n;
    uint8_t *b = txr_path(path, sizeof path, "state.txr") ? read_file(path, &n) : NULL;
    if (b) apply_bytes(b, n, false);
    free(b);
    b = txr_path(path, sizeof path, "state_name.txt") ? read_file(path, &n) : NULL;
    if (b) snprintf(g_txr_proj_cur, sizeof g_txr_proj_cur, "%.*s", (int)n, (const char *)b);
    free(b);
}

// --- projects ----------------------------------------------------------------------------

static char s_names[TXR_MAX_PROJECTS][TXR_NAME + 1];
static int s_nnames;

static bool sub_dir(char *out, int len, const char *sub) {
    char d[96];
    if (!txr_path(d, sizeof d, sub)) return false;
    mkdir(d, 0777);
    snprintf(out, len, "%s", d);
    return true;
}

static bool proj_dir(char *out, int len) { return sub_dir(out, len, "projects"); }

static int name_cmp(const void *a, const void *b) { return strcasecmp(a, b); }

// the names of the files in /files/txr02/<sub> that end in ext (4 chars), sorted
static int list_dir(const char *sub, const char *ext, char (*names)[TXR_NAME + 1], int max) {
    char d[96];
    int n = 0;
    if (!sub_dir(d, sizeof d, sub)) return 0;
    DIR *dir = opendir(d);
    if (!dir) return 0;
    struct dirent *e;
    while ((e = readdir(dir)) && n < max) {
        size_t l = strlen(e->d_name);
        if (l < 5 || l - 4 > TXR_NAME || strcmp(e->d_name + l - 4, ext)) continue;
        snprintf(names[n++], TXR_NAME + 1, "%.*s", (int)(l - 4), e->d_name);
    }
    closedir(dir);
    qsort(names, n, sizeof names[0], name_cmp);
    return n;
}

int txr_proj_count(void) {
    s_nnames = list_dir("projects", ".txr", s_names, TXR_MAX_PROJECTS);
    return s_nnames;
}

const char *txr_proj_name(int i) { return i >= 0 && i < s_nnames ? s_names[i] : "?"; }

int txr_proj_find(const char *name) {
    for (int i = 0; i < s_nnames; i++)
        if (!strcmp(s_names[i], name)) return i;
    return -1;
}

// a name that is safe as a file name: no slashes, no dots in front
static void clean_name(char *out, const char *in) {
    int k = 0;
    for (const char *c = in; *c && k < TXR_NAME; c++) {
        char ch = *c;
        if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' ||
            ch == '>' || ch == '|' || (ch == '.' && k == 0))
            ch = '_';
        out[k++] = ch;
    }
    out[k] = 0;
    if (!k) strcpy(out, "Untitled");
}

static bool proj_path(char *out, int len, const char *name) {
    char d[96];
    if (!proj_dir(d, sizeof d)) return false;
    snprintf(out, len, "%s/%s.txr", d, name);
    return true;
}

bool txr_proj_save(const char *name) {
    char nm[TXR_NAME + 1], path[136];
    clean_name(nm, name);
    if (!proj_path(path, sizeof path, nm)) return false;
    if (txr_proj_find(nm) < 0 && s_nnames >= TXR_MAX_PROJECTS) return false;
    bool ok = save_proj(path);
    if (ok) snprintf(g_txr_proj_cur, sizeof g_txr_proj_cur, "%s", nm);
    txr_proj_count();
    txr_changed();
    return ok;
}

bool txr_proj_load(int i) {
    char path[136];
    size_t n;
    if (i < 0 || i >= s_nnames || !proj_path(path, sizeof path, s_names[i])) return false;
    uint8_t *b = read_file(path, &n);
    bool ok = b && apply_bytes(b, n, true);
    free(b);
    if (ok) {
        snprintf(g_txr_proj_cur, sizeof g_txr_proj_cur, "%s", s_names[i]);
        txr_changed();
    }
    return ok;
}

bool txr_proj_delete(int i) {
    char path[136];
    if (i < 0 || i >= s_nnames || !proj_path(path, sizeof path, s_names[i])) return false;
    if (!strcmp(s_names[i], g_txr_proj_cur)) g_txr_proj_cur[0] = 0;
    bool ok = remove(path) == 0;
    txr_proj_count();
    return ok;
}

void txr_proj_new(void) {
    static txr_proj_t p;
    if (!s_spare) return;
    txr_proj_init(&p, s_spare, txr_init_kit);
    txr_hold(true);
    txr_pat_t *old = g_txr.song.pats;
    g_txr = p;
    s_spare = old;
    g_txr_next = -1;
    txr_hold(false);
    txr_send_kit();
    g_txr_proj_cur[0] = 0;
    g_txr_reload++;
    txr_changed();
}

// --- your kits ---------------------------------------------------------------------------

static char s_kits[TXR_MAX_KITS][TXR_NAME + 1];
static int s_nkits;

int txr_ukit_count(void) {
    s_nkits = list_dir("kits", ".kit", s_kits, TXR_MAX_KITS);
    return s_nkits;
}

const char *txr_ukit_name(int i) { return i >= 0 && i < s_nkits ? s_kits[i] : "?"; }

int txr_ukit_find(const char *name) {
    for (int i = 0; i < s_nkits; i++)
        if (!strcmp(s_kits[i], name)) return i;
    return -1;
}

static bool kit_path(char *out, int len, const char *name) {
    char d[96];
    if (!sub_dir(d, sizeof d, "kits")) return false;
    snprintf(out, len, "%s/%s.kit", d, name);
    return true;
}

void txr_kit_use(const uint8_t *kit, const char *name) {
    memcpy(g_txr.kit, kit, TXR_KIT_PARAMS);   // single bytes: the player only reads them for locks
    snprintf(g_txr.kit_name, sizeof g_txr.kit_name, "%s", name);
    txr_send_kit();
    txr_changed();
}

bool txr_ukit_save(const char *name) {
    char nm[TXR_NAME + 1], path[136];
    uint8_t buf[TXR_KIT_FILE_MAX];
    clean_name(nm, name);
    if (!kit_path(path, sizeof path, nm)) return false;
    if (txr_ukit_find(nm) < 0 && s_nkits >= TXR_MAX_KITS) return false;
    size_t n = txr_kit_pack(g_txr.kit, nm, buf, sizeof buf);
    bool ok = n && write_file(path, buf, n);
    if (ok) {
        snprintf(g_txr.kit_name, sizeof g_txr.kit_name, "%s", nm);
        txr_changed();
    }
    txr_ukit_count();
    return ok;
}

bool txr_ukit_load(int i) {
    char path[136], nm[TXR_NAME + 1];
    uint8_t kit[TXR_KIT_PARAMS];
    size_t n;
    if (i < 0 || i >= s_nkits || !kit_path(path, sizeof path, s_kits[i])) return false;
    uint8_t *b = read_file(path, &n);
    bool ok = b && txr_kit_unpack(b, n, txr_init_kit, kit, nm, sizeof nm);
    free(b);
    if (ok) txr_kit_use(kit, s_kits[i]);   // the file's name, as the list shows it
    return ok;
}

bool txr_ukit_delete(int i) {
    char path[136];
    if (i < 0 || i >= s_nkits || !kit_path(path, sizeof path, s_kits[i])) return false;
    bool ok = remove(path) == 0;
    txr_ukit_count();
    return ok;
}

// --- Studio patches: the project as hex, plus the MIDI channel ---------------------------

static cJSON *patch_save(void) {
    cJSON *o = cJSON_CreateObject();
    g_txr.bpm = 0;   // the tempo is the Studio patch's
    uint8_t *buf = psram(txr_proj_pack_max());
    size_t n = buf ? txr_proj_pack(&g_txr, buf, txr_proj_pack_max()) : 0;
    char *hex = n ? psram(2 * n + 1) : NULL;
    if (hex) {
        static const char H[] = "0123456789abcdef";
        for (size_t i = 0; i < n; i++) {
            hex[2 * i] = H[buf[i] >> 4];
            hex[2 * i + 1] = H[buf[i] & 15];
        }
        hex[2 * n] = 0;
        cJSON_AddStringToObject(o, "project", hex);
    }
    free(hex);
    free(buf);
    cJSON_AddStringToObject(o, "name", g_txr_proj_cur);
    cJSON_AddNumberToObject(o, "midi_ch", g_txrset.midi_ch);
    return o;
}

static int hexval(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static void patch_load(const cJSON *o) {
    const cJSON *p = cJSON_GetObjectItem(o, "project");
    if (cJSON_IsString(p)) {
        size_t n = strlen(p->valuestring) / 2;
        uint8_t *b = psram(n ? n : 1);
        bool ok = b != NULL;
        for (size_t i = 0; ok && i < n; i++) {
            int hi = hexval(p->valuestring[2 * i]), lo = hexval(p->valuestring[2 * i + 1]);
            if (hi < 0 || lo < 0) ok = false;
            else b[i] = (uint8_t)(hi << 4 | lo);
        }
        if (ok && apply_bytes(b, n, false)) {
            const cJSON *nm = cJSON_GetObjectItem(o, "name");
            snprintf(g_txr_proj_cur, sizeof g_txr_proj_cur, "%s", cJSON_IsString(nm) ? nm->valuestring : "");
        }
        free(b);
    }
    const cJSON *ch = cJSON_GetObjectItem(o, "midi_ch");
    if (cJSON_IsNumber(ch) && ch->valueint >= -1 && ch->valueint <= 16) {
        g_txrset.midi_ch = (int8_t)ch->valueint;
        txr_settings_save();
    }
    txr_changed();
}

// --- module ------------------------------------------------------------------------------

static void *engine_alloc(size_t n) { return heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

// Every 2 s, the engine's cost on the serial log: as % of one core per
// voice, the FX and the rest, and which voices were awake. On core 1, at low
// priority: it still prints when the audio keeps core 0 busy.
static void prof_task(void *arg) {
    static const char *const nm[TXR_PROF_N] = {"d1", "d2", "d3", "sn", "cy", "hh", "fx", "rest"};
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        uint32_t c[TXR_PROF_N];
        const uint32_t blocks = txr_engine_prof(c);
        if (!blocks) continue;
        // a block is 64 frames: 64 / 44100 s of one core's cycles
        const float per = (float)esp_clk_cpu_freq() * 64.f / (float)STUDIO_SR;
        char line[160];
        int n = 0;
        float tot = 0;
        for (int i = 0; i < TXR_PROF_N; i++) {
            const float pc = 100.f * (float)c[i] / (float)blocks / per;
            tot += pc;
            n += snprintf(line + n, sizeof line - n, " %s %.0f", nm[i], pc);
        }
        int awake = 0;
        for (int v = 0; v < 6; v++) awake += txr_engine_voice_awake(v);
        ESP_LOGI(TAG, "engine %.0f%% of a core:%s (%d voices awake)", tot, line, awake);
    }
}

static void init(void) {
    txr_audio_init();
    txr_pat_t *pats = engine_alloc(TXR_PATTERNS * sizeof(txr_pat_t));
    s_spare = engine_alloc(TXR_PATTERNS * sizeof(txr_pat_t));
    g_txrs.ok = pats && s_spare && txr_engine_init(engine_alloc) == 0;
    for (int t = 0; t < TXR_TRACKS; t++) g_txrs.step[t] = -1;
    if (!g_txrs.ok) {
        ESP_LOGE(TAG, "no room for the engine");
        if (!pats) pats = calloc(TXR_PATTERNS, sizeof *pats);   // the UI still has patterns to show
        if (pats) txr_proj_init(&g_txr, pats, txr_init_kit);
        return;
    }
    txr_proj_init(&g_txr, pats, txr_init_kit);
    xTaskCreatePinnedToCore(prof_task, "txr_prof", 3072, NULL, 1, NULL, 1);
    settings_load();
    state_load();
    txr_proj_count();
    txr_ukit_count();
}

static void ui_poll(bool visible) {
    if (s_dirty && studio_now_us() - s_dirty_at > 1500000) state_save();
    txr_ui_poll(visible);
}

static bool busy(void) {
    if (s_dirty) state_save();
    return false;
}

static void enable(bool on, int64_t now) {
    (void)now;
    txr_audio_enable(on);
}

tmod_t mod_txr02 = {
    .name = "txr02",
    .title = "TXR 02",
    .blurb = "6-voice synth drums on the LXR-02's open-source engine: 64 patterns, chains",
    .role = TMOD_DRUMS,
    .flags = TMOD_F_AUDIO | TMOD_F_CLOCKED,
    .init = init,
    .rt_enable = enable,
    .render = txr_audio_render,
    .midi = midi_in,
    .midi_desc = midi_desc,
    .ui_create = txr_ui_create,
    .ui_poll = ui_poll,
    .ui_show = txr_ui_show,
    .busy = busy,
    .patch_save = patch_save,
    .patch_load = patch_load,
};
