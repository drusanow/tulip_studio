/*
 * TXR 02: the SOUND page's parameters. Pure C.
 *
 * The pages follow the LXR-02's menu (OSC AMP MOD FM TRANSIENT FILTER LFO
 * MIX); the labels and value names here are this app's own.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "txr_params.h"
#include <stdio.h>
#include <string.h>
#include "menu/modTargets.h"     // Parameters.h, modTargets[]

const char *const txr_voice_names[TXR_UI_VOICES] = {
    "DRUM 1", "DRUM 2", "DRUM 3", "SNARE", "CYMBAL", "HIHAT", "FX" };
const char *const txr_track_names[7] = {
    "DRUM 1", "DRUM 2", "DRUM 3", "SNARE", "CYMBAL", "CL HAT", "OP HAT" };
const char *const txr_page_names[TXR_PAGES] = {
    "OSC", "AMP", "MOD", "FM", "TRANS", "FILTER", "LFO", "MIX" };

/* ---- value lists ------------------------------------------------------ */

static const char *const m_wave[]   = { "Sine", "Triangle", "Saw", "Square", "Noise", "PWM" };
static const char *const m_trans[]  = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10",
                                        "11", "12" };
static const char *const m_filter[] = { "Low pass", "High pass", "Band pass", "Band pass 2",
                                        "Notch", "Peak", "Low pass 2", "Off" };
static const char *const m_lfow[]   = { "Sine", "Triangle", "Saw up", "Saw down", "Square",
                                        "Random", "Exp up", "Exp down" };
static const char *const m_sync[]   = { "Free", "4 bars", "2 bars", "1 bar", "1/2", "1/3",
                                        "1/4", "1/6", "1/8", "1/12", "1/16", "1/32" };
static const char *const m_retrig[] = { "Off", "Drum 1", "Drum 2", "Drum 3", "Snare",
                                        "Cymbal", "Hihat" };
static const char *const m_mixfm[]  = { "FM", "Mix" };
static const char *const m_out[]    = { "Stereo 1", "Stereo 2", "Left 1", "Right 1",
                                        "Left 2", "Right 2", "FX" };
static const char *const m_fx[]     = { "Off", "Drive", "Ring mod", "Compressor", "Delay" };
static const char *const m_dist[]   = { "Tube", "Fold", "Clip" };
static const char *const m_ratio[]  = { "1:1", "2:1", "3:1", "4:1", "6:1", "8:1" };
static const char *const m_delay[]  = { "Delay", "Ping pong" };

#define N(a) (int)(sizeof(a) / sizeof((a)[0]))
static const struct { const char *const *v; int n; } menus[M_COUNT] = {
    [M_WAVE] = { m_wave, N(m_wave) },       [M_TRANS] = { m_trans, N(m_trans) },
    [M_FILTER] = { m_filter, N(m_filter) }, [M_LFOWAVE] = { m_lfow, N(m_lfow) },
    [M_SYNC] = { m_sync, N(m_sync) },       [M_RETRIG] = { m_retrig, N(m_retrig) },
    [M_MIXFM] = { m_mixfm, N(m_mixfm) },    [M_OUT] = { m_out, N(m_out) },
    [M_OUTFX] = { m_out, N(m_out) - 1 },    [M_FX] = { m_fx, N(m_fx) },
    [M_DIST] = { m_dist, N(m_dist) },       [M_RATIO] = { m_ratio, N(m_ratio) },
    [M_DELAY] = { m_delay, N(m_delay) },
};

int txr_menu_count(int menu) { return (menu >= 0 && menu < M_COUNT) ? menus[menu].n : 0; }

const char *txr_menu_name(int menu, int v)
{
    if (menu < 0 || menu >= M_COUNT || v < 0) return "?";
    if (v >= menus[menu].n) v = menus[menu].n - 1;
    return menus[menu].v[v];
}

/* ---- every kit parameter: how it shows, and a short name -------------- */

#define IN(i, a, n) ((i) >= (a) && (i) < (a) + (n))

