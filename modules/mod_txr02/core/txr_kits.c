/*
 * TXR 02: the factory kits and kit files. See txr_kits.h.
 *
 * Each factory kit is the init kit with some values changed. The values are
 * the kit's raw ones (0..127, menus from 0), as the SOUND page shows them:
 * a coarse tune is 60 + the shown value, a click pitch of 25 is the sample's
 * own, a filter type is 0 low pass, 1 high pass, 2 band pass ...
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "txr_kits.h"

#include <string.h>

#include "Parameters.h"

// voice v: 0..2 the drums, 3 snare, 4 cymbal, 5 hihat
#define COARSE(v) (PAR_COARSE1 + 2 * (v))
#define FINE(v)   (PAR_FINE1 + 2 * (v))
#define WAVE(v)   ((v) < 4 ? PAR_OSC_WAVE_DRUM1 + (v) : (v) == 4 ? PAR_WAVE1_CYM : PAR_WAVE1_HH)
#define ATT(v)    ((v) < 5 ? PAR_VELOA1 + 2 * (v) : PAR_VELOA6)
#define DEC(v)    (PAR_VELOD1 + 2 * (v))          // v < 5; the hat has two
#define SHAPE(v)  (PAR_VOL_SLOPE1 + (v))
#define PDEC(v)   (PAR_MOD_EG1 + (v))             // v < 4
#define PAMT(v)   (PAR_MODAMNT1 + (v))
#define FMAMT(v)  (PAR_FMAMNT1 + 2 * (v))         // v < 3
#define FMFRQ(v)  (PAR_FM_FREQ1 + 2 * (v))
#define FMWAV(v)  (PAR_MOD_WAVE_DRUM1 + (v))
#define CUT(v)    (PAR_FILTER_FREQ_1 + (v))
#define RESO(v)   (PAR_RESO_1 + (v))
#define FTYPE(v)  (PAR_FILTER_TYPE_1 + (v))
#define FDRV(v)   (PAR_FILTER_DRIVE_1 + (v))
#define CLK(v)    (PAR_TRANS1_VOL + (v))
#define CLKS(v)   (PAR_TRANS1_WAVE + (v))
#define CLKP(v)   (PAR_TRANS1_FREQ + (v))
#define VOL(v)    (PAR_VOL1 + (v))
#define PAN(v)    ((v) < 3 ? PAR_PAN1 + (v) : PAR_PAN4 + (v) - 3)
#define DRIVE(v)  (PAR_DRIVE1 + (v))
#define RATE(v)   (PAR_VOICE_DECIMATION1 + (v))
#define OUT(v)    (PAR_AUDIO_OUT1 + (v))

enum { LP, HP, BP };
enum { SINE, TRI, SAW, SQUARE, NOISE, PWM };
#define TO_FX 6

typedef struct {
    const char *name;
    const uint8_t (*set)[2];
    int n;
} kit_t;

#define KIT(nm, arr) { nm, arr, (int)(sizeof(arr) / sizeof(arr[0])) }

// a long, round kick with a soft click; low toms; a wide snare and hats
static const uint8_t k_deep[][2] = {
    {COARSE(0), 24}, {DEC(0), 58}, {SHAPE(0), 60}, {PDEC(0), 34}, {PAMT(0), 52},
    {CLK(0), 40}, {CLKS(0), 2}, {CLKP(0), 18},
    {COARSE(1), 34}, {DEC(1), 34}, {PAMT(1), 30},
    {COARSE(2), 44}, {DEC(2), 26}, {PDEC(2), 30}, {PAMT(2), 40},
    {PAMT(3), 70}, {DEC(3), 18}, {PAR_MIX1, 84}, {PAN(3), 58},
    {DEC(4), 118}, {PAN(4), 80},
    {PAR_VELOD6_CLOSED, 7}, {PAR_VELOD6_OPEN, 40}, {PAN(5), 48},
};

// short and loud: clicky kick, driven toms, a tight snare and hat
static const uint8_t k_punch[][2] = {
    {COARSE(0), 33}, {DEC(0), 14}, {PDEC(0), 18}, {PAMT(0), 60}, {DRIVE(0), 96},
    {CLK(0), 96}, {CLKS(0), 0}, {CLKP(0), 32},
    {DEC(1), 9}, {DRIVE(1), 84}, {DEC(2), 5},
    {COARSE(3), 50}, {DEC(3), 7}, {PAR_MIX1, 76}, {DRIVE(3), 88}, {CLK(3), 60}, {CLKS(3), 5},
    {DEC(4), 70},
    {PAR_VELOD6_CLOSED, 3}, {PAR_VELOD6_OPEN, 12},
};

// everything through a low sample rate and darker filters
static const uint8_t k_dusty[][2] = {
    {RATE(0), 84}, {RATE(1), 76}, {RATE(2), 76}, {RATE(3), 70}, {RATE(4), 64}, {RATE(5), 70},
    {CUT(0), 96}, {CUT(1), 92}, {CUT(2), 92}, {CUT(3), 88},
    {DRIVE(0), 80}, {DRIVE(3), 76}, {DEC(0), 26}, {COARSE(0), 29},
    {DEC(3), 14}, {PAR_MIX1, 80},
    {CUT(4), 52}, {DEC(4), 90}, {CUT(5), 88},
};

// FM toms and bells, a ringing cymbal and a metallic hat
static const uint8_t k_metal[][2] = {
    {FMAMT(0), 18}, {FMFRQ(0), 84},
    {COARSE(1), 52}, {DEC(1), 30}, {FMAMT(1), 70}, {FMFRQ(1), 77}, {PAMT(1), 6},
    {COARSE(2), 70}, {DEC(2), 40}, {FMAMT(2), 86}, {FMFRQ(2), 95}, {PAMT(2), 10}, {PDEC(2), 40},
    {WAVE(4), SQUARE}, {COARSE(4), 96}, {PAR_MOD_OSC_F1_CYM, 83}, {PAR_MOD_OSC_GAIN1_CYM, 100},
    {PAR_MOD_OSC_F2_CYM, 101}, {PAR_MOD_OSC_GAIN2_CYM, 80}, {CUT(4), 80}, {FTYPE(4), BP}, {RESO(4), 50},
    {WAVE(5), SQUARE}, {PAR_MOD_OSC_F1, 70}, {PAR_MOD_OSC_F2, 110},
};

// every voice into the drive
static const uint8_t k_grit[][2] = {
    {OUT(0), TO_FX}, {OUT(1), TO_FX}, {OUT(2), TO_FX}, {OUT(3), TO_FX}, {OUT(4), TO_FX}, {OUT(5), TO_FX},
    {PAR_FX_TYPE, 1}, {PAR_FX_ROUTING, 0}, {PAR_FX_DRY_WET, 60}, {PAR_FX_DIST_TYPE, 0},
    {PAR_FX_P1, 90}, {PAR_FX_P2, 60}, {PAR_FX_P3, 80}, {PAR_FX_P4, 80},
    {COARSE(0), 28}, {DEC(0), 30}, {DEC(3), 12}, {PAR_MIX1, 90},
    {PAR_VELOD6_CLOSED, 6}, {PAR_VELOD6_OPEN, 24},
};

// the snare, a tom and the open hat echo (ping pong)
static const uint8_t k_space[][2] = {
    {OUT(2), TO_FX}, {OUT(3), TO_FX}, {OUT(5), TO_FX},
    {PAR_FX_TYPE, 4}, {PAR_FX_ROUTING, 0}, {PAR_FX_DRY_WET, 35}, {PAR_FX_DELAY_TYPE, 1},
    {PAR_FX_P1, 70}, {PAR_FX_P2, 64}, {PAR_FX_P3, 70}, {PAR_FX_P4, 64},
    {COARSE(2), 66}, {DEC(2), 12}, {PAMT(2), 60},
    {DEC(3), 12}, {CUT(3), 100},
    {CUT(5), 96}, {PAR_VELOD6_OPEN, 30},
    {DEC(0), 30},
};

// a short kick and high, dry percussion
static const uint8_t k_minimal[][2] = {
    {COARSE(0), 34}, {DEC(0), 11}, {CLK(0), 70}, {CLKS(0), 7}, {CLKP(0), 40},
    {COARSE(1), 82}, {DEC(1), 4}, {PAMT(1), 30}, {PDEC(1), 20}, {WAVE(1), TRI},
    {COARSE(2), 96}, {DEC(2), 3}, {WAVE(2), SQUARE}, {CUT(2), 100}, {FTYPE(2), BP}, {RESO(2), 60},
    {COARSE(3), 60}, {DEC(3), 6}, {PAR_MIX1, 100}, {PAR_NOISE_FREQ1, 110}, {CUT(3), 90}, {FTYPE(3), BP},
    {VOL(4), 80}, {DEC(4), 60},
    {PAR_VELOD6_CLOSED, 2}, {PAR_VELOD6_OPEN, 10}, {VOL(5), 110},
};

// a fat kick and a snappy, crunchy snare
static const uint8_t k_breaks[][2] = {
    {COARSE(0), 36}, {DEC(0), 20}, {PAMT(0), 48}, {DRIVE(0), 86}, {RATE(0), 110},
    {COARSE(3), 52}, {DEC(3), 16}, {PAR_MIX1, 70}, {RESO(3), 40}, {CUT(3), 110}, {DRIVE(3), 90},
    {RATE(3), 100}, {CLK(3), 70}, {CLKS(3), 3},
    {COARSE(1), 46}, {DEC(1), 18}, {COARSE(2), 56}, {DEC(2), 14},
    {PAR_VELOD6_CLOSED, 5}, {PAR_VELOD6_OPEN, 22}, {RATE(5), 100},
};

// tuned toms with long pitch sweeps
static const uint8_t k_toms[][2] = {
    {COARSE(0), 30}, {DEC(0), 24},
    {COARSE(1), 48}, {DEC(1), 36}, {PDEC(1), 44}, {PAMT(1), 80}, {CUT(1), 110}, {RESO(1), 50},
    {COARSE(2), 62}, {DEC(2), 32}, {PDEC(2), 40}, {PAMT(2), 90}, {CUT(2), 110}, {RESO(2), 50},
    {PAN(1), 44}, {PAN(2), 82},
    {COARSE(3), 40}, {DEC(3), 14}, {PAMT(3), 50},
};

// the toms and the cymbal through the ring modulator
static const uint8_t k_ring[][2] = {
    {OUT(1), TO_FX}, {OUT(2), TO_FX}, {OUT(4), TO_FX},
    {PAR_FX_TYPE, 2}, {PAR_FX_ROUTING, 0}, {PAR_FX_DRY_WET, 55}, {PAR_FX_WAVE, SINE}, {PAR_FX_P1, 42},
    {DEC(1), 30}, {DEC(2), 24}, {COARSE(1), 46}, {COARSE(2), 60},
    {DEC(4), 70}, {COARSE(4), 110},
};

// soft: a slow-attack snare, a gentle kick, quiet airy hats
static const uint8_t k_soft[][2] = {
    {COARSE(0), 28}, {DEC(0), 30}, {PAMT(0), 26}, {CUT(0), 90}, {DRIVE(0), 50},
    {ATT(3), 8}, {DEC(3), 22}, {PAR_MIX1, 110}, {PAR_NOISE_FREQ1, 90}, {CUT(3), 84}, {PAMT(3), 30},
    {VOL(3), 110},
    {CUT(4), 60}, {DEC(4), 100}, {VOL(4), 90},
    {ATT(5), 4}, {PAR_VELOD6_CLOSED, 9}, {PAR_VELOD6_OPEN, 34}, {CUT(5), 96}, {VOL(5), 100},
    {DEC(1), 22}, {DEC(2), 18}, {CUT(1), 100}, {CUT(2), 100},
};

// every voice through the compressor
static const uint8_t k_squash[][2] = {
    {OUT(0), TO_FX}, {OUT(1), TO_FX}, {OUT(2), TO_FX}, {OUT(3), TO_FX}, {OUT(4), TO_FX}, {OUT(5), TO_FX},
    {PAR_FX_TYPE, 3}, {PAR_FX_ROUTING, 0}, {PAR_FX_DRY_WET, 100}, {PAR_FX_RATIO, 3},
    {PAR_FX_P1, 20}, {PAR_FX_P2, 50}, {PAR_FX_P3, 100}, {PAR_FX_P4, 40},
    {DEC(0), 28}, {DEC(3), 14}, {PAR_VELOD6_OPEN, 26},
};

static const uint8_t k_init[][2] = {{PAR_NONE, 0}};

static const kit_t kits[] = {
    KIT("Init", k_init),     KIT("Deep", k_deep),       KIT("Punch", k_punch),   KIT("Dusty", k_dusty),
    KIT("Metal", k_metal),   KIT("Grit", k_grit),       KIT("Space", k_space),   KIT("Minimal", k_minimal),
    KIT("Breaks", k_breaks), KIT("Tom Tom", k_toms),     KIT("Ring", k_ring),     KIT("Soft", k_soft),
    KIT("Squash", k_squash),
};

int txr_kit_factory_count(void) { return (int)(sizeof kits / sizeof kits[0]); }

const char *txr_kit_factory_name(int i) { return i >= 0 && i < txr_kit_factory_count() ? kits[i].name : "?"; }

void txr_kit_factory(int i, const uint8_t *init, uint8_t kit[TXR_KIT_PARAMS])
{
    memcpy(kit, init, TXR_KIT_PARAMS);
    if (i < 0 || i >= txr_kit_factory_count()) return;
    for (int k = 0; k < kits[i].n; k++)
        if (kits[i].set[k][0] != PAR_NONE && kits[i].set[k][0] < TXR_KIT_PARAMS)
            kit[kits[i].set[k][0]] = kits[i].set[k][1];
}

/* ---- kit files ---------------------------------------------------------- */

