// TXR 02: the factory kits. Every voice of every kit sounds, stays finite and
// fades out (the delay's echoes too); a kit file reads back as it was written.
// TXR_WAV=dir writes each kit's seven tracks, one after another, as a WAV.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "txr_engine.h"
#include "txr_kits.h"

#define SR 44100

static void *alloc(size_t n) { return calloc(1, n); }

static void render(float *l, float *r, int n)
{
    memset(l, 0, sizeof(float) * n);
    memset(r, 0, sizeof(float) * n);
    for (int i = 0; i < n; i += 48) txr_engine_render(l + i, r + i, n - i < 48 ? n - i : 48);
}

static double rms(const float *l, const float *r, int a, int b, float *peak)
{
    double s = 0;
    for (int i = a; i < b; i++) {
        assert(isfinite(l[i]) && isfinite(r[i]));
        s += l[i] * l[i] + r[i] * r[i];
        float p = fabsf(l[i]) > fabsf(r[i]) ? fabsf(l[i]) : fabsf(r[i]);
        if (peak && p > *peak) *peak = p;
    }
    return sqrt(s / (2.0 * (b - a)));
}

static void wav(const char *dir, const char *name, const float *l, const float *r, int n)
{
    if (!dir) return;
    char path[512];
    snprintf(path, sizeof path, "%s/kit_%s.wav", dir, name);
    for (char *c = path + strlen(dir); *c; c++) if (*c == ' ') *c = '_';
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

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *dir = getenv("TXR_WAV");
    assert(txr_engine_init(alloc) == 0);
    const int hit = SR / 2, n = 7 * hit, tail = 3 * SR;
    float *l = malloc(sizeof(float) * (n + tail)), *r = malloc(sizeof(float) * (n + tail));
    uint8_t kit[TXR_KIT_PARAMS];

    assert(txr_kit_factory_count() >= 10);
    for (int k = 0; k < txr_kit_factory_count(); k++) {
        const char *nm = txr_kit_factory_name(k);
        assert(nm && nm[0] && strlen(nm) <= 24);
        for (int j = 0; j < k; j++) assert(strcmp(nm, txr_kit_factory_name(j)));
        txr_kit_factory(k, txr_init_kit, kit);
        for (int i = 0; i < TXR_KIT_PARAMS; i++) assert(kit[i] <= 127);
        if (k == 0) assert(!memcmp(kit, txr_init_kit, TXR_KIT_PARAMS));
        else assert(memcmp(kit, txr_init_kit, TXR_KIT_PARAMS));

        txr_engine_kit(kit);
        render(l, r, SR);                   // let the kit settle (and smoothing glide)
        printf("txr kit %-8s", nm);
        for (int t = 0; t < 7; t++) {
            txr_hit_t h = { (uint8_t)t, 110, 60, TXR_NO_LOCK, 0, TXR_NO_LOCK, 0, false, 0 };
            txr_engine_trigger(&h);
            render(l + t * hit, r + t * hit, hit);
            float peak = 0;
            double lv = rms(l + t * hit, r + t * hit, 0, 4410, &peak);
            printf(" %.3f/%.2f", lv, peak);
            assert(lv > 0.002);             // it sounds
            assert(peak < 4.f);             // and isn't wildly loud
        }
        render(l + n, r + n, tail);         // then dies away
        double end = rms(l + n, r + n, tail - 4410, tail, NULL);
        printf("  tail %.5f\n", end);
        assert(end < 0.002);
        wav(dir, nm, l, r, n + tail);
    }

    // a kit file round trip, and a short / foreign one
    txr_kit_factory(3, txr_init_kit, kit);
    uint8_t buf[TXR_KIT_FILE_MAX], back[TXR_KIT_PARAMS];
    char name[25];
    size_t sz = txr_kit_pack(kit, "My Kit", buf, sizeof buf);
    assert(sz > 0);
    assert(txr_kit_unpack(buf, sz, txr_init_kit, back, name, sizeof name));
    assert(!memcmp(kit, back, TXR_KIT_PARAMS) && !strcmp(name, "My Kit"));
    assert(!txr_kit_unpack(buf, sz - 1, txr_init_kit, back, name, sizeof name));
    assert(!txr_kit_unpack((const uint8_t *)"TXR2xxxxxx", 10, txr_init_kit, back, name, sizeof name));
    buf[5 + 6] = 100;                       // an older, shorter kit: the rest from the init kit
    assert(txr_kit_unpack(buf, 6 + 6 + 100, txr_init_kit, back, name, sizeof name));
    assert(!memcmp(back, kit, 100) && !memcmp(back + 100, txr_init_kit + 100, TXR_KIT_PARAMS - 100));
    free(l);
    free(r);
    printf("test_txr02_kits: OK\n");
    return 0;
}
