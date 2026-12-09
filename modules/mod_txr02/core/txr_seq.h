/*
 * TXR 02: the pattern sequencer, played on the Studio's master clock.
 *
 * It follows the LXR-02's sequencer (sequencer.c): 7 tracks of up to 64
 * steps, each step with velocity, probability, note, flam (x2..x8), a
 * micro-shift of -7..+7 (3 of the 24 pulses a step has, each) and two
 * parameter locks; a length per track, a shuffle per pattern; 64 patterns
 * and a chain (the LXR's song mode).
 *
 * Differences, because the Studio clock sets the time:
 *  - shuffle delays every other 16th by the LXR's amount (shuffle x 16 of
 *    24 pulses) without slowing the tempo down as the LXR's clock does;
 *  - a flam / shift on one track never cuts the notes of another (on the
 *    LXR the "choke" flags are shared by all tracks).
 *
 * Steps are anchored to song position 0, like Drumster9 and GinTonix. A
 * queued pattern starts when the playing one ends (the longest track), as on
 * the LXR; at once while stopped.
 *
 * Pure C: tested on the host.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "studio/tclock.h"

#define TXR_TRACKS      7
#define TXR_STEPS       64          // 4 bars of 16
#define TXR_BANKS       4           // A..D
#define TXR_BANK_PATS   16
#define TXR_PATTERNS    (TXR_BANKS * TXR_BANK_PATS)
#define TXR_CHAIN_MAX   64
#define TXR_PULSES      24          // per step, as the LXR's 96 ppq clock
#define TXR_PULSE_UNITS (TC_U16 / TXR_PULSES)
#define TXR_STEP_UNITS  TC_U16
#define TXR_NO_PARAM    0xff

#define TXR_ON          0x80        // vol: the step plays (LXR: the volume's top bit)
#define TXR_VEL(v)      ((v) & 0x7f)
#define TXR_FLAM(t)     ((t) & 0x0f)        // 0 off, 1..5: x2 x3 x4 x6 x8
#define TXR_SHIFT(t)    ((int)((t) >> 4) - 7)   // -7..+7
#define TXR_TIMING(flam, shift) ((uint8_t)(((shift) + 7) << 4 | (flam)))

typedef struct {
    uint8_t vol;        // TXR_ON | velocity 1..127
    uint8_t prob;       // 0..127: plays if a random 0..127 is <= prob
    uint8_t note;       // 60: the kit's pitch
    uint8_t timing;     // TXR_TIMING(flam, shift)
    uint8_t p1, v1;     // parameter lock 1: kit parameter or TXR_NO_PARAM
    uint8_t p2, v2;     // parameter lock 2
} txr_step_t;

typedef struct {
    txr_step_t st[TXR_TRACKS][TXR_STEPS];
    uint8_t len[TXR_TRACKS];    // 1..64
    uint8_t shuffle;            // 0..127
} txr_pat_t;

typedef struct {
    txr_pat_t *pats;            // TXR_PATTERNS of them
    uint8_t chain[TXR_CHAIN_MAX];
    uint8_t chain_len;
    bool chain_on;              // play the chain instead of one pattern
    uint8_t mute, solo;         // a bit per track
} txr_song_t;

typedef struct {
    int64_t pos;                // song position (units)
    uint8_t track, step;
    uint8_t vel, note;
    uint8_t p1, v1, p2, v2;
} txr_seq_hit_t;

#define TXR_QUEUE 512
typedef struct {
    uint32_t epoch;
    bool active;
    int64_t cursor;             // hits up to here are out
    int64_t next_k;             // the next step to start
    int64_t pat_k0;             // where the playing pattern started
    uint8_t pat;                // the playing pattern
    uint8_t chain_pos;
    uint32_t seed;
    int8_t cur[TXR_TRACKS];     // the step each track is on (-1: none)
    int nq;
    txr_seq_hit_t q[TXR_QUEUE]; // hits worked out, not yet due
} txr_player_t;

void txr_step_clear(txr_step_t *s);
void txr_pat_clear(txr_pat_t *p);
bool txr_pat_empty(const txr_pat_t *p);
int txr_pat_longest(const txr_pat_t *p);

void txr_player_init(txr_player_t *q, uint8_t pat);

/* The hits in (cursor, pos_end], in time order (max `max`); advances the
 * cursor. *pending >= 0 is the pattern queued by the UI: it is taken (and set
 * to -1) where the playing pattern ends. *switched counts pattern changes.
 * While the clock is stopped nothing plays, and a queued pattern is taken at
 * once. Restarts itself when the clock's epoch changes. */
int txr_player_run(txr_player_t *q, const txr_song_t *song, const tclock_tl_t *tl,
                   int64_t pos_end, volatile int8_t *pending, uint32_t *switched,
                   txr_seq_hit_t *out, int max);

/* The pattern after `pat` at its end: the chain's next entry, or itself. */
uint8_t txr_song_next(const txr_song_t *song, uint8_t pat, uint8_t *chain_pos);

/* The LXR's Euclid generator: `fills` hits spread over `len` steps, turned by
 * `rot`; sets those steps on (keeping their other settings) and the rest off. */
void txr_euclid(txr_pat_t *p, int track, int len, int fills, int rot);
