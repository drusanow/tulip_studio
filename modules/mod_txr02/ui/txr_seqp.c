// txr_seqp.c - the SEQ page: the 7 tracks of the pattern shown, a bar of 16
// steps at a time.
//
//   A1  BAR 1 2 3 4   LEN - 16 +   SHUFFLE - 0 +   EUCLID - 4 +   CLEAR
//                 ==                                    where the pattern plays
//   [DRUM 1] M S  [][][][] [][][][] [][][][] [][][][]
//   ... 7 tracks
//   DRUM 1 STEP 5   VELOCITY  CHANCE  NOTE  FLAM  SHIFT
//                   LOCK 1  VALUE   LOCK 2  VALUE
//   A B C D   1 2 3 ... 16                                  the patterns
//   CHAIN  A1 A2 B1 ...            ADD  UNDO  CLR  COPY  PASTE
//
// Tap an empty step to set it (and pick it); tap a step that's set to pick
// it, and tap it again to clear it. The picked step's settings are the
// sliders: its velocity, the chance it plays, its note, a flam (x2 to x8),
// a shift off the grid, and two parameter locks - any of the track's sound
// settings, set for that step alone.
//
// A pattern tapped while playing comes in when the one playing ends (it
// blinks till then), as on the LXR-02. With CHAIN on the chain plays in turn.
//
// SPDX-License-Identifier: GPL-3.0-only
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/txr_params.h"
#include "esp_heap_caps.h"
#include "txr_ui_int.h"

#define LANE_Y0  58
#define LANE_DY  40
#define CELL_H   34
#define CELL_X0  172
#define CELL_DX  52
#define CELL_W   48
#define ED_Y     344
#define BANK_Y   454
#define CHAIN_Y  496

static int cell_x(int k) { return CELL_X0 + k * CELL_DX + (k / 4) * 2; }

enum { F_VEL, F_PROB, F_NOTE, F_FLAM, F_SHIFT, F_L1, F_V1, F_L2, F_V2, F_COUNT };

static struct {
    lv_obj_t *cell[TXR_TRACKS][16], *mark, *pad[TXR_TRACKS], *mute[TXR_TRACKS], *solo[TXR_TRACKS];
    lv_obj_t *name, *bar[4], *len, *shuf, *euc, *clear, *steplbl;
    lv_obj_t *bank[TXR_BANKS], *pat[TXR_BANK_PATS], *chain_b, *chain_l, *paste;
    txr_slot_t ed[F_COUNT];
    int bar_shown, bank_shown, sel_t, sel_s;
    int mark_at;
    uint32_t swaps_seen;
    int blink, pend_shown, chain_shown;
    bool clear_armed, have_clip;
    txr_pat_t *clip;    // PSRAM, from the first COPY
} S = {.sel_s = 0, .pend_shown = -2, .chain_shown = -2};

static txr_pat_t *cur(void) { return &g_txr.song.pats[g_txr.pat]; }

static void pat_name(int i, char *t, int n) { snprintf(t, n, "%c%d", 'A' + i / TXR_BANK_PATS, i % TXR_BANK_PATS + 1); }

// --- drawing ------------------------------------------------------------------------------

static void paint_cell(int t, int k) {
    const txr_pat_t *p = cur();
    const int s = S.bar_shown * 16 + k;
    const txr_step_t *st = &p->st[t][s];
    const bool on = st->vol & TXR_ON, in = s < p->len[t], sel = t == S.sel_t && s == S.sel_s;
    const bool locks = st->p1 != TXR_NO_PARAM || st->p2 != TXR_NO_PARAM;
    uint32_t bg = on ? (TXR_VEL(st->vol) >= 64 ? ACC : 0x8a3010) : SW_BG;
    if (!in) bg = on ? 0x3a2018 : 0x0c0c0c;
    lv_obj_t *c = S.cell[t][k];
    lv_obj_set_style_bg_color(c, sw_c(bg), 0);
    lv_obj_set_style_border_width(c, sel ? 3 : 1, 0);
    lv_obj_set_style_border_color(c, sw_c(sel ? SW_TEXT : locks ? SW_YELLOW : (k % 4 == 0 ? SW_EDGE : SW_LINE)), 0);
}

