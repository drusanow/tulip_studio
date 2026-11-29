# DX7

A 6-operator FM synth for Tulip Studio (role: **SYNTH**) that plays DX7 voices, as the
Tulip does with AMY. The 128 voices the Tulip has are built in, and any DX7 bank
(`.syx`) you put in `/files/dx7/` plays as it is. It runs on its own from its tile on the
start page, or in the Studio, played from MIDI IN or from a sequencer track routed to it.

| VOICE | EDIT |
|---|---|
| ![panel](img/dx7_1_panel.png) | ![edit](img/dx7_4_edit.png) |
| **ALL VOICES** | **An algorithm** |
| ![voices](img/dx7_2_voices.png) | ![algorithm](img/dx7_3_algorithm.png) |

Two pages, **VOICE** and **EDIT**, from the buttons by the title.

## VOICE

* **VOICE:** where it came from (bank and number, YOURS, or the file), its name, **<**
  **>** to step through, **ALL VOICES**, **TRANSPOSE** in semitones, and 8 **VOICES**
  lights for what is sounding.
* **ALGORITHM:** **-** / **+** step through the 32, and the diagram under them redraws:
  the operators heard (the carriers, green) along the bottom bar, each modulator above
  what it modulates, and the feedback loop. The carriers are listed too, and their tabs
  below light up. **FBACK** is the feedback, 0-7.
* **LFO:** **SPEED**, **DELAY**, its depth on **PITCH** and on **AMP**, **P.SENS** (pitch
  mod sensitivity) and the **WAVE**: TRI, SAW DN, SAW UP, SQUARE, SINE, S + H.
* **OP 1 - OP 6:** each operator's
  * **LEVEL** (0-99): for a carrier, how loud; for a modulator, how bright;
  * frequency: the ratio (x 0.50 to x 31) or, on fixed-frequency operators, Hz.
    **COARSE** - / + steps the ratio, **FINE** - / + (hold to run) nudges it;
  * **ON**: switch the operator off to hear what it adds. This is kept with the sound,
    but not written into the voice.

LEVEL changes take effect from the next note; everything else plays at once.

## EDIT

* **QUICK** (for the whole voice): **ATTACK**, **DECAY**, **SUSTAIN**, **RELEASE** and
  **TONE**. In the middle (`--`) the voice is as it was. ATTACK, DECAY and RELEASE slow or
  speed up every operator's envelope rates; SUSTAIN raises or lowers the carriers'
  sustain level (L3); TONE turns the modulators up or down (brighter / duller). They don't
  change the voice data until you **SAVE** (or **SAVE AS**), which writes them in and puts
  them back to the middle. Picking another voice puts them back to the middle too.
* **OPERATOR:** **OP 1 - OP 6** picks the operator the page shows (green: a carrier).
  **RATIO / FIXED Hz** switches its frequency mode. The graph is its envelope, roughly to
  scale: from L4 through R1 / L1, R2 / L2, R3 / L3 (held while the key is down), then R4
  back to L4. **TUNE** is its detune (-7..+7), **VEL** its velocity sensitivity (0-7),
  **AMS** how much the LFO's AMP moves it (0-3), **R.SCL** how much faster its envelope
  runs up the keyboard (0-7).
* **OP n ENVELOPE:** its rates **R1-R4** and levels **L1-L4**, 0-99, as on a DX7 (a high
  rate is fast).
* **KEY SCALING:** the **BREAK** point (39 = C3) and how much the level falls to the left
  (**L.DEP**) and right (**R.DEP**) of it.
* **SYNC:** **OSC KEY** starts the operators at the same phase on each note; **LFO KEY**
  restarts the LFO.
* **PITCH ENVELOPE:** its rates and levels (L 50 is no change).

## Voices

* **ALL VOICES:** **1-32**, **33-64**, **65-96**, **97-128** (the Tulip's 128: brass,
  strings, pianos, organs, basses, bells, effects ...), **YOURS** and **FILES**.
  Tap one to play it; **CLOSE** goes back.
* **FILES** lists the `.syx` files in `/files/dx7/` (put them there from the launcher's
  web page or `tools/tulip.py`). Tap a file to see its voices, then tap one to play it.
  A 32-voice bank (4104 bytes) and a single voice (163 bytes) both work.
* **SAVE** keeps the sound over one of yours; on any other it asks for a name (10
  letters, the DX7's), like **SAVE AS**. **DEL** (tap twice) deletes one of yours. Yours
  are in `/files/dx7/voices.json`, 32 at most.
* The sound you were on is kept in `/files/dx7/dx7.json` a moment after a change; a Studio
  patch keeps it too.

## MIDI and notes

* **MIDI IN** - / + in the header: a channel 1-16, OMNI, or OFF (routed tracks only).
* Notes, velocity (each operator's velocity sensitivity, as in the voice) and the pitch
  wheel (2 semitones).
* 8 voices: a 9th note takes the voice released longest ago, else the oldest. A few
  effect voices (ST.HELENS) hold their sound after the key is let go, as they do on a
  DX7, until the voice is needed.

## How it is made

* `core/dx_dsp.c`: the engine, in plain C (tested on the PC: `tests/test_dx7.c`). The
  operators' envelopes, keyboard level and rate scaling, velocity and the pitch envelope
  follow the open-source MSFA engine (as in Dexed and AMY); the 32 algorithms are
  MSFA's table, with feedback on the operator that feeds itself.
* `core/dx_voice.c`: voice data, names, and reading `.syx` banks.
* `core/dx_presets.c`: the 128 voices, from AMY's `default-dx7-patches.bin` (MIT licence).
