# PLAITS

A macro oscillator: Mutable Instruments' **Plaits**, as in VCV Rack's *Macro Oscillator 2*
(Audible Instruments), laid out for the Tulip. One voice, with 16 synthesis models, a
low-pass gate and an internal envelope. It plays notes from MIDI IN, or from a sequencer
track routed to it in the Studio.

![PLAITS](img/plaits_1_panel.png)

## The panel

The controls are the module's:

| On the Tulip | On the module | What it does |
|---|---|---|
| **MODEL**: 16 buttons | the two MODEL buttons | top row: the pitched models; bottom row: noise and drums |
| **FREQUENCY** | FREQ | -4 to +4 octaves around the note you play |
| **HARMONICS**, **TIMBRE**, **MORPH** | the same | each model's three controls (see below) |
| **TIMBRE MOD**, **FM**, **MORPH MOD** | the three attenuverters | -100% to +100%: how far each note's envelope moves TIMBRE, the pitch and MORPH |
| **LPG COLOUR** | LPG colour | the low-pass gate from VCA (left) to filter (right) |
| **LPG DECAY** | LPG decay | how long a note rings |
| **OUT / AUX** | the OUT and AUX jacks | which output you hear; in between, a mix |
| **LEVEL**, **VELOCITY** | (new) | output level, and how much a note's velocity sets its level |

**NOTES:**
* **TRIG** works as if the TRIGGER and V/OCT inputs were patched. Each note pings the
  low-pass gate, and the three amounts apply.
* **GATE** works as if only V/OCT were patched. The oscillator sounds while a key is held:
  the LPG is open and the envelope amounts do nothing.

Only one note sounds at a time. While you hold several keys, the last one plays; letting it
go returns to the one before, without a new trigger.

## The models

| | Model | HARMONICS / TIMBRE / MORPH |
|---|---|---|
| VA | pair of classic waveforms | detune / variable square / variable saw |
| WAVESHAPE | waveshaping oscillator | waveshaper / fold amount / waveform asymmetry |
| FM | two-operator FM | frequency ratio / modulation index / feedback |
| FORMANT | granular formant oscillator | formant ratio / formant frequency / formant width |
| HARMONIC | harmonic oscillator | number of bumps / prominent harmonic / bump shape |
| WAVETABLE | wavetable oscillator | bank / row / column |
| CHORDS | chords | chord type / inversion and transposition / waveform |
| SPEECH | vowels and speech | type of synthesis / species / phoneme or word |
| SWARM | granular cloud | pitch spread / grain density / grain duration |
| NOISE | filtered noise | filter type / clock frequency / resonance |
| DUST | particle noise | frequency spread / density / filter type |
| STRING | inharmonic string | inharmonicity / excitation brightness / decay |
| MODAL | modal resonator | material / excitation brightness / decay |
| BASS DRUM | analog bass drum | attack sharpness / brightness / decay |
| SNARE | analog snare drum | tone / noise balance / decay |
| HI-HAT | analog hi-hat | metallic tone / high-pass / decay |

## Presets

* **The factory presets:** 29 sounds across the models, made for this app. VCV's module
  doesn't ship presets to port.
* **Your own:** SAVE, SAVE AS and DEL work as in Sloe. They're kept in
  `/files/plaits/presets.json`.
* **Studio patches:** these keep the sound and the MIDI channel.

## MIDI

* **MIDI IN:** one channel, OMNI, or OFF (routed tracks only). The default is channel 1.
* **In the Studio:** any sequencer track can be routed to PLAITS on the home page.

## Notes

* The DSP is the open-source Plaits code by Émilie Gillet (MIT licence), from
  `pichenettes/eurorack`. VCV's GPL module code was only used as a reference for the
  controls.
* The DSP runs at 44.1 kHz, the Studio's rate. The original's 48 kHz constants are changed
  and marked `Tulip Studio` in the source.
* The CHORDS engine's setup read past the end of its chord table. This is fixed and marked.
* When no note has played for 8 seconds, or the gate is shut in GATE mode, PLAITS skips its
  audio work.