static void paint_lane(int t) {
    for (int k = 0; k < 16; k++) paint_cell(t, k);
    sw_btn_set(S.mute[t], (g_txr.song.mute >> t) & 1);
    sw_btn_set(S.solo[t], (g_txr.song.solo >> t) & 1);
    sw_btn_set(S.pad[t], t == S.sel_t);
}

static void paint_top(void) {
    char t[24];
    const txr_pat_t *p = cur();
    pat_name(g_txr.pat, t, sizeof t);
    lv_label_set_text(S.name, t);
    for (int b = 0; b < 4; b++) sw_btn_set(S.bar[b], b == S.bar_shown);
    snprintf(t, sizeof t, "%d", p->len[S.sel_t]);
    lv_label_set_text(S.len, t);
    snprintf(t, sizeof t, "%d", p->shuffle);
    lv_label_set_text(S.shuf, t);
    int n = 0;
    for (int s = 0; s < p->len[S.sel_t]; s++) n += (p->st[S.sel_t][s].vol & TXR_ON) != 0;
    snprintf(t, sizeof t, "%d", n);
    lv_label_set_text(S.euc, t);
}

static void paint_editor(void) {
    char t[40];
    snprintf(t, sizeof t, "%s\nSTEP %d", txr_track_names[S.sel_t], S.sel_s + 1);
    lv_label_set_text(S.steplbl, t);
    static const char *const names[F_COUNT] = {"VELOCITY", "CHANCE", "NOTE", "FLAM", "SHIFT",
                                               "LOCK 1", "VALUE", "LOCK 2", "VALUE"};
    const txr_step_t *st = &cur()->st[S.sel_t][S.sel_s];
    for (int f = 0; f < F_COUNT; f++) {
        bool vis = !(f == F_V1 && st->p1 == TXR_NO_PARAM) && !(f == F_V2 && st->p2 == TXR_NO_PARAM);
        txr_slot_show(&S.ed[f], vis ? names[f] : NULL);
    }
}

static void paint_pats(void) {
    const int pend = g_txr_next;
    for (int b = 0; b < TXR_BANKS; b++) sw_btn_set(S.bank[b], b == S.bank_shown);
    for (int i = 0; i < TXR_BANK_PATS; i++) {
        const int idx = S.bank_shown * TXR_BANK_PATS + i;
        lv_obj_t *b = S.pat[i];
        const bool is_pend = idx == pend && pend != g_txr.pat;
        sw_btn_accent(b, is_pend ? SW_YELLOW : ACC);
        const bool on = idx == g_txr.pat || (is_pend && S.blink);
        sw_btn_set(b, on);
        if (!on)
            lv_obj_set_style_text_color(sw_btn_label(b),
                                        sw_c(txr_pat_empty(&g_txr.song.pats[idx]) ? SW_LINE : SW_TEXT), 0);
    }
    sw_btn_set(S.paste, S.have_clip);
}

static void paint_chain(void) {
    char t[200];
    int n = 0;
    const int at = g_txrs.playing && g_txr.song.chain_on ? g_txrs.chain_pos : -1;
    t[0] = 0;
    for (int i = 0; i < g_txr.song.chain_len && n < (int)sizeof t - 12; i++) {
        char nm[8];
        pat_name(g_txr.song.chain[i], nm, sizeof nm);
        n += snprintf(t + n, sizeof t - n, i == at ? "[%s] " : "%s ", nm);
    }
    if (!g_txr.song.chain_len) snprintf(t, sizeof t, "empty: ADD puts the pattern shown at its end");
    lv_label_set_text(S.chain_l, t);
    sw_btn_set(S.chain_b, g_txr.song.chain_on);
    S.chain_shown = at;
}

