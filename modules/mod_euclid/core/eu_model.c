// eu_model.c - see eu_model.h.
#include "eu_model.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"

const char *const EU_RATE_NAME[EU_NRATES] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4"};
const uint8_t EU_RATE_TICKS[EU_NRATES] = {3, 4, 6, 8, 12, 24};

void eu_defaults(eu_state_t *s) {
    memset(s, 0, sizeof *s);
    // a beat to start from, on Drumster9: kick, snare, hats, clap, toms
    static const uint8_t ST[EU_TRACKS] = {16, 16, 16, 16, 12, 16, 16, 16};
    static const uint8_t HI[EU_TRACKS] = {4, 2, 7, 1, 5, 3, 0, 0};
    static const uint8_t RO[EU_TRACKS] = {0, 4, 0, 14, 0, 2, 0, 0};
    static const uint8_t LN[EU_TRACKS] = {0, 1, 3, 2, 6, 4, 5, 0};
    for (int i = 0; i < EU_TRACKS; i++) {
        eu_track_t *t = &s->t[i];
        t->steps = ST[i];
        t->hits = HI[i];
        t->rot = RO[i];
        t->rate = 2;   // 1/16
        t->note = (uint8_t)(48 + i * 2);
        t->vel = i == 0 ? 120 : 100;
        t->lane = LN[i];
        t->chance = 100;
        t->gate = 50;
        t->ch = 11;
        snprintf(t->dest, sizeof t->dest, "%s", i < 6 ? "drumster9" : "");
    }
}

void eu_clamp(eu_track_t *t) {
    if (t->steps < 1) t->steps = 1;
    if (t->steps > EU_MAX_STEPS) t->steps = EU_MAX_STEPS;
    if (t->hits > t->steps) t->hits = t->steps;
    if (t->rot >= t->steps) t->rot = 0;
    if (t->rate >= EU_NRATES) t->rate = 2;
    if (t->note > 127) t->note = 127;
    if (t->vel < 1) t->vel = 1;
    if (t->vel > 127) t->vel = 127;
    if (t->chance > 100) t->chance = 100;
    if (t->gate < 10) t->gate = 10;
    if (t->gate > 100) t->gate = 100;
    if (t->ch < 1 || t->ch > 16) t->ch = 1;
    t->dest[EU_DEST_LEN] = 0;
}

bool eu_hit(const eu_track_t *t, int i) {
    // Bresenham's spread (the same rhythms as Bjorklund's, up to rotation):
    // step k is a hit when k * hits wraps past a multiple of steps; turned
    // so the first hit falls on step 0, then by ROTATE
    int n = t->steps, k = t->hits;
    if (n < 1 || k < 1) return false;
    int j = ((i - t->rot) % n + n) % n;
    return (j * k) % n < k;
}

void eu_pattern_text(const eu_track_t *t, char *out, int n) {
    int i = 0;
    for (; i < t->steps && i < n - 1; i++) out[i] = eu_hit(t, i) ? 'x' : '.';
    out[i] = 0;
}

// --- drum machines ------------------------------------------------------------------------------

static const uint8_t D9_NOTE[7] = {36, 38, 39, 42, 46, 49, 45};   // Drumster9's GM notes
static const char *const D9_NAME[7] = {"KICK", "SNARE", "CLAP", "CL HAT", "OP HAT", "CRASH", "TOM"};
static const char *const GX_NAME[8] = {"DRUM 1", "DRUM 2", "DRUM 3", "DRUM 4", "DRUM 5", "DRUM 6", "DRUM 7", "DRUM 8"};

int eu_drum_lanes(const char *app) {
    if (!strcmp(app, "drumster9")) return 7;
    if (!strcmp(app, "gintonix")) return 8;
    return 0;
}

int eu_drum_note(const char *app, int lane) {
    int n = eu_drum_lanes(app);
    if (!n) return -1;
    lane = lane < 0 ? 0 : lane >= n ? n - 1 : lane;
    return !strcmp(app, "drumster9") ? D9_NOTE[lane] : 36 + lane;   // GinTonix: C1.. play its channels
}

const char *eu_drum_lane_name(const char *app, int lane) {
    int n = eu_drum_lanes(app);
    if (!n) return "";
    lane = lane < 0 ? 0 : lane >= n ? n - 1 : lane;
    return !strcmp(app, "drumster9") ? D9_NAME[lane] : GX_NAME[lane];
}

int eu_drum_default_ch(const char *app) {
    if (!strcmp(app, "drumster9")) return 11;
    if (!strcmp(app, "gintonix")) return 10;
    return 1;
}

// --- files ------------------------------------------------------------------------------------

