# flitter

<img src="flitter/art/hummingbird.png" alt="flitter's hummingbird" width="300">

**A classic filter for the OP-1 Field that refuses to sit still.** A pack for
[open-field](https://github.com/LaP0573/open-field), the community custom firmware. Unofficial: see
[NOTICE.md](NOTICE.md). MIT licence: see [LICENSE](LICENSE).

flitter is a classic analogue-style filter. On the surface it is four knobs: cutoff, resonance, a smooth morph from
low-pass through band-pass to high-pass, and mix. Hold shift and a second layer appears: **flit** makes the cutoff jump
to a new place in time with the tempo, **follow** makes the filter respond to how hard you play, **spread** pulls left
and right apart, and **tangle** lets all of them steer each other. Push resonance to the top and the filter sings on
its own, as an analogue filter does, and becomes an instrument you play with the cutoff. It costs about 7% of the
unit's audio budget at its busiest and changes nothing in the OP-1's own firmware.

**Status: v16.** Tried on one unit; reports from others are welcome. What has and has not been tried is in
[flitter/README.md](flitter/README.md).

## Try flitter

1. You need an OP-1 Field on OS 1.7.3 with open-field installed (base 65 or later).
2. Open the [open-field install page](https://lap0573.github.io/open-field/) in Chrome with the OP-1 connected. In
   the pack list, pick **flitter** (with the effects, or under **beta** while it is still listed there) and send it.
   Or download [`flitter/flitter.pack`](flitter/flitter.pack) and add it with the last tile, **add your own**.
3. On a synth sound, hold shift, press T3 and pick **flitter**.

Then read the [manual](flitter/manual.md), and the [notes for testers](flitter/TESTERS.md) for what still needs
trying. Tell me what you find in this repository's [issues](../../issues).

flitter was written with AI assistance (Claude) and tried on a real unit at every version; the change history is in
[`flitter/changes.json`](flitter/changes.json).

## Playing flitter

- **The four knobs:** blue cutoff (20 Hz to 18 kHz), ochre resonance (to 80 the classic range; 81 to 95 the edge of
  singing, the peak climbing evenly to a long ring; from 96 it self-oscillates and keeps singing after the sound stops,
  until resonance comes down; from v16 that tone is about 6 dB quieter at 100), grey mode (low-pass, band-pass, high-pass, morphing
  smoothly), red mix.
- **Shift + knobs, on flitter's page (T3):** blue flit, ochre follow, grey spread, red tangle. While shift is held the page
  shows them. **flit**: on every 16th at the OP-1's tempo the cutoff jumps to a new random place and glides
  there (click the blue knob with shift held to change the rate: 1/16, 1/8, 1/4, bar, random, 1/32; the shift page
  shows it under flit; random draws each step's length afresh from a 32nd to a quarter), up to about 3 octaves either side at 100; starting the tape starts a step, so the steps fall with the tape.
  **spread**: the left side's cutoff moves down and the right's up, two octaves apart at 100; and the two sides'
  flit parts with it: in step at 0, each side its own random steps at 100, so low spread is a steady stereo tilt
  and high spread a wide shimmer.
  **tangle**: one knob for how much the parts steer each other; at 0 none of it acts. Five links, all scaled
  by it: louder playing makes flit step faster (up to 32nds) and spread wider; each flit jump nudges mode; a lower
  cutoff adds resonance (as far as 86: tangle never starts the filter singing, only the resonance knob does); more resonance makes follow ring longer (up to about 2.4x).
  **follow**: above 0 the cutoff opens as you play harder, below 0 it closes; it falls back
  slowly, like a vactrol. It blends two things: the sound's level (dense or loud playing holds it open) and each
  note's velocity (every new note kicks it by how hard it was struck, even on top of a held note; turn velocity on
  in the OP-1's settings, or every note counts as the same). A synth sound hears the synth's notes, a drum sound the
  drum's, the master both. flit, follow and the OP-1's
  LFO all stack: the LFO moves the cutoff knob's value, flit and follow move the filter from wherever that is.
- **Marks on the page:** a small bar in the knob's colour under a name means that knob's shift value is away from 0
  (under cutoff: flit; resonance: follow; mode: spread; mix: tangle).
- **The OP-1's LFO (T4)** reaches all nine (flit's rate is the last, named `rate`): turn its red knob past the last parameter to step into the shift values.
- **On an fx train wagon** flitter is the plain filter of four knobs: a wagon has no shift values (open-field hands a
  hosted effect its more values at their starts), the page says "no shift values here" under shift, and shift + knob go to the OP-1.

## Layout

| Path | What |
| --- | --- |
| `flitter/README.md` | The controls at a glance, and what has been tried on a unit |
| `flitter/manual.md` | The player's manual, in the form open-field's install page shows beside a pack |
| `flitter/changes.json` | What each version brought, in open-field's form |
| `flitter/art/` | The hummingbird: `hummingbird.svg` and a 300 x 240 thumbnail for a catalog listing (not used by the pack yet) |
| `flitter/recipe.json` | The pack's recipe: its name, version, sources, and what it registers: the effect (four values and four more, stands on `nitro`, wagons) and a notes listener |
| `flitter/flitter.cpp` | The pack: hands the base's audio blocks to the filter core, and draws the effect's page |
| `flitter/flitter_card.s` | The pack's card, generated from the recipe by open-field's `pack_build.py card` (do not edit by hand) |
| `flitter/flitter_dsp.h` | The filter core: one file, compiled into both the pack and the Mac test program |
| `flitter/flitter_table.h` | The cutoff tables, generated by `tools/make_table.py` (do not edit by hand) |
| `tools/make_table.py` | Writes the cutoff table |
| `flitter/flitter.pack` | The built pack, as tried on the unit: what the install page hands out |
| `flitter/TESTERS.md` | Notes for testers: what to try and how to report |
| `tools/mutants.py` | Tests the test: plants one bug at a time in a copy of the core and reports any the host test misses |
| `open-field.json` | The open-field commit the packs are built and tried against |
| `LICENSE`, `NOTICE.md`, `THIRD-PARTY.md` | MIT licence; the unofficial-project notice; credits: open-field (MIT) and the filter's design |
| `host/` | The Mac test program: checks the core and renders WAVs to listen to |

## Test the filter on the Mac

```bash
cd ~/Code/flitter && mkdir -p host/out && clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-unused-function -o host/flitter_test host/flitter_test.cpp && ./host/flitter_test host/out
```

The same checks on the OP-1's own arithmetic (a model of the Blackfin built-ins the pack uses on the unit):

```bash
cd ~/Code/flitter && mkdir -p host/out-model && clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-unused-function -DFLITTER_MODEL_BFIN -o host/flitter_test_model host/flitter_test.cpp && ./host/flitter_test_model host/out-model
```

The stricter run, with the undefined-behaviour checker on (slower; catches overflow bugs):

```bash
cd ~/Code/flitter && mkdir -p host/out && clang++ -std=c++17 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -fsanitize=undefined -fno-sanitize-recover=all -o host/flitter_test_strict host/flitter_test.cpp && ./host/flitter_test_strict host/out
```

It ends with `ALL CHECKS PASSED`. Open `host/out/` in Finder and play the WAVs with Quick Look (space bar).

After changing the core or the test, test the test too (a few minutes): it plants 32 bugs one at a time and every
one must be `caught`.

```bash
cd ~/Code/flitter && python3 tools/mutants.py
```

Not covered on the Mac: `flitter.cpp` itself (the notes listener, the page, the shift knobs), which only builds for
the OP-1; and whether the model of the OP-1's arithmetic matches the real thing. Those are tried on the unit.

## Build the pack

Packs are built with open-field's own tools and toolchain, from the open-field folder, which must sit beside this
one (`~/Code/open-field`) at the commit `open-field.json` names. The build tool will not overwrite a file, so the command first removes the last build.

```bash
cd ~/Code/open-field && rm -f ../flitter/out/flitter.pack && mkdir -p ../flitter/out && python3 -I tools/pack_build.py build3 --recipe ../flitter/flitter/recipe.json --profile profiles/op1f-1.7.3.json --out ../flitter/out/flitter.pack && python3 -I tools/pack_build.py check --pack ../flitter/out/flitter.pack
```

Then put `out/flitter.pack` on the OP-1 with the install page's **add your own** tile (the last tile of the pack
list).

**After changing the recipe** (a value's range, the version, the cycles), write the card again before building:

```bash
cd ~/Code/open-field && python3 -I tools/pack_build.py card --recipe ../flitter/flitter/recipe.json --out ../flitter/flitter/flitter_card.s
```

**For every change that goes on the unit**, raise `version` in `flitter/recipe.json` first, so the OP-1's log
shows which build is running.

## Rules this repo keeps

- Nothing of the OP-1's firmware ever goes in here: no `os.ldr`, dumps, device logs or display assets.
- The filter core follows open-field's audio-thread rules: no standard library, no floating point, no 64-bit
  multiply, no division except by powers of two, every sum held at full scale.
- A build that passes on the Mac proves nothing about the OP-1: each pack's README records what was actually tried
  on a unit.
- The published `flitter/flitter.pack` is the very file that was tried on the unit; after a new build is tried, copy
  it over: `cp out/flitter.pack flitter/flitter.pack`.
