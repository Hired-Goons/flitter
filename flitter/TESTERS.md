# flitter v14: notes for testers

Thanks for trying flitter. It is a filter effect for the OP-1 Field, running through the open-field custom
firmware. `manual.md` in this folder explains every control.

## Before you start

- You need an OP-1 Field on OS 1.7.3 with open-field already installed (base 65 or later).
- flitter is an ordinary open-field pack. It changes nothing in the OP-1's firmware; delete the pack and the unit is
  as it was.
- It has been tried on one unit only (open-field 0.51, base 77). You are the second.

## Install

1. Open the open-field install page (https://lap0573.github.io/open-field/) in Chrome with the OP-1 connected.
2. In the pack list, use the last tile, **add your own**, pick `flitter.pack` (in this folder) and send it.
3. Confirm on the unit. It restarts.
4. On a synth sound, hold shift, press T3 and pick **flitter** from the list.

To remove it, delete `flitter.pack` from the unit's `packs` folder in disk mode.

## What would help most

These have not been tried yet:

- **A drum sound.** Does it work as on a synth? With follow up (shift + ochre), does it respond to drum hits?
- **The `lfo` pack**, if you have it: can it move flitter's values?
- **Removing the pack.** A sound saved with flitter should then show nitro, switched off, and play dry.
- **Your unit and your open-field version.** Anything that differs from the manual.

And the open question I would most like opinions on:

- **The singing tone's level.** At resonance 96 or more the filter sings on its own. Is that tone too loud next to
  normal playing, about right, or too quiet?

## Two things to know

- From resonance 96 the filter keeps singing after you stop playing. That is by design. Bring resonance down or set
  mix to 0 to stop it.
- On current open-field bases, turning quickly back and forth through a sound's effect list past any pack effect
  can stop the unit. That is an open-field issue, not flitter's. Scroll the list calmly.

## Reporting back

Please open an issue on this repository (or reply where you found flitter) with:

1. Your open-field version (the OP-1's start screen shows it, for example `1.7.3 - open-field 0.51`).
2. The sound you used and where flitter was (synth, drum, master, a train's wagon).
3. The settings: the four knobs, and the shift values if any were up.
4. What you expected and what happened.
