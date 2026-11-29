// eu_mod.c - EUCLID as a Studio module: 8 Euclidean tracks on the master
// clock's timeline, each sent to a synth, a drum machine's lane or MIDI OUT;
// the rings, the track editor and the SETTINGS page.
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cJSON.h"
#include "core/eu_model.h"
#include "mod_euclid.h"
#include "studio/widgets.h"

#define ACC  0xffdb00
#define TICK_U (TC_U16 / EU_TICKS)
#define SRC_BASE 0x60   // the src of our notes at a synth: one voice a track

static const uint32_t COL[EU_TRACKS] = {0xff4900, 0xffdb00, 0x6dff00, 0x24b6ff,
                                        0xdb6dff, 0xff49aa, 0x49dbaa, 0xb6b6ff};

static eu_state_t s_st;               // the UI edits it a byte at a time; rt reads it
static eu_seq_t s_q;
static uint32_t s_last_tick, s_epoch;
static bool s_running;
static volatile int8_t s_shown_step[EU_TRACKS];
static bool s_dirty;
static int64_t s_dirty_at;

// --- sending (rt task) -----------------------------------------------------------------------

static int find_app(const char *name) {
    for (int i = 0; i < studio_module_count(); i++) {
        const tmod_t *m = studio_module(i);
        if (m && m != &mod_euclid && !strcmp(m->name, name)) return studio_module_enabled(i) ? i : -1;
    }
    return -1;
}

static void send(const eu_ev_t *e, int64_t t) {
    const eu_track_t *tr = &s_st.t[e->track];
    bool on = e->type == EU_EV_ON;
    uint8_t ch = (uint8_t)((tr->ch - 1) & 15);
    if (!strcmp(tr->dest, "midi")) {
        uint8_t m[3] = {(uint8_t)((on ? 0x90 : 0x80) | ch), e->note, on ? e->vel : 0};
        studio_midi_out_at(t, m, 3);
        return;
    }
    int i = find_app(tr->dest);
    if (i < 0) return;
    const tmod_t *m = studio_module(i);
    if (m->note) {   // a synth: as a routed track
        tnote_t n = {.type = on ? TN_ON : TN_OFF, .src = (uint8_t)(SRC_BASE + e->track), .key = e->track,
                     .vel = e->vel, .cents = e->note * 100, .t = t};
        m->note(&n);
    } else if (m->midi && on) {   // a drum machine: its lane's note, on its channel
        int note = eu_drum_note(tr->dest, tr->lane);
        uint8_t msg[3] = {(uint8_t)(0x90 | ch), (uint8_t)(note < 0 ? e->note : note), e->vel};
        m->midi(msg, 3, t);
    }
}

static void all_off(int64_t t) {
    eu_ev_t ev[EU_TRACKS];
    int n = eu_seq_all_off(&s_q, ev, EU_TRACKS);
    for (int i = 0; i < n; i++) send(&ev[i], t);
}

static int64_t m_next_due(void) {
    tclock_tl_t tl;
    studio_timeline(&tl);
    if (!tl.running) return s_running ? studio_now_us() : INT64_MAX;
    if (!s_running || tl.epoch != s_epoch) return studio_now_us();
    return tclock_tl_time(&tl, (int64_t)(s_last_tick + 1) * TICK_U);
}

static void m_advance(int64_t now) {
    tclock_tl_t tl;
    studio_timeline(&tl);
    if (s_running && (!tl.running || tl.epoch != s_epoch)) {   // stop, locate, continue
        all_off(now);
        s_running = false;
        for (int i = 0; i < EU_TRACKS; i++) s_shown_step[i] = -1;
    }
    s_epoch = tl.epoch;
    if (!tl.running) return;
    int64_t pos = tclock_tl_pos(&tl, now + TC_LOOKAHEAD_US);
    if (pos < 0) return;
    uint32_t cur = (uint32_t)(pos / TICK_U);
    if (!s_running) {
        s_running = true;
        s_last_tick = cur - 1;
    }
    if (cur - s_last_tick > 64) s_last_tick = cur - 1;   // a long stall: don't burst
    eu_ev_t ev[2 * EU_TRACKS];
    for (uint32_t t = s_last_tick + 1; (int32_t)(t - cur) <= 0; t++) {
        int n = eu_seq_tick(&s_q, &s_st, t, ev, 2 * EU_TRACKS);
        int64_t at = tclock_tl_time(&tl, (int64_t)t * TICK_U);
        for (int i = 0; i < n; i++) send(&ev[i], at);
    }
    s_last_tick = cur;
    for (int i = 0; i < EU_TRACKS; i++) s_shown_step[i] = s_q.step[i];
}

static void m_enable(bool on, int64_t now) {
    if (on) return;
    all_off(now);
    s_running = false;
}

// --- the state file ---------------------------------------------------------------------------

