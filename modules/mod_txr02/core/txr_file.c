/*
 * TXR 02: a project as bytes. Pure C.
 *
 *   "TXR2" version(1)
 *   tagged blocks: tag(1) length(u16 LE) data
 *     'K' kit: name length(1) name, then the kit's values
 *     'C' chain: pat bpm*100(u16) chain_on mute solo chain_len chain[]
 *     'P' a pattern: index len[7] shuffle, then 10 bytes per step that
 *         isn't blank: track step vol prob note timing p1 v1 p2 v2
 *   'E' end
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "txr_file.h"
#include <string.h>

#define VERSION 1

void txr_proj_init(txr_proj_t *p, txr_pat_t *pats, const uint8_t *kit)
{
    memset(p, 0, sizeof *p);
    memcpy(p->kit, kit, TXR_KIT_PARAMS);
    strcpy(p->kit_name, "Init");
    p->song.pats = pats;
    for (int i = 0; i < TXR_PATTERNS; i++) txr_pat_clear(&pats[i]);
}

static int step_blank(const txr_step_t *s)
{
    txr_step_t b;
    txr_step_clear(&b);
    return !memcmp(s, &b, sizeof b);
}

static int pat_blank(const txr_pat_t *p)
{
    if (p->shuffle) return 0;
    for (int t = 0; t < TXR_TRACKS; t++) {
        if (p->len[t] != 16) return 0;
        for (int s = 0; s < TXR_STEPS; s++)
            if (!step_blank(&p->st[t][s])) return 0;
    }
    return 1;
}

size_t txr_proj_pack_max(void)
{
    return 5 + (3 + 1 + TXR_NAME + TXR_KIT_PARAMS) + (3 + 8 + TXR_CHAIN_MAX) +
           TXR_PATTERNS * (3 + 9 + TXR_TRACKS * TXR_STEPS * 10) + 1;
}

typedef struct { uint8_t *b; size_t n, max; int bad; } wr_t;

static void put(wr_t *w, const void *d, size_t n)
{
    if (w->n + n > w->max) { w->bad = 1; return; }
    memcpy(w->b + w->n, d, n);
    w->n += n;
}
static void put8(wr_t *w, uint8_t v) { put(w, &v, 1); }
static size_t block(wr_t *w, char tag) { put8(w, (uint8_t)tag); put8(w, 0); put8(w, 0); return w->n; }
static void end_block(wr_t *w, size_t at)
{
    if (w->bad) return;
    const size_t len = w->n - at;
    w->b[at - 2] = (uint8_t)len;
    w->b[at - 1] = (uint8_t)(len >> 8);
}

size_t txr_proj_pack(const txr_proj_t *p, uint8_t *buf, size_t max)
{
    wr_t w = { buf, 0, max, 0 };
    put(&w, "TXR2", 4);
    put8(&w, VERSION);

    size_t at = block(&w, 'K');
    size_t nl = 0;
    while (nl < TXR_NAME && p->kit_name[nl]) nl++;
    put8(&w, (uint8_t)nl);
    put(&w, p->kit_name, nl);
    put(&w, p->kit, TXR_KIT_PARAMS);
    end_block(&w, at);

    at = block(&w, 'C');
    const unsigned bpm = p->bpm > 0 && p->bpm < 600 ? (unsigned)(p->bpm * 100 + 0.5f) : 0;
    put8(&w, p->pat);
    put8(&w, (uint8_t)bpm);
    put8(&w, (uint8_t)(bpm >> 8));
    put8(&w, p->song.chain_on);
    put8(&w, p->song.mute);
    put8(&w, p->song.solo);
    put8(&w, p->song.chain_len);
    put(&w, p->song.chain, p->song.chain_len);
    end_block(&w, at);

    for (int i = 0; i < TXR_PATTERNS; i++) {
        const txr_pat_t *pt = &p->song.pats[i];
        if (pat_blank(pt)) continue;
        at = block(&w, 'P');
        put8(&w, (uint8_t)i);
        put(&w, pt->len, TXR_TRACKS);
        put8(&w, pt->shuffle);
        for (int t = 0; t < TXR_TRACKS; t++)
            for (int s = 0; s < TXR_STEPS; s++) {
                const txr_step_t *st = &pt->st[t][s];
                if (step_blank(st)) continue;
                const uint8_t r[10] = { (uint8_t)t, (uint8_t)s, st->vol, st->prob, st->note,
                                        st->timing, st->p1, st->v1, st->p2, st->v2 };
                put(&w, r, 10);
            }
        end_block(&w, at);
    }
    put8(&w, 'E');
    return w.bad ? 0 : w.n;
}

static uint8_t clamp(uint8_t v, uint8_t lo, uint8_t hi) { return v < lo ? lo : v > hi ? hi : v; }

int txr_proj_unpack(txr_proj_t *p, const uint8_t *b, size_t n, const uint8_t *kit)
{
    if (n < 6 || memcmp(b, "TXR2", 4) || b[4] < 1) return 0;
    // a blank project, then what the bytes hold
    txr_pat_t *pats = p->song.pats;
    txr_proj_init(p, pats, kit);
    size_t i = 5;
    while (i + 3 <= n && b[i] != 'E') {
        const char tag = (char)b[i];
        const size_t len = b[i + 1] | (size_t)b[i + 2] << 8;
        const uint8_t *d = b + i + 3;
        i += 3 + len;
        if (i > n) break;
        if (tag == 'K' && len >= 1) {
            size_t nl = d[0] > TXR_NAME ? TXR_NAME : d[0];
            if (1 + nl > len) continue;
            memcpy(p->kit_name, d + 1, nl);
            p->kit_name[nl] = 0;
            size_t nk = len - 1 - d[0];
            if (1 + (size_t)d[0] > len) nk = 0;
            if (nk > TXR_KIT_PARAMS) nk = TXR_KIT_PARAMS;
            memcpy(p->kit, d + 1 + d[0], nk);
            for (size_t k = 0; k < TXR_KIT_PARAMS; k++) p->kit[k] &= 0x7f;
        } else if (tag == 'C' && len >= 7) {
            p->pat = d[0] < TXR_PATTERNS ? d[0] : 0;
            p->bpm = (d[1] | d[2] << 8) / 100.f;
            p->song.chain_on = d[3] != 0;
            p->song.mute = d[4] & 0x7f;
            p->song.solo = d[5] & 0x7f;
            size_t cl = d[6] > TXR_CHAIN_MAX ? TXR_CHAIN_MAX : d[6];
            if (7 + cl > len) cl = len - 7;
            p->song.chain_len = (uint8_t)cl;
            for (size_t k = 0; k < cl; k++) p->song.chain[k] = d[7 + k] % TXR_PATTERNS;
        } else if (tag == 'P' && len >= 9 && d[0] < TXR_PATTERNS) {
            txr_pat_t *pt = &pats[d[0]];
            for (int t = 0; t < TXR_TRACKS; t++) pt->len[t] = clamp(d[1 + t], 1, TXR_STEPS);
            pt->shuffle = d[8] & 0x7f;
            for (size_t k = 9; k + 10 <= len; k += 10) {
                const uint8_t *r = d + k;
                if (r[0] >= TXR_TRACKS || r[1] >= TXR_STEPS) continue;
                txr_step_t *st = &pt->st[r[0]][r[1]];
                st->vol = r[2];
                st->prob = r[3] & 0x7f;
                st->note = r[4] & 0x7f;
                st->timing = TXR_FLAM(r[5]) > 5 || (r[5] >> 4) > 14 ? TXR_TIMING(0, 0) : r[5];
                st->p1 = r[6] < TXR_KIT_PARAMS ? r[6] : TXR_NO_PARAM;
                st->v1 = r[7] & 0x7f;
                st->p2 = r[8] < TXR_KIT_PARAMS ? r[8] : TXR_NO_PARAM;
                st->v2 = r[9] & 0x7f;
            }
        }
    }
    return 1;
}