void txr_seq_page_refresh(void) {
    if (S.sel_t >= TXR_TRACKS) S.sel_t = 0;
    S.bank_shown = g_txr.pat / TXR_BANK_PATS;
    S.clear_armed = false;
    sw_btn_text(S.clear, "CLEAR");
    sw_btn_set(S.clear, false);
    for (int t = 0; t < TXR_TRACKS; t++) paint_lane(t);
    paint_top();
    paint_editor();
    paint_pats();
    paint_chain();
    S.swaps_seen = g_txrs.swaps;
}

// --- the step editor -----------------------------------------------------------------------

static uint8_t s_locks[64];
static int s_nlocks;

static void locks_for(int t) { s_nlocks = txr_lock_params(t, s_locks, 64); }

static int steps_of(int f, const txr_step_t *st) {
    txr_pdef_t d;
    switch (f) {
    case F_VEL: return 127;
    case F_PROB: case F_NOTE: return 128;
    case F_FLAM: return 6;
    case F_SHIFT: return 15;
    case F_L1: case F_L2: return s_nlocks + 1;
    case F_V1: case F_V2: {
        const uint8_t p = f == F_V1 ? st->p1 : st->p2;
        if (p == TXR_NO_PARAM) return 0;
        txr_param_def(p, &d);
        const int n = txr_param_steps(&d, g_txr.kit);
        return n > 128 ? 128 : n;
    }
    }
    return 0;
}

static int pos_of(int f, const txr_step_t *st) {
    switch (f) {
    case F_VEL: return TXR_VEL(st->vol) - 1;
    case F_PROB: return st->prob;
    case F_NOTE: return st->note;
    case F_FLAM: return TXR_FLAM(st->timing);
    case F_SHIFT: return TXR_SHIFT(st->timing) + 7;
    case F_L1: case F_L2: {
        const uint8_t p = f == F_L1 ? st->p1 : st->p2;
        for (int i = 0; i < s_nlocks; i++)
            if (s_locks[i] == p) return i + 1;
        return 0;
    }
    case F_V1: return st->v1;
    case F_V2: return st->v2;
    }
    return 0;
}

static float ed_get(void *ud) {
    const int f = (int)(intptr_t)ud;
    const txr_step_t *st = &cur()->st[S.sel_t][S.sel_s];
    locks_for(S.sel_t);
    const int n = steps_of(f, st), p = pos_of(f, st);
    return n > 1 ? (float)(p >= n ? n - 1 : p) / (float)(n - 1) : 0.f;
}

static void ed_set(void *ud, float v) {
    const int f = (int)(intptr_t)ud;
    txr_step_t *st = &cur()->st[S.sel_t][S.sel_s];
    locks_for(S.sel_t);
    const int n = steps_of(f, st);
    if (n < 2) return;
    const int p = (int)lroundf(v * (float)(n - 1));
    if (p == pos_of(f, st)) return;
    switch (f) {
    case F_VEL: st->vol = (uint8_t)((st->vol & TXR_ON) | (p + 1)); break;
    case F_PROB: st->prob = (uint8_t)p; break;
    case F_NOTE: st->note = (uint8_t)p; break;
    case F_FLAM: st->timing = TXR_TIMING(p, TXR_SHIFT(st->timing)); break;
    case F_SHIFT: st->timing = TXR_TIMING(TXR_FLAM(st->timing), p - 7); break;
    case F_L1:
    case F_L2: {
        const uint8_t par = p ? s_locks[p - 1] : TXR_NO_PARAM;
        // a new lock starts at the kit's value
        if (f == F_L1) {
            st->v1 = par != TXR_NO_PARAM ? g_txr.kit[par] : 64;
            st->p1 = par;
        } else {
            st->v2 = par != TXR_NO_PARAM ? g_txr.kit[par] : 64;
            st->p2 = par;
        }
        paint_editor();
        sw_slider_refresh(S.ed[f + 1].s);
        paint_cell(S.sel_t, S.sel_s - S.bar_shown * 16);
        break;
    }
    case F_V1:
    case F_V2: {
        txr_pdef_t d;
        txr_param_def(f == F_V1 ? st->p1 : st->p2, &d);
        const uint8_t raw = txr_param_value_at(&d, g_txr.kit, p);
        if (f == F_V1) st->v1 = raw; else st->v2 = raw;
        break;
    }
    }
    if (f == F_VEL) paint_cell(S.sel_t, S.sel_s - S.bar_shown * 16);
    txr_changed();
}