static void changed(void) {
    s_dirty = true;
    s_dirty_at = studio_now_us();
}

static void state_path(char *out, int n) {
    const char *root = studio_files_root();
    snprintf(out, n, "%s/euclid/euclid.json", root ? root : "/nonexistent");
}

// the tracks as JSON to p (false if it couldn't be written)
static bool write_state(const char *p) {
    cJSON *o = eu_to_json(&s_st);
    char *txt = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    FILE *f = txt ? fopen(p, "w") : NULL;
    bool ok = f && fputs(txt, f) >= 0;
    if (f) ok = fclose(f) == 0 && ok;
    cJSON_free(txt);
    return ok;
}

// p into the tracks (keys it lacks keep their values); false if unreadable
static bool read_state(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = n > 0 && n < 64 * 1024 ? malloc((size_t)n + 1) : NULL;
    bool ok = false;
    if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) {
        buf[n] = 0;
        cJSON *o = cJSON_Parse(buf);
        if (o) {
            eu_from_json(o, &s_st);
            ok = true;
        }
        cJSON_Delete(o);
    }
    free(buf);
    fclose(f);
    return ok;
}

// the last session, kept as a backup (EUCLID starts from its starter beat)
static void save_now(void) {
    s_dirty = false;
    const char *root = studio_files_root();
    if (!root) return;
    char p[80];
    snprintf(p, sizeof p, "%s/euclid", root);
    mkdir(p, 0775);
    state_path(p, sizeof p);
    write_state(p);
}

// --- projects: /files/euclid/projects/<name>.json, all 8 tracks ---------------------------

#define EU_PROJ_NAME 24
#define EU_MAX_PROJ 16

static void proj_path(char *out, int n, const char *name) {
    const char *root = studio_files_root();
    snprintf(out, n, "%s/euclid/projects/%s%s", root ? root : "/nonexistent", name, name[0] ? ".json" : "");
}

static int cmp_name(const void *a, const void *b) { return strcasecmp((const char *)a, (const char *)b); }

static int proj_list(char (*names)[EU_PROJ_NAME + 1], int max) {
    char p[96];
    proj_path(p, sizeof p, "");
    DIR *d = opendir(p);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        size_t l = strlen(e->d_name);
        if (l < 6 || l - 5 > EU_PROJ_NAME || strcmp(e->d_name + l - 5, ".json")) continue;
        snprintf(names[n], EU_PROJ_NAME + 1, "%.*s", (int)(l - 5), e->d_name);
        n++;
    }
    closedir(d);
    qsort(names, (size_t)n, sizeof names[0], cmp_name);
    return n;
}

static bool proj_save(const char *name) {
    const char *root = studio_files_root();
    if (!root || !name[0]) return false;
    char p[112];
    snprintf(p, sizeof p, "%s/euclid", root);
    mkdir(p, 0775);
    snprintf(p, sizeof p, "%s/euclid/projects", root);
    mkdir(p, 0775);
    proj_path(p, sizeof p, name);
    return write_state(p);
}

static bool proj_load(const char *name) {
    char p[112];
    proj_path(p, sizeof p, name);
    static eu_state_t keep;
    keep = s_st;
    if (!read_state(p)) {
        s_st = keep;
        return false;
    }
    changed();
    return true;
}

static bool proj_delete(const char *name) {
    char p[112];
    proj_path(p, sizeof p, name);
    return unlink(p) == 0;
}

// --- UI ---------------------------------------------------------------------------------------

#define CX 236          // the rings' centre
#define CY 330
#define R0 52           // the inner ring's radius
#define RS 23           // ring to ring

enum { E_STEPS, E_HITS, E_ROT, E_RATE, E_NOTE, E_VEL, E_CHANCE, E_GATE, E_N };
static const char *const E_LABEL[E_N] = {"STEPS", "HITS", "ROTATE", "RATE", "NOTE", "VELOCITY", "CHANCE", "GATE"};

static struct {
    lv_obj_t *page[3], *page_b[3], *play, *bpm;
    lv_obj_t *rings;
    int8_t seen[EU_TRACKS];   // the step each ring was last on (the playhead)
    lv_obj_t *trk_b[EU_TRACKS], *mute_b[EU_TRACKS], *sum[EU_TRACKS];
    lv_obj_t *ev[E_N], *elabel[E_N], *edit_title;
    lv_obj_t *dest_b[EU_TRACKS], *ch_l[EU_TRACKS], *lane_l[EU_TRACKS];
    int sel;
    int8_t lit[EU_TRACKS];
    uint32_t drawn_sig[EU_TRACKS];
    int play_shown, bpm_shown;
    bool built;
} U = {.play_shown = -1, .bpm_shown = -1};

