// txr_ui_int.h - shared by TXR 02's UI pages.
//
// Four pages under one header (studio/widgets.h look):
//
//   SOUND    a voice (DRUM 1-3, SNARE, CYMBAL, HIHAT) or the FX, one of its
//            pages (OSC AMP MOD FM TRANS FILTER LFO MIX) as sliders, the pads
//   KIT      the factory kits, your own (save, delete), the pads
//   SEQ      7 tracks x 16 steps of the bar shown (4 bars), the step's
//            settings and locks, the track's length and Euclid; at the bottom
//            the banks A-D x 16 patterns and the chain
//   PROJECT  projects, the setup (clock, MIDI, the CV clock), notes in
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "studio/widgets.h"
#include "txr_app.h"

#define ACC      0xff5a1f   // TXR 02's colour
#define C_DIM    SW_DIM
#define C_OFF    0x242424
#define PAGE_Y   (STUDIO_HDR_LINE_Y + 8)
#define PAGE_H   (600 - PAGE_Y)

enum { PG_SOUND, PG_KIT, PG_SEQ, PG_PROJ, PG_COUNT };

void txr_snd_page_create(lv_obj_t *p);
void txr_snd_page_refresh(void);
void txr_snd_page_tick(uint32_t ms);
void txr_kit_page_create(lv_obj_t *p);
void txr_kit_page_refresh(void);
void txr_kit_page_tick(uint32_t ms);
void txr_seq_page_create(lv_obj_t *p);
void txr_seq_page_refresh(void);
void txr_seq_page_tick(uint32_t ms);
void txr_prj_page_create(lv_obj_t *p);
void txr_prj_page_refresh(void);

// txr_ui.c
void txr_say(const char *msg);        // the header's info line, for a while
void txr_set_param(uint8_t idx, uint8_t val);   // the kit: the engine follows, saved soon
extern int g_txr_track;               // the track picked (SOUND's pads, SEQ's lanes)

// a slider in a box of its own, with a label that can change, so one set of
// them serves every page
typedef struct {
    lv_obj_t *box, *name;
    sw_slider_t *s;
} txr_slot_t;
void txr_slot(txr_slot_t *k, lv_obj_t *p, int x, int y, int w, uint32_t col, const sw_slider_ops_t *ops,
              void *ud);
void txr_slot_show(txr_slot_t *k, const char *name);   // NULL hides it
