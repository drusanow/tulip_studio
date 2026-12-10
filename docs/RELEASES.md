# Release notes

## Next (not released yet)

### New apps

* **TXR 02** ([docs](TXR02.md)): a synth drum machine on the Erica Synths LXR-02's
  open-source sound engine (GPL-3.0; not made or endorsed by Erica Synths).
  * Six voices on seven tracks: 3 drum voices, snare, cymbal, closed and open hat, with
    the LXR-02's own DSP code and transient samples, its FX bus (drive, ring mod,
    compressor, delay), LFOs and velocity routing.
  * SOUND: every setting of every voice, page by page as on the LXR-02, as sliders.
  * SEQ: 64 patterns (A-D x 16) of up to 64 steps; per step velocity, chance, note, flam,
    shift and two parameter locks; a length per track, shuffle, Euclid; a pattern chain.
  * KIT: 13 factory kits made for TXR 02, and your own kits in `/files/txr02/kits`.
  * PROJECT: projects in `/files/txr02/projects`, the setup, MIDI notes in.
  * The voices run at 22,050 Hz to save CPU (duller hats and cymbals); the mix and FX at
    44,100 Hz.
  * A `studio.bin` with TXR 02 in it is covered by the GPL-3.0 as a whole.
* **PLAITS** ([docs](PLAITS.md)): Mutable Instruments' Plaits macro oscillator, laid out
  like VCV Rack's Macro Oscillator 2.
  * All 16 models, in two banks: pitched, and noise and drums.
  * FREQUENCY, HARMONICS, TIMBRE and MORPH; the three envelope amounts; and the low-pass
    gate's colour and decay.
  * Notes from MIDI IN or a Studio track. TRIG mode pings the gate; GATE mode sounds
    while a key is held.
  * A FILTER page: LP12, LP24, BP, HP and NOTCH, with drive, key tracking and its own
    envelope.
  * A MOD page as on ENSEMBLE: two LFOs, a mod envelope and a 6-slot modulation matrix.
  * 29 factory presets plus your own.
* **ENSEMBLE** ([docs](ENSEMBLE.md)): the 4ms Ensemble Oscillator as a polyphonic synth.
  * Each voice is an ensemble of oscillator pairs on one of 30 scales: ROOT, PITCH,
    SPREAD, DETUNE, BALANCE, CROSS FM, TWIST and WARP, with the module's switches.
  * Up to 6 voices, sharing 12 oscillator pairs.
  * Two LFOs, a modulation envelope and a 6-slot modulation matrix (velocity, mod wheel,
    random and key too).
  * An amp envelope per voice, AMY's reverb, 16 factory presets plus your own.

### Changes

* **Fewer crashes with several apps on:** internal RAM had run out (the apps' globals
  filled it), so an app switched on could fail to make its note queue and crash in its
  sound (`assert failed: xQueueReceive`). About 85 KB of big UI and file buffers moved
  to PSRAM, and every app's sound now copes with a missing queue.
* **Audio on two cores:** an app playing on its own (or a few light ones) now renders on
  core 1, the audio core, instead of on core 0 beside the screen and touch. Core 0 takes
  an app only once core 1 is busy. A heavy app alone, like TXR 02, no longer slows the UI.
* **STUDIO SETUP:** the Studio opens on a page with every app, where you ADD the ones
  you want. The Studio page then shows only those, and **+ ADD / REMOVE APPS** goes back
  to add more or take some out (it asks first). ON / OFF on the home page is gone.
* **SOLO** on each app's mixer strip, beside MUTE. The level now runs across the whole
  tile.
* MUTE works for every app: before, apps after the eighth (JUNO-6, PLAITS, ENSEMBLE)
  couldn't be muted.
* **Launcher:** when a newly flashed `tulip-full.bin` holds a newer Tulip Studio than the
  copy in `/files/apps` (an earlier upload), the newer one now replaces it. Before, an
  uploaded `studio.bin` stayed, so a flashed update didn't show.
* Every released app keeps its place in the Studio, not just the first six, so new apps
  don't move the ones you have.

## v2.2.0

