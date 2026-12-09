// txr_kitp.c - the KIT page: the factory kits, your own, and the pads.
//
//   FACTORY KITS                     YOUR KITS (/files/txr02/kits)
//   [Init][Deep][Punch]              [..][..][..]
//   ...                              ...
//   PLAYING <name>   UNDO            SAVE  SAVE AS...  DELETE
//   [pads: the 7 tracks]
//
// A tap loads a kit at once (the patterns stay); UNDO brings back the kit
// you had before. A kit is the sound only: the PROJECT page keeps a kit and
// its patterns together.
//
// SPDX-License-Identifier: GPL-3.0-only
#include <stdio.h>
#include <string.h>

#include "core/txr_kits.h"
#include "core/txr_params.h"
#include "txr_ui_int.h"

#define NFAC   15
#define FAC_X  12
#define FAC_DX 162
#define LIST_Y 40
#define ROW_DY 48
#define USER_X 524
#define NUSER  TXR_MAX_KITS   // 3 x 8
#define PAD_Y  452

static struct {
    lv_obj_t *fac[NFAC], *user[NUSER], *empty, *now, *undo, *del, *msg, *pad[TXR_TRACKS];
    int sel;                  // your kit picked, -1 none
    uint8_t prev[TXR_KIT_PARAMS];
    char prev_name[TXR_NAME + 1];
    bool has_prev, del_armed;
    uint8_t lit;
} K = {.sel = -1};

static void say(const char *t) { lv_label_set_text(K.msg, t); }

static void disarm(void) {
    K.del_armed = false;
    sw_btn_text(K.del, "DELETE");
    sw_btn_set(K.del, false);
}

