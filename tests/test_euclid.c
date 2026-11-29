// test_euclid.c - host tests for EUCLID's patterns and player.   make -C tests test
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "eu_model.h"

static int failures;
#define CHECK(cond, ...)                                        \
    do {                                                        \
        if (!(cond)) {                                          \
            failures++;                                         \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);       \
            printf(__VA_ARGS__);                                \
            printf("\n");                                       \
        }                                                       \
    } while (0)

static void pat(int steps, int hits, int rot, char *out) {
    eu_track_t t = {.steps = (uint8_t)steps, .hits = (uint8_t)hits, .rot = (uint8_t)rot};
    eu_pattern_text(&t, out, 40);
}

int main(void) {
    char p[40];
    // the classic rhythms (as Toussaint's paper lists them, up to rotation)
    pat(8, 3, 0, p);
    CHECK(!strcmp(p, "x..x..x."), "E(3,8) %s", p);      // tresillo
    pat(8, 5, 0, p);
    char twice[90];
    snprintf(twice, sizeof twice, "%s%s", p, p);
    CHECK(strstr(twice, "x.xx.xx.") != NULL, "E(5,8) %s", p);   // cinquillo, some rotation
    pat(16, 4, 0, p);
    CHECK(!strcmp(p, "x...x...x...x..."), "E(4,16) %s", p);
    pat(12, 7, 0, p);
    int n = 0;
    for (int i = 0; p[i]; i++) n += p[i] == 'x';
    CHECK(n == 7 && strlen(p) == 12, "E(7,12) %s", p);
    pat(8, 3, 1, p);
    CHECK(!strcmp(p, ".x..x..x"), "rotate 1: %s", p);
    pat(5, 0, 0, p);
    CHECK(!strcmp(p, "....."), "no hits: %s", p);
    pat(4, 4, 0, p);
    CHECK(!strcmp(p, "xxxx"), "all hits: %s", p);
    printf("patterns: tresillo, cinquillo, four on the floor, rotation\n");

    // playing: one bar of 4 / 16 at 1/16 gives 4 notes on the beats, each
    // let go half a step later
    eu_state_t s;
    eu_defaults(&s);
    for (int i = 1; i < EU_TRACKS; i++) s.t[i].dest[0] = 0;
    s.t[0] = (eu_track_t){.steps = 16, .hits = 4, .rate = 2, .note = 36, .vel = 100, .chance = 100, .gate = 50,
                          .ch = 10};
    strcpy(s.t[0].dest, "midi");
    eu_seq_t q;
    eu_seq_init(&q);
    eu_ev_t ev[16];
    int on_at[8], non = 0, noff = 0;
    for (uint32_t t = 0; t < 16 * EU_TICKS; t++) {
        int k = eu_seq_tick(&q, &s, t, ev, 16);
        for (int i = 0; i < k; i++) {
            if (ev[i].type == EU_EV_ON && non < 8) on_at[non++] = (int)t;
            if (ev[i].type == EU_EV_OFF) noff++;
        }
    }
    CHECK(non == 4 && on_at[0] == 0 && on_at[1] == 24 && on_at[2] == 48 && on_at[3] == 72, "hits %d at %d %d %d %d", non,
          on_at[0], on_at[1], on_at[2], on_at[3]);
    CHECK(noff == 4, "note-offs %d", noff);
    // 1/8T: 3 to a beat
    s.t[0].rate = 3;
    s.t[0].hits = 16;
    eu_seq_init(&q);
    non = 0;
    for (uint32_t t = 0; t < 24; t++) {
        int k = eu_seq_tick(&q, &s, t, ev, 16);
        for (int i = 0; i < k; i++) non += ev[i].type == EU_EV_ON;
    }
    CHECK(non == 3, "1/8T: %d to a beat", non);
    // mute and chance 0 play nothing; OFF plays nothing
    s.t[0].chance = 0;
    eu_seq_init(&q);
    non = 0;
    for (uint32_t t = 0; t < 96; t++) {
        int k = eu_seq_tick(&q, &s, t, ev, 16);
        for (int i = 0; i < k; i++) non += ev[i].type == EU_EV_ON;
    }
    CHECK(non == 0, "chance 0 played %d", non);
    printf("player: hits on the grid, note-offs, triplets, chance\n");

    // drum lanes
    CHECK(eu_drum_note("drumster9", 0) == 36 && eu_drum_note("drumster9", 3) == 42, "drumster9 notes");
    CHECK(eu_drum_note("gintonix", 7) == 43, "gintonix lane 8");
    CHECK(eu_drum_lanes("sloe") == 0, "sloe is no drum machine");

    // files: a round trip, and junk is clamped
    eu_defaults(&s);
    s.t[2].hits = 5;
    s.t[2].mute = true;
    strcpy(s.t[5].dest, "juno");
    cJSON *o = eu_to_json(&s);
    eu_state_t r;
    memset(&r, 0, sizeof r);
    eu_from_json(o, &r);
    cJSON_Delete(o);
    cJSON *a = eu_to_json(&s), *b = eu_to_json(&r);
    char *ta = cJSON_PrintUnformatted(a), *tb = cJSON_PrintUnformatted(b);
    CHECK(!strcmp(ta, tb), "round trip");
    cJSON_free(ta);
    cJSON_free(tb);
    cJSON_Delete(a);
    cJSON_Delete(b);
    o = cJSON_Parse("{\"tracks\":[{\"steps\":99,\"hits\":50,\"rot\":40,\"rate\":9}]}");
    eu_from_json(o, &r);
    cJSON_Delete(o);
    CHECK(r.t[0].steps == 32 && r.t[0].hits == 32 && r.t[0].rot == 0 && r.t[0].rate == 2, "clamped");
    printf("files: round trip, junk clamped\n");

    printf(failures ? "test_euclid: %d FAILED\n" : "test_euclid: all passed\n", failures);
    return failures != 0;
}