static void classify(uint8_t i, txr_pdef_t *d)
{
    d->idx = i; d->kind = PK_NUM; d->menu = 0; d->label = "?";
    if (i == PAR_OSC_WAVE_DRUM1 || i == PAR_OSC_WAVE_DRUM2 || i == PAR_OSC_WAVE_DRUM3 ||
        i == PAR_OSC_WAVE_SNARE || i == PAR_WAVE1_CYM || i == PAR_WAVE1_HH) {
        d->kind = PK_MENU; d->menu = M_WAVE; d->label = "Wave";
    } else if (IN(i, PAR_COARSE1, 12)) {
        d->kind = (i - PAR_COARSE1) & 1 ? PK_PM63 : PK_PM60;
        d->label = (i - PAR_COARSE1) & 1 ? "Fine" : "Coarse";
    } else if (IN(i, PAR_MOD_WAVE_DRUM1, 3)) {
        d->kind = PK_MENU; d->menu = M_WAVE; d->label = "FM wave";
    } else if (i == PAR_WAVE2_CYM || i == PAR_WAVE2_HH) {
        d->kind = PK_MENU; d->menu = M_WAVE; d->label = "Mod 1 wave";
    } else if (i == PAR_WAVE3_CYM || i == PAR_WAVE3_HH) {
        d->kind = PK_MENU; d->menu = M_WAVE; d->label = "Mod 2 wave";
    } else if (i == PAR_NOISE_FREQ1) d->label = "Noise freq";
    else if (i == PAR_MIX1) d->label = "Noise mix";
    else if (i == PAR_MOD_OSC_F1_CYM || i == PAR_MOD_OSC_F1) { d->kind = PK_PM60; d->label = "Mod 1 freq"; }
    else if (i == PAR_MOD_OSC_F2_CYM || i == PAR_MOD_OSC_F2) { d->kind = PK_PM60; d->label = "Mod 2 freq"; }
    else if (i == PAR_MOD_OSC_GAIN1_CYM || i == PAR_MOD_OSC_GAIN1) d->label = "Mod 1 gain";
    else if (i == PAR_MOD_OSC_GAIN2_CYM || i == PAR_MOD_OSC_GAIN2) d->label = "Mod 2 gain";
    else if (IN(i, PAR_FILTER_FREQ_1, 6)) d->label = "Cutoff";
    else if (IN(i, PAR_RESO_1, 6)) d->label = "Resonance";
    else if (IN(i, PAR_VELOA1, 10)) d->label = (i - PAR_VELOA1) & 1 ? "Decay" : "Attack";
    else if (i == PAR_VELOA6) d->label = "Attack";
    else if (i == PAR_VELOD6_CLOSED) d->label = "Closed decay";
    else if (i == PAR_VELOD6_OPEN) d->label = "Open decay";
    else if (IN(i, PAR_VOL_SLOPE1, 6)) d->label = "Decay shape";
    else if (i == PAR_REPEAT4 || i == PAR_REPEAT5) d->label = "Repeat";
    else if (IN(i, PAR_MOD_EG1, 4)) d->label = "Pitch decay";
    else if (IN(i, PAR_MODAMNT1, 4)) d->label = "Pitch amount";
    else if (IN(i, PAR_PITCH_SLOPE1, 4)) d->label = "Pitch shape";
    else if (IN(i, PAR_FMAMNT1, 6)) {
        d->kind = (i - PAR_FMAMNT1) & 1 ? PK_PM60 : PK_NUM;
        d->label = (i - PAR_FMAMNT1) & 1 ? "FM freq" : "FM amount";
    } else if (IN(i, PAR_VOL1, 6)) d->label = "Volume";
    else if (i == PAR_PAN1 || i == PAR_PAN2 || i == PAR_PAN3 || IN(i, PAR_PAN4, 3)) {
        d->kind = PK_PM63; d->label = "Pan";
    } else if (IN(i, PAR_DRIVE1, 6)) d->label = "Drive";
    else if (IN(i, PAR_VOICE_DECIMATION1, 6)) d->label = "Sample rate";
    else if (i == PAR_VOICE_DECIMATION_ALL) d->label = "All rate";
    else if (IN(i, PAR_FREQ_LFO1, 6)) d->label = "LFO rate";
    else if (IN(i, PAR_AMOUNT_LFO1, 6)) d->label = "LFO amount";
    else if (IN(i, PAR_FILTER_DRIVE_1, 6)) d->label = "Filter drive";
    else if (IN(i, PAR_MIX_MOD_1, 3)) { d->kind = PK_MENU; d->menu = M_MIXFM; d->label = "FM mode"; }
    else if (IN(i, PAR_VOLUME_MOD_ON_OFF1, 6)) { d->kind = PK_ONOFF; d->label = "Vel > volume"; }
    else if (IN(i, PAR_VELO_MOD_AMT_1, 6)) d->label = "Vel amount";
    else if (IN(i, PAR_VEL_DEST_1, 6)) { d->kind = PK_VELDEST; d->label = "Vel target"; }
    else if (IN(i, PAR_WAVE_LFO1, 6)) { d->kind = PK_MENU; d->menu = M_LFOWAVE; d->label = "LFO wave"; }
    else if (IN(i, PAR_VOICE_LFO1, 6)) { d->kind = PK_VOICE; d->label = "LFO voice"; }
    else if (IN(i, PAR_TARGET_LFO1, 6)) { d->kind = PK_LFODEST; d->label = "LFO target"; }
    else if (IN(i, PAR_RETRIGGER_LFO1, 6)) { d->kind = PK_MENU; d->menu = M_RETRIG; d->label = "LFO retrig"; }
    else if (IN(i, PAR_SYNC_LFO1, 6)) { d->kind = PK_MENU; d->menu = M_SYNC; d->label = "LFO sync"; }
    else if (IN(i, PAR_OFFSET_LFO1, 6)) d->label = "LFO phase";
    else if (IN(i, PAR_FILTER_TYPE_1, 6)) { d->kind = PK_MENU; d->menu = M_FILTER; d->label = "Filter"; }
    else if (IN(i, PAR_TRANS1_VOL, 6)) d->label = "Click level";
    else if (IN(i, PAR_TRANS1_WAVE, 6)) { d->kind = PK_MENU; d->menu = M_TRANS; d->label = "Click sample"; }
    else if (IN(i, PAR_TRANS1_FREQ, 6)) d->label = "Click pitch";
    else if (IN(i, PAR_AUDIO_OUT1, 6)) { d->kind = PK_MENU; d->menu = M_OUT; d->label = "Output"; }
    else if (IN(i, PAR_PWM_1, 6)) d->label = "Pulse width";
    else if (i == PAR_FX_TYPE) { d->kind = PK_MENU; d->menu = M_FX; d->label = "Effect"; }
    else if (i == PAR_FX_ROUTING) { d->kind = PK_MENU; d->menu = M_OUTFX; d->label = "FX output"; }
    else if (i == PAR_FX_DRY_WET) { d->kind = PK_PCT; d->label = "Dry / wet"; }
    else if (i == PAR_FX_DIST_TYPE) { d->kind = PK_MENU; d->menu = M_DIST; d->label = "Drive type"; }
    else if (i == PAR_FX_RATIO) { d->kind = PK_MENU; d->menu = M_RATIO; d->label = "Ratio"; }
    else if (i == PAR_FX_WAVE) { d->kind = PK_MENU; d->menu = M_WAVE; d->label = "Ring wave"; }
    else if (i == PAR_FX_DELAY_TYPE) { d->kind = PK_MENU; d->menu = M_DELAY; d->label = "Delay type"; }
    else if (IN(i, PAR_FX_P1, 4)) {
        static const char *const p[4] = { "FX 1", "FX 2", "FX 3", "FX 4" };
        d->label = p[i - PAR_FX_P1];
    }
}