// lit: the kit whose name is playing
static void refresh(void) {
    const int nf = txr_kit_factory_count();
    for (int i = 0; i < NFAC; i++) {
        if (i >= nf) {
            lv_obj_add_flag(K.fac[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        sw_btn_set(K.fac[i], !strcmp(g_txr.kit_name, txr_kit_factory_name(i)));
    }
    int n = txr_ukit_count();
    if (n > NUSER) n = NUSER;
    if (K.sel >= n) K.sel = -1;
    if (n)
        lv_obj_add_flag(K.empty, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(K.empty, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < NUSER; i++) {
        if (i >= n) {
            lv_obj_add_flag(K.user[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(K.user[i], LV_OBJ_FLAG_HIDDEN);
        sw_btn_text(K.user[i], txr_ukit_name(i));
        sw_btn_set(K.user[i], i == K.sel || !strcmp(g_txr.kit_name, txr_ukit_name(i)));
    }
    lv_label_set_text(K.now, g_txr.kit_name[0] ? g_txr.kit_name : "-");
    if (K.has_prev)
        lv_obj_remove_flag(K.undo, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(K.undo, LV_OBJ_FLAG_HIDDEN);
}

void txr_kit_page_refresh(void) {
    disarm();
    if (K.sel < 0) K.sel = txr_ukit_find(g_txr.kit_name);
    refresh();
}

// the kit playing now, so UNDO can bring it back
static void keep_prev(void) {
    memcpy(K.prev, g_txr.kit, TXR_KIT_PARAMS);
    snprintf(K.prev_name, sizeof K.prev_name, "%s", g_txr.kit_name);
    K.has_prev = true;
}

static void fac_cb(void *ud) {
    const int i = (int)(intptr_t)ud;
    uint8_t kit[TXR_KIT_PARAMS];
    disarm();
    keep_prev();
    txr_kit_factory(i, txr_init_kit, kit);
    txr_kit_use(kit, txr_kit_factory_name(i));
    K.sel = -1;
    refresh();
    say("");
    if (!g_txrs.playing) txr_trigger(g_txr_track, 100);   // hear it
}

static void user_cb(void *ud) {
    const int i = (int)(intptr_t)ud;
    char t[64];
    uint8_t was[TXR_KIT_PARAMS];
    char was_name[TXR_NAME + 1];
    disarm();
    memcpy(was, g_txr.kit, sizeof was);
    snprintf(was_name, sizeof was_name, "%s", g_txr.kit_name);
    K.sel = i;
    if (txr_ukit_load(i)) {
        memcpy(K.prev, was, sizeof was);   // UNDO: the kit before this one
        snprintf(K.prev_name, sizeof K.prev_name, "%s", was_name);
        K.has_prev = true;
        say("");
        if (!g_txrs.playing) txr_trigger(g_txr_track, 100);
    } else {
        snprintf(t, sizeof t, "couldn't read %s", txr_ukit_name(i));
        say(t);
    }
    refresh();
}

static void undo_cb(void *ud) {
    if (!K.has_prev) return;
    disarm();
    uint8_t kit[TXR_KIT_PARAMS];
    char nm[TXR_NAME + 1];
    memcpy(kit, K.prev, sizeof kit);
    snprintf(nm, sizeof nm, "%s", K.prev_name);
    keep_prev();   // UNDO again swaps back
    txr_kit_use(kit, nm);
    K.sel = txr_ukit_find(nm);
    refresh();
    say("the kit before");
}

static void saved(const char *name, void *ud) {
    char t[64];
    bool ok = txr_ukit_save(name);
    K.sel = txr_ukit_find(g_txr.kit_name);
    refresh();
    if (ok)
        snprintf(t, sizeof t, "saved %s", g_txr.kit_name);
    else
        snprintf(t, sizeof t, txr_ukit_count() >= TXR_MAX_KITS ? "%d kits at most: delete one first"
                                                               : "couldn't write the file",
                 TXR_MAX_KITS);
    say(t);
}

static void save_as_cb(void *ud) {
    disarm();
    char def[TXR_NAME + 1];
    if (g_txr.kit_name[0] && txr_ukit_find(g_txr.kit_name) < 0)
        snprintf(def, sizeof def, "%s", g_txr.kit_name);
    else
        snprintf(def, sizeof def, "My kit %d", txr_ukit_count() + 1);
    sw_text_entry("SAVE KIT AS", def, TXR_NAME, ACC, saved, NULL);
}

// SAVE: over your kit picked; none picked: a new name
static void save_cb(void *ud) {
    disarm();
    if (K.sel >= 0) {
        char nm[TXR_NAME + 1];
        snprintf(nm, sizeof nm, "%s", txr_ukit_name(K.sel));
        saved(nm, NULL);
    } else {
        save_as_cb(NULL);
    }
}

static void del_cb(void *ud) {
    if (K.sel < 0) return say("pick one of your kits first");
    if (!K.del_armed) {   // tap twice
        K.del_armed = true;
        sw_btn_text(K.del, "SURE?");
        sw_btn_set(K.del, true);
        return;
    }
    disarm();
    char t[64];
    snprintf(t, sizeof t, "deleted %s", txr_ukit_name(K.sel));
    if (!txr_ukit_delete(K.sel)) snprintf(t, sizeof t, "couldn't delete it");
    K.sel = -1;
    refresh();
    say(t);
}

static void pad_cb(void *ud) {
    const int t = (int)(intptr_t)ud;
    txr_trigger(t, 100);
    g_txr_track = t;
}

void txr_kit_page_tick(uint32_t ms) {
    for (int t = 0; t < TXR_TRACKS; t++) {
        bool on = (uint32_t)(ms - g_txrs.hit_ms[t]) < 90;
        if (on != ((K.lit >> t) & 1)) {
            sw_btn_set(K.pad[t], on);
            K.lit ^= (uint8_t)(1u << t);
        }
    }
}

void txr_kit_page_create(lv_obj_t *p) {
    sw_label(p, "FACTORY KITS", SW_F_LABEL, SW_ORANGE, FAC_X, 12, 0, false);
    for (int i = 0; i < NFAC; i++)
        K.fac[i] = sw_btn(p, i < txr_kit_factory_count() ? txr_kit_factory_name(i) : "", FAC_X + (i % 3) * FAC_DX,
                          LIST_Y + (i / 3) * ROW_DY, 156, 42, ACC, fac_cb, (void *)(intptr_t)i, NULL);
    const int ny = LIST_Y + 5 * ROW_DY + 14;
    sw_label(p, "PLAYING", SW_F_SMALL, C_DIM, FAC_X, ny + 14, 0, false);
    K.now = sw_label(p, "", SW_F_LABEL, SW_TEXT, FAC_X + 80, ny + 12, 250, false);
    lv_label_set_long_mode(K.now, LV_LABEL_LONG_CLIP);
    K.undo = sw_btn(p, "UNDO", FAC_X + 340, ny, 140, 40, ACC, undo_cb, NULL, NULL);
    sw_label(p, "Tap a kit to play it: the patterns stay. Edit it on the\n"
                "SOUND page, then SAVE it under YOUR KITS.",
             SW_F_SMALL, C_DIM, FAC_X, ny + 56, 480, false);

    sw_line(p, USER_X - 14, 8, 1, PAD_Y - 24);
    sw_label(p, "YOUR KITS", SW_F_LABEL, SW_ORANGE, USER_X, 12, 0, false);
    sw_label(p, "/files/txr02/kits", SW_F_SMALL, C_DIM, USER_X + 120, 14, 0, false);
    for (int i = 0; i < NUSER; i++)
        K.user[i] = sw_btn(p, "", USER_X + (i % 3) * 164, LIST_Y + (i / 3) * 42, 158, 36, ACC, user_cb,
                           (void *)(intptr_t)i, NULL);
    K.empty = sw_label(p, "None yet: make a kit on the SOUND page,\nthen SAVE AS... keeps it here.",
                       SW_F_LABEL, C_DIM, USER_X, LIST_Y + 10, 480, false);
    const int by = LIST_Y + 8 * 42 + 4;
    sw_btn(p, "SAVE", USER_X, by, 110, 40, ACC, save_cb, NULL, NULL);
    sw_btn(p, "SAVE AS...", USER_X + 116, by, 150, 40, ACC, save_as_cb, NULL, NULL);
    K.del = sw_btn(p, "DELETE", USER_X + 272, by, 120, 40, SW_RED, del_cb, NULL, NULL);
    K.msg = sw_label(p, "", SW_F_SMALL, SW_TEXT, USER_X, by + 48, 480, false);
    lv_label_set_long_mode(K.msg, LV_LABEL_LONG_CLIP);

    for (int t = 0; t < TXR_TRACKS; t++)
        K.pad[t] = sw_btn(p, txr_track_names[t], 8 + t * 144, PAD_Y, 138, 72, ACC, pad_cb, (void *)(intptr_t)t,
                          NULL);
    txr_kit_page_refresh();
}