static const char *dest_title(const char *d) {
    if (!d[0]) return "OFF";
    if (!strcmp(d, "midi")) return "MIDI OUT";
    for (int i = 0; i < studio_module_count(); i++)
        if (!strcmp(studio_module(i)->name, d)) return studio_module(i)->title;
    return d;   // an app this image doesn't have
}

static bool is_drum(const eu_track_t *t) { return eu_drum_lanes(t->dest) > 0; }

static void note_name(int n, char *o, int len) {
    static const char *const N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    snprintf(o, len, "%s%d", N[n % 12], n / 12 - 1);
}

// what a track sounds as, for its row
static void track_name(int i, char *o, int n) {
    const eu_track_t *t = &s_st.t[i];
    if (is_drum(t))
        snprintf(o, n, "%d %s", i + 1, eu_drum_lane_name(t->dest, t->lane));
    else
        snprintf(o, n, "%d %s", i + 1, dest_title(t->dest));
}

// --- the rings: one object that draws every step as an arc - hits as dashes
// in the track's colour over a dim ring marking every step -------------------------------
//
// One LVGL object instead of 256 dots: LVGL walks every object on each
// redraw, and a step change now redraws only the two dashes it touches.

#define RING_R (R0 + (EU_TRACKS - 1) * RS + 8)   // the object's radius

// a step's arc, in degrees (0 = 3 o'clock, clockwise; step 0 at 12)
static void step_angles(int n, int k, float *a0, float *a1) {
    float span = 360.0f / (float)n, gap = span * 0.22f;
    if (gap > 5.0f) gap = 5.0f;
    if (n == 1) gap = 2.0f;
    *a0 = -90.0f + span * (float)k + gap * 0.5f;
    *a1 = *a0 + span - gap;
}

static uint32_t hit_colour(int i, const eu_track_t *t) {
    return t->mute ? 0x6d6d6d : COL[i];
}

static void draw_step(lv_layer_t *layer, const lv_area_t *o, int i, int k, bool playing) {
    const eu_track_t *t = &s_st.t[i];
    bool hit = eu_hit(t, k);
    int r = R0 + i * RS;
    float a0, a1;
    step_angles(t->steps, k, &a0, &a1);
    lv_point_t c = {o->x1 + RING_R, o->y1 + RING_R};
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.center = c;
    // LVGL wants 0..360 (an end below the start wraps through 0)
    d.start_angle = a0 < 0 ? a0 + 360.0f : a0;
    d.end_angle = a1 < 0 ? a1 + 360.0f : a1 >= 360.0f ? a1 - 360.0f : a1;
    if (hit) {
        d.width = 8;
        d.radius = (uint16_t)(r + 4);
        d.color = sw_c(playing ? SW_TEXT : hit_colour(i, t));
    } else {   // a rest: the dim step grid (brighter on the picked track)
        d.width = 2;
        d.radius = (uint16_t)(r + 1);
        d.color = sw_c(i == U.sel ? 0x494955 : 0x242424);
    }
    lv_draw_arc(layer, &d);
}

// the screen area a step's dash covers (for redrawing just it)
static void step_area(const lv_area_t *o, int i, int k, lv_area_t *out) {
    const eu_track_t *t = &s_st.t[i];
    float a0, a1;
    step_angles(t->steps, k, &a0, &a1);
    int r = R0 + i * RS, cx = o->x1 + RING_R, cy = o->y1 + RING_R;
    int x1 = 9999, y1 = 9999, x2 = -9999, y2 = -9999;
    for (int s = 0; s <= 4; s++) {
        float a = (a0 + (a1 - a0) * (float)s / 4.0f) * 0.0174533f;
        for (int rr = r - 10; rr <= r + 10; rr += 20) {
            int x = cx + (int)(rr * cosf(a)), y = cy + (int)(rr * sinf(a));
            x1 = x < x1 ? x : x1, y1 = y < y1 ? y : y1, x2 = x > x2 ? x : x2, y2 = y > y2 ? y : y2;
        }
    }
    *out = (lv_area_t){x1 - 3, y1 - 3, x2 + 3, y2 + 3};
}

static void rings_draw(lv_event_t *e) {
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t o;
    lv_obj_get_coords(lv_event_get_target(e), &o);
    for (int i = 0; i < EU_TRACKS; i++) {
        const eu_track_t *t = &s_st.t[i];
        for (int k = 0; k < t->steps; k++) {
            lv_area_t a;
            const lv_area_t *c = &layer->_clip_area;
            step_area(&o, i, k, &a);
            if (a.x2 < c->x1 || a.x1 > c->x2 || a.y2 < c->y1 || a.y1 > c->y2) continue;   // only what's redrawn
            draw_step(layer, &o, i, k, k == U.lit[i]);
        }
    }
}