void txr_param_def(uint8_t idx, txr_pdef_t *d) { classify(idx, d); }

int txr_param_redraws(uint8_t idx)
{
    return idx == PAR_FX_TYPE || IN(idx, PAR_VOICE_LFO1, 6);
}

int txr_param_lfo_target(uint8_t idx)
{
    return IN(idx, PAR_VOICE_LFO1, 6) ? PAR_TARGET_LFO1 + (idx - PAR_VOICE_LFO1) : -1;
}

const char *txr_param_name(uint8_t idx)
{
    txr_pdef_t d;
    classify(idx, &d);
    return d.label;
}

/* ---- pages ------------------------------------------------------------ */

#define X 0     // an empty slot (PAR_NONE is never on a page)
static const uint8_t pan_idx[6]  = { PAR_PAN1, PAR_PAN2, PAR_PAN3, PAR_PAN4, PAR_PAN5, PAR_PAN6 };
static const uint8_t wave_idx[6] = { PAR_OSC_WAVE_DRUM1, PAR_OSC_WAVE_DRUM2, PAR_OSC_WAVE_DRUM3,
                                     PAR_OSC_WAVE_SNARE, PAR_WAVE1_CYM, PAR_WAVE1_HH };

static int page_idx(int v, int pg, uint8_t o[TXR_PAGE_PARAMS])
{
    memset(o, X, TXR_PAGE_PARAMS);
    const int n = v < 3 ? v : 0;    // drum number
    switch (pg) {
    case 0:     // OSC
        o[0] = PAR_COARSE1 + 2 * v; o[1] = PAR_FINE1 + 2 * v; o[2] = wave_idx[v];
        o[3] = PAR_PWM_1 + v;
        if (v == 3) { o[4] = PAR_NOISE_FREQ1; o[5] = PAR_MIX1; }
        return 1;
    case 1:     // AMP
        if (v == 5) {
            o[0] = PAR_VELOA6; o[1] = PAR_VELOD6_CLOSED; o[2] = PAR_VELOD6_OPEN;
            o[3] = PAR_VOL_SLOPE6;
        } else {
            o[0] = PAR_VELOA1 + 2 * v; o[1] = PAR_VELOD1 + 2 * v; o[2] = PAR_VOL_SLOPE1 + v;
            if (v == 3) o[3] = PAR_REPEAT4;
            if (v == 4) o[3] = PAR_REPEAT5;
        }
        return 1;
    case 2: {   // MOD: pitch envelope (drums, snare) and velocity
        int k = 0;
        if (v < 4) {
            o[k++] = PAR_MOD_EG1 + v; o[k++] = PAR_MODAMNT1 + v; o[k++] = PAR_PITCH_SLOPE1 + v;
            k = 4;
        }
        o[k++] = PAR_VEL_DEST_1 + v; o[k++] = PAR_VELO_MOD_AMT_1 + v;
        o[k++] = PAR_VOLUME_MOD_ON_OFF1 + v;
        return 1;
    }
    case 3:     // FM
        if (v < 3) {
            o[0] = PAR_FMAMNT1 + 2 * n; o[1] = PAR_FM_FREQ1 + 2 * n;
            o[2] = PAR_MOD_WAVE_DRUM1 + n; o[3] = PAR_MIX_MOD_1 + n;
            return 1;
        }
        if (v == 3) return 0;
        if (v == 4) {
            o[0] = PAR_MOD_OSC_F1_CYM; o[1] = PAR_MOD_OSC_GAIN1_CYM; o[2] = PAR_WAVE2_CYM;
            o[4] = PAR_MOD_OSC_F2_CYM; o[5] = PAR_MOD_OSC_GAIN2_CYM; o[6] = PAR_WAVE3_CYM;
        } else {
            o[0] = PAR_MOD_OSC_F1; o[1] = PAR_MOD_OSC_GAIN1; o[2] = PAR_WAVE2_HH;
            o[4] = PAR_MOD_OSC_F2; o[5] = PAR_MOD_OSC_GAIN2; o[6] = PAR_WAVE3_HH;
        }
        return 1;
    case 4:     // TRANSIENT
        o[0] = PAR_TRANS1_WAVE + v; o[1] = PAR_TRANS1_VOL + v; o[2] = PAR_TRANS1_FREQ + v;
        return 1;
    case 5:     // FILTER
        o[0] = PAR_FILTER_FREQ_1 + v; o[1] = PAR_RESO_1 + v; o[2] = PAR_FILTER_TYPE_1 + v;
        o[3] = PAR_FILTER_DRIVE_1 + v;
        return 1;
    case 6:     // LFO
        o[0] = PAR_WAVE_LFO1 + v; o[1] = PAR_FREQ_LFO1 + v; o[2] = PAR_SYNC_LFO1 + v;
        o[3] = PAR_AMOUNT_LFO1 + v; o[4] = PAR_VOICE_LFO1 + v; o[5] = PAR_TARGET_LFO1 + v;
        o[6] = PAR_RETRIGGER_LFO1 + v; o[7] = PAR_OFFSET_LFO1 + v;
        return 1;
    case 7:     // MIX
        o[0] = PAR_VOL1 + v; o[1] = pan_idx[v]; o[2] = PAR_DRIVE1 + v;
        o[3] = PAR_VOICE_DECIMATION1 + v; o[4] = PAR_AUDIO_OUT1 + v;
        return 1;
    }
    return 0;
}

