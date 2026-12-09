#include <stdlib.h>
// studio_preview.c - render the Studio's real UI code on the host: the
// Studio home page, metroseq, GinTonix and Sloe, through the panel's
// RGB332 conversion.   make -C tools/ui_preview -> build/*.png
#include <math.h>
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>

#include "app.h"
#include "gx_app.h"
#include "harness.h"
#include "lvgl.h"
#include "mod_gintonix.h"
#include "mod_sloe.h"
#include "mod_wavetron.h"
#include "mod_drumster9.h"
#include "mod_seq101.h"
#include "mod_juno.h"
#include "mod_dx7.h"
#include "mod_euclid.h"
#include "mod_plaits.h"
#include "mod_ensemble.h"
#include "mod_txr02.h"
#include "txr_app.h"
#include "s1_app.h"
#include "d9_app.h"
#include "platform/preview_audio.h"
#include "platform/storage.h"
#include "studio_priv.h"
#include "tulip/settings.h"
#include "tulip/touch_cal.h"
#include "ui/ui.h"
#include "ui/ui_common.h"

void preview_ui_create(void);
void preview_set_clock(bool playing, bool armed, bool ext, int ext_bpm_x10);
void preview_set_monitor(const char *t);
void shell_ui_poll(void);

// --- stand-ins for metroseq's platform layer ---------------------------------

pattern_t g_pat;
seq_status_t g_status;
void pat_lock(void) {}
void pat_unlock(void) {}
void pat_store(const pattern_t *src) { g_pat = *src; }
void pat_load(pattern_t *dst) { *dst = g_pat; }
static uint32_t s_swaps;
static bool s_swap_pending;
static pattern_t s_next;
void pat_swap(const pattern_t *p) {
    s_next = *p;
    if (!g_status.playing) {
        g_pat = s_next;
        s_swaps++;
    } else {
        s_swap_pending = true;
    }
}
bool pat_swap_pending(void) { return s_swap_pending; }
bool pat_swap_cancel(void) {
    bool w = s_swap_pending;
    s_swap_pending = false;
    return w;
}
uint32_t pat_swap_count(void) { return s_swaps; }
void pat_swap_poll(void) {}
static int s_swap_at;
int pat_swap_at(void) { return s_swap_at; }
void pat_set_swap_at(int v) { s_swap_at = v; }
const char *pat_swap_at_name(int v) {
    static const char *const N[] = {"BAR", "2 BARS", "4 BARS", "TRK 1 END"};
    return v >= 0 && v < 4 ? N[v] : "?";
}
const char *pat_swap_when(void) { return "next bar"; }
static bool s_cv5;
bool storage_cv_5v(void) { return s_cv5; }
void storage_set_cv_5v(bool on) { s_cv5 = on; }
void cv_dac_set_pitch_max(float v) {}
uint32_t pat_snapshot(pattern_t *d) {
    *d = g_pat;
    return s_swaps;
}
static int s_cur = -1;
int storage_cur_preset(void) { return s_cur; }
void storage_set_cur_preset(int s) { s_cur = s; }
void status_info(const char *msg) {
    snprintf(g_status.info, sizeof g_status.info, "%s", msg);
    g_status.info_seq++;
}
void status_info_get(char *buf, int len, uint32_t *seq) {
    snprintf(buf, len, "%s", g_status.info);
    *seq = g_status.info_seq;
}
bool seq_cmd(seq_cmd_t cmd) {
    if (cmd == CMD_TOGGLE_PLAY) g_status.playing = !g_status.playing;
    return true;
}
void preview_render(float *l, float *r, const studio_block_t *b) {}
static bool s_audio = true;
void preview_set_enabled(bool on) { s_audio = on; }
bool preview_enabled(void) { return s_audio; }
static pattern_t s_presets[NUM_PRESETS];
static bool s_used[NUM_PRESETS];
bool storage_preset_used(int s) { return s_used[s]; }
bool storage_preset_get(int s, pattern_t *o) {
    if (!s_used[s]) return false;
    *o = s_presets[s];
    return true;
}
void storage_preset_save(int s, const pattern_t *p) {
    s_presets[s] = *p;
    s_used[s] = true;
}
int storage_project_count(void) { return 2; }
const char *storage_project_name(int i) { return i ? "Dark Arp" : "Live Set A"; }
bool storage_project_get(int i, pattern_t *o) {
    pattern_default(o);
    return true;
}
int storage_project_save(const char *n, const pattern_t *p) { return 0; }
bool storage_write_pending(void) { return false; }