static void draw_ring(int i) {
    const eu_track_t *t = &s_st.t[i];
    uint32_t sig = (uint32_t)t->steps | (uint32_t)t->hits << 6 | (uint32_t)t->rot << 12 | (uint32_t)t->mute << 18 |
                   (uint32_t)(i == U.sel) << 19;
    if (sig == U.drawn_sig[i]) return;
    U.drawn_sig[i] = sig;
    lv_obj_invalidate(U.rings);   // a new pattern: the lot (only on an edit)
    U.lit[i] = U.seen[i] = -1;
}

// The playhead: only a hit flashes (white until the next step). A rest, a
// muted track or one sent nowhere draws nothing - an empty ring costs nothing.
static void light(int i, int step) {
    if (step == U.seen[i]) return;
    U.seen[i] = (int8_t)step;
    const eu_track_t *t = &s_st.t[i];
    int lit = step >= 0 && step < t->steps && !t->mute && t->dest[0] && eu_hit(t, step) ? step : -1;
    if (lit == U.lit[i]) return;
    lv_area_t o, a;
    lv_obj_get_coords(U.rings, &o);
    int old = U.lit[i];
    U.lit[i] = (int8_t)lit;
    if (old >= 0 && old < t->steps) {
        step_area(&o, i, old, &a);
        lv_obj_invalidate_area(U.rings, &a);
    }
    if (lit >= 0) {
        step_area(&o, i, lit, &a);
        lv_obj_invalidate_area(U.rings, &a);
    }
}

static void refresh_rows(void) {
    char b[40];
    for (int i = 0; i < EU_TRACKS; i++) {
        const eu_track_t *t = &s_st.t[i];
        track_name(i, b, sizeof b);
        sw_btn_text(U.trk_b[i], b);
        sw_btn_set(U.trk_b[i], i == U.sel);
        sw_btn_set(U.mute_b[i], t->mute);
        snprintf(b, sizeof b, "%d / %d  %+d  %s", t->hits, t->steps, t->rot, EU_RATE_NAME[t->rate]);
        lv_label_set_text(U.sum[i], b);
        draw_ring(i);
    }
}

static void refresh_edit(void) {
    const eu_track_t *t = &s_st.t[U.sel];
    char b[24];
    snprintf(b, sizeof b, "TRACK %d", U.sel + 1);
    lv_label_set_text(U.edit_title, b);
    lv_obj_set_style_text_color(U.edit_title, sw_c(COL[U.sel]), 0);
    for (int e = 0; e < E_N; e++) {
        switch (e) {
        case E_STEPS: snprintf(b, sizeof b, "%d", t->steps); break;
        case E_HITS: snprintf(b, sizeof b, "%d", t->hits); break;
        case E_ROT: snprintf(b, sizeof b, "%d", t->rot); break;
        case E_RATE: snprintf(b, sizeof b, "%s", EU_RATE_NAME[t->rate]); break;
        case E_NOTE:
            if (is_drum(t))
                snprintf(b, sizeof b, "%s", eu_drum_lane_name(t->dest, t->lane));
            else
                note_name(t->note, b, sizeof b);
            break;
        case E_VEL: snprintf(b, sizeof b, "%d", t->vel); break;
        case E_CHANCE: snprintf(b, sizeof b, "%d%%", t->chance); break;
        default: snprintf(b, sizeof b, "%d%%", t->gate); break;
        }
        lv_label_set_text(U.ev[e], b);
    }
    lv_label_set_text(U.elabel[E_NOTE], is_drum(t) ? "LANE" : "NOTE");
}

static void refresh_settings(void) {
    char b[24];
    for (int i = 0; i < EU_TRACKS; i++) {
        const eu_track_t *t = &s_st.t[i];
        sw_btn_text(U.dest_b[i], dest_title(t->dest));
        sw_btn_set(U.dest_b[i], t->dest[0] != 0);
        bool usech = is_drum(t) || !strcmp(t->dest, "midi");
        if (usech)
            snprintf(b, sizeof b, "CH %d", t->ch);
        else
            snprintf(b, sizeof b, "-");
        lv_label_set_text(U.ch_l[i], b);
        if (is_drum(t))
            snprintf(b, sizeof b, "%s", eu_drum_lane_name(t->dest, t->lane));
        else if (t->dest[0])
            note_name(t->note, b, sizeof b);
        else
            b[0] = 0;
        lv_label_set_text(U.lane_l[i], b);
    }
}

static void refresh_all(void) {
    refresh_rows();
    refresh_edit();
    refresh_settings();
}

static void sel_cb(void *ud) {
    int old = U.sel;
    U.sel = (int)(intptr_t)ud;
    U.drawn_sig[old] = 0;   // its unlit steps are dimmer now
    U.drawn_sig[U.sel] = 0;
    refresh_all();
}

static void mute_cb(void *ud) {
    eu_track_t *t = &s_st.t[(intptr_t)ud];
    t->mute = !t->mute;
    changed();
    refresh_rows();
}

static int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

