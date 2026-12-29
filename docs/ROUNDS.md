# Improvement rounds

One round = one improvement, fully finished (sound, controls, saved state, a page in the app's look, tests), pushed to master.
Scores are 1 to 5 each for **V**alue to a lead guitarist, **C**onfidence it can be finished in a round, and **S**mall size;
the total is out of 15. Existing presets and sessions must load and sound the same, new effects start off, and parameter IDs
are never renamed or removed.

Sound target (from Scott): singing sustain and attack with smooth mids, not thin or fizzy; sustain without more gain; prefers
choosing from short, labelled, level-matched clips of real guitar over describing a sound.

## Backlog

Checked against master and the other worktrees on 2026-12-29: none of these exist yet. Chord Studio and Song Builder are on
`chord-song`, tabs are on `tab-ui` (on hold); neither is in this list.

| Idea | V | C | S | Total | Notes |
| --- | --- | --- | --- | --- | --- |
| Speed trainer (the metronome steps its tempo up every N bars, with a loop of bars) | 4 | 5 | 5 | 14 | The metronome and its count-in already exist; mostly UI and a little timing |
| Tremolo (depth, rate, wave shape, tempo sync) | 3 | 5 | 5 | 13 | Simple, safe, post-amp block; the delay's tempo sync can be reused |
| Factory presets (clean, crunch, lead, rhythm, with the gate set for each) | 4 | 4 | 4 | 12 | Needs Scott's ears; offer them as short clips to choose from |
| Chorus (then phaser, flanger on the same modulated delay) | 3 | 4 | 4 | 11 | One block with a mode switch is the small version |
| Wah (pedal position, auto-wah by pick strength) | 4 | 4 | 3 | 11 | Position wants a MIDI or mouse control to be useful |
| Undo / redo and A/B compare of the whole rig | 4 | 4 | 3 | 11 | Snapshots of the state tree; a button pair in the top bar |
| Preset browser with favourites and search (blocks and rigs) | 3 | 4 | 3 | 10 | The lists are plain drop-downs today |
| IR favourites and search | 3 | 4 | 3 | 10 | The IR library window exists |
| Play-along track with slow-down and loop | 5 | 3 | 2 | 10 | Needs time-stretch without a new library (or a licence check) |
| MIDI footswitch control (switch blocks, tap tempo, next preset) | 4 | 3 | 3 | 10 | Standalone needs a MIDI input setting; the VST3 gets it from the host |
| Looper | 4 | 3 | 2 | 9 | Record-play-overdub with its own transport |
| Sustain without more gain (a sustainer: compressor into gentle saturation with a release that blooms) | 5 | 2 | 2 | 9 | The sound goal; needs clips for Scott to choose from, so it is a listening round |
| More drive types / amp voices | 4 | 2 | 2 | 8 | Each wants A/B listening; best done with Scott choosing |
| Harmonizer (fixed intervals) | 3 | 2 | 2 | 7 | Pitch shifting that sounds good is a project of its own |
| Noise gate | 4 | 5 | 5 | 14 | **Done in round 1** |

## Round log

### Round 1: noise gate (2026-12-29)

**Shipped.** A **Gate** block, first in the chain by default (draggable anywhere, off by default). Threshold (-75 to -30 dB),
Release (30 ms to 1.2 s for a 60 dB fall) and Depth (12 dB to silence). Peak follower, 6 dB of hysteresis, 40 ms hold, opens
in about 0.5 ms (time constant 0.15 ms) with no look-ahead, so it adds no latency and keeps the pick. The page draws the last five
seconds of what goes in and what comes out with the line where the gate opens, so the threshold can be set by eye just above the
hiss. Saved with the rig, as a page preset, and in the plugin state. A new pedal in the family (graphite), a chain-strip icon, and
the strip's tiles narrow a little (98 to 90 px) to fit eleven items.

**Changes underneath.** The chain order is now packed into 64 bits (nine blocks at four bits do not fit 32). A saved order with no gate
gains it at the front, and a state with no gate parameters loads them on their defaults, so older presets and sessions are unchanged.

**Tests.** `tests/fx_tests.cpp` (gate section, at 44.1, 48 and 96 kHz): an open gate changes nothing at +20 dB or 0.5; hiss
under the threshold goes down 59.6 dB (the depth); a pick keeps over 90% of its peak and loses 0.19 dB over its first 2 ms; the release takes
60 dB in 0.19 s to within 15% (measured 320 dB/s against 316); no flutter around the threshold; stereo shares one gain; the result does
not depend on the block size (1, 64, 997); extreme settings, silence and loud input stay finite. `tests/chain_tests.cpp`: gate position, old
orders, 36-bit packing. `tests/juce_layer_check`: the same through the real processor at 44.1, 48 and 96 kHz, mono and stereo output, 64-sample
blocks; switching it on and off every block makes no larger a step than the note itself; no latency added; save and reload; a session from before
the gate; a page preset. DSP tests, effect tests, chain tests and the JUCE layer check pass; Release standalone and VST3 build.
`tools/gate/bench.cpp`: the gate costs about 0.05% of a core (0.18% at 96 kHz), 0.5% to 1.4% of the amp's own cost; switched off it is not run.

**Listening clips** (made from the dry recording `2026-12-26 15-24-56 (clean guitar)`, drive channel at gain 6 and 9, built-in cabinet, off and on pairs with one
shared gain so only the gate differs): in the quietest quarter of the clip the level drops about 13 dB with the gate on and the loud parts are identical to
the digit. They are in `C:\Users\scott\AmpSim\GateClips`, not in the repository. Whether the fade sounds natural is for ears.

**Learned.**
- A peak follower on real hiss sits about 12 dB above its RMS. Scott's recordings have a floor near -73 to -77 dB RMS between notes, so peaks are near -65:
  right at the default close threshold (-65.25 dB). Threshold at 3.5 is the safe edge; a little higher (4 to 5) is where most rigs will want it.
- `AmpProcessor::processBlock` only handles the block size it was prepared for (anything larger is cleared); the snapshot harness has to feed it in that size.
- The chain-order tests that built an eight-block array by hand silently became invalid when a ninth block arrived; `Order` is a fixed array, so list every block.

**Not verified.** How it sounds on a real, noisy rig through the real amp at gain 8 to 10, and whether 0.5 ms is quick enough for the hardest picking
(the measured pick keeps its peak, but a lookahead would be more exact at the cost of latency, which was not worth it). The Mac build was not compiled.

**Next (see the backlog above):** speed trainer, tremolo, then factory presets (or A/B and undo).
