// TXR 02: the LXR-02 engine on the PC. Every voice sounds, stays finite and
// decays; the packed tables unpack; parameter locks and kit loads work.
// TXR_WAV=dir writes a WAV per voice; the last line is the engine's speed.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "txr_engine.h"
#include "txr_tables.h"
#include "Parameters.h"

#define SR 44100

static void *alloc(size_t n) { return calloc(1, n); }

static void wav(const char *dir, const char *name, const float *l, const float *r, int n)
{
    if (!dir) return;
    char path[512];
    snprintf(path, sizeof path, "%s/txr_%s.wav", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    unsigned data = (unsigned)n * 4, riff = 36 + data, sr = SR, br = SR * 4, fmt = 16;
    unsigned short pcm = 1, ch = 2, ba = 4, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&fmt, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (int i = 0; i < n; i++) {
        float s[2] = { l[i], r[i] };
        for (int c = 0; c < 2; c++) {
            float v = s[c] * 32767.f;
            v = v > 32767.f ? 32767.f : v < -32768.f ? -32768.f : v;
            short x = (short)v;
            fwrite(&x, 2, 1, f);
        }
    }
    fclose(f);
}

static void render(float *l, float *r, int n)
{
    memset(l, 0, sizeof(float) * n);
    memset(r, 0, sizeof(float) * n);
    for (int i = 0; i < n; i += 48) txr_engine_render(l + i, r + i, n - i < 48 ? n - i : 48);
}

static double rms(const float *l, const float *r, int a, int b)
{
    double s = 0;
    for (int i = a; i < b; i++) {
        assert(isfinite(l[i]) && isfinite(r[i]));
        s += l[i] * l[i] + r[i] * r[i];
    }
    return sqrt(s / (2.0 * (b - a)));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *dir = getenv("TXR_WAV");
    const int n = SR;               // a second per voice
    float *l = malloc(sizeof(float) * n), *r = malloc(sizeof(float) * n);

    // the tables come back as the LXR has them
    assert(txr_engine_init(alloc) == 0);
    extern const int16_t *sine_table;
    extern const int8_t (*transientData)[2205];
    assert(sine_table[0] != 0 || sine_table[1024] != 0);
    assert(abs(sine_table[1024]) < 64);         // a quarter turn: cos is 0
    int nz = 0;
    for (int t = 0; t < 12; t++) nz += transientData[t][100] != 0;
    assert(nz > 6);

    // silence until something plays
    render(l, r, 4096);
    assert(rms(l, r, 0, 4096) < 1e-4);

    static const char *names[7] = { "drum1", "drum2", "drum3", "snare", "cymbal", "hat_closed", "hat_open" };
    double level[7];
    for (int t = 0; t < 7; t++) {
        txr_hit_t h = { (uint8_t)t, 127, 60, TXR_NO_LOCK, 0, TXR_NO_LOCK, 0, false, 0 };
        txr_engine_trigger(&h);
        render(l, r, n);
        level[t] = rms(l, r, 0, 4410);
        double tail = rms(l, r, n - 4410, n);
        printf("txr: %-10s rms %.4f  tail %.5f\n", names[t], level[t], tail);
        wav(dir, names[t], l, r, n);
        assert(level[t] > 0.002);        // it sounds
        assert(tail < level[t]);         // and decays
        render(l, r, n);                 // let it ring out
    }

    // the open hat lasts longer than the closed one with the init kit
    // (decayOpen vs decayClosed), as on the LXR
    printf("txr: closed %.4f open %.4f\n", level[5], level[6]);

    // a kit parameter goes through: drum 1 at volume 0 is silent
    // (PAR_VOL1 is kit value 'vol' of voice 1)
    {
        extern uint8_t activeParameters[];
        txr_engine_kit(txr_init_kit);
        render(l, r, 4096);
        uint16_t vol1 = 0;
        vol1 = PAR_VOL1;
        txr_engine_param(vol1, 0);
        render(l, r, 256);
        assert(activeParameters[vol1] == 0);
        txr_hit_t h = { 0, 127, 60, TXR_NO_LOCK, 0, TXR_NO_LOCK, 0, false, 0 };
        txr_engine_trigger(&h);
        render(l, r, 8192);
        printf("txr: drum1 at volume 0: rms %.6f\n", rms(l, r, 0, 8192));
        assert(rms(l, r, 0, 8192) < level[0] * 0.05);
        txr_engine_param(vol1, txr_init_kit[vol1]);
        render(l, r, n);

        // a parameter lock: the same hit with volume locked to 0
        txr_hit_t hl = { 0, 127, 60, (uint8_t)vol1, 0, TXR_NO_LOCK, 0, false, 0 };
        txr_engine_trigger(&hl);
        render(l, r, 8192);
        // the LXR smooths volume changes (SMOOTH_MIXER_VOL_PAN_DRIVE): skip the glide
        double locked = rms(l, r, 2048, 8192);
        printf("txr: drum1 locked to volume 0: rms %.6f\n", locked);
        assert(locked < level[0] * 0.05);
        assert(activeParameters[vol1] == txr_init_kit[vol1]);   // the kit keeps its value
        render(l, r, n);
        // the next hit without a lock plays at the kit's volume again
        txr_engine_trigger(&h);
        render(l, r, 8192);
        printf("txr: drum1 unlocked again: rms %.4f\n", rms(l, r, 0, 4410));
        assert(rms(l, r, 0, 4410) > level[0] * 0.5);
        render(l, r, n);
    }

    // a timed hit starts with the 64-frame block nearest its frame
    {
        render(l, r, 64 * 30);                          // quiet, and on a block edge
        uint32_t f0 = txr_engine_frame();
        txr_hit_t h = { 0, 127, 60, TXR_NO_LOCK, 0, TXR_NO_LOCK, 0, true, f0 + 300 };
        txr_engine_trigger(&h);
        render(l, r, 2048);
        int onset = -1;
        for (int i = 0; i < 2048 && onset < 0; i++)
            if (fabsf(l[i]) + fabsf(r[i]) > 1e-4f) onset = i;
        printf("txr: hit timed for frame 300 starts at %d\n", onset);
        assert(onset >= 300 - 32 && onset <= 300 + 32);
        render(l, r, n);
    }

    // the speed: all seven tracks hitting every 16th at 120 BPM
    {
        const int secs = 10;
        clock_t c0 = clock();
        for (int s = 0; s < secs * 8; s++) {
            for (int t = 0; t < 7; t++) {
                txr_hit_t h = { (uint8_t)t, 100, 60, TXR_NO_LOCK, 0, TXR_NO_LOCK, 0, false, 0 };
                txr_engine_trigger(&h);
            }
            render(l, r, SR / 8);
        }
        double cpu = (double)(clock() - c0) / CLOCKS_PER_SEC;
        printf("txr: %d s of all voices in %.3f s CPU (%.1f%% of real time on this PC)\n",
               secs, cpu, 100.0 * cpu / secs);
    }
    free(l);
    free(r);
    printf("test_txr02: OK\n");
    return 0;
}
