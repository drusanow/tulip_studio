// txr_sndp.c - the SOUND page: one voice's page of the kit at a time.
//
//   [DRUM 1][DRUM 2][DRUM 3][SNARE][CYMBAL][HIHAT][FX]       the voice
//   [OSC][AMP][MOD][FM][TRANS][FILTER][LFO][MIX]            its page
//   eight sliders, two columns
//   KIT <name>   RENAME   INIT KIT   (more kits: the KIT page)
//   [pads: the 7 tracks]                    tap to play (and pick the voice)
//
// The pages and what's on them follow the LXR-02's menu; the snare has no FM
// page, and the FX page changes with the effect picked.
//
// SPDX-License-Identifier: GPL-3.0-only
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/txr_params.h"
#include "txr_ui_int.h"

#define SLOT_Y  108
#define SLOT_DY 62
#define PAD_Y   420

static struct {
    lv_obj_t *vtab[TXR_UI_VOICES], *ptab[TXR_PAGES], *pad[TXR_TRACKS], *kit, *init;
    txr_slot_t slot[TXR_PAGE_PARAMS];
    txr_page_t pg;      // the page shown
    int voice, page;
    uint8_t lit;
    bool init_armed;
} S;

// --- the sliders ------------------------------------------------------------------------

static float sl_get(void *ud) {
    const txr_pdef_t *d = &S.pg.p[(intptr_t)ud];
    const int n = d->label ? txr_param_steps(d, g_txr.kit) : 0;
    return n > 1 ? (float)txr_param_pos(d, g_txr.kit) / (float)(n - 1) : 0.f;
}

static void show(void);

static void sl_set(void *ud, float v) {
    const txr_pdef_t *d = &S.pg.p[(intptr_t)ud];
    if (!d->label) return;
    const int n = txr_param_steps(d, g_txr.kit);
    if (n < 2) return;
    const uint8_t raw = txr_param_value_at(d, g_txr.kit, (int)lroundf(v * (float)(n - 1)));
    if (raw == g_txr.kit[d->idx]) return;
    const uint8_t idx = d->idx;
    txr_set_param(idx, raw);
    // an LFO on another voice has another voice's targets: none picked yet
    const int tgt = txr_param_lfo_target(idx);
    if (tgt >= 0) txr_set_param((uint8_t)tgt, 0);
    if (txr_param_redraws(idx)) show();
}

static void sl_text(void *ud, char *buf, int len) {
    const txr_pdef_t *d = &S.pg.p[(intptr_t)ud];
    if (!d->label) {
        buf[0] = 0;
        return;
    }
    txr_param_text(d, g_txr.kit, buf, len);
}

static const sw_slider_ops_t OPS = {sl_get, sl_set, sl_text};

// --- the page ---------------------------------------------------------------------------

