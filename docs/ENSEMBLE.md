# ENSEMBLE

A polyphonic synth built on the **4ms Ensemble Oscillator**: its firmware's oscillator core,
played from a keyboard. Each voice is an *ensemble* of oscillator pairs, tuned to a scale,
chained by cross FM, and shaped by TWIST and WARP. Around it are an amp envelope per voice,
two LFOs, a modulation envelope, a 6-slot modulation matrix and AMY's reverb.

It plays notes from MIDI IN, or from a sequencer track routed to it in the Studio. The mod
wheel (CC 1) is a modulation source.

![ENSEMBLE](img/ensemble_1_osc.png)

## How a voice sounds

The key you play sets the pitch of a voice's lowest pair. The other pairs sit above it:
**SPREAD** sets how far apart they are, and the **SCALE** chooses which notes they land on.
**ROOT** starts the ensemble higher up the scale, which changes the chord's voicing. Each
pair is two oscillators that crossfade from one scale note to the next. **NOTE GLIDE** sets
how smoothly they do that, from a jump to a slide.

## OSC: the module's panel

| Control | On the module | What it does |
|---|---|---|
| **12TET / OCTAVE / FREE** + **SCALE** | the Scale switch and knob | 30 scales: 10 in equal temperament (triads, fifths, semitones ...), 10 that repeat at the octave (harmonics, Pythagorean, just, 5- and 7-TET), 10 free (fifths spiral, whole tone, Messiaen modes, Bohlen-Pierce, Carlos alpha and beta) |
| **NOTE GLIDE** | Balance's second function | how pairs move between scale notes |
| **ROOT** | Root | where the ensemble starts on the scale (0 to 36 semitones up) |
| **PITCH** | Pitch | transposes everything, ±3 octaves |
| **SPREAD** | Spread | the distance between pairs, along the scale |
| **DETUNE** | Detune | detunes the pairs against each other |
| **BALANCE** | Balance | low pairs louder (left) or high pairs louder (right) |
| **CROSS FM** + **UP / ALL / DOWN** | Cross FM and its switch | each pair modulating the next, all of them, or the other way |
| **TWIST** + **FEEDBACK / PULSAR / CRUSH** | Twist and its switch | phase feedback, pulsar windowing, or bit crushing of the phase |
| **WARP** + **FOLD / CHEBY / SEGMENT** | Warp and its switch | wavefolding, Chebyshev harmonics, or a segment waveshaper |
| **FREEZE** | the Freeze input | holds the lower half's pitches while you play |
| **STEREO** | Warp's second function | which pairs go left and right: alternate, low / high, or the lowest / the rest |
| **VOICES**, **PAIRS** | (new) | how many notes at once, and how many pairs each |

## MOD: modulators

* **LFO 1** and **LFO 2:** 0.02 to 20 Hz, with sine, triangle, saw, square or sample-and-hold.
  They're shared by every voice.
* **MOD ENV:** an attack-decay envelope for each note.
* **MODULATION:** 6 slots, each a **source**, a **destination** and an **amount** (-100% to
  +100%).
  * Sources: LFO 1, LFO 2, MOD ENV, VELOCITY, WHEEL (CC 1), RANDOM (a new value each note)
    and KEY (the note's pitch).
  * Destinations: PITCH, ROOT, SPREAD, DETUNE, BALANCE, CROSS FM, TWIST, WARP and LEVEL.
  * The amount is in the control's own range: +100% of LFO 1 on WARP sweeps WARP all the
    way.

![ENSEMBLE MOD](img/ensemble_2_mod.png)

## AMP / FX

* **ATTACK, DECAY, SUSTAIN, RELEASE:** each voice's amp envelope.
* **VELOCITY:** how much a note's velocity sets its level.
* **LEVEL:** the output level.
* **REVERB, SIZE, DAMPING:** AMY's reverb, the one Drumster9 and Wavetron use.
* **MIDI IN:** the channel, OMNI or OFF (routed tracks only).

## CPU: the pair budget

The module runs 16 pairs on a processor made for it. On the Tulip, every app shares the
audio time, so all of ENSEMBLE's voices share a budget of **12 pairs**:

* 4 voices × 3 pairs, 6 × 2, 2 × 6, 1 × 12 ...
* PAIRS asks for more; the screen shows what you get.

A pair that has settled on a scale note costs one oscillator. While it glides between notes
it costs two: NOTE GLIDE, or ROOT and SPREAD moving. Silent voices cost nothing.

## Presets

* **The factory presets:** 16 sounds, including organ fifths, harmonic bells, a Bohlen-Pierce
  pad, a crushed bass, a cross-FM metal and a 12-pair drone.
* **Your own:** SAVE, SAVE AS and DEL, kept in `/files/ensemble/presets.json`.
* **Studio patches** keep the sound and the MIDI channel.

## Notes

* The DSP is the 4ms firmware's oscillator core (BSD licence, Matthias Puech and Dan Green),
  from `4ms/enosc`. `modules/mod_ensemble/third_party/enosc/README.md` lists what was
  changed for the Tulip. The VCV Rack port (GPL) was only used as a reference.
* Not ported: LEARN (recording your own scales) and the module's calibration.
