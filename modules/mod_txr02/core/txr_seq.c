/*
 * TXR 02: the pattern sequencer (see txr_seq.h).
 *
 * The step logic follows the LXR-02's sequencer.c (seq_processFlam,
 * seq_getShiftFlamPattern, flamIdxToPattern) and the Euclid generator
 * EuklidGenerator.c. Copyright (C) 2012-2026 Erica Synths.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "txr_seq.h"
#include <string.h>

void txr_step_clear(txr_step_t *s)
{
    s->vol = 100;               // off, velocity ready for when it's switched on
    s->prob = 127;
    s->note = 60;
    s->timing = TXR_TIMING(0, 0);
    s->p1 = s->p2 = TXR_NO_PARAM;
    s->v1 = s->v2 = 64;
}

void txr_pat_clear(txr_pat_t *p)
{
    for (int t = 0; t < TXR_TRACKS; t++) {
        for (int s = 0; s < TXR_STEPS; s++) txr_step_clear(&p->st[t][s]);
        p->len[t] = 16;
    }
    p->shuffle = 0;
}

bool txr_pat_empty(const txr_pat_t *p)
{
    for (int t = 0; t < TXR_TRACKS; t++)
        for (int s = 0; s < TXR_STEPS; s++)
            if (p->st[t][s].vol & TXR_ON) return false;
    return true;
}

int txr_pat_longest(const txr_pat_t *p)
{
    int n = 1;
    for (int t = 0; t < TXR_TRACKS; t++)
        if (p->len[t] > n) n = p->len[t];
    return n > TXR_STEPS ? TXR_STEPS : n;
}

void txr_player_init(txr_player_t *q, uint8_t pat)
{
    memset(q, 0, sizeof *q);
    q->pat = pat;
    q->cursor = -1;
    q->seed = 0x9E3779B9u;
    memset(q->cur, -1, sizeof q->cur);
}

uint8_t txr_song_next(const txr_song_t *song, uint8_t pat, uint8_t *chain_pos)
{
    if (!song->chain_on || song->chain_len == 0) return pat;
    uint8_t p = (uint8_t)((*chain_pos + 1) % song->chain_len);
    *chain_pos = p;
    return song->chain[p];
}

// ---- the LXR's step pulses ------------------------------------------------

// flamIdxToPattern(): which of the step's 24 pulses play (bit 23 = pulse 0)
static uint32_t txr_flam_bits(int flam)
{
    switch (flam) {
    case 1: return 0x800800;    // x2
    case 2: return 0x808080;    // x3
    case 3: return 0x820820;    // x4
    case 4: return 0x888888;    // x6
    case 5: return 0x924924;    // x8
    default: return 0x800000;   // off
    }
}

enum { POS_PREV, POS_CURRENT, POS_NEXT };

// seq_getShiftFlamPattern(): the pulses of `step` that land in the step being
// played, seen from there as its previous, own or next step.
static uint32_t txr_pulses(const txr_step_t *s, int where, uint8_t rnd)
{
    if (!(s->vol & TXR_ON) || rnd > s->prob) return 0;
    const uint32_t bits = txr_flam_bits(TXR_FLAM(s->timing));
    int shift = TXR_SHIFT(s->timing) * 3;   // 8 shift values over 24 pulses
    if (shift == 0) return where == POS_CURRENT ? bits & 0xFFFFFF : 0;
    if (shift > 0) {
        if (where == POS_PREV) return (bits << (24 - shift)) & 0xFFFFFF;
        if (where == POS_CURRENT) return (bits >> shift) & 0xFFFFFF;
        return 0;
    }
    shift = -shift;
    if (where == POS_CURRENT) return (bits << shift) & 0xFFFFFF;
    if (where == POS_NEXT) return (bits >> (24 - shift)) & 0xFFFFFF;
    return 0;
}

// The probability draw of a track at a step, 0..127 (GetRngValue() & 0x7f on
// the LXR). Hashed from the step's place in the song, so it does not matter
// how the audio blocks fall; the same step seen as next, own or previous
// gets the same draw, as on the LXR.
static uint8_t txr_rnd(uint32_t seed, int track, int64_t k)
{
    uint32_t x = seed ^ (uint32_t)(k * 0x9E3779B1u) ^ (uint32_t)(track * 0x85EBCA77u);
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (uint8_t)(x & 0x7f);
}

static bool txr_audible(const txr_song_t *song, int t)
{
    if (song->mute & (1u << t)) return false;
    if (song->solo && !(song->solo & (1u << t))) return false;
    return true;
}

static void txr_queue(txr_player_t *q, const txr_seq_hit_t *h)
{
    if (q->nq < TXR_QUEUE) q->q[q->nq++] = *h;
}

// seq_processFlam() for all 24 pulses of global step k: what plays where.
static void txr_plan_step(txr_player_t *q, const txr_song_t *song, int64_t k)
{
    const txr_pat_t *p = &song->pats[q->pat];
    const int64_t m = k - q->pat_k0;    // steps into the pattern
    // LXR shuffle: every other 16th starts shuffle x 16 pulses late
    const int64_t delay = (k & 1) ? (int64_t)p->shuffle * 16 * TXR_PULSE_UNITS / 127 : 0;
    const int64_t base = k * TXR_STEP_UNITS + delay;

    for (int t = 0; t < TXR_TRACKS; t++) {
        const int len = p->len[t] < 1 ? 1 : p->len[t] > TXR_STEPS ? TXR_STEPS : p->len[t];
        const int cur = (int)(m % len);
        const int next = (cur + 1) % len, prev = cur ? cur - 1 : len - 1;
        q->cur[t] = (int8_t)cur;
        if (!txr_audible(song, t)) continue;

        const txr_step_t *sc = &p->st[t][cur], *sn = &p->st[t][next], *sp = &p->st[t][prev];
        const uint32_t pc = txr_pulses(sc, POS_CURRENT, txr_rnd(q->seed, t, k));
        const uint32_t pn = txr_pulses(sn, POS_NEXT, txr_rnd(q->seed, t, k + 1));
        const uint32_t pp = txr_pulses(sp, POS_PREV, txr_rnd(q->seed, t, k - 1));
        if (!(pc | pn | pp)) continue;

        // priority next > current > prev; a pulse from a later step "chokes"
        // the earlier ones for the rest of the step (per track here)
        bool choke_next = false, choke_cur = false;
        for (int i = 0; i < TXR_PULSES; i++) {
            const uint32_t bit = 1u << (23 - i);
            const txr_step_t *s = NULL;
            int idx = 0;
            if (pn & bit) {
                choke_next = true;
                s = sn, idx = next;
            } else if ((pc & bit) && !choke_next) {
                choke_cur = true;
                s = sc, idx = cur;
            } else if ((pp & bit) && !choke_next && !choke_cur) {
                s = sp, idx = prev;
            }
            if (!s) continue;
            txr_seq_hit_t h = {
                base + i * TXR_PULSE_UNITS, (uint8_t)t, (uint8_t)idx,
                TXR_VEL(s->vol), s->note, s->p1, s->v1, s->p2, s->v2,
            };
            txr_queue(q, &h);
        }
    }
}

int txr_player_run(txr_player_t *q, const txr_song_t *song, const tclock_tl_t *tl,
                   int64_t pos_end, volatile int8_t *pending, uint32_t *switched,
                   txr_seq_hit_t *out, int max)
{
    if (!tl->running) {
        q->active = false;
        q->epoch = tl->epoch;
        q->nq = 0;
        memset(q->cur, -1, sizeof q->cur);
        if (pending && *pending >= 0) {         // stopped: switch at once
            q->pat = (uint8_t)*pending;
            *pending = -1;
            if (switched) (*switched)++;
        }
        return 0;
    }
    if (!q->active || tl->epoch != q->epoch) {
        // from the first step at or after where the clock (re)started
        const int64_t p0 = tl->ref_pos <= 0 ? 0
            : ((tl->ref_pos + TXR_STEP_UNITS - 1) / TXR_STEP_UNITS) * TXR_STEP_UNITS;
        q->next_k = p0 / TXR_STEP_UNITS;
        const int L = txr_pat_longest(&song->pats[q->pat]);
        q->pat_k0 = q->next_k - q->next_k % L;  // patterns line up with song position 0
        if (song->chain_on && song->chain_len) {
            q->chain_pos = 0;
            q->pat = song->chain[0];
        }
        q->cursor = p0 - 1;
        q->epoch = tl->epoch;
        q->active = true;
        q->nq = 0;
        q->seed = q->seed * 1664525u + 1013904223u + tl->epoch;
    }

    // start every step that begins by pos_end; hits are queued ahead
    while (q->next_k * TXR_STEP_UNITS <= pos_end) {
        const int64_t k = q->next_k;
        if (k - q->pat_k0 >= txr_pat_longest(&song->pats[q->pat])) {
            // the end of the pattern: a queued one, else the chain, else again
            if (pending && *pending >= 0) {
                q->pat = (uint8_t)*pending;
                *pending = -1;
                if (song->chain_on)                     // keep the chain in step
                    for (int i = 0; i < song->chain_len; i++)
                        if (song->chain[i] == q->pat) { q->chain_pos = (uint8_t)i; break; }
            } else {
                q->pat = txr_song_next(song, q->pat, &q->chain_pos);
            }
            q->pat_k0 = k;
            if (switched) (*switched)++;
        }
        txr_plan_step(q, song, k);
        q->next_k++;
    }

    // hand out what is due, earliest first
    int n = 0;
    while (n < max) {
        int best = -1;
        for (int i = 0; i < q->nq; i++)
            if (q->q[i].pos <= pos_end && (best < 0 || q->q[i].pos < q->q[best].pos)) best = i;
        if (best < 0) break;
        if (q->q[best].pos > q->cursor) out[n++] = q->q[best];
        q->q[best] = q->q[--q->nq];
    }
    if (pos_end > q->cursor) q->cursor = pos_end;
    return n;
}

// ---- the Euclid generator (EuklidGenerator.c) -----------------------------

typedef struct {
    uint16_t next_cnt1, orig_len;
    uint64_t bits;
} txr_eu_t;

static uint8_t txr_eu_size(uint16_t group)
{
    if (group == 0) return 1;
    return (uint8_t)(32 - __builtin_clz((uint32_t)group));
}

static void txr_eu_calc(txr_eu_t *e, uint8_t length, uint8_t steps, uint16_t g1, uint16_t g2)
{
    const uint16_t rem = steps ? length % steps : 0;
    if (e->next_cnt1 == 0) e->next_cnt1 = steps;
    const int cnt1 = e->next_cnt1;
    const int size1 = txr_eu_size(g1), size2 = txr_eu_size(g2);
    const int cnt2 = (e->orig_len - cnt1 * size1) / size2;
    e->next_cnt1 = (uint16_t)(cnt1 > cnt2 ? cnt2 : cnt1);

    if (cnt2 <= 1) {
        int pos = 0;
        for (int i = 0; i < cnt1; i++)
            for (int j = size1 - 1; j >= 0; j--, pos++)
                if (g1 & (1 << j)) e->bits |= (uint64_t)1 << pos;
        for (int i = 0; i < cnt2; i++)
            for (int j = size2 - 1; j >= 0; j--, pos++)
                if (g2 & (1 << j)) e->bits |= (uint64_t)1 << pos;
        return;
    }
    const uint16_t orig1 = g1;
    g1 = (uint16_t)(g1 << size2);
    for (int i = 0; i < size2; i++)
        if (g2 & (1 << i)) g1 |= (uint16_t)(1 << i);
    g2 = cnt2 - cnt1 > 0 ? g2 : orig1;
    txr_eu_calc(e, steps, (uint8_t)rem, g1, g2);
}

void txr_euclid(txr_pat_t *p, int track, int len, int fills, int rot)
{
    if (track < 0 || track >= TXR_TRACKS) return;
    if (len < 1) len = 1;
    if (len > TXR_STEPS) len = TXR_STEPS;
    if (fills < 1) fills = 1;
    if (fills > len) fills = len;
    txr_eu_t e = { 0, (uint16_t)len, 0 };
    txr_eu_calc(&e, (uint8_t)len, (uint8_t)fills, 1, 0);
    if (rot % len && len > 1) {
        const int a = rot % len;
        e.bits = (e.bits << a) | (e.bits >> (len - a));
        if (len < 64) e.bits &= ~(~(uint64_t)0 << len);
    }
    for (int s = 0; s < TXR_STEPS; s++) {
        txr_step_t *st = &p->st[track][s];
        if (e.bits & ((uint64_t)1 << s)) st->vol |= TXR_ON;
        else st->vol &= (uint8_t)~TXR_ON;
    }
    p->len[track] = (uint8_t)len;
}