#define F(k, f) {k, offsetof(eu_track_t, f)}
static const struct {
    const char *key;
    size_t off;
} FIELDS[] = {F("steps", steps), F("hits", hits), F("rot", rot), F("rate", rate), F("note", note),
              F("vel", vel), F("lane", lane), F("chance", chance), F("gate", gate), F("ch", ch)};
#define NFIELDS (int)(sizeof FIELDS / sizeof FIELDS[0])

cJSON *eu_to_json(const eu_state_t *s) {
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "tracks");
    for (int i = 0; i < EU_TRACKS; i++) {
        const eu_track_t *t = &s->t[i];
        cJSON *e = cJSON_CreateObject();
        for (int f = 0; f < NFIELDS; f++)
            cJSON_AddNumberToObject(e, FIELDS[f].key, *((const uint8_t *)t + FIELDS[f].off));
        cJSON_AddBoolToObject(e, "mute", t->mute);
        cJSON_AddStringToObject(e, "dest", t->dest);
        cJSON_AddItemToArray(a, e);
    }
    return o;
}

void eu_from_json(const cJSON *o, eu_state_t *s) {
    const cJSON *a = cJSON_GetObjectItem(o, "tracks");
    for (int i = 0; i < EU_TRACKS && cJSON_IsArray(a) && i < cJSON_GetArraySize(a); i++) {
        const cJSON *e = cJSON_GetArrayItem(a, i);
        eu_track_t *t = &s->t[i];
        for (int f = 0; f < NFIELDS; f++) {
            const cJSON *v = cJSON_GetObjectItem(e, FIELDS[f].key);
            if (cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint <= 255)
                *((uint8_t *)t + FIELDS[f].off) = (uint8_t)v->valueint;
        }
        const cJSON *v = cJSON_GetObjectItem(e, "mute");
        if (cJSON_IsBool(v)) t->mute = cJSON_IsTrue(v);
        v = cJSON_GetObjectItem(e, "dest");
        if (cJSON_IsString(v)) snprintf(t->dest, sizeof t->dest, "%s", v->valuestring);
        eu_clamp(t);
    }
}

// --- playing ------------------------------------------------------------------------------------

void eu_seq_init(eu_seq_t *q) {
    memset(q, 0, sizeof *q);
    for (int i = 0; i < EU_TRACKS; i++) {
        q->step[i] = -1;
        q->held[i] = -1;
    }
    q->rnd = 0x9E3779B9u;
}

static int put(eu_ev_t *out, int n, int max, int type, int tr, int note, int vel) {
    if (n < max) out[n] = (eu_ev_t){(uint8_t)type, (uint8_t)tr, (uint8_t)note, (uint8_t)vel};
    return n < max ? n + 1 : n;
}

int eu_seq_tick(eu_seq_t *q, const eu_state_t *s, uint32_t t, eu_ev_t *out, int max) {
    int n = 0;
    for (int i = 0; i < EU_TRACKS; i++) {
        const eu_track_t *tr = &s->t[i];
        if (q->held[i] >= 0 && (int32_t)(t - q->off_at[i]) >= 0) {
            n = put(out, n, max, EU_EV_OFF, i, q->held[i], 0);
            q->held[i] = -1;
        }
        int rt = EU_RATE_TICKS[tr->rate < EU_NRATES ? tr->rate : 2];
        if (t % (uint32_t)rt) continue;
        int st = (int)((t / (uint32_t)rt) % (uint32_t)(tr->steps ? tr->steps : 1));
        q->step[i] = (int8_t)st;
        if (tr->mute || !tr->dest[0] || !eu_hit(tr, st)) continue;
        if (tr->chance < 100) {
            q->rnd ^= q->rnd << 13;
            q->rnd ^= q->rnd >> 17;
            q->rnd ^= q->rnd << 5;
            if ((int)(q->rnd % 100) >= tr->chance) continue;
        }
        if (q->held[i] >= 0) n = put(out, n, max, EU_EV_OFF, i, q->held[i], 0);
        n = put(out, n, max, EU_EV_ON, i, tr->note, tr->vel);
        q->held[i] = tr->note;
        int len = rt * tr->gate / 100;
        q->off_at[i] = t + (uint32_t)(len < 1 ? 1 : len);
    }
    return n;
}

int eu_seq_all_off(eu_seq_t *q, eu_ev_t *out, int max) {
    int n = 0;
    for (int i = 0; i < EU_TRACKS; i++) {
        if (q->held[i] >= 0) n = put(out, n, max, EU_EV_OFF, i, q->held[i], 0);
        q->held[i] = -1;
        q->step[i] = -1;
    }
    return n;
}
