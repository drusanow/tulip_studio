// txr_prjp.c - the PROJECT page: projects, and the setup (the runtime's I/O
// panel: clock, MIDI clock out, the CV clock; then MIDI notes in).
//
// A project is everything: the kit, the 64 patterns, the chain, mutes and
// the tempo, in /files/txr02/projects/<name>.txr.
//
// SPDX-License-Identifier: GPL-3.0-only
#include <stdio.h>
#include <string.h>

#include "mod_txr02.h"
#include "txr_ui_int.h"

#define NLIST 16
#define LIST_Y 40
#define LIST_DY 46

static struct {
    lv_obj_t *item[NLIST], *del, *neu, *msg, *empty, *ch;
    int sel;
    bool del_armed, new_armed;
} P = {.sel = -1};

static void say(const char *t) { lv_label_set_text(P.msg, t); }

static void disarm(void) {
    P.del_armed = P.new_armed = false;
    sw_btn_text(P.del, "DELETE");
    sw_btn_set(P.del, false);
    sw_btn_text(P.neu, "NEW");
    sw_btn_set(P.neu, false);
}

static void refresh_list(void) {
    int n = txr_proj_count();
    if (n > NLIST) n = NLIST;
    if (P.sel >= n) P.sel = n - 1;
    if (n)
        lv_obj_add_flag(P.empty, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(P.empty, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < NLIST; i++) {
        if (i >= n) {
            lv_obj_add_flag(P.item[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(P.item[i], LV_OBJ_FLAG_HIDDEN);
        sw_btn_text(P.item[i], txr_proj_name(i));
        sw_btn_set(P.item[i], i == P.sel);
    }
}

static void refresh_setup(void) {
    char t[24];
    if (g_txrset.midi_ch < 0)
        snprintf(t, sizeof t, "OFF");
    else if (g_txrset.midi_ch == 0)
        snprintf(t, sizeof t, "OMNI");
    else
        snprintf(t, sizeof t, "CH %d", g_txrset.midi_ch);
    lv_label_set_text(P.ch, t);
}

void txr_prj_page_refresh(void) {
    disarm();
    txr_proj_count();
    if (P.sel < 0 && g_txr_proj_cur[0]) P.sel = txr_proj_find(g_txr_proj_cur);
    refresh_list();
    refresh_setup();
}

static void item_cb(void *ud) {
    disarm();
    P.sel = (int)(intptr_t)ud;
    refresh_list();
}

static void load_cb(void *ud) {
    disarm();
    if (P.sel < 0) return say("pick a project first");
    char t[64];
    snprintf(t, sizeof t, txr_proj_load(P.sel) ? "loaded %s" : "couldn't load %s", txr_proj_name(P.sel));
    say(t);
}

static void saved(const char *name, void *ud) {
    char t[64];
    bool ok = txr_proj_save(name);
    P.sel = txr_proj_find(g_txr_proj_cur);
    refresh_list();
    if (ok)
        snprintf(t, sizeof t, "saved %s", g_txr_proj_cur);
    else
        snprintf(t, sizeof t, txr_proj_count() >= TXR_MAX_PROJECTS ? "%d projects at most: delete one first"
                                                                   : "couldn't write the file",
                 TXR_MAX_PROJECTS);
    say(t);
}

static void save_as_cb(void *ud) {
    disarm();
    char def[TXR_NAME + 1];
    if (g_txr_proj_cur[0])
        snprintf(def, sizeof def, "%s", g_txr_proj_cur);
    else
        snprintf(def, sizeof def, "Project %d", txr_proj_count() + 1);
    sw_text_entry("SAVE TXR 02 PROJECT", def, TXR_NAME, ACC, saved, NULL);
}

// SAVE: over the one picked; none picked: a new name
static void save_cb(void *ud) {
    disarm();
    if (P.sel >= 0) {
        char nm[TXR_NAME + 1];
        snprintf(nm, sizeof nm, "%s", txr_proj_name(P.sel));
        saved(nm, NULL);
    } else {
        save_as_cb(NULL);
    }
}

static void del_cb(void *ud) {
    if (P.sel < 0) return say("pick a project first");
    if (!P.del_armed) {   // tap twice
        disarm();
        P.del_armed = true;
        sw_btn_text(P.del, "SURE?");
        sw_btn_set(P.del, true);
        return;
    }
    disarm();
    char t[64];
    snprintf(t, sizeof t, "deleted %s", txr_proj_name(P.sel));
    if (!txr_proj_delete(P.sel)) snprintf(t, sizeof t, "couldn't delete it");
    P.sel = -1;
    refresh_list();
    say(t);
}

static void new_cb(void *ud) {
    if (!P.new_armed) {   // tap twice: the patterns and kit go
        disarm();
        P.new_armed = true;
        sw_btn_text(P.neu, "SURE?");
        sw_btn_set(P.neu, true);
        return;
    }
    disarm();
    txr_proj_new();
    P.sel = -1;
    refresh_list();
    say("a new project: the init kit, no patterns");
}

static void ch_cb(void *ud) {
    int c = g_txrset.midi_ch + ((intptr_t)ud & 1 ? 1 : -1);
    g_txrset.midi_ch = (int8_t)(c < -1 ? 16 : (c > 16 ? -1 : c));
    txr_settings_save();
    refresh_setup();
}

void txr_prj_page_create(lv_obj_t *p) {
    sw_label(p, "PROJECTS", SW_F_LABEL, SW_ORANGE, 12, 12, 0, false);
    sw_label(p, "/files/txr02/projects - the kit, 64 patterns, the chain, the tempo", SW_F_SMALL, C_DIM, 110,
             14, 0, false);
    for (int i = 0; i < NLIST; i++)
        P.item[i] = sw_btn(p, "", 12 + (i / 8) * 316, LIST_Y + (i % 8) * LIST_DY, 310, 40, ACC, item_cb,
                           (void *)(intptr_t)i, NULL);
    P.empty = sw_label(p, "No projects yet: SAVE AS... keeps everything - the kit, the 64\n"
                          "patterns, the chain, mutes and the tempo - under a name.\n\n"
                          "What you play is kept by itself too, and comes back next time.",
                       SW_F_LABEL, C_DIM, 12, LIST_Y + 10, 640, false);
    int y = LIST_Y + 8 * LIST_DY + 12;
    sw_btn(p, "LOAD", 12, y, 100, 44, ACC, load_cb, NULL, NULL);
    sw_btn(p, "SAVE", 118, y, 100, 44, ACC, save_cb, NULL, NULL);
    sw_btn(p, "SAVE AS...", 224, y, 140, 44, ACC, save_as_cb, NULL, NULL);
    P.del = sw_btn(p, "DELETE", 370, y, 120, 44, SW_RED, del_cb, NULL, NULL);
    P.neu = sw_btn(p, "NEW", 496, y, 140, 44, SW_RED, new_cb, NULL, NULL);
    P.msg = sw_label(p, "", SW_F_LABEL, SW_TEXT, 12, y + 58, 620, false);
    lv_label_set_long_mode(P.msg, LV_LABEL_LONG_CLIP);

    const int x = 676;
    sw_line(p, x - 16, 8, 1, PAGE_H - 24);
    sw_label(p, "SETUP", SW_F_LABEL, SW_ORANGE, x, 12, 0, false);
    studio_io_panel(p, x, 44, &mod_txr02, ACC);
    const int my = 44 + 6 * 46 + 6;
    sw_label(p, "NOTES IN", SW_F_SMALL, C_DIM, x, my + 12, 0, false);
    sw_btn_repeat(sw_btn(p, "-", x + 120, my, 44, 40, ACC, ch_cb, (void *)0, SW_F_MID));
    P.ch = sw_label(p, "", SW_F_LABEL, SW_TEXT, x + 164, my + 12, 118, true);
    sw_btn_repeat(sw_btn(p, "+", x + 282, my, 44, 40, ACC, ch_cb, (void *)1, SW_F_MID));
    sw_label(p, "GM notes play the tracks: 36 D1, 45 D2, 48 D3,\n38 SN, 49 CY, 42 CH, 46 OH", SW_F_SMALL,
             C_DIM, x, my + 48, 0, false);
    sw_label(p, "ENGINE", SW_F_LABEL, SW_ORANGE, x, 436, 0, false);
    sw_label(p, "The LXR-02's open-source sound engine (GPL-3.0),\n"
                "ported to the Tulip. Not made or endorsed by\n"
                "Erica Synths. See docs/TXR02.md.",
             SW_F_SMALL, C_DIM, x, 460, 340, false);
    txr_prj_page_refresh();
}