Tulip Studio `2.2.0`, launcher `1.1.0`. Each build shows its exact version, with the commit it
was built from (for example `2.2.0-fd48a74`), on the start page's STUDIO tile and on the web
page's FIRMWARE tab.

### New apps

* **JUNO-6** ([docs](JUNO.md)): a 6-voice polysynth in the style of the Juno-6 / 106, ported
  from the Tulip's Juno.
  * DCO (pulse with PWM, saw, sub, noise), a 24 dB VCF that self-oscillates, VCA on the
    envelope or the gate, an LFO with delay, a 4-step HPF and the chorus (I, II, I+II).
  * The 128 Juno-106 factory patches, in an 8 x 8 bank browser, plus your own.
  * The panel is laid out section by section, with vertical faders.
* **DX7** ([docs](DX7.md)): a 6-operator FM synth that plays DX7 voices.
  * The 32 algorithms, operator envelopes, keyboard scaling, velocity, the pitch envelope
    and the LFO, as on a DX7. 8 voices.
  * The Tulip's 128 voices, your own, and any DX7 bank (`.syx`) in `/files/dx7/`.
  * The algorithm is drawn as a diagram.
  * An EDIT page has every operator's envelope (with a graph), tuning, sensitivities, key
    scaling and sync, plus quick ATTACK / DECAY / SUSTAIN / RELEASE / TONE controls.
* **EUCLID** ([docs](EUCLID.md)): an 8-track Euclidean rhythm sequencer.
  * Each track spreads its hits over its steps, with rotation, its own rate (1/32 to 1/4,
    triplets too), velocity, chance and gate.
  * Each track plays a drum machine's lane, a synth on the Tulip, or MIDI OUT. You set
    this on its SETTINGS page.
  * The rings show hits as coloured dashes over a ring marking every step.
  * A PROJECTS page saves and loads your rhythms.

### Improvements

* **Reverb:** Drumster9 and Wavetron now use AMY's own reverb: the same algorithm, delay
  lengths, early reflections and settings as on the AMYboard. It is bigger and denser.
* **Web page** (`http://tulip.local`, while the start page shows), with four tabs:
  * **STUDIO PROJECTS:** Studio, SEQ101 and EUCLID projects: download, upload, rename and
    delete them.
  * **SOUNDS:** Wavetron wavetables, DX7 banks and voices, and JUNO-6 patches.
  * **FIRMWARE:** upload a new `studio.bin`. It installs on its next start.
  * **ALL FILES:** the file browser.
* **Sequencers start fresh:**
  * metroseq starts on its starter pattern with no preset picked. Edits don't write over a
    preset until you pick one.
  * SEQ101 and EUCLID start from their starter project.
  * Keep your work on their PROJECTS pages or in a Studio patch.
* **Start page:** every app tile fits without scrolling, with the transfer details in a
  strip along the bottom.
* **Smoother screens with 4 apps playing:**
  * SEQ101 and Drumster9 draw their playheads more cheaply.
  * EUCLID draws its rings as one object.
  * SEQ101 redraws a lane as soon as a chain switches its pattern.
* **Faders:** a new vertical fader widget for synth panels (`sw_fader`).

### Fixes

* **Web transfer** now starts reliably. Before, it could stay on WEB OFF or show a white
  page: the server failed to start when Wi-Fi had taken the memory it needed, and that
  kept port 80 blocked until a restart.
* **Studio projects:** loading big ones no longer runs internal RAM out. Patch files are
  now parsed in PSRAM, and DX7 voices are stored compactly.
* **Wavetron** no longer crashes if its effects can't get memory.

### Known issues

* The project DAVEWAVE (with JUNO-6, DX7 and the Wavetron reverb on) still crashes when it
  loads. We couldn't reproduce this off the device. A USB serial log of the crash will help.

### Installing

* **Fresh install, or to update the launcher:** flash `tulip-full.bin` at `0x0` over USB.
* **Tulip Studio only:** upload `studio.bin` on the web page's FIRMWARE tab, then start
  Tulip Studio. Check the new version on its tile.
* Studio routes and patches keep working: the first six apps keep their places, and new
  apps come after them.
