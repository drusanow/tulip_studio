// eu_model.h - EUCLID's patterns: 8 tracks, each a Euclidean rhythm - HITS
// spread as evenly as they go over STEPS, turned by ROTATE - at its own
// rate, sent to a synth, a drum machine's lane, or MIDI OUT. Plain C:
// tested on the PC.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define EU_TRACKS 8
#define EU_MAX_STEPS 32
#define EU_TICKS 6          // ticks to a 1/16 (24 to a beat)
#define EU_NRATES 6
#define EU_DEST_LEN 15      // an app's name ("drumster9"), "midi" or ""

extern const char *const EU_RATE_NAME[EU_NRATES];
extern const uint8_t EU_RATE_TICKS[EU_NRATES];   // 1/32 .. 1/4

typedef struct {
    uint8_t steps, hits, rot;     // 1..32, 0..steps, 0..steps-1
    uint8_t rate;                 // EU_RATE_*
    uint8_t note, vel;            // MIDI note (synths, MIDI OUT), 1..127
    uint8_t lane;                 // a drum machine's lane
    uint8_t chance;               // 0..100 %: each hit plays with this chance
    uint8_t gate;                 // 10..100 %: how much of its step a note lasts
    uint8_t ch;                   // MIDI channel 1..16 (MIDI OUT, drum machines)
    bool mute;
    char dest[EU_DEST_LEN + 1];   // where it goes: "" off, "midi", or an app's name
} eu_track_t;

typedef struct {
    eu_track_t t[EU_TRACKS];
} eu_state_t;

void eu_defaults(eu_state_t *s);
void eu_clamp(eu_track_t *t);
// is step i (0..steps-1) of the track a hit?
bool eu_hit(const eu_track_t *t, int i);
// the pattern as text, 'x' and '.' (for tests and the read-outs)
void eu_pattern_text(const eu_track_t *t, char *out, int n);

// the drum machines this knows the lanes of: a lane's note and name
int eu_drum_lanes(const char *app);                 // 0: not a drum machine it knows
int eu_drum_note(const char *app, int lane);
const char *eu_drum_lane_name(const char *app, int lane);
int eu_drum_default_ch(const char *app);

struct cJSON;
struct cJSON *eu_to_json(const eu_state_t *s);
void eu_from_json(const struct cJSON *o, eu_state_t *s);   // missing keys keep their values

// --- playing (rt task) ---------------------------------------------------------------------

enum { EU_EV_ON = 1, EU_EV_OFF };
typedef struct {
    uint8_t type, track, note, vel;
} eu_ev_t;

typedef struct {
    int8_t step[EU_TRACKS];       // the step each track is on (-1 before its first)
    uint32_t off_at[EU_TRACKS];   // tick its held note ends
    int16_t held[EU_TRACKS];      // the note it holds (-1 none)
    uint32_t rnd;
} eu_seq_t;

void eu_seq_init(eu_seq_t *q);
// What tick t (from the top of the song) brings: note-offs, then hits. The
// note sent is the track's note (the caller turns it into a lane for drums).
int eu_seq_tick(eu_seq_t *q, const eu_state_t *s, uint32_t t, eu_ev_t *out, int max);
int eu_seq_all_off(eu_seq_t *q, eu_ev_t *out, int max);