size_t txr_kit_pack(const uint8_t kit[TXR_KIT_PARAMS], const char *name, uint8_t *buf, size_t max)
{
    size_t nl = 0;
    while (name && name[nl] && nl < 64) nl++;
    const size_t n = 4 + 1 + nl + 1 + TXR_KIT_PARAMS;
    if (n > max) return 0;
    memcpy(buf, "TXK1", 4);
    buf[4] = (uint8_t)nl;
    memcpy(buf + 5, name, nl);
    buf[5 + nl] = TXR_KIT_PARAMS;
    memcpy(buf + 6 + nl, kit, TXR_KIT_PARAMS);
    return n;
}

bool txr_kit_unpack(const uint8_t *buf, size_t n, const uint8_t *init, uint8_t kit[TXR_KIT_PARAMS], char *name,
                    size_t name_len)
{
    if (n < 6 || memcmp(buf, "TXK1", 4)) return false;
    const size_t nl = buf[4];
    if (5 + nl + 1 > n) return false;
    const size_t cnt = buf[5 + nl];
    if (6 + nl + cnt > n) return false;
    if (name && name_len) {
        const size_t c = nl < name_len - 1 ? nl : name_len - 1;
        memcpy(name, buf + 5, c);
        name[c] = 0;
    }
    memcpy(kit, init, TXR_KIT_PARAMS);
    for (size_t k = 0; k < cnt && k < TXR_KIT_PARAMS; k++) {
        const uint8_t v = buf[6 + nl + k];
        kit[k] = v > 127 ? 127 : v;
    }
    return true;
}
