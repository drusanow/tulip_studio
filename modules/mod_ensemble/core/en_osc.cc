// en_osc.cc - see en_osc.h.
#include "en_osc.h"

#include <new>

#include "polyptic_oscillator.hh"

namespace {

// a firmware Quantizer, for its scale table; its "learn" storage isn't used
Quantizer *g_scales;

struct Ensemble {
    Oscillators<EN_BLOCK> osc;
    DCBlocker dc1, dc2;
    Parameters params;
};

}  // namespace

struct en_osc {
    Ensemble e;
};

extern "C" {

bool en_osc_tables(void *(*alloc)(size_t)) {
    if (g_scales) return true;
    static bool math_done;
    if (!math_done) {
        Math m(alloc);       // Math's exp2 table
        (void)m;
        math_done = true;
    }
    DynamicData d(alloc);    // sine, Chebyshev, fold and triangle tables
    (void)d;
    if (!DynamicData::sine || !DynamicData::cheby || !DynamicData::fold || !DynamicData::fold_max ||
        !DynamicData::triangles)
        return false;
    void *q = alloc(sizeof(Quantizer));
    if (!q) return false;
    g_scales = new (q) Quantizer();
    return true;
}

en_osc_t *en_osc_new(void *(*alloc)(size_t)) {
    void *mem = alloc(sizeof(en_osc));
    if (!mem) return nullptr;
    return new (mem) en_osc();
}

void en_osc_free(en_osc_t *o, void (*release)(void *)) {
    if (!o) return;
    o->~en_osc();
    release(o);
}

void en_osc_render(en_osc_t *o, const en_osc_params_t *p, float *l, float *r, int n) {
    Parameters &q = o->e.params;
    q.root = f(p->root < 0.0f ? 0.0f : p->root);
    q.pitch = f(p->pitch);
    q.spread = f(p->spread);
    q.detune = f(p->detune);
    q.balance = f(p->balance);
    q.modulation.mode = (ModulationMode)p->fm_mode;
    q.modulation.value = f(p->fm);
    q.twist.mode = (TwistMode)p->twist_mode;
    q.twist.value = f(p->twist);
    q.warp.mode = (WarpMode)p->warp_mode;
    q.warp.value = f(p->warp);
    // the firmware's switch order is 12TET, OCTAVE, FREE: so is ours
    q.scale.mode = (ScaleMode)p->scale_mode;
    q.scale.value = p->scale < 0 ? 0 : (p->scale >= EN_NSCALES ? EN_NSCALES - 1 : p->scale);
    q.alt.numOsc = p->pairs < 1 ? 1 : (p->pairs > EN_MAX_PAIRS ? EN_MAX_PAIRS : p->pairs);
    q.alt.stereo_mode = (SplitMode)p->stereo_mode;
    q.alt.freeze_mode = (SplitMode)p->freeze_mode;
    q.alt.crossfade_factor = f(p->crossfade);
    o->e.osc.set_freeze(p->freeze);

    Scale const &scale = *g_scales->get_scale(q.scale);
    Buffer<f, EN_BLOCK> b1, b2;
    for (int at = 0; at + EN_BLOCK <= n; at += EN_BLOCK) {
        o->e.osc.Process(q, scale, b1, b2);
        for (int i = 0; i < EN_BLOCK; i++) {
            l[at + i] = o->e.dc1.process(b1[i]).repr();
            r[at + i] = o->e.dc2.process(b2[i]).repr();
        }
    }
}

}  // extern "C"
