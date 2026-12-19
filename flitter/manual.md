# flitter

A classic filter that refuses to sit still. Four knobs: cutoff, resonance, a smooth morph from low-pass through band-pass to high-pass, and mix. Hold shift for a second layer that makes it move: flit jumps the cutoff in time with the tempo, follow answers how hard you play, spread pulls left and right apart, and tangle lets them steer each other. At the top of resonance the filter sings on its own.

## Pick flitter on a sound

`shift` + `T3`

1. On a synth or drum sound, hold `shift` and press `T3`, the third of the four keys under the screen. The list of effects opens.
2. Pick **flitter** from the list. The list is sorted by name.
3. Play. A new flitter is a plain low-pass filter, fully wet, with every shift value at 0.

## Pick flitter on the master

1. Press the mixer key.
2. Open the master effect's list and pick **flitter**.

## Open the page, switch it off and on

`T3`

1. Press `T3` to see flitter's page: the four values in their knobs' colours.
2. Press `T3` again to switch flitter off. The page shows **off**.
3. Press `T3` once more to switch it on.

## The four knobs

- `blue`: **cutoff**, 20 Hz to 18 kHz, shown in hertz
- `ochre`: **resonance**, the peak at the cutoff
- `grey`: **mode**, low-pass, band-pass, high-pass and everything between
- `orange`: **mix**, dry to fully filtered

The page shows mode as lp, lp-bp, bp, bp-hp or hp. At mix 0 the sound passes untouched.

## Resonance: three zones

| Resonance | What you hear |
|---|---|
| 0 to 80 | The classic range: from no peak to a clear, vocal one |
| 81 to 95 | The edge of singing: notes ring on, longer the higher you go |
| 96 to 100 | The filter sings on its own at the cutoff's pitch |

> From 96 the filter keeps singing after the sound stops. Bring resonance down, set mix to 0 or switch flitter off to stop it. It needs a sound to start it.

## The shift layer

hold `shift`, turn `blue`, `ochre`, `grey` or `orange`

- `blue`: **flit**, the cutoff jumps to a new random place on every step
- `ochre`: **follow**, your playing moves the cutoff, up above 0 and down below
- `grey`: **spread**, left and right get different cutoffs
- `orange`: **tangle**, the others steer each other

While `shift` is held the page shows these four. All start at 0, where they do nothing, and all are saved with the sound.

> On the plain page, a small bar in a knob's colour under a name means that knob's shift value is away from 0.

## flit and its rates

hold `shift`, turn `blue`

flit sets how far the jumps reach: up to about three octaves either side of the cutoff at 100. Each jump glides, so it never clicks. Starting the tape starts a step, so the steps fall with the tape.

To change the step length, hold `shift` and click the blue knob. Each click moves on: 1/16, 1/8, 1/4, bar, rnd, 1/32. The shift page shows the rate under flit.

- **bar** is one step every four beats
- **rnd** draws each step's length afresh from a 32nd to a quarter note: irregular, but in time

## follow

hold `shift`, turn `ochre`

follow blends two things: how loud the sound is, and how hard each new note is struck. A hard note moves the cutoff further than a soft one, even over a held note. After each push the cutoff falls back over about a third of a second. Below 0 each note closes the filter instead: a ducking feel.

> Switch velocity on in the OP-1's settings, or every note counts the same.

A synth sound hears the synth's notes, a drum sound the drum's, the master both.

## spread

hold `shift`, turn `grey`

The left side's cutoff moves down and the right side's up, two octaves apart at 100. As spread rises the two sides' flit steps part as well: together at low spread, each side its own at 100.

## tangle

hold `shift`, turn `orange`

One knob for how much the parts steer each other.

| When | Then |
|---|---|
| You play louder | flit steps faster and spread gets wider |
| flit jumps | mode shifts with it |
| The cutoff is low | resonance rises |
| Resonance is high | follow takes longer to fall back |

> tangle never starts the filter singing. Only the resonance knob does.

## The LFO

The OP-1's own LFO (`T4`) reaches all nine values. Turn its red knob past mix to step into flit, follow, spread, tangle and rate.

## On a train

On a wagon of fx train flitter is the plain filter of four knobs. A wagon has no shift values, and the shift page says so.

## Things to try

| For | Set |
|---|---|
| A touch filter | Cutoff low, resonance 50, follow +60 |
| A stepped sequence | Resonance 70, flit 60 at 1/16, a held pad, the tape running |
| Wide shimmer | flit 60, spread 60 or more, in headphones |
| The filter as an instrument | Play a note, resonance 100, then play the cutoff |

## Good to know

- A sound saved with resonance at 96 or more hums once something has played through it.
- The singing tone can stand above quiet playing. On the master, bring mix down to tame it.
- flitter stands on the unit's nitro. Without the pack, a sound saved with it shows nitro switched off and plays dry. Add the pack again and flitter comes back with its settings.
- It changes nothing in the OP-1's firmware.