// ud: field << 1 | (1: +)
static void edit_cb(void *ud) {
    int e = (int)(intptr_t)ud >> 1, d = ((intptr_t)ud & 1) ? 1 : -1;
    eu_track_t *t = &s_st.t[U.sel];
    switch (e) {
    case E_STEPS:
        t->steps = (uint8_t)clampi(t->steps + d, 1, EU_MAX_STEPS);
        if (t->hits > t->steps) t->hits = t->steps;
        if (t->rot >= t->steps) t->rot = 0;
        break;
    case E_HITS: t->hits = (uint8_t)clampi(t->hits + d, 0, t->steps); break;
    case E_ROT: t->rot = (uint8_t)((t->rot + d + t->steps) % t->steps); break;
    case E_RATE: t->rate = (uint8_t)clampi(t->rate + d, 0, EU_NRATES - 1); break;
    case E_NOTE:
        if (is_drum(t))
            t->lane = (uint8_t)clampi(t->lane + d, 0, eu_drum_lanes(t->dest) - 1);
        else
            t->note = (uint8_t)clampi(t->note + d, 0, 127);
        break;
    case E_VEL: t->vel = (uint8_t)clampi(t->vel + d * 4, 1, 127); break;
    case E_CHANCE: t->chance = (uint8_t)clampi(t->chance + d * 5, 0, 100); break;
    default: t->gate = (uint8_t)clampi(t->gate + d * 10, 10, 100); break;
    }
    changed();
    refresh_all();
}

// SETTINGS: where a track goes - OFF, MIDI OUT, then every app on the Tulip
// that makes sound
static void dest_cb(void *ud) {
    eu_track_t *t = &s_st.t[(intptr_t)ud];
    // the list: "", "midi", then the audio apps
    const char *opts[STUDIO_MAX_MODULES + 2];
    int n = 0, cur = 0;
    opts[n++] = "";
    opts[n++] = "midi";
    for (int i = 0; i < studio_module_count(); i++) {
        const tmod_t *m = studio_module(i);
        if (m != &mod_euclid && (m->flags & TMOD_F_AUDIO)) opts[n++] = m->name;
    }
    for (int i = 0; i < n; i++)
        if (!strcmp(opts[i], t->dest)) cur = i;
    const char *next = opts[(cur + 1) % n];
    snprintf(t->dest, sizeof t->dest, "%s", next);
    if (is_drum(t)) {
        t->ch = (uint8_t)eu_drum_default_ch(t->dest);
        t->lane = (uint8_t)clampi(t->lane, 0, eu_drum_lanes(t->dest) - 1);
    }
    changed();
    refresh_all();
}

// ud: track << 1 | (1: +)
static void ch_cb(void *ud) {
    eu_track_t *t = &s_st.t[(intptr_t)ud >> 1];
    t->ch = (uint8_t)(((t->ch - 1 + (((intptr_t)ud & 1) ? 1 : 15)) % 16) + 1);
    changed();
    refresh_settings();
}

static void lane_cb(void *ud) {
    int i = (int)(intptr_t)ud >> 1, d = ((intptr_t)ud & 1) ? 1 : -1;
    eu_track_t *t = &s_st.t[i];
    if (is_drum(t))
        t->lane = (uint8_t)clampi(t->lane + d, 0, eu_drum_lanes(t->dest) - 1);
    else
        t->note = (uint8_t)clampi(t->note + d, 0, 127);
    changed();
    refresh_all();
}

// --- PROJECTS: all 8 tracks under a name (as SEQ101's) ---------------------------------------

#define PJ_N 16
#define PJ_Y 100
#define PJ_DY 50

static struct {
    lv_obj_t *item[PJ_N], *del, *msg, *empty;
    char names[EU_MAX_PROJ][EU_PROJ_NAME + 1];
    int n, sel;
    bool armed;
    char cur[EU_PROJ_NAME + 1];   // the one loaded / saved last
} PJ = {.sel = -1};

static void pj_say(const char *t) { lv_label_set_text(PJ.msg, t); }

static void pj_disarm(void) {
    PJ.armed = false;
    sw_btn_text(PJ.del, "DELETE");
    sw_btn_set(PJ.del, false);
}

