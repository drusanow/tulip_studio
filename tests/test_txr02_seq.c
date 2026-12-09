// TXR 02: the sequencer on the PC: steps, flam, shift, shuffle, probability,
// track lengths, parameter locks, queued patterns, the chain, Euclid.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "txr_file.h"
#include "txr_seq.h"

static txr_pat_t pats[TXR_PATTERNS];
static txr_song_t song;
static txr_player_t pl;

static tclock_tl_t tl_run(uint32_t epoch)
{
    return (tclock_tl_t){ .epoch = epoch, .running = 1, .ref_pos = 0, .p16_us = 125000 };
}

// all hits in [0, steps) 16ths, run in blocks of `blk` units
static int run(int steps, int blk, txr_seq_hit_t *out, int max, volatile int8_t *pend)
{
    tclock_tl_t tl = tl_run(1);
    txr_player_init(&pl, pl.pat);
    int n = 0;
    const int64_t end = (int64_t)steps * TXR_STEP_UNITS;
    for (int64_t e = 0; e < end; e += blk) {
        int64_t pe = e + blk - 1 < end - 1 ? e + blk - 1 : end - 1;
        n += txr_player_run(&pl, &song, &tl, pe, pend, NULL, out + n, max - n);
    }
    return n;
}

static void reset(void)
{
    for (int i = 0; i < TXR_PATTERNS; i++) txr_pat_clear(&pats[i]);
    memset(&song, 0, sizeof song);
    song.pats = pats;
    txr_player_init(&pl, 0);
}

static void on(int pat, int t, int s) { pats[pat].st[t][s].vol |= TXR_ON; }

