/*
 * TXR 02: the glue between the LXR-02 engine and the Studio.
 *
 * txr_engine_block() follows the LXR's mixer_calcNextSampleBlock() (mixer.c):
 * modulation, LFOs, filters, then each voice, its decimator and its output,
 * then the FX bus. The LXR's two stereo outputs and four single jacks all
 * land on the Tulip's stereo out: St1 / St2 panned, L1 / L2 left, R1 / R2
 * right; FX goes through the FX bus as on the LXR.
 *
 * Based on the LXR-02 firmware, Copyright (C) 2012-2026 Erica Synths.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "txr_engine.h"
#include "txr_tables.h"

#include <math.h>
#include <string.h>

#include "Soundengine/config.h"
#include "Soundengine/DSPAudio/DrumVoice.h"
#include "Soundengine/DSPAudio/Snare.h"
#include "Soundengine/DSPAudio/HiHat.h"
#include "Soundengine/DSPAudio/CymbalVoice.h"
#include "Soundengine/DSPAudio/BufferTools.h"
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/DSPAudio/modulationNode.h"
#include "Soundengine/DSPAudio/automationNode.h"
#include "Soundengine/DSPAudio/FX/FxRamBuffer.h"
#include "Soundengine/MIDI/MidiParser.h"
#include "Soundengine/MIDI/MidiMessages.h"
#include "Soundengine/MIDI/ParameterArray.h"
#include "Soundengine/FxBus.h"
#include "frontPanelParser_ui.h"
#include "menu/modTargets.h"
// its declaration is old-style ("const extern"): the LXR's header, kept as it is
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-declaration"
#include "Preset/InitKit.h"
#pragma GCC diagnostic pop

#if OUTPUT_DMA_SIZE != TXR_ENGINE_BLOCK || INIT_KIT_SIZE - 8 > TXR_KIT_PARAMS
#error "the LXR block size changed"
#endif
_Static_assert(END_OF_SOUND_PARAMETERS == TXR_KIT_PARAMS, "a kit's size changed");

// ---- what the LXR sources expect from the rest of its firmware -------------

uint8_t activeParameters[NUM_PARAMS];
uint8_t mixer_audioRouting[6];
float mixer_decimation_rate[7];
static float mixer_decimation_cnt[6];
static int16_t mixer_voice_samples[6];

static uint32_t txr_rng = 0x2545F491u;
uint32_t GetRngValue(void)
{
    // xorshift32 in place of the STM32's hardware RNG
    uint32_t x = txr_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return txr_rng = x;
}
void initRng(void) {}

static volatile float txr_bpm = 120.f;
float seq_getBpm(void) { return txr_bpm; }
void seq_setMute(uint8_t trackNr, uint8_t isMuted) { (void)trackNr; (void)isMuted; }

// The sequencer's two parameter locks per track (sequencer.c).
static AutomationNode txr_auto[TXR_TRACKS][2];

// ---- the queue from the UI / sequencer to the audio task -------------------

enum { EV_PARAM = 1, EV_HIT, EV_HIT_AT };
typedef struct {
    uint8_t type, a, b, c;
    uint8_t p1, v1, p2, v2;
    uint32_t at;            // EV_HIT_AT: the frame it plays at
} txr_ev_t;

#define TXR_QLEN 1024           // a whole kit (247) fits several times over
static txr_ev_t *txr_q;
static volatile uint32_t txr_qw, txr_qr;
static volatile bool txr_ready;

static void txr_push(const txr_ev_t *e)
{
    if (!txr_ready) return;
    uint32_t w = txr_qw;
    if (w - txr_qr >= TXR_QLEN) return;     // full: drop rather than wait
    txr_q[w & (TXR_QLEN - 1)] = *e;
    __atomic_store_n(&txr_qw, w + 1, __ATOMIC_RELEASE);
}

// ---- applying parameters, as the LXR's preset and front-panel code does ----

// One kit value through the LXR's own CC handler (presetManager.c, morph tick).
static void txr_apply_param(uint16_t idx, uint8_t val)
{
    if (idx >= END_OF_SOUND_PARAMETERS) return;
    activeParameters[idx] = val;

    // the kit holds mod targets as indexes into modTargets[]; the engine
    // wants parameter numbers (preset_sendDrumsetParameters + CortexParser)
    const uint8_t nmt = getNumModTargets();
    if (idx >= PAR_VEL_DEST_1 && idx <= PAR_VEL_DEST_6) {
        if (val >= nmt) activeParameters[idx] = val = 0;
        modNode_setDestination(&velocityModulators[idx - PAR_VEL_DEST_1],
                               (uint8_t)modTargets[val].param);
    } else if (idx >= PAR_TARGET_LFO1 && idx <= PAR_TARGET_LFO6) {
        if (val >= nmt) activeParameters[idx] = val = 0;
        const uint8_t dest = (uint8_t)modTargets[val].param;
        switch (idx - PAR_TARGET_LFO1) {
        case 0: case 1: case 2:
            modNode_setDestination(&voiceArray[idx - PAR_TARGET_LFO1].lfo.modTarget, dest);
            break;
        case 3: modNode_setDestination(&snareVoice.lfo.modTarget, dest); break;
        case 4: modNode_setDestination(&cymbalVoice.lfo.modTarget, dest); break;
        default: modNode_setDestination(&hatVoice.lfo.modTarget, dest); break;
        }
    }
    if (idx >= PAR_VOICE_LFO1 && idx <= PAR_VOICE_LFO6 && (val < 1 || val > 6))
        activeParameters[idx] = val = 1;
    // the reserved transport slots are skipped (preset_isTransportParameter)
    if (idx == PAR_NRPN_DATA_ENTRY_COARSE || idx == PAR_NRPN_FINE ||
        idx == PAR_NRPN_COARSE || idx == PAR_BANK_CHANGE)
        return;

    MidiMsg msg;
    if (idx < 128) {
        msg.status = MIDI_CC;
        msg.data1 = (uint8_t)((idx + 1) & 0x7f);
    } else {
        msg.status = CC_2;
        msg.data1 = (uint8_t)((idx - 128) & 0x7f);
    }
    msg.data2 = val;
    midiParser_ccHandler(msg, 1, 0, 0.f);
}

// A step stores its lock as the LXR's front panel sends it to the cortex
// (CortexParser.c, FRONT_SET_P1_DEST): the lower parameters +1, as CC numbers.
static uint16_t txr_lock_dest(uint8_t p)
{
    if (p == TXR_NO_LOCK || p >= END_OF_SOUND_PARAMETERS) return NO_AUTOMATION;
    return (p && p < 128) ? (uint16_t)(p + 1) : p;
}

// A voice sleeps (isn't computed) once its amp envelope has ended and its
// output has been exactly 0 for TXR_SLEEP blocks; a hit wakes it. The LXR
// computes every voice all the time; asleep, a voice would only make zeros.
#define TXR_SLEEP 4
static uint8_t txr_quiet[6];   // blocks of silence, up to TXR_SLEEP

// cycles spent: each voice, the FX and the rest (txr_engine_prof)
static uint32_t txr_cyc[TXR_PROF_N], txr_cyc_blocks;
#ifdef ESP_PLATFORM
#include "esp_cpu.h"
#include "esp_heap_caps.h"
static inline uint32_t txr_now(void) { return (uint32_t)esp_cpu_get_cycle_count(); }
#else
static inline uint32_t txr_now(void) { return 0; }
#endif

static void txr_hit(const txr_ev_t *e)
{
    const uint8_t t = e->a;
    if (t >= TXR_TRACKS) return;
    // parameter locks, as seq_parseAutomationNodes()
    autoNode_setDestination(&txr_auto[t][0], txr_lock_dest(e->p1));
    autoNode_setDestination(&txr_auto[t][1], txr_lock_dest(e->p2));
    autoNode_updateValue(&txr_auto[t][0], e->v1);
    autoNode_updateValue(&txr_auto[t][1], e->v2);

    // voiceControl_noteOn(): tracks 6 and 7 are the hat, closed and open
    const uint8_t vel = e->b, note = e->c;
    const uint8_t v = t < 5 ? t : 5;
    // waking: the drum's volume and drive smoothing didn't run while it slept,
    // so they start where they'd be by now
    if (txr_quiet[v] >= TXR_SLEEP && v < 3) {
        setOnePoleValue(&voiceArray[v].MixerPageFilter[0], voiceArray[v].vol);
        setOnePoleValue(&voiceArray[v].distortion.DriveParamFilter, voiceArray[v].distortion.shape);
    }
    txr_quiet[v] = 0;   // awake
    if (t < 3) Drum_trigger(t, vel, note);
    else if (t < 4) Snare_trigger(vel, note);
    else if (t < 5) Cymbal_trigger(vel, note);
    else HiHat_trigger(vel, t - 5, note);
}

static uint32_t txr_frames;     // frames rendered so far

// What is due by the block starting at output frame `start`. A few params per
// block keeps a kit load from costing one block a lot; a timed hit waits for
// the block nearest to it (and holds back what came after it).
static void txr_drain(uint32_t start)
{
    int params = 0;
    uint32_t r = txr_qr;
    const uint32_t w = __atomic_load_n(&txr_qw, __ATOMIC_ACQUIRE);
    while (r != w) {
        const txr_ev_t *e = &txr_q[r & (TXR_QLEN - 1)];
        if (e->type == EV_PARAM) {
            if (params == 32) break;
            txr_apply_param((uint16_t)(e->a | (e->b << 8)), e->c);
            params++;
        } else if (e->type == EV_HIT_AT) {
            if ((int32_t)(e->at - start) >= OUTPUT_DMA_SIZE / 2) break;
            txr_hit(e);
        } else if (e->type == EV_HIT) {
            txr_hit(e);
        }
        r++;
    }
    __atomic_store_n(&txr_qr, r, __ATOMIC_RELEASE);
}

uint32_t txr_engine_frame(void) { return txr_frames; }

// ---- the mixer (mixer.c) ---------------------------------------------------

static void txr_decimate(uint8_t v, int16_t *buf)
{
    const float inc = mixer_decimation_rate[v] * mixer_decimation_rate[6];
    for (int i = 0; i < OUTPUT_DMA_SIZE; i++) {
        mixer_decimation_cnt[v] += inc;
        if (mixer_decimation_cnt[v] >= 1.f) {
            mixer_decimation_cnt[v] -= 1.f;
            mixer_voice_samples[v] = buf[i];
        }
        buf[i] = mixer_voice_samples[v];
    }
}

static float txr_peak[TXR_VOICES];

// mixer_addDataToOutput(): out and out2 are the LXR's DAC 2 and DAC 1 (St2,
// St1), fx the FX bus, each interleaved L/R int16 with saturating adds.
static void txr_route(uint8_t v, uint8_t dest, float panL, float panR,
                      const int16_t *d, int16_t *out, int16_t *out2, int16_t *fx)
{
    int16_t *dst;
    int peak = 0;
    for (int i = 0; i < OUTPUT_DMA_SIZE; i++) {
        int a = d[i] < 0 ? -d[i] : d[i];
        if (a > peak) peak = a;
    }
    if (peak / 32768.f > txr_peak[v]) txr_peak[v] = peak / 32768.f;

    switch (dest) {
    case MIXER_ROUTING_FX_BUS:      dst = fx; break;
    case MIXER_ROUTING_DAC1_STEREO: dst = out2; break;
    case MIXER_ROUTING_DAC2_STEREO: dst = out; break;
    case MIXER_ROUTING_DAC1_L:
        for (int i = 0; i < OUTPUT_DMA_SIZE; i++)
            out2[2 * i] = (int16_t)__QADD16((uint16_t)out2[2 * i], (uint16_t)d[i]);
        return;
    case MIXER_ROUTING_DAC1_R:
        for (int i = 0; i < OUTPUT_DMA_SIZE; i++)
            out2[2 * i + 1] = (int16_t)__QADD16((uint16_t)out2[2 * i + 1], (uint16_t)d[i]);
        return;
    case MIXER_ROUTING_DAC2_L:
        for (int i = 0; i < OUTPUT_DMA_SIZE; i++)
            out[2 * i] = (int16_t)__QADD16((uint16_t)out[2 * i], (uint16_t)d[i]);
        return;
    case MIXER_ROUTING_DAC2_R:
        for (int i = 0; i < OUTPUT_DMA_SIZE; i++)
            out[2 * i + 1] = (int16_t)__QADD16((uint16_t)out[2 * i + 1], (uint16_t)d[i]);
        return;
    default:
        return;
    }
    for (int i = 0; i < OUTPUT_DMA_SIZE; i++) {
        uint32_t y, x;
        memcpy(&y, &dst[2 * i], 4);
        x = __PKHBT((int16_t)(d[i] * panL), (int16_t)(d[i] * panR), 16);
        y = __QADD16(x, y);
        memcpy(&dst[2 * i], &y, 4);
    }
}

static int16_t txr_out[OUTPUT_DMA_SIZE * 2], txr_out2[OUTPUT_DMA_SIZE * 2];

// The voices run at VOICE_FS (config.h): TXR_VDIV times fewer samples, which
// is most of the engine's cost. Their block is stretched back to REAL_FS by
// linear interpolation before the mixer, decimator and FX.
#define TXR_VBLOCK (OUTPUT_DMA_SIZE / TXR_VDIV)
static int16_t txr_vlast[6];

static void txr_upsample(uint8_t v, int16_t *s)
{
#if TXR_VDIV == 2
    const int16_t last = s[TXR_VBLOCK - 1];
    for (int k = TXR_VBLOCK - 1; k >= 0; k--) {
        const int a = k ? s[k - 1] : txr_vlast[v];
        const int b = s[k];
        s[2 * k + 1] = (int16_t)b;
        s[2 * k] = (int16_t)((a + b) >> 1);
    }
    txr_vlast[v] = last;
#elif TXR_VDIV != 1
#error "TXR_VDIV is 1 or 2"
#else
    (void)v; (void)s;
#endif
}

static void txr_engine_block(void)
{
    const uint32_t txr_c0 = txr_now();
    txr_drain(txr_frames);

    modNode_resetTargets();
    modNode_reassignVeloMod();

    lfo_dispatchNextValue(&voiceArray[0].lfo);
    lfo_dispatchNextValue(&voiceArray[1].lfo);
    lfo_dispatchNextValue(&voiceArray[2].lfo);
    lfo_dispatchNextValue(&snareVoice.lfo);
    lfo_dispatchNextValue(&cymbalVoice.lfo);
    lfo_dispatchNextValue(&hatVoice.lfo);

    SVF_recalcFreq(&voiceArray[0].filter);
    SVF_recalcFreq(&voiceArray[1].filter);
    SVF_recalcFreq(&voiceArray[2].filter);
    SVF_recalcFreq(&snareVoice.filter);
    SVF_recalcFreq(&cymbalVoice.filter);
    SVF_recalcFreq(&hatVoice.filter);

    calcDrumVoiceAsync(0);
    calcDrumVoiceAsync(1);
    calcDrumVoiceAsync(2);
    Snare_calcAsync();
    Cymbal_calcAsync();
    HiHat_calcAsync();

    int16_t s[OUTPUT_DMA_SIZE];
    int16_t fx[OUTPUT_DMA_SIZE * 2];
    memset(txr_out, 0, sizeof txr_out);
    memset(txr_out2, 0, sizeof txr_out2);
    memset(fx, 0, sizeof fx);

    static SlopeEg2 *const eg[6] = { &voiceArray[0].oscVolEg, &voiceArray[1].oscVolEg,
                                      &voiceArray[2].oscVolEg, &snareVoice.oscVolEg,
                                      &cymbalVoice.oscVolEg, &hatVoice.oscVolEg };
    uint32_t c = txr_now();
    txr_cyc[TXR_PROF_REST] += c - txr_c0;
    for (uint8_t v = 0; v < 6; v++) {
        const SlopeEg2 *g = eg[v];
        const bool eg_done = g->state == EG_STOPPED || (g->state == EG_D && g->value <= 0);
        if (txr_quiet[v] >= TXR_SLEEP && eg_done) continue;
        float pl, pr;
        if (v < 3) {
            calcDrumVoiceSyncBlock(v, s, TXR_VBLOCK);
            pl = voiceArray[v].triggeredPanL; pr = voiceArray[v].triggeredPanR;
        } else if (v == 3) {
            Snare_calcSyncBlock(s, TXR_VBLOCK);
            pl = snareVoice.triggeredPanL; pr = snareVoice.triggeredPanR;
        } else if (v == 4) {
            Cymbal_calcSyncBlock(s, TXR_VBLOCK);
            pl = cymbalVoice.triggeredPanL; pr = cymbalVoice.triggeredPanR;
        } else {
            HiHat_calcSyncBlock(s, TXR_VBLOCK);
            pl = hatVoice.triggeredPanL; pr = hatVoice.triggeredPanR;
        }
        txr_upsample(v, s);
        bool zero = eg_done;
        for (int i = 0; zero && i < OUTPUT_DMA_SIZE; i++) zero = s[i] == 0;
        txr_quiet[v] = zero ? (txr_quiet[v] < TXR_SLEEP ? txr_quiet[v] + 1 : TXR_SLEEP) : 0;
        if (mixer_decimation_rate[v] * mixer_decimation_rate[6] < 1.f) txr_decimate(v, s);
        txr_route(v, mixer_audioRouting[v], pl, pr, s, txr_out, txr_out2, fx);
        const uint32_t c2 = txr_now();
        txr_cyc[v] += c2 - c;
        c = c2;
    }

    FxBus_process(fx, &txr_out[0], &txr_out[1], &txr_out2[0], &txr_out2[1],
                  OUTPUT_DMA_SIZE);
    txr_cyc[TXR_PROF_FX] += txr_now() - c;
    txr_cyc_blocks++;
}

bool txr_engine_voice_awake(int v) { return v >= 0 && v < 6 && txr_quiet[v] < TXR_SLEEP; }

uint32_t txr_engine_prof(uint32_t out[TXR_PROF_N])
{
    const uint32_t n = txr_cyc_blocks;
    memcpy(out, txr_cyc, sizeof txr_cyc);
    memset(txr_cyc, 0, sizeof txr_cyc);
    txr_cyc_blocks = 0;
    return n;
}

// ---- the Studio side -------------------------------------------------------

static int txr_pos = OUTPUT_DMA_SIZE;   // frames of the current block used

static float txr_dc[4];   // the DC blocker: last in and out, left and right

void txr_engine_render(float *l, float *r, int n)
{
    if (!txr_ready) return;
    const float k = 1.f / 32768.f;
    while (n > 0) {
        if (txr_pos == OUTPUT_DMA_SIZE) {
            txr_engine_block();
            txr_pos = 0;
        }
        int m = OUTPUT_DMA_SIZE - txr_pos;
        if (m > n) m = n;
        const int16_t *a = &txr_out[2 * txr_pos], *b = &txr_out2[2 * txr_pos];
        // the LXR's outputs are AC-coupled: the same here (about 3 Hz), so
        // the tube drive's offset doesn't stay on the mix
        float xl = txr_dc[0], yl = txr_dc[1], xr = txr_dc[2], yr = txr_dc[3];
        for (int i = 0; i < m; i++) {
            const float il = (a[2 * i] + b[2 * i]) * k, ir = (a[2 * i + 1] + b[2 * i + 1]) * k;
            yl = il - xl + 0.9996f * yl;
            yr = ir - xr + 0.9996f * yr;
            xl = il;
            xr = ir;
            l[i] += yl;
            r[i] += yr;
        }
        txr_dc[0] = xl; txr_dc[1] = yl; txr_dc[2] = xr; txr_dc[3] = yr;
        l += m;
        r += m;
        n -= m;
        txr_pos += m;
        txr_frames += (uint32_t)m;
    }
}

void txr_engine_trigger(const txr_hit_t *h)
{
    txr_ev_t e = { h->timed ? EV_HIT_AT : EV_HIT, h->track, h->vel, h->note,
                   h->p1, h->v1, h->p2, h->v2, h->at };
    txr_push(&e);
}

void txr_engine_param(uint16_t idx, uint8_t val)
{
    txr_ev_t e = { EV_PARAM, (uint8_t)(idx & 0xff), (uint8_t)(idx >> 8), val, 0, 0, 0, 0, 0 };
    txr_push(&e);
}

void txr_engine_kit(const uint8_t *kit)
{
    for (uint16_t i = 0; i < TXR_KIT_PARAMS; i++) txr_engine_param(i, kit[i]);
}

void txr_engine_set_bpm(float bpm) { txr_bpm = bpm; }

void txr_engine_levels(float out[TXR_VOICES])
{
    for (int i = 0; i < TXR_VOICES; i++) {
        out[i] = txr_peak[i];
        txr_peak[i] = 0.f;
    }
}

// preset_init(): the init kit's values follow its 8-byte name
// The init kit holds every sound parameter but the last (its 8-byte name
// first); the rest stay 0.
static uint8_t txr_kit0[TXR_KIT_PARAMS];
const uint8_t *const txr_init_kit = txr_kit0;

int txr_engine_init(void *(*alloc)(size_t))
{
    if (txr_ready) return 0;
    void *tables = alloc(TXR_TABLES_BYTES);
    FX_BUFFER = alloc((FX_BUFFER_SIZE + 1) * sizeof(float));
    txr_q = alloc(TXR_QLEN * sizeof(txr_ev_t));
    if (!tables || !FX_BUFFER || !txr_q) return -1;
    if (txr_tables_unpack(tables)) return -1;
#ifdef ESP_PLATFORM
    // the sine is read every sample by most voices: from internal RAM when
    // there's room (PSRAM misses the cache often), else it stays in PSRAM
    {
        extern const int16_t *sine_table;
        int16_t *fast = heap_caps_malloc(4097 * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (fast) {
            memcpy(fast, sine_table, 4097 * sizeof(int16_t));
            sine_table = fast;
        }
    }
#endif
    memset(FX_BUFFER, 0, (FX_BUFFER_SIZE + 1) * sizeof(float));

    // soundengine_init() and mixer_init()
    for (int i = 0; i < 6; i++) {
        mixer_decimation_rate[i] = 1.f;
        mixer_decimation_cnt[i] = 0.f;
        mixer_voice_samples[i] = 0;
        mixer_audioRouting[i] = 0;
    }
    mixer_decimation_rate[6] = 1.f;
    FxBus_init();
    parameterArray_init();
    for (int i = 0; i < 6; i++) modNode_init(&velocityModulators[i]);
    initDrumVoice();
    Snare_init();
    HiHat_init();
    Cymbal_init();
    for (int t = 0; t < TXR_TRACKS; t++) {
        autoNode_init(&txr_auto[t][0]);
        autoNode_init(&txr_auto[t][1]);
    }

    memcpy(txr_kit0, initKit + 8, INIT_KIT_SIZE - 8);
    for (uint16_t i = 0; i < TXR_KIT_PARAMS; i++) txr_apply_param(i, txr_init_kit[i]);

    txr_pos = OUTPUT_DMA_SIZE;
    txr_qw = txr_qr = 0;
    txr_ready = true;
    return 0;
}