static void ed_text(void *ud, char *buf, int len) {
    static const char *const flam[6] = {"Off", "x2", "x3", "x4", "x6", "x8"};
    const int f = (int)(intptr_t)ud;
    const txr_step_t *st = &cur()->st[S.sel_t][S.sel_s];
    switch (f) {
    case F_VEL: snprintf(buf, len, "%d", TXR_VEL(st->vol)); break;
    case F_PROB: snprintf(buf, len, "%d%%", (st->prob * 100 + 63) / 127); break;
    case F_NOTE: snprintf(buf, len, st->note == 60 ? "kit" : "%+d", st->note - 60); break;
    case F_FLAM: snprintf(buf, len, "%s", flam[TXR_FLAM(st->timing) % 6]); break;
    case F_SHIFT: snprintf(buf, len, "%+d", TXR_SHIFT(st->timing)); break;
    case F_L1:
    case F_L2: {
        const uint8_t p = f == F_L1 ? st->p1 : st->p2;
        snprintf(buf, len, "%s", p == TXR_NO_PARAM ? "none" : txr_param_name(p));
        break;
    }
    case F_V1:
    case F_V2: {
        const uint8_t p = f == F_V1 ? st->p1 : st->p2;
        if (p == TXR_NO_PARAM) {
            buf[0] = 0;
            break;
        }
        static uint8_t kit[TXR_KIT_PARAMS];   // the kit with the lock's value in it
        memcpy(kit, g_txr.kit, sizeof kit);
        kit[p] = f == F_V1 ? st->v1 : st->v2;
        txr_pdef_t d;
        txr_param_def(p, &d);
        txr_param_text(&d, kit, buf, len);
        break;
    }
    }
}

static const sw_slider_ops_t ED_OPS = {ed_get, ed_set, ed_text};

static void refresh_editor(void) {
    paint_editor();
    for (int f = 0; f < F_COUNT; f++) sw_slider_refresh(S.ed[f].s);
}

// --- editing ---------------------------------------------------------------------------------

static void pick(int t, int s) {
    const int ot = S.sel_t, os = S.sel_s;
    S.sel_t = t;
    S.sel_s = s;
    if (os / 16 == S.bar_shown) paint_cell(ot, os % 16);
    paint_cell(t, s % 16);
    if (ot != t) {
        sw_btn_set(S.pad[ot], false);
        sw_btn_set(S.pad[t], true);
        g_txr_track = t;
        paint_top();
    }
    refresh_editor();
}

static void cell_event(lv_event_t *e) {
    const int i = (int)(intptr_t)lv_event_get_user_data(e);
    const int t = i >> 4, s = S.bar_shown * 16 + (i & 15);
    txr_step_t *st = &cur()->st[t][s];
    const bool picked = t == S.sel_t && s == S.sel_s;
    if (!(st->vol & TXR_ON))
        st->vol |= TXR_ON;
    else if (picked)
        st->vol &= (uint8_t)~TXR_ON;
    pick(t, s);
    paint_top();
    txr_changed();
}

static void pad_cb(void *ud) {
    const int t = (int)(intptr_t)ud;
    txr_trigger(t, 100);
    pick(t, S.sel_s);
}

static void mute_cb(void *ud) {
    const int t = (int)(intptr_t)ud;
    g_txr.song.mute ^= (uint8_t)(1u << t);
    paint_lane(t);
    txr_changed();
}

static void solo_cb(void *ud) {
    const int t = (int)(intptr_t)ud;
    g_txr.song.solo ^= (uint8_t)(1u << t);
    paint_lane(t);
    txr_changed();
}