int main(void)
{
    static txr_seq_hit_t h[4096];
    const int64_t P = TXR_PULSE_UNITS, S = TXR_STEP_UNITS;

    // plain steps, on the grid, whatever the block size
    reset();
    on(0, 0, 0); on(0, 0, 4); on(0, 3, 4); on(0, 6, 15);
    for (int blk = 1; blk <= 4000; blk = blk * 7 + 3) {
        int n = run(16, blk, h, 4096, NULL);
        assert(n == 4);
        assert(h[0].pos == 0 && h[0].track == 0);
        assert(h[1].pos == 4 * S && h[2].pos == 4 * S);
        assert(h[3].pos == 15 * S && h[3].track == 6 && h[3].step == 15);
        assert(h[0].vel == 100 && h[0].note == 60 && h[0].p1 == TXR_NO_PARAM);
    }
    // two bars: the 16-step pattern repeats
    assert(run(32, 480, h, 4096, NULL) == 8 && h[4].pos == 16 * S);

    // flam x4 on step 2: pulses 0, 6, 12, 18
    reset();
    on(0, 1, 2);
    pats[0].st[1][2].timing = TXR_TIMING(3, 0);
    assert(run(16, 480, h, 4096, NULL) == 4);
    for (int i = 0; i < 4; i++) assert(h[i].pos == 2 * S + i * 6 * P && h[i].step == 2);
    // flam x8: 8 hits, 3 pulses apart
    pats[0].st[1][2].timing = TXR_TIMING(5, 0);
    assert(run(16, 480, h, 4096, NULL) == 8 && h[7].pos == 2 * S + 21 * P);

    // shift +2 (6 pulses late) and -3 (9 pulses early, from the step before)
    reset();
    on(0, 2, 4); pats[0].st[2][4].timing = TXR_TIMING(0, 2);
    on(0, 2, 8); pats[0].st[2][8].timing = TXR_TIMING(0, -3);
    assert(run(16, 480, h, 4096, NULL) == 2);
    assert(h[0].pos == 4 * S + 6 * P && h[0].step == 4);
    assert(h[1].pos == 8 * S - 9 * P && h[1].step == 8);
    // a step shifted early from step 0 sounds at the end of the bar before
    reset();
    on(0, 0, 0); pats[0].st[0][0].timing = TXR_TIMING(0, -1);
    int n = run(32, 480, h, 4096, NULL);
    assert(n == 2 && h[0].pos == 16 * S - 3 * P);   // (bar 1's can't be early of 0)

    // a step shifted forward chokes the earlier flam pulses after it (next > current)
    reset();
    on(0, 0, 0); pats[0].st[0][0].timing = TXR_TIMING(5, 0);    // x8 on step 0
    on(0, 0, 1); pats[0].st[0][1].timing = TXR_TIMING(0, -7);   // step 1, 21 pulses early
    n = run(16, 480, h, 4096, NULL);
    // step 0's pulses 0..18 (7 hits), then step 1 at pulse 3 of step 0? no:
    // -7 shifts step 1 to pulse 24-21 = 3 of step 0, which chokes the rest
    printf("txr seq: choke case %d hits:", n);
    for (int i = 0; i < n; i++) printf(" %lld/%d", (long long)(h[i].pos / P), h[i].step);
    printf("\n");
    assert(n == 2 && h[0].pos == 0 && h[1].pos == 3 * P && h[1].step == 1);

    // shuffle: every other 16th late by shuffle*16/127 pulses
    reset();
    for (int s = 0; s < 4; s++) on(0, 5, s);
    pats[0].shuffle = 127;
    assert(run(16, 480, h, 4096, NULL) == 4);
    assert(h[0].pos == 0 && h[1].pos == S + 16 * P && h[2].pos == 2 * S && h[3].pos == 3 * S + 16 * P);
    pats[0].shuffle = 40;
    run(16, 480, h, 4096, NULL);
    assert(h[1].pos == S + 40 * 16 * P / 127);

    // probability: 0 never... well, a draw of 0 plays; 64 about half; 127 always
    reset();
    for (int s = 0; s < 16; s++) on(0, 0, s);
    for (int s = 0; s < 16; s++) pats[0].st[0][s].prob = 64;
    n = run(16 * 64, 4800, h, 4096, NULL);
    printf("txr seq: prob 64 -> %d of %d\n", n, 16 * 64);
    assert(n > 16 * 64 * 4 / 10 && n < 16 * 64 * 6 / 10);
    for (int s = 0; s < 16; s++) pats[0].st[0][s].prob = 0;
    n = run(16 * 64, 4800, h, 4096, NULL);
    assert(n < 16 * 64 / 50);

    // track lengths: a 3-step track against the 16-step pattern
    reset();
    on(0, 0, 0); pats[0].len[0] = 3;
    on(0, 1, 0);
    n = run(16, 480, h, 4096, NULL);
    int t0 = 0;
    for (int i = 0; i < n; i++) if (h[i].track == 0) { assert(h[i].pos % (3 * S) == 0); t0++; }
    assert(t0 == 6);        // steps 0 3 6 9 12 15
    // the pattern's length is the longest track: 20 steps
    reset();
    on(0, 0, 0); pats[0].len[0] = 20;
    n = run(40, 480, h, 4096, NULL);
    assert(n == 2 && h[1].pos == 20 * S);

    // parameter locks ride with the hit
    reset();
    on(0, 4, 3);
    pats[0].st[4][3].p1 = 33; pats[0].st[4][3].v1 = 7;
    pats[0].st[4][3].p2 = 140; pats[0].st[4][3].v2 = 99;
    n = run(16, 480, h, 4096, NULL);
    assert(n == 1 && h[0].p1 == 33 && h[0].v1 == 7 && h[0].p2 == 140 && h[0].v2 == 99);

    // mute and solo
    reset();
    on(0, 0, 0); on(0, 1, 0); on(0, 2, 0);
    song.mute = 1u << 1;
    assert(run(16, 480, h, 4096, NULL) == 2);
    song.mute = 0; song.solo = 1u << 2;
    assert(run(16, 480, h, 4096, NULL) == 1 && h[0].track == 2);

    // a queued pattern starts where the playing one ends
    reset();
    on(0, 0, 0); on(1, 1, 0);
    volatile int8_t pend = -1;
    {
        tclock_tl_t tl = tl_run(1);
        txr_player_init(&pl, 0);
        uint32_t sw = 0;
        n = txr_player_run(&pl, &song, &tl, 5 * S, &pend, &sw, h, 4096);
        assert(n == 1 && h[0].track == 0);
        pend = 1;
        n = txr_player_run(&pl, &song, &tl, 15 * S, &pend, &sw, h, 4096);
        assert(n == 0 && pend == 1 && pl.pat == 0);
        n = txr_player_run(&pl, &song, &tl, 16 * S, &pend, &sw, h, 4096);
        assert(n == 1 && h[0].track == 1 && h[0].pos == 16 * S && pend == -1 && pl.pat == 1 && sw == 1);
        // stopped: a queued pattern switches at once
        tl.running = 0;
        tl.epoch = 2;
        pend = 0;
        txr_player_run(&pl, &song, &tl, 17 * S, &pend, &sw, h, 4096);
        assert(pl.pat == 0 && pend == -1);
    }

    // the chain: 2, 2, 5, then round again
    reset();
    on(2, 0, 0); on(5, 3, 0);
    pats[5].len[3] = 8;     // a half-bar pattern
    for (int t = 0; t < TXR_TRACKS; t++) pats[5].len[t] = 8;
    song.chain[0] = 2; song.chain[1] = 2; song.chain[2] = 5; song.chain_len = 3; song.chain_on = true;
    n = run(16 + 16 + 8 + 16, 480, h, 4096, NULL);
    assert(n == 4);
    assert(h[0].track == 0 && h[0].pos == 0);
    assert(h[1].track == 0 && h[1].pos == 16 * S);
    assert(h[2].track == 3 && h[2].pos == 32 * S);
    assert(h[3].track == 0 && h[3].pos == 40 * S);

    // Euclid: the LXR's generator
    reset();
    txr_euclid(&pats[0], 0, 16, 4, 0);
    char row[65] = {0};
    for (int s = 0; s < 16; s++) row[s] = (pats[0].st[0][s].vol & TXR_ON) ? 'x' : '.';
    printf("txr seq: euclid 4/16  %s\n", row);
    assert(!strcmp(row, "x...x...x...x..."));
    txr_euclid(&pats[0], 0, 8, 3, 0);
    for (int s = 0; s < 8; s++) row[s] = (pats[0].st[0][s].vol & TXR_ON) ? 'x' : '.';
    row[8] = 0;
    printf("txr seq: euclid 3/8   %s\n", row);
    int cnt = 0;
    for (int s = 0; s < 8; s++) cnt += row[s] == 'x';
    assert(cnt == 3 && pats[0].len[0] == 8);
    txr_euclid(&pats[0], 0, 8, 3, 1);
    for (int s = 0; s < 8; s++) row[s] = (pats[0].st[0][s].vol & TXR_ON) ? 'x' : '.';
    printf("txr seq: euclid 3/8>1 %s\n", row);
    txr_euclid(&pats[0], 0, 13, 5, 0);
    cnt = 0;
    for (int s = 0; s < 13; s++) cnt += (pats[0].st[0][s].vol & TXR_ON) != 0;
    assert(cnt == 5);

    // stopping clears the player; restarting starts at the downbeat again
    reset();
    on(0, 0, 0);
    {
        tclock_tl_t tl = tl_run(1);
        txr_player_init(&pl, 0);
        n = txr_player_run(&pl, &song, &tl, 3 * S, NULL, NULL, h, 4096);
        assert(n == 1 && pl.cur[0] == 3);
        tl.running = 0; tl.epoch = 2;
        assert(txr_player_run(&pl, &song, &tl, 4 * S, NULL, NULL, h, 4096) == 0 && pl.cur[0] == -1);
        tl.running = 1; tl.epoch = 3; tl.ref_pos = 0;
        n = txr_player_run(&pl, &song, &tl, 1, NULL, NULL, h, 4096);
        assert(n == 1 && h[0].pos == 0);
    }

    // a project as bytes and back
    {
        static txr_pat_t a[TXR_PATTERNS], b[TXR_PATTERNS];
        static txr_proj_t pa, pb;
        uint8_t kit[TXR_KIT_PARAMS];
        for (int i = 0; i < TXR_KIT_PARAMS; i++) kit[i] = (uint8_t)(i * 7 & 0x7f);
        txr_proj_init(&pa, a, kit);
        size_t blank = 0;
        uint8_t *buf = malloc(txr_proj_pack_max());
        blank = txr_proj_pack(&pa, buf, txr_proj_pack_max());
        assert(blank > 0 && blank < 320);           // nothing but the kit
        strcpy(pa.kit_name, "Hard 909");
        pa.kit[3] = 99;
        pa.pat = 17; pa.bpm = 128.5f;
        pa.song.chain_on = true; pa.song.chain_len = 3;
        pa.song.chain[0] = 0; pa.song.chain[1] = 17; pa.song.chain[2] = 63;
        pa.song.mute = 0x05; pa.song.solo = 0x40;
        a[17].len[2] = 13; a[17].shuffle = 40;
        a[17].st[0][0].vol = TXR_ON | 100;
        a[17].st[6][63] = (txr_step_t){ TXR_ON | 5, 64, 67, TXR_TIMING(3, -2), 40, 0, 200, 127 };
        a[63].st[3][4].vol = TXR_ON | 127;
        size_t n = txr_proj_pack(&pa, buf, txr_proj_pack_max());
        assert(n > blank && n < blank + 80);
        assert(txr_proj_pack(&pa, buf, n - 1) == 0);    // too small: nothing
        n = txr_proj_pack(&pa, buf, txr_proj_pack_max());
        uint8_t kit0[TXR_KIT_PARAMS] = {0};
        pb.song.pats = b;
        assert(txr_proj_unpack(&pb, buf, n, kit0));
        assert(!strcmp(pb.kit_name, "Hard 909") && !memcmp(pb.kit, pa.kit, TXR_KIT_PARAMS));
        assert(pb.pat == 17 && pb.bpm > 128.49f && pb.bpm < 128.51f);
        assert(pb.song.chain_on && pb.song.chain_len == 3 && pb.song.chain[2] == 63);
        assert(pb.song.mute == 0x05 && pb.song.solo == 0x40);
        assert(!memcmp(a, b, sizeof a));
        assert(!txr_proj_unpack(&pb, (const uint8_t *)"JUNK", 4, kit0));
        // cut short: what's whole is kept, nothing past the end is read
        txr_proj_t pc = { .song.pats = b };
        assert(txr_proj_unpack(&pc, buf, n - 15, kit0));
        assert(pc.song.chain_len == 3 && b[63].st[3][4].vol == 100);
        printf("txr seq: a project packs to %zu bytes (blank %zu)\n", n, blank);
        free(buf);
    }

    printf("test_txr02_seq: OK\n");
    return 0;
}