static void pj_refresh(void) {
    PJ.n = proj_list(PJ.names, EU_MAX_PROJ);
    if (PJ.sel >= PJ.n) PJ.sel = -1;
    if (PJ.sel < 0 && PJ.cur[0])
        for (int i = 0; i < PJ.n; i++)
            if (!strcmp(PJ.names[i], PJ.cur)) PJ.sel = i;
    for (int i = 0; i < PJ_N; i++) {
        if (i >= PJ.n) {
            lv_obj_add_flag(PJ.item[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(PJ.item[i], LV_OBJ_FLAG_HIDDEN);
        sw_btn_text(PJ.item[i], PJ.names[i]);
        sw_btn_set(PJ.item[i], i == PJ.sel);
    }
    if (PJ.n)
        lv_obj_add_flag(PJ.empty, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(PJ.empty, LV_OBJ_FLAG_HIDDEN);
}

static void pj_item_cb(void *ud) {
    pj_disarm();
    PJ.sel = (int)(intptr_t)ud;
    pj_refresh();
}

static void pj_saved(const char *name, void *ud) {
    char nm[EU_PROJ_NAME + 1];
    snprintf(nm, sizeof nm, "%s", name);
    for (char *c = nm; *c; c++)   // a file name: no folders
        if (*c == '/' || *c == '\\' || *c == ':') *c = '-';
    char t[64];
    if (proj_save(nm)) {
        snprintf(PJ.cur, sizeof PJ.cur, "%s", nm);
        PJ.sel = -1;
        snprintf(t, sizeof t, "saved %s", nm);
    } else {
        snprintf(t, sizeof t, "couldn't write the file");
    }
    pj_refresh();
    pj_say(t);
}

static void pj_save_as_cb(void *ud) {
    pj_disarm();
    char def[EU_PROJ_NAME + 1];
    if (PJ.cur[0])
        snprintf(def, sizeof def, "%s", PJ.cur);
    else
        snprintf(def, sizeof def, "Rhythm %d", PJ.n + 1);
    sw_text_entry("SAVE EUCLID PROJECT", def, EU_PROJ_NAME, ACC, pj_saved, NULL);
}

static void pj_save_cb(void *ud) {
    pj_disarm();
    if (PJ.sel < 0) return pj_save_as_cb(NULL);
    char nm[EU_PROJ_NAME + 1];
    snprintf(nm, sizeof nm, "%s", PJ.names[PJ.sel]);
    pj_saved(nm, NULL);
}

static void pj_load_cb(void *ud) {
    pj_disarm();
    if (PJ.sel < 0) return pj_say("pick a project first");
    char t[64];
    if (proj_load(PJ.names[PJ.sel])) {
        snprintf(PJ.cur, sizeof PJ.cur, "%s", PJ.names[PJ.sel]);
        memset(U.drawn_sig, 0, sizeof U.drawn_sig);
        refresh_all();
        snprintf(t, sizeof t, "loaded %s", PJ.cur);
    } else {
        snprintf(t, sizeof t, "couldn't read %s", PJ.names[PJ.sel]);
    }
    pj_say(t);
}

static void pj_del_cb(void *ud) {
    if (PJ.sel < 0) return pj_say("pick a project first");
    if (!PJ.armed) {   // tap twice
        PJ.armed = true;
        sw_btn_text(PJ.del, "SURE?");
        sw_btn_set(PJ.del, true);
        return;
    }
    pj_disarm();
    char t[64];
    snprintf(t, sizeof t, proj_delete(PJ.names[PJ.sel]) ? "deleted %s" : "couldn't delete %s", PJ.names[PJ.sel]);
    if (!strcmp(PJ.cur, PJ.names[PJ.sel])) PJ.cur[0] = 0;
    PJ.sel = -1;
    pj_refresh();
    pj_say(t);
}

static void pj_create(lv_obj_t *p) {
    sw_label(p, "PROJECTS", SW_F_LABEL, SW_ORANGE, 12, 66, 0, false);
    sw_label(p, "all 8 tracks - their rhythms, rates, notes and where they go - under a name, in "
                "/files/euclid/projects",
             SW_F_SMALL, SW_DIM, 110, 68, 0, false);
    for (int i = 0; i < PJ_N; i++)
        PJ.item[i] = sw_btn(p, "", 12 + (i / 8) * 336, PJ_Y + (i % 8) * PJ_DY, 330, 44, ACC, pj_item_cb,
                            (void *)(intptr_t)i, NULL);
    PJ.empty = sw_label(p, "No projects yet. SAVE AS... keeps what you have under a name.", SW_F_LABEL, SW_DIM,
                        12, PJ_Y + 10, 640, false);
    const int x = 700;
    sw_btn(p, "LOAD", x, PJ_Y, 150, 48, ACC, pj_load_cb, NULL, NULL);
    sw_btn(p, "SAVE", x + 158, PJ_Y, 150, 48, ACC, pj_save_cb, NULL, NULL);
    sw_btn(p, "SAVE AS...", x, PJ_Y + 56, 308, 48, ACC, pj_save_as_cb, NULL, NULL);
    PJ.del = sw_btn(p, "DELETE", x, PJ_Y + 112, 308, 48, SW_RED, pj_del_cb, NULL, NULL);
    PJ.msg = sw_label(p, "", SW_F_LABEL, SW_TEXT, x, PJ_Y + 176, 308, false);
    sw_label(p, "LOAD replaces all 8 tracks (it plays on, in time).\nSAVE writes over the picked one;\n"
                "SAVE AS... asks for a name.\nDELETE: tap twice.\n\nEUCLID starts from its starter beat.",
             SW_F_SMALL, SW_DIM, x, PJ_Y + 210, 308, false);
}

static void page_cb(void *ud) {
    int pg = (int)(intptr_t)ud;
    for (int i = 0; i < 3; i++) {
        sw_btn_set(U.page_b[i], i == pg);
        if (i == pg)
            lv_obj_remove_flag(U.page[i], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(U.page[i], LV_OBJ_FLAG_HIDDEN);
    }
    refresh_all();
    if (pg == 2) pj_refresh();
}

static void play_cb(void *ud) { studio_toggle_play(); }

static void bpm_cb(void *ud) {
    int d = ud ? 1 : -1;
    studio_set_bpm_x100((studio_bpm_x100() + 50) / 100 * 100 + d * 100);
}

static void stepper(lv_obj_t *p, int e, int x, int y) {
    U.elabel[e] = sw_label(p, E_LABEL[e], SW_F_SMALL, SW_DIM, x, y, 128, true);
    lv_obj_t *b = sw_btn(p, "-", x, y + 18, 38, 40, ACC, edit_cb, (void *)(intptr_t)(e << 1), SW_F_MID);
    sw_btn_repeat(b);
    U.ev[e] = sw_label(p, "", SW_F_LABEL, SW_TEXT, x + 38, y + 30, 52, true);
    lv_label_set_long_mode(U.ev[e], LV_LABEL_LONG_CLIP);
    b = sw_btn(p, "+", x + 90, y + 18, 38, 40, ACC, edit_cb, (void *)(intptr_t)(e << 1 | 1), SW_F_MID);
    sw_btn_repeat(b);
}

static void ui_create(lv_obj_t *s) {
    sw_label(s, "EUCLID", SW_F_BIG, SW_TEXT, 12, 8, 0, false);
    U.play = sw_btn(s, "PLAY", 150, 8, 80, 40, SW_GREEN, play_cb, NULL, NULL);
    sw_btn_repeat(sw_btn(s, "-", 238, 8, 40, 40, ACC, bpm_cb, NULL, SW_F_MID));
    U.bpm = sw_label(s, "", SW_F_LABEL, SW_TEXT, 280, 20, 76, true);
    sw_btn_repeat(sw_btn(s, "+", 358, 8, 40, 40, ACC, bpm_cb, (void *)1, SW_F_MID));
    U.page_b[0] = sw_btn(s, "RINGS", 520, 8, 100, 40, ACC, page_cb, (void *)0, NULL);
    U.page_b[1] = sw_btn(s, "SETTINGS", 626, 8, 110, 40, ACC, page_cb, (void *)1, NULL);
    U.page_b[2] = sw_btn(s, "PROJECTS", 742, 8, 110, 40, ACC, page_cb, (void *)2, NULL);
    studio_chrome(s);
    sw_line(s, 0, STUDIO_HDR_LINE_Y, 1024, 1);
    lv_obj_t *p0 = U.page[0] = sw_box(s, 0, 0, 1024, 600, -1, 0);
    lv_obj_t *p1 = U.page[1] = sw_box(s, 0, 0, 1024, 600, -1, 0);
    U.page[2] = sw_box(s, 0, 0, 1024, 600, -1, 0);
    pj_create(U.page[2]);

    // the rings: track 1 inside, 8 outside
    U.rings = sw_box(p0, CX - RING_R, CY - RING_R, 2 * RING_R, 2 * RING_R, -1, 0);
    lv_obj_add_event_cb(U.rings, rings_draw, LV_EVENT_DRAW_MAIN, NULL);
    for (int i = 0; i < EU_TRACKS; i++) U.lit[i] = U.seen[i] = -1;

    // the tracks
    int x = 486;
    sw_label(p0, "TRACKS", SW_F_LABEL, SW_ORANGE, x, 66, 0, false);
    for (int i = 0; i < EU_TRACKS; i++) {
        int y = 90 + i * 37;
        U.trk_b[i] = sw_btn(p0, "", x, y, 170, 32, COL[i], sel_cb, (void *)(intptr_t)i, SW_F_SMALL);
        U.mute_b[i] = sw_btn(p0, "M", x + 176, y, 40, 32, SW_RED, mute_cb, (void *)(intptr_t)i, NULL);
        U.sum[i] = sw_label(p0, "", SW_F_SMALL, SW_DIM, x + 224, y + 9, 300, false);
    }
    // the picked track
    sw_line(p0, x, 392, 1012 - x, 1);
    U.edit_title = sw_label(p0, "", SW_F_LABEL, ACC, x, 400, 0, false);
    for (int e = 0; e < E_N; e++) stepper(p0, e, x + (e % 4) * 134, 422 + (e / 4) * 84);

    // SETTINGS: where each track goes
    sw_label(p1, "WHERE EACH TRACK GOES", SW_F_LABEL, SW_ORANGE, 12, 66, 0, false);
    sw_label(p1,
             "Tap SEND TO for: OFF, MIDI OUT, or an app on the Tulip. A drum machine plays the lane you pick, on the "
             "channel it listens to (GinTonix: 10, Drumster9: 11 unless you changed it). A synth plays the note.",
             SW_F_SMALL, SW_DIM, 12, 88, 1000, false);
    sw_label(p1, "SEND TO", SW_F_SMALL, SW_DIM, 90, 132, 0, false);
    sw_label(p1, "MIDI CHANNEL", SW_F_SMALL, SW_DIM, 352, 132, 0, false);
    sw_label(p1, "LANE / NOTE", SW_F_SMALL, SW_DIM, 580, 132, 0, false);
    for (int i = 0; i < EU_TRACKS; i++) {
        int y = 152 + i * 52;
        char t[4];
        snprintf(t, sizeof t, "%d", i + 1);
        lv_obj_t *n = sw_box(p1, 12, y, 60, 44, (int32_t)COL[i], 4);
        sw_label(n, t, SW_F_MID, SW_BG, 0, 10, 60, true);
        U.dest_b[i] = sw_btn(p1, "", 90, y, 240, 44, ACC, dest_cb, (void *)(intptr_t)i, NULL);
        sw_btn(p1, "-", 352, y, 44, 44, ACC, ch_cb, (void *)(intptr_t)(i << 1), SW_F_MID);
        U.ch_l[i] = sw_label(p1, "", SW_F_LABEL, SW_TEXT, 398, y + 13, 76, true);
        sw_btn(p1, "+", 476, y, 44, 44, ACC, ch_cb, (void *)(intptr_t)(i << 1 | 1), SW_F_MID);
        sw_btn_repeat(sw_btn(p1, "-", 580, y, 44, 44, ACC, lane_cb, (void *)(intptr_t)(i << 1), SW_F_MID));
        U.lane_l[i] = sw_label(p1, "", SW_F_LABEL, SW_TEXT, 626, y + 13, 100, true);
        sw_btn_repeat(sw_btn(p1, "+", 728, y, 44, 44, ACC, lane_cb, (void *)(intptr_t)(i << 1 | 1), SW_F_MID));
    }
    sw_label(p1, "On its own (not in the Studio), only MIDI OUT has anything to play.", SW_F_SMALL, SW_DIM, 12, 572,
             0, false);
    U.built = true;
    page_cb((void *)0);
}

static void ui_poll(bool visible) {
    if (s_dirty && studio_now_us() - s_dirty_at > 1500000) save_now();
    if (!visible || !U.built) return;
    studio_clock_status_t st;
    studio_clock_status(&st);
    if (st.playing != U.play_shown) {
        U.play_shown = st.playing;
        sw_btn_text(U.play, st.playing ? "STOP" : "PLAY");
        sw_btn_set(U.play, st.playing);
    }
    int bpm = (int)((studio_bpm_x100() + 50) / 100);
    if (bpm != U.bpm_shown) {
        U.bpm_shown = bpm;
        char b[16];
        snprintf(b, sizeof b, "%d BPM", bpm);
        lv_label_set_text(U.bpm, b);
    }
    if (lv_obj_has_flag(U.page[0], LV_OBJ_FLAG_HIDDEN)) return;
    for (int i = 0; i < EU_TRACKS; i++) light(i, s_running ? s_shown_step[i] : -1);
}

static void init(void) {
    eu_defaults(&s_st);   // the starter beat: projects are on the PROJECTS page
    eu_seq_init(&s_q);
    for (int i = 0; i < EU_TRACKS; i++) s_shown_step[i] = -1;
}

static bool busy(void) {
    if (s_dirty) save_now();
    return false;
}

static cJSON *patch_save(void) { return eu_to_json(&s_st); }

static void patch_load(const cJSON *o) {
    eu_from_json(o, &s_st);
    changed();
    if (U.built) {
        memset(U.drawn_sig, 0, sizeof U.drawn_sig);
        refresh_all();
    }
}

tmod_t mod_euclid = {
    .name = "euclid",
    .title = "EUCLID",
    .blurb = "8-track Euclidean rhythms for the drum machines, synths and MIDI OUT",
    .role = TMOD_SEQUENCER,
    .flags = TMOD_F_CLOCKED,
    .init = init,
    .rt_next_due = m_next_due,
    .rt_advance = m_advance,
    .rt_enable = m_enable,
    .ui_create = ui_create,
    .ui_poll = ui_poll,
    .busy = busy,
    .patch_save = patch_save,
    .patch_load = patch_load,
};

TULIP_APP(mod_euclid)
