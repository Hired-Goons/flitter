# flitter v16: notes for testers

Thanks for trying flitter. It is a filter effect for the OP-1 Field, running through the open-field custom
firmware. `manual.md` in this folder explains every control.

## Before you start

- You need an OP-1 Field on OS 1.7.3 with open-field already installed (base 65 or later).
- flitter is an ordinary open-field pack. It changes nothing in the OP-1's firmware; delete the pack and the unit is
  as it was.
- It has been tried on one unit only so far, on open-field 0.51, 0.52 and 0.54.

## Install

1. Open the open-field install page (https://lap0573.github.io/open-field/) in Chrome with the OP-1 connected.
2. In the pack list, pick **flitter** (with the effects, or under **beta** while it is still listed there) and send it.
3. Confirm on the unit. It restarts.
4. On a synth sound, hold shift, press T3 and pick **flitter** from the list.

To remove it, connect on the install page, click **remove −** beside flitter, send the change and press T1 on the unit.
On Windows or Linux you can instead delete `flitter.pack` from the unit's `packs` folder in disk mode and restart.

## What would help most

- **Your unit and your open-field version.** Anything that differs from the manual.

Version 16 made the tone the filter sings at resonance 96 to 100 quieter, by about 6 dB at 100. Tell me if it now sits
wrong next to your playing.

## Two things to know

- From resonance 96 the filter keeps singing after you stop playing. That is by design. Bring resonance down or set
  mix to 0 to stop it.
- Before open-field 0.52, turning quickly back and forth through a sound's effect list past any pack effect could
  stop the unit. That was open-field's issue, not flitter's, and 0.52 fixes it. Update if you can.

## Reporting back

Please open an issue on this repository (or reply where you found flitter) with:

1. Your open-field version (the OP-1's start screen shows it, for example `1.7.3 - open-field 0.52`).
2. The sound you used and where flitter was (synth, drum, master, a train's wagon).
3. The settings: the four knobs, and the shift values if any were up.
4. What you expected and what happened.