static void bar_cb(void *ud) {
    S.bar_shown = (int)(intptr_t)ud;
    S.sel_s = S.bar_shown * 16 + S.sel_s % 16;
    for (int t = 0; t < TXR_TRACKS; t++) paint_lane(t);
    paint_top();
    refresh_editor();
}

static void len_cb(void *ud) {
    txr_pat_t *p = cur();
    int n = p->len[S.sel_t] + ((intptr_t)ud ? 1 : -1);
    if (n < 1 || n > TXR_STEPS) return;
    p->len[S.sel_t] = (uint8_t)n;
    paint_lane(S.sel_t);
    paint_top();
    txr_changed();
}

static void shuf_cb(void *ud) {
    txr_pat_t *p = cur();
    int n = p->shuffle + ((intptr_t)ud ? 1 : -1);
    if (n < 0 || n > 127) return;
    p->shuffle = (uint8_t)n;
    paint_top();
    txr_changed();
}

static void euc_cb(void *ud) {
    txr_pat_t *p = cur();
    const int len = p->len[S.sel_t];
    int n = 0;
    for (int s = 0; s < len; s++) n += (p->st[S.sel_t][s].vol & TXR_ON) != 0;
    n += (intptr_t)ud ? 1 : -1;
    if (n < 0 || n > len) return;
    txr_euclid(p, S.sel_t, len, n, 0);
    paint_lane(S.sel_t);
    paint_top();
    txr_changed();
}

static void clear_cb(void *ud) {
    if (!S.clear_armed) {   // tap twice
        S.clear_armed = true;
        sw_btn_text(S.clear, "SURE?");
        sw_btn_set(S.clear, true);
        return;
    }
    txr_pat_clear(cur());
    txr_changed();
    txr_seq_page_refresh();
    txr_say("pattern cleared");
}

// --- patterns and the chain -------------------------------------------------------------------

static void bank_cb(void *ud) {
    S.bank_shown = (int)(intptr_t)ud;
    paint_pats();
}

static void pat_cb(void *ud) {
    const int idx = S.bank_shown * TXR_BANK_PATS + (int)(intptr_t)ud;
    char t[40], nm[8];
    pat_name(idx, nm, sizeof nm);
    if (idx == g_txr.pat || idx == g_txr_next) {   // tap again: stay
        g_txr_next = -1;
        paint_pats();
        return;
    }
    if (g_txrs.playing) {
        g_txr_next = (int8_t)idx;
        snprintf(t, sizeof t, "%s when this pattern ends", nm);
    } else {
        g_txr.pat = (uint8_t)idx;
        g_txr_next = (int8_t)idx;   // the player takes it at once
        txr_changed();
        snprintf(t, sizeof t, "pattern %s", nm);
    }
    txr_seq_page_refresh();
    txr_say(t);
}

static void chain_cb(void *ud) {
    if (!g_txr.song.chain_len) return txr_say("ADD patterns to the chain first");
    g_txr.song.chain_on = !g_txr.song.chain_on;
    paint_chain();
    txr_changed();
}

static void add_cb(void *ud) {
    txr_song_t *s = &g_txr.song;
    if (s->chain_len >= TXR_CHAIN_MAX) return txr_say("the chain is full");
    s->chain[s->chain_len] = g_txr.pat;
    s->chain_len++;
    paint_chain();
    txr_changed();
}

static void undo_cb(void *ud) {
    txr_song_t *s = &g_txr.song;
    if (!s->chain_len) return;
    s->chain_len--;
    if (!s->chain_len) s->chain_on = false;
    paint_chain();
    txr_changed();
}

static void chclr_cb(void *ud) {
    g_txr.song.chain_on = false;
    g_txr.song.chain_len = 0;
    paint_chain();
    txr_changed();
}

static void copy_cb(void *ud) {
    if (!S.clip) S.clip = heap_caps_malloc(sizeof *S.clip, MALLOC_CAP_SPIRAM);
    if (!S.clip) return txr_say("no room to copy");
    *S.clip = *cur();
    S.have_clip = true;
    paint_pats();
    char t[24], nm[8];
    pat_name(g_txr.pat, nm, sizeof nm);
    snprintf(t, sizeof t, "copied %s", nm);
    txr_say(t);
}