static void fx_page(const uint8_t *kit, txr_page_t *pg)
{
    static const char *const lab[5][4] = {
        { NULL, NULL, NULL, NULL },
        { "Drive", "Colour", "Tone", "Level" },
        { "Freq", NULL, NULL, NULL },
        { "Attack", "Release", "Threshold", "Gain" },
        { "Time", "Range", "Tone", "Feedback" },
    };
    int t = kit ? kit[PAR_FX_TYPE] : 0;
    if (t > 4) t = 4;
    pg->name = "FX";
    classify(PAR_FX_TYPE, &pg->p[0]);
    classify(PAR_FX_ROUTING, &pg->p[1]);
    classify(PAR_FX_DRY_WET, &pg->p[2]);
    const uint8_t extra = t == 1 ? PAR_FX_DIST_TYPE : t == 2 ? PAR_FX_WAVE :
                          t == 3 ? PAR_FX_RATIO : t == 4 ? PAR_FX_DELAY_TYPE : 0;
    if (extra) classify(extra, &pg->p[3]);
    for (int k = 0; k < 4; k++)
        if (lab[t][k]) { classify(PAR_FX_P1 + k, &pg->p[4 + k]); pg->p[4 + k].label = lab[t][k]; }
}

const txr_page_t *txr_page(int voice, int page, const uint8_t *kit)
{
    static txr_page_t pg;
    memset(&pg, 0, sizeof pg);
    if (voice == 6) {
        if (page != 0) return &pg;
        fx_page(kit, &pg);
        return &pg;
    }
    if (voice < 0 || voice > 5 || page < 0 || page >= TXR_PAGES) return &pg;
    uint8_t o[TXR_PAGE_PARAMS];
    if (!page_idx(voice, page, o)) return &pg;
    pg.name = txr_page_names[page];
    for (int k = 0; k < TXR_PAGE_PARAMS; k++)
        if (o[k] != X) classify(o[k], &pg.p[k]);
    return &pg;
}