static const char *const OUTS[2] = {"TRK 1", "TRK 2"};
tmod_t mod_metroseq = {
    .name = "metroseq",
    .title = "METROSEQ",
    .blurb = "Metropolix-style 2-track sequencer: gate + 1 V/oct on the Mabee DACs",
    .role = TMOD_SEQUENCER,
    .flags = TMOD_F_CV | TMOD_F_AUDIO | TMOD_F_CLOCKED,
    .n_note_outs = 2,
    .note_out_names = OUTS,
    .ui_create = ui_create,
    .ui_poll = ui_poll,
};

#define TAB_Y 21

int main(void) {
    pattern_default(&g_pat);
    g_pat.lane_cc[0] = 74;
    storage_preset_save(0, &g_pat);
    storage_preset_save(3, &g_pat);
    storage_preset_save(5, &g_pat);
    preset_init();
    g_status.cv_enabled = true;
    g_status.dac_present[0] = true;
    g_status.cv_ready = true;
    g_status.touch_ready = true;
    g_status.late_count = 4096;
    g_status.late_sum_us = 4096 * 112;
    g_status.late_max_us = 231;

    hx_init();
    hx_poll = shell_ui_poll;
    static const tmod_t *const mods[] = {&mod_metroseq, &mod_gintonix, &mod_sloe, &mod_wavetron,
                                         &mod_drumster9, &mod_seq101, &mod_dx7, &mod_euclid, &mod_juno, &mod_plaits, &mod_ensemble,
                                         &mod_txr02};
    studio_run(mods, 12);
    g_cfg.shown = -1;   // start on the home page
    g_cfg.bpm_x100 = 12400;
    studio_route_set(0, 0, 2);            // TRK 1 -> SLOE
    studio_route_set(0, 1, ROUTE_MIDI_OUT);
    preview_ui_create();
    preview_set_clock(true, false, false, 0);
    hx_pump(300);
    hx_save("studio_0_setup");   // the Studio starts on SETUP, no app picked
    if (getenv("PATCH_COLD")) {   // a project loaded straight after start-up, every app off
        char err[64] = "";
        bool ok = studio_patch_load(getenv("PATCH_COLD"), err, sizeof err);
        hx_pump(200);
        for (int i = 0; i < 12; i++) { studio_show_module(i); hx_pump(30); }
        // and every app's audio for a few seconds, with notes in
        float l[48], r[48];
        studio_block_t b = {.n = 48};
        for (int i = 0; i < studio_module_count(); i++) {
            const tmod_t *m = studio_module(i);
            if (m->note)
                for (int k = 0; k < 3; k++) {
                    tnote_t n = {.type = TN_ON, .src = (uint8_t)k, .key = (uint8_t)k, .vel = 100, .cents = (48 + 7 * k) * 100};
                    m->note(&n);
                }
            if (m->midi) {
                uint8_t on[3] = {0x99, 36, 100}, on2[3] = {0x9A, 36, 100};
                m->midi(on, 3, 0);
                m->midi(on2, 3, 0);
            }
        }
        for (int blk = 0; blk < 44100 * 3 / 48; blk++)
            for (int i = 0; i < studio_module_count(); i++) {
                const tmod_t *m = studio_module(i);
                if (!m->render || !studio_module_started(i)) continue;
                memset(l, 0, sizeof l);
                memset(r, 0, sizeof r);
                m->render(l, r, &b);
            }
        printf("cold patch load: %s %s\n", ok ? "ok" : "FAILED", err);
        return 0;
    }
    // SETUP: ADD on METROSEQ, GINTONIX, SLOE and ENSEMBLE
#define ST_ADD(i) hx_tap(12 + ((i) % 4) * 252 + 122, 100 + ((i) % 12 / 4) * 134 + 101)
    ST_ADD(0);
    ST_ADD(1);
    ST_ADD(2);
    ST_ADD(10);
    hx_pump(600);
    hx_save("studio_0b_setup_picked");
    hx_tap(877, 551);                         // GO TO STUDIO
    hx_pump(600);
    hx_save("studio_1_home");
    hx_tap(705, 81);                          // + ADD / REMOVE APPS
    ST_ADD(5);                                // SEQ101
    ST_ADD(9);                                // PLAITS
    ST_ADD(2);                                // SLOE again: take it out?
    hx_pump(100);
    hx_save("studio_1b_setup_take_out");
    hx_tap(632, 346);                         // KEEP IT
    hx_tap(877, 551);                         // BACK TO STUDIO
    hx_tap(988, 81);                          // page 2
    studio_mix_set_solo(10, true);
    shell_set_open(10, true);                 // (refreshes the page)
    hx_pump(600);
    hx_save("studio_1c_home_page2");
    studio_mix_set_solo(10, false);
    for (int i = 0; i < 9; i++) shell_set_open(i, true);
    hx_tap(988, 81);                          // back to page 1
    hx_pump(300);

    // metroseq (its existing pictures)
    studio_show_module(0);
    hx_pump(50);
    g_status.playing = true;   // playhead LEDs
    g_status.disp_stage[0] = 2;
    g_status.disp_stage[1] = 5;
    g_status.lane_disp[0] = 3;
    status_info("CV ready");
    hx_pump(50);
    hx_tap(SEQ_X0 + 3 * 70 + 30, PAGE_Y + 456 + 22 + 20);   // preset 4: waits for the top
    hx_pump(50);
    hx_save("metroseq_1_seq");
    hx_tap(SEQ_X0 + 3 * COL_W + 50, PAGE_Y + 4 + 14 + 15);   // stage 4 -> detail
    hx_save("metroseq_2_detail");
    hx_tap(512 - 280 + 440 + 50, 300 - 160 + 12 + 20);       // Close
    show_page(1);
    hx_pump(50);
    hx_save("metroseq_3_trk");
    show_page(2);
    hx_pump(50);
    hx_save("metroseq_4_mod");
    show_page(3);
    hx_pump(300);
    hx_save("metroseq_5_set");
    hx_tap(24 + 75, PAGE_Y + 358 + 20);   // SAVE AS...
    hx_save("metroseq_6_save_project");
    hx_tap(232 + 434 + 55, 45 + 102 + 20); // Cancel
    show_page(0);
    preview_set_clock(false, true, true, 1243);   // following MIDI clock, armed
    g_status.playing = false;
    hx_pump(100);
    hx_save("metroseq_9_midi_armed");
    preview_set_clock(true, false, false, 0);
    g_status.playing = true;

    // GinTonix: blue square = next app
    studio_next_app();
    hx_pump(100);
    g_gxs.running = true;
    g_gxs.pat = 0;
    g_gxs.step = 6;
    g_gxs.hit_ms[0] = g_gxs.hit_ms[2] = hx_now_ms();
    g_gxs.load_pct = 11;
    hx_pump(60);
    hx_save("gintonix_1_main");
    hx_touch(267, 184, 1);                    // drag the MOD AMT pot up: focus + value
    hx_touch(267, 150, 1);
    hx_touch(267, 120, 1);
    hx_touch(267, 120, 0);
    hx_pump(100);
    hx_save("gintonix_2_main_edit");
    hx_tap(128 + 62 + 29, 21);                // SEQ
    hx_pump(100);
    hx_save("gintonix_3_seq");
    hx_touch(150 + 5 * 54 + 20, 58 + 22 + 2 * 45 + 18, 1);   // add a trigger: held
    hx_pump(60);
    hx_touch(150 + 5 * 54 + 20, 58 + 22 + 2 * 45 + 18, 0);
    hx_tap(150 + 11 * 54 + 20, 58 + 9);         // LENGTH 12
    hx_pump(100);
    hx_save("gintonix_3b_seq_length");
    hx_tap(150 + 15 * 54 + 20, 58 + 9);         // back to 16
    hx_tap(128 + 2 * 62 + 29, 21);            // MIDI
    preview_set_monitor("ch10 CC74 = 81");
    hx_pump(100);
    hx_save("gintonix_4_midi");
    hx_tap(128 + 3 * 62 + 29, 21);            // TOOLS
    hx_pump(100);
    hx_save("gintonix_5_tools");
    hx_tap(380 + 35, 21);                     // KITS -> picker
    hx_pump(100);
    hx_save("gintonix_6_kits");
    hx_tap(4 + 125, 64 + 27);                 // first kit
    hx_pump(100);
    hx_tap(726 + 33, 21);                     // SAVE...
    hx_pump(100);
    hx_save("gintonix_7_save");
    hx_tap(620 + 75, 118 + 22);               // CANCEL
    hx_tap(128 + 29, 21);                     // MAIN
    hx_pump(100);

    // Sloe
    studio_next_app();
    hx_pump(100);
    hx_save("sloe_1");
    hx_tap(484 + 38, 28);       // SAVE AS
    hx_pump(100);
    hx_save("sloe_2_save_as");
    hx_tap(630 + 80, 110 + 24); // SAVE
    hx_pump(100);
    hx_save("sloe_3_saved");

    // Wavetron: a chord playing, so the displays move. A WAV in its folder
    // (24-bit stereo, 32 cycles) for the browser.
    {
        mkdir("files/wavetron", 0777);
        mkdir("files/wavetron/wavetables", 0777);
        FILE *f = fopen("files/wavetron/wavetables/Demo Growl.wav", "wb");
        int n = 32 * 256;
        uint32_t data = (uint32_t)n * 6, u;
        fwrite("RIFF", 1, 4, f);
        u = 36 + data;
        fwrite(&u, 4, 1, f);
        fwrite("WAVEfmt ", 1, 8, f);
        uint32_t fmt[4] = {16, 1 | 2 << 16, 44100, 44100 * 6};
        uint16_t fmt2[2] = {6, 24};
        fwrite(fmt, 4, 4, f);
        fwrite(fmt2, 2, 2, f);
        fwrite("data", 1, 4, f);
        fwrite(&data, 4, 1, f);
        for (int i = 0; i < n; i++) {
            float c = (float)(i / 256) / 31, ph = (float)(i % 256) / 256;
            int32_t s = (int32_t)(sinf(6.2831853f * ph + c * 3 * sinf(12.566f * ph)) * 0.9f * 8388607);
            uint8_t b[6] = {s & 255, s >> 8 & 255, s >> 16 & 255, s & 255, s >> 8 & 255, s >> 16 & 255};
            fwrite(b, 1, 6, f);
        }
        fclose(f);
    }
    studio_next_app();
    hx_pump(100);
    {
        static const int notes[3] = {48, 55, 60};
        for (int i = 0; i < 3; i++) {
            tnote_t n = {.type = TN_ON, .src = 0x80, .key = (uint8_t)notes[i], .vel = 100,
                         .cents = notes[i] * 100};
            mod_wavetron.note(&n);
        }
        static float l[STUDIO_BLOCK], r[STUDIO_BLOCK];
        studio_block_t b = {.n = STUDIO_BLOCK};
        for (int i = 0; i < 300; i++) mod_wavetron.render(l, r, &b);
    }
    hx_pump(200);
    hx_save("wavetron_1_osc");
    hx_tap(8 + 144 + 98, 60 + 24);   // OSC A's table name
    hx_pump(100);
    hx_save("wavetron_8_tables");
    hx_tap(16 + 180, 60 + 340 + 27);   // LOAD A WAV FROM /files ...
    hx_pump(100);
    hx_save("wavetron_9_files");
    hx_tap(1024 - 80, 60 + 26);        // CANCEL
    static const char *const pages[] = {"wavetron_2_filter", "wavetron_3_mod", "wavetron_4_matrix",
                                        "wavetron_5_voice", "wavetron_6_fx", "wavetron_7_patch"};
    for (int k = 1; k < 7; k++) {
        hx_tap(173 + 70 * k, 28);
        hx_pump(150);
        hx_save(pages[k - 1]);
    }
    hx_tap(173, 28);

    // Drumster9: playing, so the playhead and a pad light
    studio_next_app();
    hx_pump(100);
    g_d9.bus[L_CHAT] = 1;
    g_d9.bus[L_OHAT] = 1;
    g_d9.bus[L_SNARE] = 2;
    g_d9.kit_ovr[L_TOM] = 5;
    g_d9.muted[L_CYMBAL] = 1;
    g_d9s.playing = true;
    g_d9s.step = 6;
    g_d9s.hit_ms[L_KICK] = g_d9s.hit_ms[L_CHAT] = hx_now_ms();
    g_d9s.load_pct = 4;
    g_d9_next = 2;
    g_d9.bank[1].used = 1;
    g_d9.fx[1].rev_level = 0.35f;
    g_d9.fx[1].filter = FT_LPF;
    g_d9.fx[1].freq = 2400;
    g_d9.fx[1].eq_h = 4;
    g_d9_reload++;
    hx_pump(60);
    hx_save("drumster9_1_seq");
    g_d9_next = -1;
    hx_tap(440 + 1 * 64, 28);                 // KITS
    hx_pump(100);
    hx_save("drumster9_2_kits");
    hx_tap(577, 64 + 64 + 21);                // CHANGE the kick
    hx_pump(100);
    hx_save("drumster9_3_samples");
    hx_tap(956, 64 + 28);                     // BACK
    hx_tap(440 + 2 * 64, 28);                 // FX
    hx_pump(100);
    hx_tap(12 + 104 + 49, 64 + 28);           // BUS 1
    hx_pump(100);
    hx_save("drumster9_4_fx");
    hx_tap(440 + 3 * 64, 28);                 // MIX
    g_d9s.peak = 0.5f;
    hx_pump(100);
    hx_save("drumster9_5_mix");
    hx_tap(440 + 4 * 64, 28);                 // SET
    hx_pump(100);
    hx_save("drumster9_6_set");
    hx_tap(440, 28);                          // back to SEQ

    // SEQ101: something like the sketches - a line, held chords, two arps
    {
        memset(g_s1.pat, 0, sizeof g_s1.pat);
        s1_pat_t *a = &g_s1.pat[0][0], *b = &g_s1.pat[1][2], *c = &g_s1.pat[2][2], *d = &g_s1.pat[3][0];
        static const int8_t LINE[16] = {60, -1, -1, 64, -1, -1, -1, 72, -1, -1, -1, 76, -1, 72, 72, -1};
        for (int i = 0; i < 16; i++)
            if (LINE[i] >= 0) s1_step_default(&a->st[i], LINE[i]);
        s1_step_default(&b->st[0], 60), b->st[0].chord = CH_MAJ, b->st[0].len = 8;
        s1_step_default(&c->st[0], 64), c->st[0].chord = CH_MIN7, c->st[0].len = 16;
        s1_step_default(&d->st[0], 48), d->st[0].chord = CH_MAJ, d->st[0].len = 8;
        s1_step_default(&d->st[8], 55), d->st[8].chord = CH_SUS4, d->st[8].len = 8;
        g_s1.lane[1].slot = 2;
        g_s1.lane[2].slot = 2;
        g_s1.lane[3].arp = 1, g_s1.lane[3].arp_mode = ARP_DOWN;
        g_s1.lane[2].arp = 1, g_s1.lane[2].arp_rate = ARP_R8;
        g_s1.lane[1].length = 12;
        static const uint8_t CHAIN[4] = {0, 1, 2, 3};
        memcpy(g_s1.lane[0].chain, CHAIN, 4), g_s1.lane[0].nchain = 4;
        s1_step_default(&g_s1.pat[0][1].st[0], 62);
        s1_step_default(&g_s1.pat[0][2].st[4], 65);
        s1_step_default(&g_s1.pat[0][3].st[8], 67);
        s1_ui_reload();
    }
    studio_show_module(5);
    hx_pump(100);
    hx_tap(66 + 3 * 53 + 25, 64 + 70 + 50);   // pick A's 4th step
    hx_pump(100);
    hx_save("seq101_1_steps");
    hx_tap(462 + 52, 28);                     // PATTERNS
    hx_pump(100);
    hx_save("seq101_2_patterns");
    s1_proj_save("Bass and pads");
    s1_proj_save("Live set A");
    hx_tap(572 + 52, 28);                     // PROJECTS
    hx_pump(100);
    hx_tap(12 + 165, 64 + 44 + 50 + 22);      // the second one
    hx_pump(100);
    hx_save("seq101_4_projects");
    hx_tap(682 + 32, 28);                     // SET
    hx_pump(200);
    hx_save("seq101_3_set");
    hx_tap(372 + 42, 28);                     // back to STEPS

    // DX7: the panel, then the voice browser
    studio_show_module(6);
    hx_pump(100);
    hx_save("dx7_1_panel");
    hx_tap(12 + 136 + 75, 90 + 70 + 24);      // ALL VOICES
    hx_pump(100);
    hx_save("dx7_2_voices");
    hx_tap(1024 - 12 - 60, 57 + 6 + 17);      // CLOSE
    hx_pump(50);
    hx_tap(326 + 116 + 24, 90 + 18);          // algorithm + : 23
    hx_tap(326 + 116 + 24, 90 + 18);          // 24
    hx_pump(50);
    hx_save("dx7_3_algorithm");
    hx_tap(238 + 42, 28);                     // EDIT
    hx_pump(50);
    hx_tap(324 + 2 * 72 + 33, 90 + 17);       // OP 3
    hx_pump(50);
    hx_save("dx7_4_edit");
    hx_tap(150 + 42, 28);                     // back to VOICE

    // EUCLID: the rings, playing; then where the tracks go
    studio_show_module(7);
    hx_pump(50);
    hx_tap(486 + 85, 90 + 2 * 37 + 16);       // track 3
    hx_pump(50);
    hx_save("euclid_1_rings");
    hx_tap(626 + 55, 28);                     // SETTINGS
    hx_pump(50);
    hx_save("euclid_2_settings");
    hx_tap(742 + 55, 28);                     // PROJECTS
    hx_pump(50);
    hx_save("euclid_3_projects");
    hx_tap(520 + 50, 28);                     // RINGS

    // JUNO-6: the panel, then the patch browser
    studio_show_module(8);
    hx_pump(100);
    hx_save("juno_1_panel");
    hx_tap(524 + 136 + 75, 322 + 70 + 24);    // ALL PATCHES
    hx_pump(100);
    hx_save("juno_2_patches");
    hx_tap(12 + 125 + 60, 57 + 48 + 47 + 21); // A22 Organ II
    hx_pump(100);
    hx_tap(1024 - 12 - 60, 57 + 6 + 17);      // CLOSE
    hx_pump(100);
    hx_save("juno_3_panel_a22");

    // PLAITS: the panel, then MODAL with a note played
    studio_show_module(9);
    hx_pump(100);
    hx_save("plaits_1_panel");
    hx_tap(12 + 4 * 126 + 60, 88 + 44 + 19);  // MODAL
    hx_tap(12 + 30, 470 + 60);                // C3
    hx_pump(100);
    hx_save("plaits_2_modal");
    hx_tap(198 + 36, 28);                     // FILTER
    hx_tap(12 + 2 * 84 + 39, 57 + 29 + 18);   // LP24
    hx_pump(100);
    hx_save("plaits_3_filter");
    hx_tap(274 + 28, 28);                     // MOD
    hx_tap(172 + 18, 57 + 171 + 18);          // slot 1: LFO 1 ...
    hx_tap(400 + 18, 57 + 171 + 18);          // ... -> MORPH
    hx_tap(172 + 18, 57 + 171 + 37 + 18);     // slot 2: MOD ENV (LFO 1, LFO 2, MOD ENV)
    hx_tap(172 + 18, 57 + 171 + 37 + 18);
    hx_tap(172 + 18, 57 + 171 + 37 + 18);
    for (int i = 0; i < 4; i++) hx_tap(400 + 18, 57 + 171 + 37 + 18);   // -> CUTOFF
    hx_pump(100);
    hx_save("plaits_4_mod");
    hx_tap(128 + 33, 28);                     // PANEL

    // ENSEMBLE: its three pages, with a chord playing
    studio_show_module(10);
    hx_pump(100);
    hx_tap(12 + 30, 326 + 200);               // C3
    hx_pump(50);
    hx_save("ensemble_1_osc");
    hx_tap(186 + 64 + 30, 28);                // MOD
    hx_pump(50);
    hx_save("ensemble_2_mod");
    hx_tap(186 + 128 + 46, 28);               // AMP / FX
    hx_pump(50);
    hx_save("ensemble_3_amp");
    hx_tap(186 + 30, 28);                     // OSC

    // TXR 02: a beat in A1, a step picked with a lock, the chain, playing
    studio_show_module(11);
    hx_pump(100);
    {
        txr_pat_t *a = &g_txr.song.pats[0];
        static const char *const rows[TXR_TRACKS] = {"x...x...x...x..x", "......x.......x.", "...........x....",
                                                     "....x.......x...", "x...............", "x.x.x.x.x.x.x.x.",
                                                     "...x.......x...."};
        for (int t = 0; t < TXR_TRACKS; t++)
            for (int s = 0; s < 16; s++)
                if (rows[t][s] == 'x') a->st[t][s].vol = TXR_ON | (s % 4 ? 80 : 120);
        a->st[3][12].p1 = 9;     // a lock on the snare (some kit parameter)
        a->st[3][12].timing = TXR_TIMING(2, 0);
        a->len[4] = 12;
        g_txr.song.pats[1].st[0][0].vol = TXR_ON | 100;
        g_txr.song.pats[17].st[0][0].vol = TXR_ON | 100;
        g_txr.song.chain[0] = 0, g_txr.song.chain[1] = 0, g_txr.song.chain[2] = 1, g_txr.song.chain[3] = 17;
        g_txr.song.chain_len = 4;
        g_txr.song.chain_on = true;
        g_txr.song.mute = 1u << 4;
        g_txr_reload++;
    }
    hx_pump(60);
    hx_tap(410 + 2 * 88 + 41, 28);            // SEQ
    hx_tap(172 + 12 * 52 + 6 + 20, 64 + 58 + 3 * 40 + 17);   // the snare's step 13: picked
    g_txrs.playing = true;
    g_txrs.chain_pos = 1;
    for (int t = 0; t < TXR_TRACKS; t++) g_txrs.step[t] = 6;
    g_txrs.hit_ms[0] = hx_now_ms();
    g_txrs.load_pct = 23;
    g_txr_next = 2;
    hx_pump(100);
    hx_save("txr02_1_seq");
    g_txr_next = -1;
    g_txrs.playing = false;
    for (int t = 0; t < TXR_TRACKS; t++) g_txrs.step[t] = -1;
    hx_tap(410 + 45, 28);                     // SOUND: DRUM 1's OSC
    hx_pump(100);
    hx_save("txr02_2_sound");
    hx_tap(8 + 3 * 144 + 60, 64 + 24);        // SNARE
    hx_tap(8 + 6 * 126 + 60, 64 + 72);        // LFO
    hx_pump(100);
    hx_save("txr02_3_snare_lfo");
    hx_tap(8 + 6 * 144 + 60, 64 + 24);        // FX
    hx_pump(100);
    hx_save("txr02_4_fx");
    hx_tap(410 + 88 + 41, 28);                // KIT: a kit of your own, then a factory one
    txr_ukit_save("Warehouse");
    txr_ukit_save("Night Bus");
    hx_tap(12 + 162 + 78, 64 + 40 + 20);      // Deep
    hx_pump(100);
    hx_save("txr02_6_kit");
    hx_tap(410 + 3 * 88 + 41, 28);            // PROJECT
    hx_pump(100);
    hx_save("txr02_5_project");
    hx_tap(410 + 2 * 88 + 41, 28);            // back to SEQ

    // a Studio patch: SAVE AS... with its keyboard, then it's in the list
    studio_show_home();
    hx_pump(100);
    hx_tap(612 + 60, 448 + 20);
    hx_pump(100);
    hx_save("studio_2_save_patch");
    hx_tap(630 + 80, 110 + 24);
    hx_pump(100);
    hx_save("studio_3_patch_saved");
    {
        char err[64] = "";
        bool ok = studio_patch_save("ALL APPS") && studio_patch_load("ALL APPS", err, sizeof err);
        const char *extra = getenv("PATCH");   // a user's project, copied into files/studio/patches
        if (extra) {
            ok = studio_patch_load(extra, err, sizeof err);
            hx_pump(100);
            for (int i = 0; i < 12; i++) { studio_show_module(i); hx_pump(30); }
        }
        hx_pump(100);
        printf("patch load: %s %s\n", ok ? "ok" : "FAILED", err);
    }
    return 0;
}
