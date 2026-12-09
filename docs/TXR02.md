# TXR 02

A synth drum machine for Tulip Studio, built on the **open-source sound engine of the Erica
Synths LXR-02** (GPL-3.0). The voices, the transient samples, the filters, the LFOs, the
velocity routing and the FX bus are the LXR-02 firmware's own C code, run on the Tulip at
44.1 kHz. The sequencer is a port of the LXR-02's, played on the Studio's master clock.

TXR 02 is not made, sold or endorsed by Erica Synths. "Erica Synths", "LXR" and "LXR-02"
are theirs; the names appear here only to say where the code comes from.

It's a Studio app (role: **DRUMS**), so it runs in two ways:

* **STUDIO:** alongside the other apps, on one clock.
* **TXR 02:** on its own, from its tile on the launcher's start page.

Either way it can send a **CV clock** on the Mabee DAC (in the Studio, unless a sequencer
has the DACs).

| SEQ | SOUND |
|---|---|
| ![seq](img/txr02_1_seq.png) | ![sound](img/txr02_2_sound.png) |
| **SOUND: the snare's LFO** | **SOUND: FX** |
| ![lfo](img/txr02_3_snare_lfo.png) | ![fx](img/txr02_4_fx.png) |
| **KIT** | **PROJECT** |
| ![kit](img/txr02_6_kit.png) | ![project](img/txr02_5_project.png) |

*(Rendered from the real UI code by `tools/ui_preview`.)*

## The voices

Six voices on seven tracks, as on the LXR-02:

| Track | Voice |
|---|---|
| DRUM 1, 2, 3 | Three drum voices: an oscillator with a pitch envelope, FM from a second oscillator (or a mix of the two), a click sample, a filter. Kicks, toms, blips |
| SNARE | An oscillator plus filtered noise, with a pitch envelope and repeats (claps) |
| CYMBAL | Three oscillators, the first frequency-modulated by the other two |
| CL HAT, OP HAT | One hat voice with two decays: the closed hat cuts the open one |

Each voice also has an LFO (8 shapes, free or synced to the tempo, on any of the voices'
settings), a velocity target, drive, a sample-rate reducer, pan, and an output: either
stereo pair, a side of one, or the **FX** bus. The FX bus has one effect at a time: drive
(tube, fold, clip), ring modulation, a compressor, or a delay (normal or ping-pong).

## The pages