/* ---- values ----------------------------------------------------------- */

static int lfo_voice(const txr_pdef_t *d, const uint8_t *kit)
{
    int v = kit[PAR_VOICE_LFO1 + (d->idx - PAR_TARGET_LFO1)];
    return (v < 1 || v > 6) ? 0 : v - 1;
}

/* A parameter's raw values as slider positions 0..steps-1. */
static int values(const txr_pdef_t *d, const uint8_t *kit, uint8_t *t, int max)
{
    switch (d->kind) {
    case PK_VELDEST: return txr_targets(d->idx - PAR_VEL_DEST_1, t, max);
    case PK_LFODEST: return txr_targets(lfo_voice(d, kit), t, max);
    default:         return 0;
    }
}

int txr_param_steps(const txr_pdef_t *d, const uint8_t *kit)
{
    uint8_t t[64];
    switch (d->kind) {
    case PK_NONE:   return 0;
    case PK_MENU:   return txr_menu_count(d->menu);
    case PK_ONOFF:  return 2;
    case PK_VOICE:  return 6;
    case PK_PCT:    return 101;
    case PK_VELDEST:
    case PK_LFODEST: return values(d, kit, t, 64);
    default:        return 128;
    }
}

int txr_param_pos(const txr_pdef_t *d, const uint8_t *kit)
{
    const int v = kit[d->idx];
    uint8_t t[64];
    const int n = values(d, kit, t, 64);
    if (n) {
        for (int k = 0; k < n; k++) if (t[k] == v) return k;
        return 0;
    }
    if (d->kind == PK_VOICE) return (v < 1 || v > 6) ? 0 : v - 1;
    const int s = txr_param_steps(d, kit);
    return v >= s ? s - 1 : v;
}

