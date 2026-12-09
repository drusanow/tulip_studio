/*
 * TXR 02: a project (the kit, the 64 patterns, the chain) as bytes, for its
 * files and Studio patches. Pure C.
 *
 * Only what differs from a blank project is written: the patterns that have
 * anything in them, and in those the steps that aren't blank. A missing value
 * keeps its default, so older files still load.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "txr_engine.h"
#include "txr_seq.h"

#define TXR_NAME 24

typedef struct {
    uint8_t kit[TXR_KIT_PARAMS];
    char kit_name[TXR_NAME + 1];
    txr_song_t song;            // song.pats: TXR_PATTERNS, owned by the caller
    uint8_t pat;                // the pattern shown / played first
    float bpm;                  // 0: none
} txr_proj_t;

/* A blank project on `pats`: the init kit (`kit`), empty patterns. */
void txr_proj_init(txr_proj_t *p, txr_pat_t *pats, const uint8_t *kit);

/* The bytes for p (at most `max`; returns how many, 0 if they don't fit). */
size_t txr_proj_pack(const txr_proj_t *p, uint8_t *buf, size_t max);
size_t txr_proj_pack_max(void);

/* Reads bytes into p (p->song.pats must be set; `kit` is the default kit).
 * Returns 0 if they aren't a TXR 02 project (p is then left as it was). */
int txr_proj_unpack(txr_proj_t *p, const uint8_t *buf, size_t n, const uint8_t *kit);
