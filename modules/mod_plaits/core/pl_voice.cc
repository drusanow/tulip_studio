// pl_voice.cc - see pl_voice.h.
#include "pl_voice.h"

#include <new>

#include "plaits/dsp/voice.h"
#include "stmlib/utils/buffer_allocator.h"

#define PL_SHARED_BYTES 16384   // the engines' working memory (Plaits' shared_buffer)

struct pl_voice {
    plaits::Voice voice;
    char *shared;
};

extern "C" {

const char *const PL_ENGINE_NAMES[PL_ENGINES] = {
    "VA",      "WAVESHAPE", "FM",    "FORMANT", "HARMONIC", "WAVETABLE", "CHORDS", "SPEECH",
    "SWARM",   "NOISE",     "DUST",  "STRING",  "MODAL",    "BASS DRUM", "SNARE",  "HI-HAT",
};

const char *const PL_ENGINE_LONG[PL_ENGINES] = {
    "Pair of classic waveforms",   "Waveshaping oscillator",  "Two operator FM",
    "Granular formant oscillator", "Harmonic oscillator",     "Wavetable oscillator",
    "Chords",                      "Vowel and speech synthesis", "Granular cloud",
    "Filtered noise",              "Particle noise",          "Inharmonic string modeling",
    "Modal resonator",             "Analog bass drum",        "Analog snare drum",
    "Analog hi-hat",
};

pl_voice_t *pl_voice_new(void *(*alloc)(size_t bytes)) {
    void *mem = alloc(sizeof(pl_voice));
    char *shared = static_cast<char *>(alloc(PL_SHARED_BYTES));
    if (!mem || !shared) return nullptr;
    pl_voice *v = new (mem) pl_voice();
    v->shared = shared;
    stmlib::BufferAllocator a(shared, PL_SHARED_BYTES);
    v->voice.Init(&a);
    return v;
}

void pl_voice_render(pl_voice_t *v, const pl_patch_t *p, const pl_mod_t *m, float *out, float *aux, int n) {
    plaits::Patch patch;
    patch.engine = p->engine;
    patch.note = p->note;
    patch.harmonics = p->harmonics;
    patch.timbre = p->timbre;
    patch.morph = p->morph;
    patch.frequency_modulation_amount = p->fm_amt;
    patch.timbre_modulation_amount = p->timbre_amt;
    patch.morph_modulation_amount = p->morph_amt;
    patch.decay = p->decay;
    patch.lpg_colour = p->lpg_colour;

    plaits::Modulations mod = {};
    mod.note = m->note;
    mod.trigger = m->trigger;
    mod.level = m->level;
    mod.trigger_patched = m->trigger_patched;
    mod.level_patched = m->level_patched;
    // nothing is plugged into FM / TIMBRE / MORPH: with a trigger, their
    // attenuverters set how much the internal envelope moves them (as on
    // the module)

    plaits::Voice::Frame f[plaits::kMaxBlockSize];
    v->voice.Render(patch, mod, f, (size_t)n);
    for (int i = 0; i < n; i++) {
        out[i] = f[i].out * (1.0f / 32768.0f);
        aux[i] = f[i].aux * (1.0f / 32768.0f);
    }
}

int pl_voice_engine(const pl_voice_t *v) { return const_cast<pl_voice *>(v)->voice.active_engine(); }

}  // extern "C"