static void paste_cb(void *ud) {
    if (!S.have_clip) return txr_say("COPY first");
    *cur() = *S.clip;   // the player may hear half a paste once: no harm
    txr_changed();
    txr_seq_page_refresh();
    char t[24], nm[8];
    pat_name(g_txr.pat, nm, sizeof nm);
    snprintf(t, sizeof t, "pasted to %s", nm);
    txr_say(t);
}

// --- the page --------------------------------------------------------------------------------

void txr_seq_page_tick(uint32_t ms) {
    if (g_txrs.swaps != S.swaps_seen) {   // the player moved on: show where it is
        S.swaps_seen = g_txrs.swaps;
        txr_seq_page_refresh();
    }
    // One playhead, above the tracks, for the pattern: it follows the longest
    // track (the first of them), the one the pattern's length goes by. One
    // small box moving keeps the redraw per step small.
    int lt = 0;
    const txr_pat_t *pp = cur();
    for (int t = 1; t < TXR_TRACKS; t++) if (pp->len[t] > pp->len[lt]) lt = t;
    const int st = g_txrs.step[lt];
    const int k = st >= 0 && st / 16 == S.bar_shown ? st % 16 : -1;
    if (k != S.mark_at) {
        if (k < 0) {
            lv_obj_add_flag(S.mark, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_set_x(S.mark, cell_x(k));
            lv_obj_remove_flag(S.mark, LV_OBJ_FLAG_HIDDEN);
        }
        S.mark_at = k;
    }
    // the queued pattern blinks
    const int b = g_txr_next >= 0 && g_txr_next != g_txr.pat ? (int)((ms / 250) & 1) : 0;
    if (b != S.blink || g_txr_next != S.pend_shown) {
        S.blink = b;
        S.pend_shown = g_txr_next;
        paint_pats();
    }
    const int at = g_txrs.playing && g_txr.song.chain_on ? g_txrs.chain_pos : -1;
    if (at != S.chain_shown) paint_chain();
}

void txr_seq_page_create(lv_obj_t *p) {
    S.name = sw_label(p, "", SW_F_MID, ACC, 8, 10, 64, false);
    sw_label(p, "BAR", SW_F_SMALL, C_DIM, 78, 16, 0, false);
    for (int b = 0; b < 4; b++) {
        char t[2] = {(char)('1' + b), 0};
        S.bar[b] = sw_btn(p, t, 108 + b * 46, 4, 42, 40, ACC, bar_cb, (void *)(intptr_t)b, SW_F_MID);
    }
    sw_label(p, "LEN", SW_F_SMALL, C_DIM, 302, 16, 0, false);
    sw_btn_repeat(sw_btn(p, "-", 334, 4, 40, 40, ACC, len_cb, (void *)0, SW_F_MID));
    S.len = sw_label(p, "", SW_F_LABEL, SW_TEXT, 376, 16, 40, true);
    sw_btn_repeat(sw_btn(p, "+", 418, 4, 40, 40, ACC, len_cb, (void *)1, SW_F_MID));
    sw_label(p, "SHUFFLE", SW_F_SMALL, C_DIM, 470, 16, 0, false);
    sw_btn_repeat(sw_btn(p, "-", 532, 4, 40, 40, ACC, shuf_cb, (void *)0, SW_F_MID));
    S.shuf = sw_label(p, "", SW_F_LABEL, SW_TEXT, 574, 16, 40, true);
    sw_btn_repeat(sw_btn(p, "+", 616, 4, 40, 40, ACC, shuf_cb, (void *)1, SW_F_MID));
    sw_label(p, "EUCLID", SW_F_SMALL, C_DIM, 668, 16, 0, false);
    sw_btn_repeat(sw_btn(p, "-", 724, 4, 40, 40, ACC, euc_cb, (void *)0, SW_F_MID));
    S.euc = sw_label(p, "", SW_F_LABEL, SW_TEXT, 766, 16, 40, true);
    sw_btn_repeat(sw_btn(p, "+", 808, 4, 40, 40, ACC, euc_cb, (void *)1, SW_F_MID));
    S.clear = sw_btn(p, "CLEAR", 880, 4, 136, 40, SW_RED, clear_cb, NULL, NULL);

    for (int t = 0; t < TXR_TRACKS; t++) {
        const int y = LANE_Y0 + t * LANE_DY;
        S.pad[t] = sw_btn(p, txr_track_names[t], 8, y, 76, CELL_H, ACC, pad_cb, (void *)(intptr_t)t, SW_F_SMALL);
        S.mute[t] = sw_btn(p, "M", 88, y, 38, CELL_H, SW_RED, mute_cb, (void *)(intptr_t)t, NULL);
        S.solo[t] = sw_btn(p, "S", 130, y, 38, CELL_H, SW_YELLOW, solo_cb, (void *)(intptr_t)t, NULL);
        for (int k = 0; k < 16; k++) {
            lv_obj_t *c = S.cell[t][k] = sw_box(p, cell_x(k), y, CELL_W, CELL_H, SW_BG, 2);
            lv_obj_set_style_border_width(c, 1, 0);
            lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(c, cell_event, LV_EVENT_PRESSED, (void *)(intptr_t)(t << 4 | k));
        }
    }
    S.mark = sw_box(p, cell_x(0), LANE_Y0 - 8, CELL_W, 4, SW_TEXT, 0);
    lv_obj_add_flag(S.mark, LV_OBJ_FLAG_HIDDEN);
    S.mark_at = -1;

    S.steplbl = sw_label(p, "", SW_F_LABEL, SW_TEXT, 8, ED_Y + 18, 160, false);
    for (int f = 0; f < F_COUNT; f++) {
        const bool r1 = f < F_L1;
        const int x = r1 ? 176 + f * 168 : 176 + (f - F_L1) * 210;
        const int w = r1 ? 160 : 200;
        txr_slot(&S.ed[f], p, x, r1 ? ED_Y : ED_Y + 54, w, f >= F_L1 ? SW_YELLOW : ACC, &ED_OPS,
                 (void *)(intptr_t)f);
    }

    for (int b = 0; b < TXR_BANKS; b++) {
        char t[2] = {(char)('A' + b), 0};
        S.bank[b] = sw_btn(p, t, 8 + b * 41, BANK_Y, 37, 38, SW_CYAN, bank_cb, (void *)(intptr_t)b, SW_F_MID);
    }
    for (int i = 0; i < TXR_BANK_PATS; i++) {
        char t[4];
        snprintf(t, sizeof t, "%d", i + 1);
        S.pat[i] = sw_btn(p, t, 176 + i * 52, BANK_Y, 48, 38, ACC, pat_cb, (void *)(intptr_t)i, NULL);
    }
    S.chain_b = sw_btn(p, "CHAIN", 8, CHAIN_Y, 160, 38, SW_GREEN, chain_cb, NULL, NULL);
    S.chain_l = sw_label(p, "", SW_F_SMALL, SW_TEXT, 176, CHAIN_Y + 12, 416, false);
    lv_label_set_long_mode(S.chain_l, LV_LABEL_LONG_CLIP);
    sw_btn(p, "ADD", 600, CHAIN_Y, 80, 38, SW_GREEN, add_cb, NULL, NULL);
    sw_btn(p, "UNDO", 684, CHAIN_Y, 76, 38, SW_GREEN, undo_cb, NULL, NULL);
    sw_btn(p, "CLR", 764, CHAIN_Y, 70, 38, SW_GREEN, chclr_cb, NULL, NULL);
    sw_btn(p, "COPY", 838, CHAIN_Y, 86, 38, ACC, copy_cb, NULL, NULL);
    S.paste = sw_btn(p, "PASTE", 928, CHAIN_Y, 88, 38, ACC, paste_cb, NULL, NULL);
    txr_seq_page_refresh();
}