static void show(void) {
    for (int v = 0; v < TXR_UI_VOICES; v++) sw_btn_set(S.vtab[v], v == S.voice);
    const bool fx = S.voice == 6;
    for (int k = 0; k < TXR_PAGES; k++) {
        const txr_page_t *t = txr_page(S.voice, k, g_txr.kit);
        if (fx || !t->name) {
            lv_obj_add_flag(S.ptab[k], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(S.ptab[k], LV_OBJ_FLAG_HIDDEN);
            sw_btn_set(S.ptab[k], k == S.page);
        }
    }
    if (!fx && !txr_page(S.voice, S.page, g_txr.kit)->name) S.page = 0;   // the snare's FM
    S.pg = *txr_page(S.voice, fx ? 0 : S.page, g_txr.kit);
    for (int k = 0; k < TXR_PAGE_PARAMS; k++) txr_slot_show(&S.slot[k], S.pg.p[k].label);
    lv_label_set_text(S.kit, g_txr.kit_name);
}

void txr_snd_page_refresh(void) {
    S.init_armed = false;
    sw_btn_text(S.init, "INIT KIT");
    sw_btn_set(S.init, false);
    show();
}

static void vtab_cb(void *ud) {
    S.voice = (int)(intptr_t)ud;
    show();
}

static void ptab_cb(void *ud) {
    S.page = (int)(intptr_t)ud;
    show();
}

static void pad_cb(void *ud) {
    const int t = (int)(intptr_t)ud;
    txr_trigger(t, 100);
    g_txr_track = t;
    if (S.voice != 6 && S.voice != (t > 5 ? 5 : t)) {
        S.voice = t > 5 ? 5 : t;
        show();
    }
}

static void renamed(const char *name, void *ud) {
    snprintf(g_txr.kit_name, sizeof g_txr.kit_name, "%s", name);
    txr_changed();
    show();
}

static void rename_cb(void *ud) { sw_text_entry("NAME THE KIT", g_txr.kit_name, TXR_NAME, ACC, renamed, NULL); }

static void init_cb(void *ud) {
    if (!S.init_armed) {   // tap twice
        S.init_armed = true;
        sw_btn_text(S.init, "SURE?");
        sw_btn_set(S.init, true);
        return;
    }
    memcpy(g_txr.kit, txr_init_kit, TXR_KIT_PARAMS);
    strcpy(g_txr.kit_name, "Init");
    txr_send_kit();
    txr_changed();
    txr_snd_page_refresh();
    txr_say("the init kit");
}

void txr_snd_page_tick(uint32_t ms) {
    for (int t = 0; t < TXR_TRACKS; t++) {
        bool on = (uint32_t)(ms - g_txrs.hit_ms[t]) < 90;
        if (on != ((S.lit >> t) & 1)) {
            sw_btn_set(S.pad[t], on);
            S.lit ^= (uint8_t)(1u << t);
        }
    }
}

void txr_snd_page_create(lv_obj_t *p) {
    for (int v = 0; v < TXR_UI_VOICES; v++)
        S.vtab[v] = sw_btn(p, txr_voice_names[v], 8 + v * 144, 4, 138, 40, ACC, vtab_cb, (void *)(intptr_t)v,
                           NULL);
    for (int k = 0; k < TXR_PAGES; k++)
        S.ptab[k] = sw_btn(p, txr_page_names[k], 8 + k * 126, 52, 120, 40, SW_CYAN, ptab_cb,
                           (void *)(intptr_t)k, NULL);
    for (int k = 0; k < TXR_PAGE_PARAMS; k++)
        txr_slot(&S.slot[k], p, k < 4 ? 16 : 528, SLOT_Y + (k & 3) * SLOT_DY, 480, ACC, &OPS,
                 (void *)(intptr_t)k);
    const int ky = SLOT_Y + 4 * SLOT_DY + 4;
    sw_label(p, "KIT", SW_F_SMALL, C_DIM, 16, ky + 14, 0, false);
    S.kit = sw_label(p, "", SW_F_LABEL, SW_TEXT, 52, ky + 12, 300, false);
    lv_label_set_long_mode(S.kit, LV_LABEL_LONG_CLIP);
    sw_btn(p, "RENAME", 360, ky, 110, 40, ACC, rename_cb, NULL, NULL);
    S.init = sw_btn(p, "INIT KIT", 476, ky, 120, 40, SW_RED, init_cb, NULL, NULL);
    sw_label(p, "KIT page: the factory kits, and saving your own", SW_F_SMALL, C_DIM, 612, ky + 14, 0, false);
    for (int t = 0; t < TXR_TRACKS; t++)
        S.pad[t] = sw_btn(p, txr_track_names[t], 8 + t * 144, PAD_Y, 138, 84, ACC, pad_cb, (void *)(intptr_t)t,
                          NULL);
    sw_label(p, "tap a pad to hear it  -  drag a slider left / right", SW_F_SMALL, C_DIM, 8, PAD_Y + 92, 0,
             false);
    txr_snd_page_refresh();
}
