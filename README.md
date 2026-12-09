# TULIP STUDIO

Native ESP32-S3 firmware for the [Tulip Creative Computer](https://github.com/shorepine/tulipcc),
with no MicroPython or AMY.

**One set of apps, two ways to run them.** The start page has two sections:

* **The apps, each on its own:** metroseq and SEQ101 (sequencers), GinTonix, Drumster9 and TXR 02
  (drum machines), Sloe, Wavetron, JUNO-6, DX7, PLAITS and ENSEMBLE (synths), and EUCLID (rhythm sequencer).
* **STUDIO:** the same apps together on one clock. It opens on STUDIO SETUP, where you
  pick the apps you want; the Studio page then shows only those.

The apps are written once, against one runtime ([docs/APPS.md](docs/APPS.md)). Each
gets the clock, MIDI and CV services for its role:

| Role | Gets |
|---|---|
| **Drum machines** | a CV clock out, MIDI IN, MIDI clock out (and in) |
| **Sequencers** | CV gate and pitch, MIDI OUT, MIDI clock in and out |
| **Synths** | MIDI IN, and notes from any sequencer track routed to them |

**Making your own app** (a synth, drum machine or sequencer): see
**[docs/APPS.md](docs/APPS.md)**. It covers what an app needs, a template to copy, and
how to have Claude or another coding assistant write one (§8; `CLAUDE.md` gives the
assistant the project's rules).

**Adding an app:** drop a folder in `modules/`, rebuild (on your computer, or in the
cloud on every push to GitHub), upload `studio.bin`. It then appears on the start page
and in the Studio.

**Experimental:** an app can also be built as an `.elf` file and copied to
`/files/studio/apps/`. Tulip Studio loads it at start-up, with no new `studio.bin`
(see [docs/APPS.md §7](docs/APPS.md#7-loading-apps-from-files-an-experiment); not yet
tried on a Tulip).

* **[The launcher](docs/LAUNCHER.md)**: the start page.
  * Tiles for each app, STUDIO, and any other app images; a file browser to make
    folders, rename and delete.
  * Join Wi-Fi, then move apps and files from **any browser** (`http://tulip.local`) or
    a terminal (`tools/tulip.py`).
  * Settings, touch calibration, and a **debug REPL** (on screen and over USB serial).
* **[Studio](docs/STUDIO.md)**: several apps running **at the same time on one clock**.
  * STUDIO SETUP: pick the apps for the Studio, and come back to add or take out more at
    any time. Only the apps you pick use CPU, RAM or audio time.
  * Switch between them with the blue square, as on the original Tulip.
  * Tags: metroseq and SEQ101 (SEQUENCER, CV), GinTonix, Drumster9 and TXR 02 (DRUMS), Sloe,
    Wavetron, JUNO-6, DX7, PLAITS and ENSEMBLE (SYNTH).
  * One tempo and transport, MIDI clock / Start / Stop for all of them.
  * A mixer on the Studio home page: a level, mute, solo and peak meter per app.
  * Every sequencer's tracks can play a synth on the Tulip (Sloe, Wavetron, JUNO-6, DX7, PLAITS, ENSEMBLE),
    or go out of MIDI OUT.
  * **Studio patches:** the whole session - tempo, apps, mixer, routing, and every app's
    sounds, patterns and presets - saved to one JSON file and loaded back.
* **metroseq**: a port of [`reference/metropolix_tulip.py`](reference/metropolix_tulip.py).
  It is a Metropolix-style two-track CV sequencer driving Makerfabs Mabee (GP8413) DACs,
  with rock-solid timing. Design and verification are in
  **[docs/INVESTIGATION.md](docs/INVESTIGATION.md)**.
  * It starts on its starter pattern with no preset picked: tap a preset to play it.
  * 10 presets under the tracks. They save themselves as you edit, and a new one comes
    in on the next bar, in time with the other apps (SET → Preset switch: BAR, 2 BARS,
    4 BARS or TRK 1 END; [§9](docs/INVESTIGATION.md#9-follow-up-presets-on-the-seq-page-range-midi-out)).
  * A RANGE of 1-4 octaves for the sliders, MIDI out per track, and a MIDI CC per MOD
    lane.
* **[GinTonix](docs/GINTONIX.md)**: a port of
  [`reference/gintonix/gintonix.py`](reference/gintonix/gintonix.py), the
  Microtonic-style drum machine **created by Bert Pauzé** as open source for the AMYboard.
  * 8 synth drums, 12 patterns, morph, fills, the kit bank.
  * Native DSP, sample-accurate on the master clock.
  * Your Python kit and bank files load as they are.
* **Sloe**: a small subtractive synth, the destination for routed sequencer tracks.
  It runs in the Studio or on its own, played from MIDI IN.
  Factory presets plus your own: **SAVE**, **SAVE AS** and **DEL** in its header (yours
  are marked `*`, in `/files/sloe/presets.json`).
* **[Wavetron](docs/WAVETRON.md)**: a port of the AMYboard sketch `wavetron_v1_2.py`, a
  dual wavetable synth.
  * 4 voices (MONO / UNISON / POLY), a 4 x 11 mod matrix with audio-rate FM, a filter and
    effects.
  * The 3-D wavetable waterfall, and your own WAV wavetables from `/files`.
  * The sketch's patch files load as they are.
* **[Drumster9](docs/DRUMSTER9.md)**: a port of the Python sketch
  `reference/drumster9/drumster9v6.py`, a 32-step drum machine.
  * The 155 Gamma 9001 samples from AMY built in (TR-808, TR-909, Linn 9000, MR-12, Tokyo
    Synthetics, 80s Power, Percussion, Acoustic, Extras), in 7 kits you can re-sample.
  * A-J patterns that switch on the downbeat, 4 FX buses (reverb, echo, filter, drive,
    EQ), a mixer, and the CV clock.
  * The sketch's project file loads as it is.
* **[SEQ101](docs/SEQ101.md)**: a 4-lane, 16-step note sequencer. Chords, note lengths
  from 1/16 to a bar, an arpeggiator per lane, lane lengths of their own, 12 patterns a
  lane with chains, and each lane to MIDI OUT, CV A / B or a synth on the Tulip.
* **[JUNO-6](docs/JUNO.md)**: a port of the Tulip's Juno (`juno6.py` on AMY), a 6-voice
  Juno-6 / 106 style polysynth with a panel laid out like the instrument's.
  * DCO (pulse with PWM, saw, sub, noise), a 24 dB VCF, VCA on the envelope or gate, LFO
    with delay, HPF and the chorus (I, II, I+II).
  * The 128 Juno-106 factory patches in an 8 x 8 bank browser, plus your own.
* **[DX7](docs/DX7.md)**: a 6-operator FM synth that plays DX7 voices, as the Tulip does
  with AMY.
  * The 32 algorithms, operator envelopes, scaling and velocity as on a DX7; 8 voices.
  * The Tulip's 128 voices built in, your own, and any DX7 bank (`.syx`) from
    `/files/dx7/`; the algorithm drawn as on the DX7, and an EDIT page for every
    envelope, key scaling, the pitch envelope and quick ATTACK / DECAY / SUSTAIN /
    RELEASE / TONE controls.
* **[EUCLID](docs/EUCLID.md)**: an 8-track Euclidean rhythm sequencer. Each track is a
  number of hits spread over its steps, turned, at its own rate (1/32 to 1/4, triplets),
  with velocity, chance and gate; it plays a drum machine's lane, a synth, or MIDI OUT,
  set on its SETTINGS page.
* **[PLAITS](docs/PLAITS.md)**: Mutable Instruments' Plaits macro oscillator, laid out
  like VCV's Macro Oscillator 2.
  * 16 models (VA, FM, chords, speech, strings, drums ...), with HARMONICS, TIMBRE, MORPH,
    the three envelope amounts and the low-pass gate.
  * A FILTER page (LP12, LP24, BP, HP, NOTCH, drive, its own envelope) and a MOD page
    (two LFOs, a mod envelope and a 6-slot modulation matrix).
  * Factory presets plus your own, and MIDI in.
* **[ENSEMBLE](docs/ENSEMBLE.md)**: the 4ms Ensemble Oscillator as a polyphonic synth.
  * Each voice is an ensemble of oscillator pairs on one of 30 scales, with cross FM,
    TWIST and WARP.
  * Two LFOs, a modulation envelope and a 6-slot modulation matrix.
  * AMY's reverb, factory presets plus your own, and MIDI in with the mod wheel.
* **[TXR 02](docs/TXR02.md)**: a synth drum machine on the Erica Synths LXR-02's
  open-source sound engine (GPL-3.0; not made or endorsed by Erica Synths).
  * Six voices on seven tracks (3 drums, snare, cymbal, closed and open hat), with the
    LXR-02's oscillators, FM, click samples, filters, LFOs and FX bus.
  * Its sequencer: 64 patterns of up to 64 steps, velocity, chance, flam, shift and two
    parameter locks per step, a length per track, shuffle, Euclid, and a pattern chain.
  * 13 factory kits and your own; projects, Studio patches, MIDI notes in.
  * The voices run at 22,050 Hz to keep the CPU load down (a lo-fi top end).
* **[`docs/templates/mod_example`](docs/templates/mod_example)**: the smallest complete
  app, as a template.

| Studio home | GinTonix |
|---|---|
| ![studio](docs/img/studio_1_home.png) | ![gintonix](docs/img/gintonix_1_main.png) |
| **Wavetron** | **Sloe** |
| ![wavetron](docs/img/wavetron_1_osc.png) | ![sloe](docs/img/sloe_1.png) |
| **metroseq** | **Launcher** |
| ![seq](docs/img/1_seq.png) | ![home](docs/img/launcher_1_home.png) |
| **Drumster9** | **Drumster9: a sample from any bank** |
| ![drumster9](docs/img/drumster9_1_seq.png) | ![samples](docs/img/drumster9_3_samples.png) |
| **JUNO-6** | **DX7** |
| ![juno](docs/img/juno_1_panel.png) | ![dx7](docs/img/dx7_1_panel.png) |
| **EUCLID** | **DX7: EDIT** |
| ![euclid](docs/img/euclid_1_rings.png) | ![dx7 edit](docs/img/dx7_4_edit.png) |
| **PLAITS** | **ENSEMBLE** |
| ![plaits](docs/img/plaits_1_panel.png) | ![ensemble](docs/img/ensemble_1_osc.png) |
| **TXR 02** | **TXR 02: SOUND** |
| ![txr02](docs/img/txr02_1_seq.png) | ![txr02 sound](docs/img/txr02_2_sound.png) |

*(Device screens are rendered from the real UI code by `tools/ui_preview`.)*

## Credits

* **GinTonix** was created by **Bert Pauzé** as open source for the AMYboard / Tulip; it
  is ported to Tulip Studio here.
* **AMY** (Brian Whitman and Daniel PW Ellis, MIT licence): the JUNO-6 and DX7 patches,
  their curves and the reverb, and the Gamma 9001 drum samples.
* **PLAITS** uses Mutable Instruments' Plaits DSP and stmlib by **Émilie Gillet** (MIT
  licence, `modules/mod_plaits/third_party/LICENSE`). The controls follow VCV Rack's
  Macro Oscillator 2 (Audible Instruments).
* **ENSEMBLE** uses the 4ms Ensemble Oscillator firmware's DSP by **Matthias Puech and Dan
  Green** (BSD licence, `modules/mod_ensemble/third_party/enosc/LICENSE`).
* **TXR 02** uses the sound engine of the **Erica Synths LXR-02** firmware (GPL-3.0-only
  with the terms in `modules/mod_txr02/third_party/lxr/NOTICE.md`), including its
  transient samples. Erica Synths does not make or endorse TXR 02. Because of this code,
  a `studio.bin` that includes TXR 02 is covered by the GPL-3.0 as a whole.

What changed in each version: **[docs/RELEASES.md](docs/RELEASES.md)**.

## Layout

```
launcher/              the launcher (factory app): UI, file browser, Wi-Fi, web server, REPL
  main/web/            the web app (one self-contained HTML file)
apps/studio/           Tulip Studio: every app in modules/, run on its own or together
modules/               the apps (each an ESP-IDF component with an app.json)
  mod_metroseq/        the CV sequencer: engine/ (host-tested), platform/, ui/
  mod_gintonix/        the drum machine: core/ (host-tested), ui/
  mod_sloe/            the synth
  mod_wavetron/        the wavetable synth: core/ (host-tested), ui/
  mod_drumster9/       the sample drum machine: core/ (host-tested), ui/
  mod_seq101/          the 4-lane note sequencer: core/ (host-tested), ui/
  mod_juno/            the Juno-style polysynth: core/ (host-tested)
  mod_dx7/             the FM synth: core/ (host-tested)
  mod_euclid/          the Euclidean rhythm sequencer: core/ (host-tested)
  mod_plaits/          the macro oscillator: core/ (host-tested), third_party/ (Plaits DSP)
  mod_ensemble/        the Ensemble Oscillator synth: core/ (host-tested), third_party/ (4ms DSP)
  mod_txr02/           the synth drum machine: core/ (host-tested), ui/, third_party/ (LXR-02 engine)
components/
  tulip_studio/        the runtime: master clock, real-time task, MIDI in/out, the CV
                       clock, audio mixer, routing, the squares and the home page
  tulip_hal/           shared by every app: panel + LVGL, touch + calibration, I2C,
                       /files, settings, app lifecycle; partition table + base sdkconfig
  lvgl/                LVGL v9.2.2 (git submodule)
  mdns/                vendored from espressif/esp-protocols (tulip.local)
  elf_loader/          vendored from espressif/esp-iot-solution (loads .elf apps)
tools/tulip.py         push/pull/launch over Wi-Fi (Python standard library only)
tools/make_full_image.sh   build everything into tulip-full.bin
tools/build_elf_app.sh     build an app as a loadable .elf (experimental)
tools/tulip_abi.py         what a loaded app may call; the firmware's export table
tools/gen_gx_factory.py    GinTonix factory kits -> C (from gintonic_presets.py)
tools/make_d9_samples.py   the Gamma 9001 samples -> the samples partition image
tools/ui_preview/      render the on-device UIs to PNGs on a PC
tests/                 host tests and parity checks against the Python originals
reference/             the original MicroPython sketches (metroseq, GinTonix, Wavetron, Drumster9)
third_party/gamma9001/ the drum samples, from AMY (MIT)
```

## Flash it

**First time:** flash the full image over USB. It holds the launcher and Tulip Studio
(every app, preloaded), plus Drumster9's samples.

### From a web browser (no install)

1. Download `tulip-full.bin` from the latest
   [release](https://github.com/drusanow/tulip_studio/releases/latest).
2. Open Espressif's web flasher, **https://espressif.github.io/esptool-js/**, in
   **Chrome or Edge** on a computer. Firefox and Safari can't talk to USB serial ports.
3. Plug the Tulip into the computer with the **top USB port** (the UART one). If it
   doesn't show up in step 4, hold **BOOT**, tap **RESET**, then let go of **BOOT**.
4. Under **Program**:
   * set **Baudrate** to `921600` (use `460800` if it fails);
   * click **Connect**, and pick the Tulip's port in the browser's list (often
     "USB JTAG/serial debug unit", "CP210x" or "USB Single Serial").

   The page should then show `Chip is ESP32-S3`.
5. Set **Flash Address** to `0x0`, choose `tulip-full.bin` as the file, and click
   **Program**. It takes about 3 minutes for the 16 MB image.
   * **Don't** click **Erase Flash** first: it would wipe `/files`, and the full
     image doesn't need it.
6. When it says it's done, press **RESET** on the Tulip, or unplug it and plug it back
   in. The launcher starts, sets up `/files` on its first start, and shows the apps.

### From a terminal

```sh
pip install esptool
esptool.py --chip esp32s3 write_flash 0x0 tulip-full.bin    # top (UART) USB port
```

This replaces the Tulip firmware **and the area where Tulip keeps `/user`**, so back
your files up first. (Updating from an earlier image of this project keeps `/files`.
Since Drumster9 the app slots are 1.5 MB and the samples have their own partition:
flash the full image once, then push `studio.bin` as before. The older per-app `.bin`
copies in `/files/apps` are hidden from the start page; delete them in FILES if you
like.) To go back, flash a [Tulip release](https://github.com/shorepine/tulipcc/releases)
the same way.

**After that:** you don't need to flash again. To update, download `studio.bin` from a
newer release and put it on over Wi-Fi from the launcher's WI-FI page (or with
`tools/tulip.py push studio.bin --launch`). See
[docs/LAUNCHER.md](docs/LAUNCHER.md). To use your GinTonix banks and kits, copy your
Tulip's `/user/gintonix` folder to `/files/gintonix`.

## Build it

**In the cloud:** every push to GitHub runs `.github/workflows/build.yml`. Its
**tulip-studio** artifact (on the run's page in the Actions tab) holds:
* `studio.bin`;
* `tulip-full.bin`;
* the example app as an `.elf`.

A `v*` tag also makes a release.

**On your computer:** you need [ESP-IDF v5.3.x](https://docs.espressif.com/projects/esp-idf/en/v5.3.2/esp32s3/get-started/).

```sh
git clone --recursive <this repo>        # or: git submodule update --init
. $IDF_PATH/export.sh
tools/make_full_image.sh                 # -> tulip-full.bin (launcher + Tulip Studio + samples)

# develop an app (a folder in modules/, see docs/APPS.md):
cd apps/studio && idf.py set-target esp32s3 && idf.py build
../../tools/tulip.py --pin <PIN> push build/studio.bin --launch
```

**Apps are modules** compiled into the one Tulip Studio image.
* **Writing one:** what an app must provide to run both on its own and in the Studio,
  and why apps are compiled in rather than loaded from files, is in
  **[docs/APPS.md](docs/APPS.md)**.
* **The image:** the launcher reads Tulip Studio's app list from `studio.bin` itself.
  Other plain ESP-IDF `.bin` images still run from the start page
  ([docs/LAUNCHER.md](docs/LAUNCHER.md#2-packaging-apps-recommendation)).
* **Don't `idf.py flash` an app:** that overwrites the launcher. Push it instead.

## metroseq options (`idf.py menuconfig` → Metroseq)

| Option | Default | |
|---|---|---|
| `METRO_DAC_I2C_HZ` | 400000 | DAC write speed. Lower to 100000 if the timing panel shows I2C errors |
| `METRO_TOUCH_I2C_HZ` | 100000 | GT911 speed (Tulip's value) |
| `METRO_CV_SET_RANGE_10V` | y | Force each GP8413 into its 0–10 V range at boot |
| `METRO_DEFER_FLASH_WHILE_PLAYING` | y | Preset/project flash commits wait for STOP (presets save themselves; this only delays the flash write) |
| `METRO_TIMING_PROBE_GPIO` | -1 | Mirror TRK1 gate timing onto a pin for a scope (GPIO11 is MIDI OUT now: pick a free pin) |

**CV wiring:**
* **TRK 1:** Mabee at 0x59. VOUT0 = gate (0/5 V), VOUT1 = pitch, 1 V/oct over the full
  0–10 V (C0 = 0 V, C10 = 10 V).
* **Pitch range** (SET page): **0-10 V** for eurorack, or **0-5 V** for inputs that
  take ±5 V, such as AMYboard. In 0-5 V, a note above 5 V drops by octaves
  instead of clipping.
* **With an AMYboard sketch (Megatron, Wavetron):**
  * patch VOUT0 (gate) to CV1 and VOUT1 (pitch) to CV2;
  * on metroseq's SET page, set Pitch range to **0-5 V**;
  * on Megatron's CV CAL page, set **0V NOTE** to **12** (C0), so it reads volts the
    way metroseq sends them. Its default, 60, puts every note 4 octaves high.
* **TRK 2:** optional second Mabee with its A0 link cut (0x58).
* **MERGE T2>T1:** both tracks share 0x59, with TRK 1 taking priority.
* **MIDI:**
  * **IN** (GPIO12): clock, transport and MMC go to every app when the clock is MIDI
    (Studio home, or any app's settings: Clock `MIDI`); notes and CCs go by channel.
  * **OUT** (GPIO11): clock out (Studio home, or any app's settings), GinTonix pattern
    out, routed tracks, metroseq's MOD lane CCs.
* **CV clock** (drum machines): Mabee at 0x59, VOUT0 clock (1/16, 1/8, 1/4), VOUT1
  reset each bar or run. It runs while a drum machine is on and metroseq isn't (metroseq
  needs that DAC for TRK 1).
* **Calibration:** measure VOUT1 at two notes and edit `CAL[]` in
  `modules/mod_metroseq/platform/cv_dac.c`.
* **Power:** if the Tulip browns out at power-on with a DAC attached, power the DAC from
  its own 5 V supply with a shared ground.

## Tests (no hardware needed)

```sh
make -C tests test            # master clock, MIDI, metroseq engine (+ Python parity), GinTonix
                              # (player vs the Python, voices, files), Sloe, touch cal, launcher
python3 tests/test_web.py     # tulip.py + the web app in headless Chromium vs a mock device
make -C tools/ui_preview      # render every screen (needs Pillow)
python3 tests/web_mock.py     # run the web app locally against a mock device
```
