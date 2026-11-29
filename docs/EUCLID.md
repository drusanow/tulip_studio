# EUCLID

An 8-track Euclidean rhythm sequencer for Tulip Studio (role: **SEQUENCER**). Each track
spreads a number of **hits** as evenly as they go over its **steps**: 3 over 8 is the
tresillo, 5 over 8 the cinquillo, 4 over 16 four on the floor. Turn it with **rotate**,
give each track its own rate, and the rhythms drift against each other. In the Studio,
each track plays a drum machine's lane, a synth, or MIDI OUT.

| RINGS | SETTINGS |
|---|---|
| ![rings](img/euclid_1_rings.png) | ![settings](img/euclid_2_settings.png) |
| **PROJECTS** | |
| ![projects](img/euclid_3_projects.png) | |

## RINGS

* **The rings:** track 1 inside, track 8 outside. Each hit is a dash in its track's colour,
  over a dim ring marking every step (a little brighter on the picked track). A hit flashes white as it plays; rests,
  muted tracks and empty rings draw nothing while playing. One object draws them all, and a step change redraws only the two
  dashes it touches, so the page stays light on the CPU.
* **TRACKS:** tap a track to pick it; **M** mutes it. Beside each: hits / steps, the
  rotation and the rate.
* **The picked track** (hold - / + to run):
  * **STEPS** 1-32, **HITS** 0 to the steps, **ROTATE**;
  * **RATE:** 1/32, 1/16T, 1/16, 1/8T, 1/8 or 1/4;
  * **NOTE** (for a synth or MIDI OUT) or **LANE** (for a drum machine);
  * **VELOCITY**, **CHANCE** (each hit plays with this chance, for variation) and **GATE**
    (how much of its step a note lasts).
* **PLAY / STOP** and the tempo are the Studio's (the same in every app).

## SETTINGS

For each track:

* **SEND TO** (tap to step through): **OFF**, **MIDI OUT**, or any app on the Tulip
  that makes sound: GinTonix, Drumster9, Sloe, Wavetron, JUNO-6, DX7. The app has to be
  switched on in the Studio.
* **MIDI CHANNEL:** for MIDI OUT, and for a drum machine the channel it listens to. It is
  set to the drum machine's own when you pick it (GinTonix 10, Drumster9 11); change it here
  if you changed the drum machine's MIDI IN.
* **LANE / NOTE:** a drum machine's lane (Drumster9: KICK, SNARE, CLAP, CL HAT, OP HAT,
  CRASH, TOM; GinTonix: DRUM 1-8), or the note a synth or MIDI OUT plays.

A synth gets each track as one voice, like a routed sequencer track. On its own (not in
the Studio) only MIDI OUT has anything to play.

EUCLID starts from its starter beat. Keep your rhythms on the **PROJECTS** page (as
SEQ101's: LOAD, SAVE, SAVE AS..., DELETE with two taps), in `/files/euclid/projects`, or in
a Studio patch. The last session is also kept in `/files/euclid/euclid.json`, as a backup.

## How it is made

* `core/eu_model.c`: the patterns and the player, in plain C (tested on the PC:
  `tests/test_euclid.c`). A hit is where `k * hits` wraps past a multiple of the steps
  (Bresenham's spread, the same rhythms as Bjorklund's up to rotation).
* `eu_mod.c`: plays on the master clock's timeline at 24 ticks a beat, as SEQ101 does, and
  sends each note at its due time: to a synth's note input, to a drum machine's MIDI input
  (as if from MIDI IN), or out of MIDI OUT.
