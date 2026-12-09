// txr_ui.c - TXR 02's header, pages and poll.
//
// SPDX-License-Identifier: GPL-3.0-only
#include <stdio.h>
#include <string.h>

#include "txr_ui.h"
#include "txr_ui_int.h"

int g_txr_track;

static struct {
    lv_obj_t *play, *bpm, *info, *tabs[PG_COUNT], *pages[PG_COUNT];
    int page;
    int play_shown, bpm_shown, load_shown;
    uint32_t say_until, reload_seen;
    bool built;
} U = {.page = -1, .play_shown = -1, .bpm_shown = -1, .load_shown = -1};

static uint32_t now_ms(void) { return (uint32_t)(studio_now_us() / 1000); }

void txr_say(const char *msg) {
    if (!U.built) return;
    lv_label_set_text(U.info, msg);
    lv_obj_set_style_text_color(U.info, sw_c(SW_TEXT), 0);
    U.say_until = now_ms() + 2500;
}

void txr_set_param(uint8_t idx, uint8_t val) {
    if (idx >= TXR_KIT_PARAMS || g_txr.kit[idx] == val) return;
    g_txr.kit[idx] = val;
    txr_send_param(idx, val);
    txr_changed();
}

void txr_slot(txr_slot_t *k, lv_obj_t *p, int x, int y, int w, uint32_t col, const sw_slider_ops_t *ops,
              void *ud) {
    k->box = sw_box(p, x, y, w, 50, -1, 0);
    lv_obj_remove_flag(k->box, LV_OBJ_FLAG_CLICKABLE);
    k->s = sw_slider(k->box, "", 0, 0, w, 50, col, ops, ud);
    k->name = sw_label(k->box, "", SW_F_SMALL, SW_DIM, 0, 0, w / 2, false);
}

