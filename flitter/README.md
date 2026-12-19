# flitter

An [open-field](https://github.com/LaP0573/open-field) pack for the OP-1 Field on OS 1.7.3: **a classic multimode filter that refuses to sit still.**

flitter is a classic analogue-style filter for the OP-1 Field. On the surface it is four knobs: cutoff, resonance, a
smooth morph from low-pass through band-pass to high-pass, and mix. Hold shift and a second layer appears: **flit**
makes the cutoff jump to a new place in time with the tempo, **follow** makes the filter respond to how hard you play,
**spread** pulls left and right apart, and **tangle** lets all of them steer each other. Push resonance to the top and
the filter sings on its own, as an analogue filter does, and becomes an instrument you play with the cutoff. It costs
about 7% of the unit's audio budget at its busiest and changes nothing in the OP-1's own firmware.

## Use

1. On a synth or drum sound, hold **shift**, press **T3** and pick `flitter` from the list. For the master, press the
   mixer key, open the master effect's list and pick `flitter`.
2. Press **T3** to see its page. T3 again switches flitter off or on.

| Knob | What it does |
| --- | --- |
| Blue | cutoff: 20 Hz to 18 kHz |
| Ochre | resonance: 0 to 80 classic, 81 to 95 the edge of singing, 96 to 100 the filter sings on its own |
| Grey | mode: low-pass, band-pass, high-pass and everything between |
| Red | mix: dry to fully filtered |
| Shift + blue | flit: the cutoff jumps to a new random place on every step, in time with the tempo |
| Shift + click blue | flit's rate: 1/16, 1/8, 1/4, bar, rnd, 1/32 |
| Shift + ochre | follow: your playing moves the cutoff (level and velocity), up above 0, down below |
| Shift + grey | spread: left and right get different cutoffs |
| Shift + red | tangle: the others steer each other |

Pick flitter in the install page's pack list, or download [`flitter.pack`](flitter.pack) and add it with the **add your own** tile.
[TESTERS.md](TESTERS.md) says what still needs trying. [manual.md](manual.md) has the steps card by card, in the form open-field's install page shows beside a pack.
[changes.json](changes.json) says what each version brought.

## Tried on a unit

Version 14, on one OP-1 Field, OS 1.7.3, 16 Dec 2026, on open-field 0.51 (base 77) and 0.52 (base 79):

- on synth sounds, drum sounds (synth and sampled; on 0.52), the master and an fx train wagon
- every knob and shift value across its range, alone and together, and every flit rate
- a sound saved and reopened: all values kept
- the OP-1's LFO on the knobs
- peak cost 7% of a block (PERFS) at the most extreme settings found on 0.52; 6% on 0.51, with and without a computer
  connected over USB
- 60 fast turns past flitter in the effect list on 0.52, without a stop
- the pack removed and added back: without it a saved sound shows nitro, switched off, and plays dry; with it back,
  flitter returns with its settings

Version 16 differs from it in one thing only, the level of the tone at resonance 96 to 100. Its level was chosen by ear
on the same unit, and the build was tried there on open-field 0.54 (base 82), 19 Dec 2026, before it was published:
peak cost 7% again, and the `lfo` pack moves flitter's values.

Not covered:

- other units, OS versions or open-field bases

## Known behaviour

- From resonance 96 the filter keeps singing after the sound stops, by design. The tone can stand above quiet playing
  (from version 16 it is 3 dB quieter at 96 and about 6 dB quieter at 100 than before).
- On a wagon there are no shift values: open-field hands a hosted effect its more values at their starts.
- With the effect list open and shift still held, the blue knob does not scroll the list; the OP-1's own effects
  behave the same.

## Build

See the [repository's README](../README.md).

## Licence

MIT: see [LICENSE](../LICENSE), with credits in [THIRD-PARTY.md](../THIRD-PARTY.md). Unofficial and at your own
risk: see [NOTICE.md](../NOTICE.md).