uint8_t txr_param_value_at(const txr_pdef_t *d, const uint8_t *kit, int pos)
{
    uint8_t t[64];
    const int n = values(d, kit, t, 64);
    if (pos < 0) pos = 0;
    if (n) return t[pos >= n ? n - 1 : pos];
    if (d->kind == PK_VOICE) return (uint8_t)(1 + (pos > 5 ? 5 : pos));
    const int s = txr_param_steps(d, kit);
    return (uint8_t)(pos >= s ? s - 1 : pos);
}

void txr_param_text(const txr_pdef_t *d, const uint8_t *kit, char *buf, int n)
{
    const int v = kit[d->idx];
    switch (d->kind) {
    case PK_NONE:  buf[0] = 0; break;
    case PK_MENU:  snprintf(buf, n, "%s", txr_menu_name(d->menu, v)); break;
    case PK_ONOFF: snprintf(buf, n, "%s", v ? "On" : "Off"); break;
    case PK_VOICE: snprintf(buf, n, "%s", txr_menu_name(M_RETRIG, v < 1 || v > 6 ? 1 : v)); break;
    case PK_PM60:  snprintf(buf, n, "%+d", v - 60); break;
    case PK_PM63:  snprintf(buf, n, "%+d", v - 63); break;
    case PK_PCT:   snprintf(buf, n, "%d%%", v); break;
    case PK_VELDEST:
    case PK_LFODEST: snprintf(buf, n, "%s", txr_target_name((uint8_t)v)); break;
    default:       snprintf(buf, n, "%d", v); break;
    }
}

/* ---- mod targets and locks -------------------------------------------- */

int txr_targets(int voice, uint8_t *out, int max)
{
    int k = 0;
    if (max < 1) return 0;
    out[k++] = 0;
    if (voice < 0 || voice > 5) return k;
    const int nmt = getNumModTargets();
    for (int i = modTargetVoiceOffsets[voice].start;
         i <= modTargetVoiceOffsets[voice].end && i < nmt && k < max; i++)
        out[k++] = (uint8_t)i;
    return k;
}

const char *txr_target_name(uint8_t mt)
{
    if (mt == 0 || mt >= getNumModTargets()) return "Off";
    return txr_param_name((uint8_t)modTargets[mt].param);
}

int txr_lock_params(int track, uint8_t *out, int max)
{
    const int voice = track > 5 ? 5 : track;
    uint8_t t[64];
    const int n = txr_targets(voice, t, 64);
    int k = 0;
    for (int i = 1; i < n && k < max; i++) {
        const uint16_t p = modTargets[t[i]].param;
        if (p == PAR_NONE || p >= END_OF_SOUND_PARAMETERS) continue;
        txr_pdef_t d;
        classify((uint8_t)p, &d);
        // the mod routing isn't a sound to lock
        if (d.kind == PK_VELDEST || d.kind == PK_LFODEST || d.kind == PK_VOICE) continue;
        out[k++] = (uint8_t)p;
    }
    if (k < max) out[k++] = PAR_VOICE_DECIMATION_ALL;
    return k;
}