void txr_slot_show(txr_slot_t *k, const char *name) {
    if (!name) {
        lv_obj_add_flag(k->box, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_label_set_text(k->name, name);
    lv_obj_remove_flag(k->box, LV_OBJ_FLAG_HIDDEN);
    sw_slider_refresh(k->s);
}

static void refresh_page(int i) {
    switch (i) {
    case PG_SOUND: txr_snd_page_refresh(); break;
    case PG_KIT: txr_kit_page_refresh(); break;
    case PG_SEQ: txr_seq_page_refresh(); break;
    case PG_PROJ: txr_prj_page_refresh(); break;
    }
}

static void show_page(int i) {
    if (i == U.page) return;
    U.page = i;
    for (int k = 0; k < PG_COUNT; k++) {
        sw_btn_set(U.tabs[k], k == i);
        if (k == i)
            lv_obj_remove_flag(U.pages[k], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(U.pages[k], LV_OBJ_FLAG_HIDDEN);
    }
    refresh_page(i);
}

static void tab_cb(void *ud) { show_page((int)(intptr_t)ud); }
static void play_cb(void *ud) { studio_toggle_play(); }

static void bpm_cb(void *ud) {
    int d = (intptr_t)ud == 1 ? 1 : -1;
    studio_set_bpm_x100((studio_bpm_x100() + 50) / 100 * 100 + d * 100);
}

static void header(lv_obj_t *s) {
    const int y = STUDIO_HDR_Y, h = STUDIO_HDR_BTN_H;
    sw_label(s, "TXR 02", SW_F_MID, SW_TEXT, 12, 16, 0, false);
    U.play = sw_btn(s, "PLAY", 150, y, 80, h, SW_GREEN, play_cb, NULL, SW_F_MID);
    sw_btn_repeat(sw_btn(s, "-", 238, y, 40, h, ACC, bpm_cb, (void *)0, SW_F_MID));
    U.bpm = sw_label(s, "", SW_F_LABEL, SW_TEXT, 280, 20, 76, true);
    sw_btn_repeat(sw_btn(s, "+", 358, y, 40, h, ACC, bpm_cb, (void *)1, SW_F_MID));
    static const char *const names[PG_COUNT] = {"SOUND", "KIT", "SEQ", "PROJECT"};
    for (int i = 0; i < PG_COUNT; i++)
        U.tabs[i] = sw_btn(s, names[i], 410 + i * 88, y, 82, h, ACC, tab_cb, (void *)(intptr_t)i, NULL);
    U.info = sw_label(s, "", SW_F_SMALL, C_DIM, 764, 22, STUDIO_SQ_X - 764 - 6, false);
    lv_label_set_long_mode(U.info, LV_LABEL_LONG_CLIP);
    studio_chrome(s);
    sw_line(s, 0, STUDIO_HDR_LINE_Y, 1024, 1);
}

void txr_ui_create(lv_obj_t *scr) {
    lv_obj_set_style_bg_color(scr, sw_c(SW_BG), 0);
    header(scr);
    void (*make[PG_COUNT])(lv_obj_t *) = {txr_snd_page_create, txr_kit_page_create, txr_seq_page_create,
                                           txr_prj_page_create};
    for (int i = 0; i < PG_COUNT; i++) {
        lv_obj_t *g = U.pages[i] = sw_box(scr, 0, PAGE_Y, 1024, PAGE_H, SW_BG, 0);
        lv_obj_add_flag(g, LV_OBJ_FLAG_CLICKABLE);
        make[i](g);
        lv_obj_add_flag(g, LV_OBJ_FLAG_HIDDEN);
    }
    U.built = true;
    U.reload_seen = g_txr_reload;
    show_page(PG_SEQ);
    if (!g_txrs.ok) txr_say("no room for the sound engine");
}

void txr_ui_show(bool shown) {
    if (shown && U.built) refresh_page(U.page);
}

void txr_ui_poll(bool visible) {
    if (!U.built) return;
    if (g_txr_reload != U.reload_seen) {   // a project / Studio patch
        U.reload_seen = g_txr_reload;
        if (visible) refresh_page(U.page);
    }
    if (!visible) return;
    uint32_t ms = now_ms();
    studio_clock_status_t st;
    studio_clock_status(&st);
    int ps = st.playing ? 1 : st.armed ? 2 : 0;
    if (ps != U.play_shown) {
        U.play_shown = ps;
        static const char *const txt[3] = {"PLAY", "STOP", "ARMED"};
        sw_btn_text(U.play, txt[ps]);
        sw_btn_set(U.play, ps != 0);
        sw_btn_accent(U.play, ps == 2 ? SW_YELLOW : SW_GREEN);
    }
    int bv = st.ext ? -1 - st.ext_bpm_x10 : (int)((studio_bpm_x100() + 50) / 100);
    if (bv != U.bpm_shown) {
        U.bpm_shown = bv;
        char t[16];
        if (bv >= 0)
            snprintf(t, sizeof t, "%d BPM", bv);
        else if (st.ext_bpm_x10)
            snprintf(t, sizeof t, "MIDI %d", (st.ext_bpm_x10 + 5) / 10);
        else
            snprintf(t, sizeof t, "MIDI --");
        lv_label_set_text(U.bpm, t);
    }
    if (U.say_until && (int32_t)(ms - U.say_until) > 0) {
        U.say_until = 0;
        U.load_shown = -1;
    }
    if (!U.say_until && g_txrs.load_pct != U.load_shown) {
        U.load_shown = g_txrs.load_pct;
        char t[40];
        snprintf(t, sizeof t, "DSP %d%%", U.load_shown);
        lv_label_set_text(U.info, t);
        lv_obj_set_style_text_color(U.info, sw_c(C_DIM), 0);
    }
    if (U.page == PG_SEQ) txr_seq_page_tick(ms);
    if (U.page == PG_SOUND) txr_snd_page_tick(ms);
    if (U.page == PG_KIT) txr_kit_page_tick(ms);
}