| Page | What's on it |
|---|---|
| **SOUND** | Pick a voice (DRUM 1-3, SNARE, CYMBAL, HIHAT, or FX), then one of its pages: **OSC**, **AMP**, **MOD** (pitch envelope and velocity), **FM**, **TRANS** (the click sample), **FILTER**, **LFO**, **MIX**. Every setting is a slider: drag left or right. The pads at the bottom play the tracks. **RENAME** names the kit, **INIT KIT** (tap twice) starts again from the LXR-02's init kit. More kits, and saving your own: the KIT page |
| **KIT** | **FACTORY KITS**: 13 kits made for TXR 02 (Init, Deep, Punch, Dusty, Metal, Grit, Space, Minimal, Breaks, Tom Tom, Ring, Soft, Squash). Tap one and it plays at once; the patterns stay. **UNDO** brings back the kit you had before. **YOUR KITS**: **SAVE AS...** keeps the kit as it is now under a name, **SAVE** writes over the one picked, **DELETE** (tap twice) removes it. The pads play the tracks |
| **SEQ** | The 7 tracks, 16 steps of the bar shown (**BAR 1-4**: a pattern is up to 64 steps). Tap an empty step to set it; tap a set step to pick it, and again to clear it. The picked step's **VELOCITY**, **CHANCE** (the probability it plays), **NOTE**, **FLAM** (x2 to x8), **SHIFT** (off the grid, early or late) and two **LOCKs** (any of the track's sound settings, for that step alone) are the sliders below. Above: the picked track's **LEN** (each track has its own length), the pattern's **SHUFFLE**, **EUCLID** (spreads that many hits evenly over the track), **CLEAR** (tap twice). The track name plays it; **M** mutes, **S** solos. While it plays, a single mark above the tracks shows the step (it follows the longest track) |
| **PROJECT** | Projects (load, save, save as, delete, new), the clock (Studio's INT or MIDI), MIDI clock out, the CV clock, and the MIDI channel for notes in |

### Patterns and the chain

At the bottom of SEQ: **A-D** pick a bank, **1-16** a pattern in it (64 in all). A pattern
in grey is empty.

* While stopped, the pattern changes at once.
* While playing, the pattern tapped comes in **when the one playing ends** (its longest
  track), as on the LXR-02, blinking yellow until then. Tap it again to stay.
* **ADD** puts the pattern shown at the end of the chain; **UNDO** takes the last one off;
  **CLR** empties it. With **CHAIN** on, the chain plays in turn and loops; the one
  playing is shown in [brackets].
* **COPY** / **PASTE** copy a whole pattern to another.

### Kits

A kit is the sound alone: every setting of the six voices and the FX. Your kits are kept
in `/files/txr02/kits/<name>.kit` (up to 24). A project keeps its own kit too, so a
project sounds the same when it's loaded whatever kit you had.

Some factory kits use the FX bus: **Grit** sends every voice through the drive, **Space**
echoes the snare, DRUM 3 and the hats, **Ring** ring-modulates the toms and cymbal and
**Squash** compresses the lot. Their voices' **Output** (the MIX page) is set to **FX**.

### Projects

A project is everything: the kit, the 64 patterns, the chain, the mutes and the tempo.
Projects are kept in `/files/txr02/projects/<name>.txr` (up to 32). What you're playing
is also kept by itself in `/files/txr02/state.txr` and comes back next time. In a Studio
patch, TXR 02 saves its whole project (the tempo is the patch's).

## MIDI

Notes in on the channel set on PROJECT (10 by default; OMNI or OFF too) play the tracks,
with their velocity:

| Note | Track |
|---|---|
| 36 | DRUM 1 |
| 45 | DRUM 2 |
| 48 | DRUM 3 |
| 38 | SNARE |
| 49 | CYMBAL |
| 42 | CL HAT |
| 46 | OP HAT |

## How close it is to the LXR-02

The sound is the LXR-02's own engine code, with these changes for the Tulip:

* The output runs at 44,100 Hz (the LXR-02 runs at about 44,140 Hz), in the same 64-sample
  blocks: envelopes and LFOs step once per block, as on the original.
* To save CPU, the voices are computed at half that rate, 22,050 Hz, and doubled back up
  for the mixer, the decimator and the FX bus, which stay at 44,100 Hz. This roughly
  halves what the voices cost. The price is in the top octave:
  * nothing from the voices goes above about 11 kHz, so hats and cymbals are duller and
    about a quarter quieter, and high, bright sounds alias (a grainier, lo-fi top end);
  * a filter's cutoff tops out at about 10 kHz (a setting above that acts as 10 kHz);
  * pitches, decays, envelopes and the transients keep their timing and tuning.
  `TXR_VDIV` in `third_party/lxr/Inc/Soundengine/config.h` is the switch: 1 computes the
  voices at the full rate again.
* The sequencer's timing follows the Studio clock. Flam and shift work in the LXR-02's
  24 pulses per step. Shuffle delays every other 16th by the LXR-02's amount, but keeps
  the tempo steady (the original's clock slows a little with shuffle on).
* A step's hit starts on the 64-sample block nearest to it (within 0.7 ms).
* On the LXR-02, a flam or shift on one track can cut a note on another. Here each track
  keeps its own.
* The engine computes in single precision (`float`) where the LXR-02 uses `double`: the
  ESP32-S3 has no double-precision FPU (`port/shim/txr_float.h`). The PC tests give the
  same levels either way.
* A voice that has finished sounding (its amp envelope ended, and silent for 4 blocks)
  isn't computed until its next hit; the LXR-02 computes every voice all the time.
* Divisions in the per-sample paths use the ESP32-S3's reciprocal instruction (as exact as
  a float holds) instead of a library call. The filter works out its two divisions once
  per block rather than per sample, and soft-clips its state once per sample rather than
  twice; the oscillators interpolate in 32-bit rather than 64-bit integers. These don't
  change the sound.
* Every 2 seconds the serial log shows the engine's cost: `txr02: engine N% of a core:`
  with each voice (d1 d2 d3 sn cy hh), the FX and the rest, and how many voices are awake.
* The delay's memory holds 32-bit floats (the original uses 16-bit half floats).
* The reverb, the morph between kits and the LXR-02's own preset and sample files are not
  part of this version.
* The open-source code has only the init kit. TXR 02's factory kits are its own, made as
  changes to the init kit (`core/txr_kits.c`); they are not the LXR-02's presets.
* The outputs are AC-coupled, as on the hardware: a filter at about 3 Hz takes off the
  steady offset the tube drive adds (on the LXR-02 the output stage does this).

The DSP load is shown in the header (**DSP %**), and in more detail on the serial log.
The cost on the Tulip is still being measured.

## The code and its licence

* `modules/mod_txr02/third_party/lxr/`: the LXR-02 firmware's sound engine, from
  [github.com/erica-synths/lxr-desktop-app](https://github.com/erica-synths/lxr-desktop-app).
  It is **GPL-3.0-only**, with the additional terms in `third_party/lxr/NOTICE.md`
  (`LICENSE` is the GPL). Every change made for the Tulip is marked `Tulip Studio:` in
  the file.
* The transient (click) samples are the LXR-02's: 12 sounds of 50 ms, 8-bit. Their
  source file names one of them as `4102__patchen__atik-2-10-stereoatik`, a sound from
  Freesound.
* `modules/mod_txr02/core/`: the engine's wrapper, the sequencer (a port of the
  LXR-02's), the project and kit files, the factory kits and the SOUND page's parameter
  list. Pure C, tested on the PC (`tests/test_txr02.c`, `tests/test_txr02_kits.c`,
  `tests/test_txr02_seq.c`). The tables are packed with
  `tools/make_txr_tables.py`.
* `modules/mod_txr02/port/shim/`: small stand-ins for the STM32 headers the engine
  includes.
* The names of settings and values on the screen are this app's own.

Because TXR 02 includes GPL-3.0 code, **a `studio.bin` that contains it is covered by the
GPL-3.0 as a whole**: anyone you give the binary to is entitled to its full source code.
