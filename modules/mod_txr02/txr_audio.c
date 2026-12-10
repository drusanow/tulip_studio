// txr_audio.c - TXR 02's audio task side: the player on the master clock,
// the engine, and the work the UI and MIDI send it.
//
// The engine's queue has one writer: this file, on the audio task. The UI and
// MIDI hand their work over through a FreeRTOS queue that render() empties.
//
// SPDX-License-Identifier: GPL-3.0-only
#include <string.h>

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "txr_app.h"

enum { CMD_PARAM, CMD_HIT };
typedef struct {
    uint8_t type, a, b;
} cmd_t;

static QueueHandle_t s_cmdq;
static txr_player_t *s_pl;      // PSRAM: its hit queue is 8 KB
static volatile bool s_reseq = true, s_hold, s_running;   // s_running: in the player
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

void txr_audio_init(void) {
    s_cmdq = xQueueCreate(512, sizeof(cmd_t));   // a whole kit and then some
    s_pl = heap_caps_calloc(1, sizeof *s_pl, MALLOC_CAP_SPIRAM);
}

void txr_send_param(uint8_t idx, uint8_t val) {
    cmd_t c = {CMD_PARAM, idx, val};
    if (s_cmdq) xQueueSend(s_cmdq, &c, 0);
}

void txr_send_kit(void) {
    for (int i = 0; i < TXR_KIT_PARAMS; i++) txr_send_param((uint8_t)i, g_txr.kit[i]);
}

void txr_trigger(int track, uint8_t vel) {
    cmd_t c = {CMD_HIT, (uint8_t)track, vel ? vel : 1};
    if (s_cmdq && track >= 0 && track < TXR_TRACKS) xQueueSend(s_cmdq, &c, 0);
}

void txr_hold(bool on) {
    taskENTER_CRITICAL(&s_mux);
    s_hold = on;
    if (!on) s_reseq = true;
    taskEXIT_CRITICAL(&s_mux);
    // the UI waits (a block at most) for a player run already under way
    while (on && s_running) vTaskDelay(1);
}

void txr_audio_enable(bool on) {
    // closed in Studio: don't play the steps missed meanwhile when reopened
    if (!on) s_reseq = true;
}

void txr_audio_render(float *l, float *r, const studio_block_t *b) {
    if (!g_txrs.ok || !s_pl) return;
    const int64_t c0 = studio_now_us();
    const uint32_t base = txr_engine_frame();

    // the UI's and MIDI's work: a kit load goes over a few blocks
    cmd_t c;
    for (int k = 0; k < 96 && s_cmdq && xQueueReceive(s_cmdq, &c, 0) == pdTRUE; k++) {
        if (c.type == CMD_PARAM) {
            txr_engine_param(c.a, c.b);
        } else {
            const txr_hit_t h = {c.a, c.b, 60, TXR_NO_LOCK, 0, TXR_NO_LOCK, 0, false, 0};
            txr_engine_trigger(&h);
            g_txrs.hit_ms[c.a] = (uint32_t)(c0 / 1000);
        }
    }

    tclock_tl_t tl;
    studio_timeline(&tl);
    txr_engine_set_bpm(studio_bpm_x100() / 100.0f);
    const int64_t t_end = studio_time_at(b, b->n);
    txr_seq_hit_t hits[64];
    uint32_t sw = 0;
    int nh = 0;
    taskENTER_CRITICAL(&s_mux);
    const bool hold = s_hold, reseq = !hold && s_reseq;
    if (reseq) s_reseq = false;
    s_running = !hold;
    taskEXIT_CRITICAL(&s_mux);
    if (reseq) txr_player_init(s_pl, g_txr.pat);
    if (!hold) {
        nh = txr_player_run(s_pl, &g_txr.song, &tl, tclock_tl_pos(&tl, t_end - 1), &g_txr_next, &sw,
                            hits, 64);
        if (sw) {
            g_txr.pat = s_pl->pat;
            g_txrs.swaps += sw;
        }
        s_running = false;
    }
    for (int i = 0; i < nh; i++) {
        const txr_seq_hit_t *s = &hits[i];
        const int64_t tg = tclock_tl_time(&tl, s->pos);
        int fr = studio_frame_at(b, tg);
        if (fr < 0) fr = 0;   // late (the first beat after a MIDI Start)
        if (fr >= b->n) fr = b->n - 1;
        // one engine block later than asked, so a hit is never late for the
        // block worked out already
        const txr_hit_t h = {s->track, s->vel, s->note, s->p1, s->v1, s->p2, s->v2, true,
                             base + (uint32_t)fr + TXR_ENGINE_BLOCK};
        txr_engine_trigger(&h);
        g_txrs.hit_ms[s->track] = (uint32_t)(tg / 1000);
    }
    txr_engine_render(l, r, b->n);

    g_txrs.playing = tl.running;
    for (int t = 0; t < TXR_TRACKS; t++) g_txrs.step[t] = tl.running && !hold ? s_pl->cur[t] : -1;
    g_txrs.chain_pos = s_pl->chain_pos;
    const int64_t c1 = studio_now_us();
    static float load;
    load += ((float)(c1 - c0) * (100.0f * STUDIO_SR / 1e6f / STUDIO_BLOCK) - load) * 0.02f;
    g_txrs.load_pct = (int)(load + 0.5f);
}
