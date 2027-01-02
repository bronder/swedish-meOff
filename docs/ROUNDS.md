# Improvement rounds

One round = one improvement, fully finished (sound, controls, saved state, a page in the app's look, tests), pushed to the branch you are on (master waits for Scott's OK).
Scores are 1 to 5 each for **V**alue to a lead guitarist, **C**onfidence it can be finished in a round, and **S**mall size;
the total is out of 15. Existing presets and sessions must load and sound the same, new effects start off, and parameter IDs
are never renamed or removed.

Sound target (from Scott): singing sustain and attack with smooth mids, not thin or fizzy; sustain without more gain; prefers
choosing from short, labelled, level-matched clips of real guitar over describing a sound.

## Backlog

**Removed on purpose, never to come back:** A/B compare and Copy to B (with MIDI 49), the Cab page's Manage menu and its old IR drop-down, Fav and Delete in the top header's whole-rig bar (now in the preset manager; the bottom-right page preset bars keep theirs), the section on the amp page that drew the tubes (Tube stays as a Color type). Log entries below that describe them are history.

Checked against master and the other worktrees on 2026-12-29: none of these exist yet. Chord Studio and Song Builder are on
`chord-song`, tabs are on `tab-ui` (on hold); neither is in this list.

| Idea | V | C | S | Total | Notes |
| --- | --- | --- | --- | --- | --- |
| Speed trainer (the metronome steps its tempo up every N bars) | 4 | 5 | 5 | 14 | **Done in round 2** (the loop-of-bars part is the next idea below) |
| Tremolo (depth, rate, wave shape, tempo sync) | 3 | 5 | 5 | 13 | **Done in round 3** (the extras are the next idea below) |
| Factory presets (clean, crunch, lead, rhythm, with the gate set for each) | 4 | 4 | 4 | 12 | **Done in round 7** (nine; Scott's ears decide which to keep and how to voice them); **four more in round 24**; **seven more in round 13** for the newer pedals |
| Chorus (then phaser, flanger on the same modulated delay) | 3 | 4 | 4 | 11 | **Done in round 8** (one block with a Mode box; the stereo-width control is done in round 23, tempo sync in round 27) |
| Wah (pedal position, auto-wah by pick strength) | 4 | 4 | 3 | 11 | **Done in round 10** (Pedal, Peak, Auto, Level; CC 11 is the expression pedal, CC 42 switches it; heard by nobody yet) |
| Undo / redo of the whole rig | 4 | 4 | 3 | 11 | **Done in round 6** (Undo and Redo stay; the A/B compare slots were removed later on purpose and are never coming back, so saving slots with a session is off the list) |
| Preset browser with favourites and search (blocks and rigs) | 3 | 4 | 3 | 10 | **Favourites and next/previous done in round 17** (Fav, the arrows, MIDI CC 44 and 45); search done in round 22 |
| IR favourites and search | 3 | 4 | 3 | 10 | **Done in round 26** (type to find a file; starred files list first) |
| Play-along track with slow-down and loop | 5 | 3 | 2 | 10 | **Done in round 29** (own overlap-add time-stretch, no new library; a song by ear-slowing down is the practice tool players use most) |
| MIDI footswitch control (switch blocks, tap tempo, next preset) | 4 | 3 | 3 | 10 | **Done in round 9** as a fixed map; next/previous preset in round 17, **learn mode in round 28** |
| Looper | 4 | 3 | 2 | 9 | **Done** as the four-track recorder (`claude/project-thread-gchm5u`, commit 83775ce) |
| ~~Sustain without more gain (a sustainer: compressor into gentle saturation with a release that blooms)~~ | 5 | 2 | 2 | 9 | Done in round 14 (Sustainer pedal) |
| More drive types / amp voices | 4 | 2 | 2 | 8 | **Drives done** (Jade, Lemon, Gilt, Gnaw, Fuzz: `claude/project-thread-jmgnxq`, commits 8aebe58 and 43e5207); amp voices are left, and want Scott's ears |
| Harmonizer (fixed intervals) | 3 | 2 | 2 | 7 | **Done** with Octave (`claude/project-thread-6baui8`, commit 43e5207; Octave re-done as a filter bank in 0eff0d5) |
| Noise gate | 4 | 5 | 5 | 14 | **Done in round 1** |
| Metronome extras: silent-bar "drop-out" practice, subdivisions (eighths, triplets), a loop of N bars with count-in | 4 | 4 | 4 | 12 | **Silent bars and subdivisions done in round 5**; the loop of N bars with count-in is left |
| Tap tempo from the keyboard or a MIDI note (works with the trainer, the delay and Record) | 3 | 4 | 4 | 11 | **MIDI tap done in round 9** (CC 31; the keyboard key is left) |

| CPU with a full board (measure every pedal through the real processor; make the dearest part cheaper) | 4 | 3 | 5 | 12 | **Done again in round 25** (the Reverb convolution: 7.4% to 2.1%); **done in round 16** (oversampler filter rewritten: whole board 54% to 30% of a core; the reverb's convolution, Octave and Fuzz are next) |
| Tremolo extras: lock to the DAW's bar position, ~~a stereo auto-pan mode~~ (done in round 15), a tap for the rate | 2 | 4 | 4 | 10 | Round 3 left it free-running and centred on purpose; the host's position is already read for tempo |

| Chain strip: a block library or "+" menu so unused blocks can be hidden from the strip | 3 | 3 | 3 | 9 | Only worth it once the two-row strip fills up (about 16 blocks) |
| Chain strip: a short signal-flow readout on hover (what this block does to the sound) | 2 | 4 | 4 | 10 | **Already there** (found in round 26): hovering a pedal on the board puts a line on what it does, and how to open, move and switch it, in the status line under the board; `ChainStrip` is no longer used by the window |
| Delay ducking (the repeats dip while you play and swell back in the gaps) | 3 | 4 | 4 | 11 | **Done in round 11** (Duck knob); **Return time done in round 30**; a sidechain from the dry guitar is left |
| Reverb pre-delay | 3 | 4 | 5 | 12 | **Done in round 12** (Pre-delay knob, 0 to 120 ms) |
| Set level (listen to the raw guitar and set the Input knob so the peak lands where the rig was voiced) | 4 | 4 | 5 | 13 | **Done in round 31** |
| Play along: practice keys (skip back and forward, Space, Home) | 4 | 5 | 5 | 14 | **Done in round 32** |
| Delay Wobble (how far the Analog echo time drifts, like worn tape) | 4 | 4 | 5 | 13 | **Done in round 33** |
| Reverb Low cut (the room is not fed the low end) | 3 | 5 | 5 | 13 | **Done in round 34** |
| Delay Low cut (the repeats lose their low end) | 3 | 5 | 5 | 13 | **Done in round 35** |
| Gate Hold (how long it waits before closing) | 3 | 5 | 5 | 13 | **Done in round 36** |
| Chorus Low cut (the copy loses its low end) | 3 | 5 | 5 | 13 | **Done in round 37** |
| Output limiter (a safety ceiling at -1 dBFS) | 4 | 3 | 5 | 12 | **Done in round 38** |
| Flanger and Phaser Low cut (same knob as the Chorus) | 3 | 5 | 5 | 13 | **Done in round 39** |
| Play along [ and ] mark the loop | 3 | 4 | 5 | 12 | **Done in round 40** |
| Limiter light (see when it is limiting, and by how much) | 3 | 5 | 5 | 13 | **Done in round 41** |
| Compressor gain-reduction meter | 4 | 5 | 5 | 14 | **Done in round 42** |
| MIDI for the amp channel, the Doubler and the Limiter (footswitch clean/gain) | 4 | 5 | 5 | 14 | **Done in rounds 43 and 45** (46 channel, 47 Doubler, 48 Limiter; the 49 A/B flip went with the removed A/B slots) |
| Clip lamps on the Input and Output ladders | 4 | 5 | 5 | 14 | **Done in round 44** |
| Gate Set threshold (listen to the hiss, set Threshold just above it) | 4 | 5 | 5 | 14 | **Done in round 46** |
| Output Mono switch (one speaker, PA, phone) | 3 | 5 | 5 | 13 | **Done in round 47** |
| Play along bar counter (bar and beat from a tempo you give and a beat 1 you mark) | 3 | 4 | 4 | 11 | **Done in round 48**; **loop from this bar done in round 49** **counter saved per track in round 50** |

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

### Round 2: speed trainer (2026-12-29)

**Shipped.** A **Speed trainer** on the Metronome page. A switch, **Faster by** (1 to 20 BPM), **Every** (1 to 32 bars), **Up to** (30 to 300 BPM), and a strip that
shows the plan while idle ("100 to 160, 12 steps, 24 bars to the top") and, while it runs, the tempo now, the bar number and when the next step comes. It starts at the
page's Tempo and holds at the top once it gets there; a start at or above the top just stays at the start. The tempo changes only on a downbeat, so every click of a bar
is spaced at that bar's tempo and nothing drifts. Stop and Start begin again at the Tempo; switching it on mid-run counts from that moment. New parameters
`metro.trainer`, `metro.step`, `metro.every`, `metro.top` (off, 5, 4, 160), saved with the rig and the plugin state; a session from before them loads with it off.
The lamps on the page are a little smaller (60 px, was 78) to make room for the strip.

**Left alone on purpose.** The trainer applies to the page's own Start only. The Record count-in (four clicks), the click volume, "keep clicking while recording" and
the click never being in the take all run at the plain Tempo (the processor turns the trainer off for them), so none of what Scott asked for in Record changed.
Chord Studio and Song Builder only read `metro.bpm`, which still means the starting tempo; `Metronome.h` gained fields but kept every old one, so the merge should be trivial.

**Tests.** `tests/fx_tests.cpp`: every click lands on the stepped schedule (position error 0.0 samples) at 44.1, 48 and 96 kHz with blocks of 1, 64, 477 and 4096; a start above
the top holds; the climb reaches the top; with the trainer off the output is bit-identical to the plain metronome's; the readout (bar, tempo) starts, advances and clears;
switching it on and off mid-run; extreme settings (negative, huge) stay finite and in range. `tests/juce_layer_check`: through the real processor at 44.1, 48 and 96 kHz,
mono and stereo output, 64-sample blocks: twelve clicks at 120, 140, 160, 180 BPM each within 4 samples of the schedule (measured 2.5 to 3.3, which is the click rising from zero
past the detection threshold), the readout, no added latency, count-in and kept-on click unaffected with the trainer on, switching it on and off every block makes no click louder
than a click, save and reload, and an old session. DSP, effect, chain and JUCE-layer checks pass; Release standalone and VST3 build. `tests/ui_snapshot` gained the
trainer idle and running shots (looked at; the first version had the strip's text under the last stepper, fixed).
`tools/trainer/bench.cpp`: the metronome costs 0.015% of a core at 48 kHz, 0.03% at 96 kHz with or without the trainer (stopped: 0.0005%); nothing measurable was added.

**Learned.**
- `AudioParameterInt` clamps in the parameter, so a test that sets Step to 30 silently gets 20 (the click timing came out wrong, not the DSP). Set values inside the range, and read them back.
- The click is a sine from zero, so a threshold detector hears it 1 to 3 samples after its start, more at 96 kHz; tolerances on measured click positions have to allow that.
- Making the beat interval depend on the bar (not on the tempo knob at that instant) is what keeps the tempo from changing mid-bar when the knob moves; the plain metronome still takes a tempo change on the next beat as before.

**Not verified.** How it feels to play along with, in particular whether +5 every 4 bars is the right default, and the strip's wording. Nothing was listened to this round: it changes
when clicks come, not how the amp sounds, so there are no clips. The Mac build was not compiled (no platform code was added). Chord Studio's tempo use was not run against it.

**Next (see the backlog above):** tremolo, factory presets, or metronome extras (the trainer's silent-bar drop-out is the natural follow-on).

### Round 3: tremolo (2026-12-29)

**Shipped.** A **Trem** block (tremolo), after the EQ and before the delay by default (draggable anywhere, off by default). **Rate** (0.4 to 14 Hz), **Depth** (0 to silence)
and **Shape** (a sine at 0, a triangle at 5, a soft square at 10; the corners are rounded over a few milliseconds so the square does not click), and a **Tempo** mode: one cycle
is one note (1/2, 1/4, dotted 1/8, 1/8, 1/8 triplet, 1/16) at the Metronome page's tempo, or at the DAW's with **Host** (with no host tempo it falls back to the Metronome's;
the Rate knob steps aside while Tempo is on). The top of the wave is always exactly full level, so the pedal never makes the guitar louder; depth only takes level away (the
clips are about 2.7 dB quieter in RMS at depth 6, peaks matched to the same gain, which is the nature of the effect, not a bug). Both channels share one oscillator, so it stays centred.
Switching on starts at the top of the wave and falls from there. Rate, depth and shape are smoothed (20 ms). No latency, no allocation. The page draws two cycles of the wave as set
(so the shape and depth can be seen before they are heard), a gold dot for each cycle showing where the oscillator is now, the level at the bottom in dB, and the speed in Hz (live, so
tempo mode shows the real rate). New parameters `trem.on`, `trem.rate`, `trem.depth`, `trem.shape`, `trem.sync`, `trem.host`, `trem.division` (all new; off, 6, 5, 0, off, off, 1/8),
saved with the rig, the plugin state and as a page preset (the knobs, tempo mode, Host and the note; not the switch). An order or a session saved before it gains it between the EQ and
the delay, off. A new rose pedal (a hue-turned copy of the comp pedal's art, since the other pedals are made the same way), a chain icon, and a seventh pedal in the family strip.

**Also fixed.** `pedal_gate` had no entry in `Foundry.cpp`'s art table, so the gate's pedal art was drawn squashed into the pedal's rectangle without its shadow margin; it has its entry now
(`400 x 578`, like the others).

**Tests.** `tests/fx_tests.cpp` (tremolo section, at 44.1, 48 and 96 kHz): depth 0 passes the signal bit for bit; the top of the wave is full level (never above) and the bottom is
1 minus depth at depths 1, 0.5 and 0.2; cycles counted over ten seconds match 0.5, 2, 4, 9 and 14 Hz within one, and the Rate knob's ends are 0.4 and 14 Hz; after a reset it starts at full level and falls;
the biggest gain step is 0.8% of full level a sample at 14 Hz, hard square, depth 1 (44.1 kHz), and the same when all three knobs are thrown from one end to the other; blocks of 1, 64 and 997
give identical samples; both channels get the same gain and it is never louder than the input; silence in is exact silence; wild settings (out of range, rates of 1e5) at +40 dBFS stay finite
and never louder than the input; the wave's shapes (the square is within 5% of its two levels 88% of the time, the sine 29%, the triangle 10%); the tempo-mode arithmetic.
`tests/chain_tests.cpp`: where it lands in the default order and in older saved orders, 40-bit packing, dragging it. `tests/juce_layer_check`: through the real processor at 44.1, 48 and 96 kHz,
mono and stereo output, 64-sample blocks: the level swings between 1.00 and 1 minus depth (measured 0.9995 and 0.0006 at depth 10; 0.9998 and 0.5002 at 5) at the right number of cycles in 4 s,
tempo mode counts 16 cycles at 1/8 and 120 BPM (also with Host on and no host tempo), no latency added, switching it on and off every block at 14 Hz makes no larger a step than the tone itself
(0.00119 against 0.00119), silence in is silence out, a +18 dBFS square-wave input stays finite, save and reload (knobs, switches, note, place in the chain), a session from before it, and a page preset.
DSP, effect, chain and JUCE-layer checks pass; Release standalone and VST3 build. `tests/ui_snapshot` gained the tremolo running and in tempo mode; looked at, and the first version had the Shape value
hidden behind the Tempo buttons (fixed: the knob is smaller and the buttons are lower).
`tools/tremolo/bench.cpp`: stereo, at 44.1 / 48 / 96 kHz: sine 0.052% / 0.054% / 0.114% of a core, triangle 0.065% / 0.052% / 0.121%, square 0.124% / 0.124% / 0.244%; the amp's channel 2 is 9.4% / 10.1% / 12.5%,
so the dearest tremolo is 1.3% to 2.0% of the amp. Switched off it is not run, so with it off nothing was added to the cost.

**Listening clips** (made from the dry recording `2026-12-26 15-24-56 (clean guitar)`, drive channel at gain 6, built-in cabinet, tremolo after it, one shared gain for the whole set, peak -3 dBFS):
`1 off`, `2 sine 4 Hz depth 6`, `3 triangle 4 Hz depth 6`, `4 square 4 Hz depth 6`, `5 sine 1-8 at 100 BPM depth 6` in `C:\Users\scott\AmpSim\TremoloClips`, not in the repository. Whether the sine, triangle or
square is the one you want on a given riff, and whether 80% of full depth is a good default, is for ears.

**Learned.**
- The tremolo's speed in tempo mode is only right in the processor if the Metronome page's tempo is the one used; with the trainer running it is the starting tempo (`metro.bpm`), not the trainer's current step.
- The gate's art entry was missing from `Foundry.cpp` and nothing complained (`artInfo` returns 1 x 1 for a name it does not know and the drawing still works, just wrongly): add an entry for every new art file.
- `tests/juce_layer_check`'s `run()` always puts a one-second warm-up (44100 samples) before the input, whatever the sample rate under test.
- Measuring an effect's level swing through the amp is easier as the ratio of 5 ms RMS windows with the effect on and off than as sample values (the guitar tone is AC).

**Not verified.** How it sounds on a real rig (the clips are the way to judge), and how it behaves in a DAW (the tempo-follow path reads the host's tempo the same way the delay does, but no
host was run). The tremolo is free-running, so it is not locked to the DAW's bar position: in tempo mode it has the right speed but not necessarily the right phase against the beat. The Mac build was not compiled.

**Next (see the backlog above):** metronome extras (silent-bar drop-out), A/B compare with undo, or factory presets (with clips to choose from). Not another effect: rounds 1 and 3 were effects.

### Round 4: a two-row chain strip (2026-12-29)

**Why.** The pre-amp and post-amp effects were stacking up: one row of 12 tiles, narrower with every new block. Three layouts were drawn over the real page at 12 and 16 blocks
(today's strip, two rows split at the amp, and a strip where switched-off blocks shrink to icons); Scott picked the two rows.

**Shipped.** The strip is now two rows that follow the signal. The top row, **Before the amp**, is the input and every block up to and including the amp; the bottom row,
**After the amp**, is every block after it and the output. A wire wraps from the right of the top row, down between the rows and round the left edge into the start of the bottom row,
with the same gold pulse as the other wires. Tiles are 112 x 62 at most (both rows share one width so the columns line up, and they narrow only when a row has more than 9 tiles: at 16 blocks the longer
row has 9, so 107 px, against 58 px for the single row). Where a block is in the order decides its row, so dragging a block over the amp moves its tile to the other row, and dragging stays
as it was (the amp and the cabinet cannot be moved, the cabinet stays after the amp, the drop marker shows the place and the row, the dragged tile follows the pointer both ways).
One click on the lamp switches a block, a click on the tile opens its page. The strip is 186 high (it was 118), so the design grid is 1200 x 1006 (was 938): the page area, the preset bar and the Tools bar sit 68 px lower and
nothing on any page moved relative to its page. **The window is about 7% taller at the same width**; a saved width is kept, the aspect is the new one. The nine-slice art for the strip and tiles gained slice
sizes in `Foundry.cpp` so the rope border and tile corners are not stretched by the new height.

**No change underneath.** The chain order, its saved text, the packed value and every parameter id are as they were: an order or session saved by any earlier build loads into the same
places, and then draws in two rows. The Chords and Song buttons from the unmerged `chord-song` branch live in the Tools bar (not the strip), so this layout does not need room for them; that branch's
`PluginEditor.cpp` and `TopBar` edits are the only places a merge can touch (the strip's bounds and the bottom bars' y positions here are now `... + stripExtra`).

**Tests.** `tests/ui_snapshot` now has a strip mode (`SHRED_STRIP_TEST=1`) that drives the real editor's strip with mouse events: every block has a tile inside the strip and no two overlap; the rows are right (Gate and Amp
on top, Cab, EQ, Trem, Delay, Reverb below); a click on a lamp switches the block and a second one switches it back; a click on a tile switches nothing and opens its page, in either row; dragging within the bottom row, from the bottom row
up across the amp (it lands in front of the amp and its tile changes row), from the top row down to the very end, onto the left of the cabinet (it sits between the amp and the cabinet); the amp and the cabinet cannot be dragged; a click that wobbles
a few pixels moves nothing; an order made by dragging saves and loads back the same. 18 checks pass. The chain, effect and DSP suites still pass (no processing changed; the JUCE layer check was not rerun for the same reason). Release standalone and VST3 build.
`tests/ui_snapshot` pictures of every page were looked at in the taller window.

**Learned.**
- `ChainStrip` re-lays itself out on the processor's change message, which arrives asynchronously: a test that drags and then asks which row a tile is in has to run the message loop first.
- The chain background art is a wood texture with visible seams every 300 px; stretched taller it shows them a little. Harmless, but a plain interior drawn in code would hide them.
- A row is decided by the order alone (everything up to the amp is "before"), so nothing needed saving.

**Not verified.** The 16-block case is arithmetic and the mock-ups, not a render (there are only 12 blocks to draw until the next effects land): it should fit, with 107 px tiles. The strip at a small window size, and the window on a screen under about 1000 px tall (the default width is chosen to fit the screen height, so it should come up
smaller). The Mac build was not compiled. The merge with the Chords and Song branch was not tried.

**Next (see the backlog above):** metronome extras (silent-bar drop-out), A/B compare with undo, or factory presets. Not another strip round until the new effects fill it.

### Round 5: metronome extras, silent bars and subdivisions (2026-12-29)

**Shipped.** Two additions to the Metronome page, both off by default and both for the page's own Start only (the Record count-in and the kept-on click stay plain beats).
**Click between beats** (Beats only, Eighths, Triplets, Sixteenths) puts quieter, lower clicks (0.28 of the peak, 800 Hz, against 0.6 and 1 kHz for a beat) exactly 1/n of a beat
apart, latched at each beat so a tempo change still waits for the next beat. **Silent bars** plays **Click for** 1 to 8 bars and then drops the click for **Then silent for** 1 to 8 bars, and repeats; the bar and
beat counters keep running (so the speed trainer climbs through silent bars and the click comes back at the right tempo, to the sample), the beat lights go dark in a silent bar, and a
second strip on the glass says "2 bars on" while idle and "Click, silent in 1 bar" / "Silent, click returns in 2 bars" while running. The cycle starts at the first bar after it is switched on or Start is pressed
(a bar already sounding finishes); switching it off in a silent bar brings the click back at the next beat. New parameters `metro.subdiv` (choice, default Beats only), `metro.dropout`,
`metro.playbars` (2), `metro.silentbars` (1): saved with the rig and plugin state, a session from before them loads with both off. The glass grew from 230 to 242 px to hold the second strip (lamps
smaller, 46 px, 36 px past eight beats) and the controls below sit 12 px lower; nothing else on any page moved.

**Tests.** `tests/fx_tests.cpp` (44.1, 48, 96 kHz, blocks of 1, 64, 477, 4096): sub clicks land exactly 1/n of a beat apart (0.0 samples error, 2, 3 and 4 to the beat) with the beats keeping their
accent and a level of 0.46 of a beat click; off is bit-identical to the plain metronome; a mid-beat tempo change keeps the beat in flight; silent bars: the clicks of the bars that play are on the grid and a silent bar
is exactly zero (with and without subdivisions); the readout (cycle position, lights dark, clear on stop); switching off mid-bar and on mid-run; with the speed trainer the audible bars sit at the stepped tempo; extreme
settings stay finite. `tests/juce_layer_check` through the real processor at 44.1, 48 and 96 kHz, mono and stereo, 64-sample blocks: sixteen clicks with the silent bar empty, no latency added, the count-in and kept-on
click unaffected with sixteenths and silent bars set, toggling both every block keeps the click clean, save/reload and a session from before. `tests/ui_snapshot`: idle and running pictures (looked at). DSP, effect, chain and JUCE-layer checks pass; Release standalone and VST3 build.

**Learned.**
- The JUCE check's click detector is a fixed threshold, so the quieter sub clicks are heard later (8 samples at 96 kHz); the tolerance there scales with the rate.
- In Git Bash `cmake --build ... -- /m` becomes `M:/`; use `--parallel 8` and `MSYS_NO_PATHCONV=1`.
- Tests that render "N bars" must stop short of the next downbeat or they count one click too many.

**Not verified.** Whether the sub-click level and pitch read well against a real feel, and whether 2 bars on / 1 off is the right default. Nothing was listened to (it changes when clicks come). The Mac build was not compiled.

**Next:** the loop of N bars with count-in; tap tempo from a key or MIDI note.

### Round 6: undo / redo and A/B compare (2026-12-29)

**Shipped.** At the right end of the Tools bar: **Undo**, **Redo**, the **A** and **B** slots and **Copy to B / Copy to A**; Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z in the editor. The history works on the
whole rig (every parameter, the order of the blocks and the chosen IRs, i.e. the same state a whole-rig preset holds) with the metronome (`metro.*`) left out, so undoing never moves the click or its tempo.
A change becomes a step once the state has been still for 350 ms (so a knob turned for a while is one step, and a preset load or a drag of a block is one step); Undo and the slot buttons first take any change still pending.
Each of A and B has its own history (200 steps each); B starts as a copy of A the first time it is used; Copy makes the other slot a copy of this one and is itself an undoable step there. Restoring goes through the same
`applyState` a preset load uses (missing IR files fall back as before), then tells the pages to refresh. Loading a session or a host's saved state (`setStateInformation`) resets history and slots. Not saved with a session.
It lives in `PluginProcessor.cpp` (`RigHistory`, a listener on the state tree) and `Source/UI/HistoryBar.h` (header only, so there is no CMake change and the merge with the Chords and Song branch only touches `PluginEditor.cpp`
at three lines). No DSP changed.

**Tests.** `tests/juce_layer_check` (30 checks): nothing to undo at the start; a change is a step; undo takes back a switch, a knob and a move of a block in one step; back to the start; redo walks forward; undoing is not itself a
step; a new change drops the redo list; the same value makes no step; the metronome is neither a step nor moved by undo/redo; the 350 ms rule and "undo straight after a change"; a knob turned for a while is one step;
A/B: B starts as A, A and B come back exactly as left (knobs, switches, order), each has its own history, Copy and its undo, 25 flips leave both slots intact, loading a session resets; the cap is 200;
slot flips and undo/redo while audio runs stay finite and bounded with no change in latency. `tests/ui_snapshot` (11 checks): the buttons and their enabled/lit states, Ctrl+Z/Y/Shift+Z, other keys left alone; a picture of the bar (looked at).
DSP, effect, chain and JUCE-layer checks pass; Release standalone and VST3 build.

**Learned.**
- `AudioProcessorValueTreeState::copyState()` first writes the knobs into the tree, so a snapshot is exact even a moment after a knob moved; the tree itself can lag the knobs by up to half a second.
- After a restore the tree catches up with float rounding, which sets "dirty" again; steps are compared with a small tolerance and the Undo button checks for a real difference before lighting.
- `juce::Button::triggerClick()` is delivered asynchronously: tests have to run the message loop before looking at the result.
- `near` is a macro in the Windows headers; it breaks a lambda of that name.
- In Git Bash, `MSYS_NO_PATHCONV=1` also stops `/c/...` paths being converted for native programs, so a snapshot tool run with such a path writes under `C:\c\...`. Run it without that variable.

**Not verified.** How it feels in a DAW (the host's own undo and its key handling may take Ctrl+Z before the plugin gets it; the buttons always work). Flipping A/B mid-note is not click-free by design (the rig changes at once, with the same crossfade each knob has);
a switch between very different amp settings can be audible as a jump. The Mac build was not compiled (Cmd+Z is handled through `isCommandDown`).

**Next:** saving A/B with a session; factory presets; IR and preset favourites.

### Round 7: factory presets (2026-12-29)

**Shipped.** Nine whole-rig factory presets at the end of the Whole rig list under a **Factory** heading: Clean Shimmer, Warm Blues, Edge Of Breakup, Tight Rhythm, Singing Lead, Creamy Solo, Wall Of Gain,
Open Space, Surf Tremolo (original names; `Source/FactoryPresets.h`, plain data with a one-line "about" each). Each is a list of values over the defaults, so it also switches off what it does not use, uses the
built-in cabinet and the default order (it never leans on an IR file), and leaves the Input and Output levels and the metronome alone. `AmpProcessor::loadFactoryPreset` goes through the same `applyState` as a file
preset (so Undo takes it back) and remembers `factory:<name>` so the list can show it selected, and "(edited)" once a knob moves; it cannot be deleted; Save under any name makes an ordinary preset of the user's own,
and nothing in the user's Presets folder is ever written or overwritten by loading one.

**How they were voiced** (from the sound target and a read of Scott's own saved rigs, which are not in the repo: compressor sustain about 6, bass up, treble about 4, EQ rolling off the top, high gain with the master low):
the lead presets lean on the compressor with a slow attack (so the pick comes through) and a mid-focused boost or drive in front of moderate amp gain rather than more gain, with treble and presence kept down, an EQ dip at
4 and 8 kHz (Singing Lead), a dark short echo, and a medium room; Wall Of Gain has a gate, a boost that trims the lows and the cabinet's high cut at 8 so it cannot fizz. Chosen by numbers, not ears.

**Level-matching** was done by measurement on a real dry take (`2026-12-29 20-49-10 (clean guitar)`, first 14 s, peak 0.46, RMS -26 dB): the nine come out at -29.4 to -29.6 dB RMS (within 0.2 dB; the amp's `volume`
knobs set the voicing and each preset's Cabinet **Level** trims the rest). Peaks differ by design (clean 0.44 to 0.47, the high-gain ones 0.12 to 0.2 because the amp compresses them). On a plucked-string stand-in
used by the permanent test the span is 5.4 dB, because the clean presets follow the input level and the high-gain ones do not. The top band (5 to 10 kHz against 0.5 to 3 kHz) is at least 22 dB down for every preset.

**Listening clips** (the same dry take through each preset, one shared gain so the levels are as they will be, loudest peak -3 dBFS): `C:\Users\scott\AmpSim\FactoryClips\1 Clean Shimmer.wav` ... `9 Surf Tremolo.wav`, not in
the repository. Whether any of them sings is for ears; this round only measured level, clipping, hiss and the top band.

**Tests.** `tests/juce_layer_check` (about 70 checks): at least eight, unique names; every id exists and every value is in range; loading each one sets what it names, leaves the rest at defaults, leaves the metronome and
the levels, uses the default order and built-in cabinet (even if the rig had a chain order and an IR set), is remembered and not "edited", and turning a knob makes it edited; Undo takes it back and an unknown name changes
nothing; each one on the stand-in phrase is finite, does not clip, is level-matched (within 6 dB) and has a top band 12 dB under the body; silence in is silence out and +32 dB in stays finite. With `SHRED_DRY_WAV` it prints the
same numbers for a real take and with `SHRED_FACTORY_CLIPS` writes the clips. `tests/ui_snapshot`: the list holds them, choosing one loads and names it, "(edited)", choosing it again restores; a picture (looked at).
DSP, effect, chain and JUCE-layer checks pass; Release standalone and VST3 build.

**Learned.**
- The amp's output volume is an audio taper after the power stage (gain = knob squared), and at full gain and volume it is calibrated to a 0.75 peak, so edge-of-breakup settings are quiet at the volume knob's end; the cabinet's Level (2.4 dB a step) is the clean way to trim a preset.
- Knobs step by 0.1, so a preset value like 8.05 reads back as 8.1 and would show as "edited"; use values on the step.
- A fixed-level test phrase says little about level-matching across clean and high-gain voices; matching has to be done on the real playing.

**Not verified.** Whether the presets sound good, are voiced the way Scott likes, or are even the right nine. Only level, clipping, hiss and the top band were measured. The Mac build was not compiled.

**Next:** pick the keepers by ear and revoice them; a favourites list for presets and IRs; the sustainer.

### Round 8: chorus, flanger and phaser in one block (2026-12-29)

**Shipped.** A new **Mod** block (`Source/dsp/fx/Modulation.h`, block id 10, after the tremolo and before the delay by default, off by default) with a **Mode** box (Chorus, Flanger, Phaser) and three knobs, **Rate** (0.1 to 8 Hz),
**Depth** and **Mix**. One sine sweeps a copy of the sound; the right channel's sweep runs a quarter of a cycle behind the left's, so a stereo signal gets width (a mono one uses the left sweep).
Chorus delays the copy 8 to 20 ms (Hermite interpolation, no feedback); the flanger 0.5 to 5 ms with 50 percent feedback; the phaser is four first-order all-passes sweeping from 300 Hz (up to 4.5 octaves) with 40 percent feedback.
Mix puts the effect at up to half the output (0 is bit-exact dry). Changing the Mode runs the old and new effect together for 30 ms and fades between them, the new one starting from silence. New ids `mod.on`, `mod.rate`, `mod.depth`, `mod.mix`, `mod.mode`;
the block saves with the rig, as a page preset (`mod.mode` is part of it) and in the plugin state; a session from before it loads with it off, in Chorus, between the tremolo and the delay. The page has a teal pedal (the comp pedal's art with the hue turned,
`pedal_mod.png`), a chain icon, the Mode box under the knobs and a picture of the gain by pitch (100 Hz to 10 kHz) with the sweep where it is now, drawn from the same formula the tests check the effect against.
No added latency. The strip now holds 11 blocks in two rows; nothing else moved.

**Tests.** `tests/fx_tests.cpp` (all three sample rates): Mix 0 bit-exact; with the sweep held still the measured gain at five pitches is within 0.05 of the formula (worst gap 0.0008) for all three modes; fully swept on noise the level
is within 4 dB of dry and the peaks under twice the input's; one sample at a time equals blocks of 512; silence in is exact silence out, +32 dB in is exactly 40 times the +0 dB result and finite, a burst's tail dies to nothing; mode changes every 0.2 s make
no step bigger than 0.12 (the note's own is 0.03); stereo left and right differ and have the same level (within 0.3 dB). `tests/chain_tests.cpp`: the order rules (default place, an older saved order gains it in place, packs, drags, ids). `tests/juce_layer_check`
(three rates, mono and stereo, 64 samples): Mix 0 bit for bit through the chain, each mode changes the sound and stays within 6 dB of the dry, on/off every 3 blocks with a mode change every 7 stays finite and bounded, silence in is silence out,
+18 dBFS in stays finite, save and reload (knobs, mode, place), an old session, the page preset. `tests/ui_snapshot`: the tile is in the bottom row and the page for each mode renders (pictures looked at). All suites pass; Release standalone and VST3 build.

**CPU** (10 s of stereo at 48 kHz in 64-sample blocks, everything swept, one core): chorus 0.21 percent, flanger 0.28, phaser 0.32.

**Listening clips** (the same dry take as the factory clips through the drive channel and the built-in cabinet, one shared gain; not in the repository): `C:\Users\scott\AmpSim\ModulationClips\` `1 off.wav` to `5 phaser.wav`. Level against off, on the real take: chorus -2.4 and -1.6 dB,
flanger -2.3, phaser -3.1 (power adds when the copy is unrelated to the note, so the block lowers the level a little at high Mix; there is no make-up gain on purpose, so Mix 0 and the low pitches stay exact).

**Learned.**
- A 50/50 mix of a sound and a delayed copy keeps low notes at unity but loses about 3 dB on broadband sound, so a level test on noise has to allow for it; the choice is between unity on notes and equal level on noise, and unity won.
- The chorus's comb is too fine (14 ms is a 70 Hz spacing) for the picture to show the sweep's range as well as the curve, so the faint range curves are drawn for flanger and phaser only.
- The effect and the page share `modulationResponse`, so a test that compares the real processing with the formula also checks the picture.

**Not verified.** How any of it sounds (the clips are for choosing), tempo sync (not built), behaviour in a DAW, and the Mac build.

**Next (see the backlog above):** tempo sync and a stereo-width control for the block, then something that is not an effect (rounds 5 to 7 were the metronome, the history bar and presets).

### Round 9: MIDI control (2026-12-29)

**Why this one.** Scott's redesign thread is changing the chain strip, the amp page and the cab page, so this round stays off them; it adds a Tools-bar page and processor code only. Rounds 5 to 8 were the metronome, the history bar, presets and an effect.

**Shipped.** A fixed MIDI map (`Source/MidiControl.h`, plain C++): **control change 20 to 30** switches a block on or off on a press (a value of 64 or more; the release does nothing, so a momentary footswitch toggles once), **control change 31** taps the tempo
(the Metronome's and the Delay's tempo follow the average of the last five taps, 40 to 240 BPM, forgotten after two seconds), **program change 0 to 8** loads the factory presets in list order. New parameter `midi.channel` (Any, 1 to 16). Notes and all other messages are ignored.
The audio thread only reads the messages, stamps the taps with their sample position, and queues them in a lock-free FIFO (128 deep, extras dropped); a 60 Hz timer on the message thread (it runs with the editor closed) switches the parameters (with host change gestures, so a DAW can record
them), averages the taps and loads the preset. The plugin now declares MIDI input (`NEEDS_MIDI_INPUT TRUE`, `acceptsMidi`). The **MIDI** button in the Tools bar opens a page with the channel, the map and a live "Last message / what it did" line.
The channel is kept across loading a rig preset, a factory preset and Undo (it belongs to the player's gear, not to a sound), and is saved in the plugin state.

**Tests.** `tests/midi_tests.cpp` (plain g++): every control change 20 to 30 at 127, 64 and below 64, the neighbours 19 and 32, tap on a press only, program change, notes/pitch bend/clock/data bytes ignored, the channel filter (1 and 16 map to 0xB0 and 0xBF), tap tempo averages (120 BPM from half-second taps, a late tap, the restart after two seconds, the 40 and 240 limits).
`tests/juce_layer_check` (three rates, mono and stereo, 64 samples, through `processBlock` with a real `MidiBuffer`): a press switches the compressor and a second press switches it back with the release between doing nothing; gate and Mod by CC; the amp's CC 23 has nothing to switch; notes, volume and pitch bend change nothing;
the channel filter; five taps half a second apart (at odd sample positions, over many blocks) give 120 BPM on the Metronome and the Delay; program change 2 loads the third factory preset and 99 changes nothing; the channel survives a factory preset and Undo; a thousand messages in one block do not break it;
the channel comes back from saved state; notes sent into the plugin leave its audio bit for bit unchanged. `tests/ui_snapshot`: the page renders after a press (picture looked at). All suites pass; Release standalone and VST3 build.

**Learned.**
- The tap clock has to be the audio thread's own sample count, not the time the message thread gets round to it: with a 60 Hz timer the timer's jitter (up to 16 ms) would make 120 BPM read 117 to 123.
- MIDI that does nothing must not touch the state, so the page's "last control" text is kept apart from the "last message" counter.

**Not verified.** No real MIDI device or DAW was used: the messages in the tests are made in code, so the standalone app's device selection, the VST3 host's routing, and whether any host reacts badly to a plugin that now declares MIDI input are unchecked. The Mac build was not compiled.

**Next:** a learn mode (press a control, pick what it does), next and previous preset and A/B on a CC, and the keyboard key for tap tempo.

### Rig redesign step 1: one-row strip in five sections (2026-12-30)
**What.** Direction A from `design/rig-ideas`: the chain strip is one row of 124 px (it was two rows of 186) with IN and OUT jacks and one wire, grouped as Before the amp, Amp, Cab, EQ (only while EQ sits straight after the cab) and After the cab. Tiles are drawn in code with the block's tint band, icon, name (struck through when off), a sub label ("on", "off", "ch 1"/"ch 2") and a lamp; the Mod tile shows its mode (Chorus, Flanger, Phaser). A block on the "wrong" side of the amp (or between amp and cab) keeps its audio position and gets a CUSTOM tag. Dragging works as before (`blocks::moved`); dropping in front of the cab outside the Amp section means right after the cab. The page area is unchanged: the window is 1200 x 944 design units.
**Saved state.** Nothing changed: same chain order, parameters and MIDI mappings; old rigs sound the same and show CUSTOM tags where needed.
**Tests.** `tests/ui_snapshot` (`SHRED_STRIP_TEST=1`): tiles inside their sections and not overlapping, chain order along one row, no CUSTOM by default, lamp and tile clicks, Mod-mode switching, drags inside a section, across the amp both ways (CUSTOM tags appear and go), onto the cab, between amp and cab, amp and cab not draggable, a small wobble does not move, the EQ section disappears when EQ is dragged before the amp, state round-trip. Chain and MIDI tests pass; Release standalone and VST3 build. Pictures of every page looked at, default and with a scrambled order.
**Not verified.** Not played by ear (no audio change); 900 x 660 check is left for the last step.

### Rig redesign step 2: slots you can add and remove, Tidy up (2026-12-30)
**What.** Right-click a tile and choose "Take ... off the strip": the block is switched off and its tile goes. A dashed "+" tile appears at the end of Before the amp (for Gate, Comp, Boost, Drive) or After the cab (Trem, Mod, Delay, Reverb, EQ) while something of that kind is off the strip; clicking it lists those blocks, and picking one puts it on the strip, switched on, at the end of the section (right in front of the amp for Before). The amp and cab can't be taken off. A hidden block that gets switched on (a preset, MIDI) is drawn anyway, so nothing audible is out of sight. "Tidy up" (in the same menu, shown while any CUSTOM tag exists) sends before-the-amp kinds in front of the amp and everything else after the cab, each side keeping its own order.
**Saved state.** One new property, `hiddenBlocks` (a list of block keys; absent means none hidden), so old rigs and presets load with every block shown. Hiding never changes the chain order, parameter ids or MIDI mappings.
**Tests.** `tests/chain_tests.cpp`: `tidied` (default unchanged, sides, order kept, idempotent). `tests/ui_snapshot` strip test: no "+" with nothing hidden, hidden tile gone and "+" in the right section, hiding an on block switches it off, all four Before blocks hidden leaves only the "+", chain order unchanged, a hidden block switched on comes back, add puts it at the end of the section / in front of the amp, the list survives save and load, the amp can't be hidden, Tidy up removes every CUSTOM tag. All pass.
**Not verified.** The popup menus themselves were not clicked (the checks call what they do); not heard.

### Rig redesign step 3: the amp page as a head with tubes (2026-12-30)
**What.** The Amp page is laid out like a valve head: a tube bay across the top (a dark window under a fine mesh) with three preamp valves in the middle and a power valve at each end, each labelled underneath ("Preamp tubes", "Power tubes", clear of the glass), then one long gold control plate: Channel 1 (Gain, Volume), the two channel pads with their lamps, Channel 2, and Tone (Bass, Mid, Treble, Presence), then the tone-response window and a short "Power amp" note. The valves glow harder as the Gain of the channel in use goes up. Layout and art only: same knobs, same parameters, same saved state and sound.
**Tests.** Strip checks still pass; pictures of the page looked at. **Not verified.** Not heard (no audio change); 900 x 660 left for the last step.

### Rig redesign step 4: cab page drop zone (2026-12-30)
**What.** The Cab page already loaded IRs (Load, Add, a drop on the page, the library window, two IR slots with a blend). It now says so: a label on the cabinet front ("Drop impulse response .wav files (or a folder of them) here") and a gold outline with "Let go to add these impulse responses" while files are dragged over. Nothing else changed: same buttons, state and sound.
**Tests.** The IR library test still passes; picture looked at. **Not verified.** A real drag from Explorer was not made (the drop handler was already tested).

### Rig redesign step 5: Neural Amp Modeler engine (2026-12-30)
**What.** The amp can run a .nam profile instead of the built-in preamp, per channel. `Source/dsp/NamModel.*` wraps NeuralAmpModelerCore (MIT; fetched at configure time by `cmake/Nam.cmake`, pinned to 0.7.0, not in the repo; Eigen (MPL-2) and nlohmann/json (MIT) come with it) in a small C++20 object library, with a streaming windowed-sinc resampler for profiles trained at another rate than the host (48 kHz is the usual; at 44.1 and 96 kHz the audio is converted to the profile's rate and back, 25 samples of latency or so, none at equal rates). `Source/NamHost.*` holds one profile per channel: it loads on a worker thread, swaps the finished model into the audio thread without a lock, keeps the old model alive until no block can still be using it, and keeps the old profile if a new file fails to load. In `AmpDSP`, a profile channel's sound goes through the same tone stack and power stage as the built-in one (a second copy at the host rate), lined up in time with the built-in path, with the built-in preamp left out of the mix; the Gain knob becomes a trim in front of the profile (centre 0 dB, plus or minus 12 dB), and `amp.match` levels profiles to NAM's usual -18 dB loudness. New saved things: parameters `amp.source1`, `amp.source2` (Built-in or NAM) and `amp.match`, and the state properties `namPath1` and `namPath2` (the file paths). With nothing chosen, the output is bit for bit what it was.
**CPU (the engine as built with MSVC, no AVX, 64-sample blocks, one core of a Ryzen 7 7800X3D).** A1 standard WaveNet 18%, A2 10%, the A2 feature-test model 7%, LSTM under 1%. Built with g++ and `-march=native` the same models ran at about a quarter of that, so an AVX2 build option is worth trying later; it is not on because older CPUs would not start.
**Tests.** `tests/nam_check` (new, no JUCE): A1 and A2 test models load; sound is finite and does not depend on the block size (1, 64, 480, 977) at 44.1, 48, 88.2 and 96 kHz; a 440 Hz tone keeps its level when resampled (under 0.01 dB); bad files (text, missing, cut off, empty, no weights) are refused with a message. `tests/dsp_tests.cpp`: with the switch off the output is identical to before; a silent profile gives silence (built-in preamp out of the mix); block size does not matter; trim; smooth switch between a built-in and a profile channel; a block longer than prepared. `tests/juce_layer_check`: through the real processor at 44.1, 48 and 96 kHz with both models: NAM chosen with no file loaded plays the built-in preamp; the profile plays and differs from it; left equals right; the profile is saved with the rig and loads back at the same level; a bad file leaves the old profile playing; switching and loading while audio runs stays finite; Clear returns to the built-in sound. All pass.
**Not verified.** Only NAM's own small test models were used (they are for software tests, not real amps); no real captured amp was heard, no DAW. TONE3000 profiles use a licence that forbids redistribution, so none can be bundled; the app loads files from the player's disk. The Mac build was not compiled.

### Rig redesign step 6: profile controls on the amp page (2026-12-30)
**What.** The Amp page's lower right panel is now "Profiles". Per channel: a Built-in | NAM switch (choosing NAM with no file opens the file chooser), the file's name (or "Loading...", or the reason a file was refused, in red), a "Cab: automatic / use it / bypass" menu, Load... and a clear button. A .nam file dropped on the page loads into the channel in use. "Match levels" switches the level matching. A line says what the channel in use plays, whether it was converted from another sample rate and what the Cab block is doing. While a channel runs a profile its Gain knob is labelled "Input" and reads in dB (centre 0 dB, plus or minus 12), the valves idle, and the profile goes through the Tone knobs. The Cab block: automatic bypasses it while the channel in use plays a profile whose file says it includes a cabinet (gear type amp_cab, amp_pedal_cab, full_rig); the tile's second line then reads "NAM", and the Cab page shows a dimmed front with "Bypassed: the profile on this channel includes its own cabinet" and a "Use the cab anyway" button. New saved parameters: `amp.cabmode1`, `amp.cabmode2`.
**Tests.** `tests/ui_snapshot` (`SHRED_NAM_UI_TEST=1`, uses NAM's own test models): the rows start at "no profile" and "Gain"; choosing a file shows its name, switches the channel to NAM and relabels only that knob to "Input"; the cab stays on for a profile that does not include one; the menu's bypass bypasses it for the channel in use only; a bad file shows a message and the old profile stays; channel 2 takes an A2 profile separately; clearing puts the row and knob back; a dropped file loads into the channel in use. The earlier suites (strip, IR library, juce layer check including the profile checks, DSP, chain) still pass. Pictures of the page looked at, with and without a profile.
**Not verified.** The file chooser dialog itself and a real drag from Explorer were not driven by hand; the test models are not real amps, so the includes-cab path was only tested through the menu, not with a real amp+cab capture.

### Rig redesign step 7: modulation type on the strip (2026-12-30)
**What.** The Mod tile already carried the type's name (Chorus, Flanger, Phaser, from step 1); right-clicking it now offers the three types, with a tick on the current one, next to "Take Mod off the strip". Same parameter (`mod.mode`), same sound.
**Not done.** A separate Distortion block (the Drive block is the strip's distortion/overdrive slot and stays one block) and a second Mod unit: both need a new block, its saved parameters, DSP, page and tests, and were left out of this round rather than rushed. **Tests.** The strip test switches the type through the menu's function and back.

### Rig redesign step 8: small window, full build, notes (2026-12-30)
**What.** Pictures of every page at 900 x 660 (0.75 scale, with a profile loaded): everything scales together and stays legible, nothing overlaps. The full app (standalone and VST3) builds in a fresh folder with the profile engine in, and the standalone starts and stays up (not played). `third_party/DEPENDENCIES.md` has the NAM licences and the offline-build switch. All suites run through the rounds still pass: chain, MIDI, DSP (with the external-stage checks), NAM engine, strip, IR library, profile page, juce layer check.
**Not verified.** Nothing was played by ear and no real captured amp was loaded; the Mac build was not compiled; the AVX2 build option for the profile engine is not tried.

### Rig redesign step 9: Browse TONE3000 (2026-12-30)
**What.** A "Browse TONE3000" button and a "Powered by TONE3000" link on the amp page's Profiles panel; `Source/Tone3000.*`; setup and rules in `docs/TONE3000.md`. Select flow with PKCE, loopback redirect `http://127.0.0.1:53682/callback`, publishable key only, no secret in the repo or app, no tokens stored, key kept in user settings, models downloaded only when picked, creator and licence shown at the pick and under the loaded profile. Needs the `juce_cryptography` module (SHA-256).
**Tests.** `AmpSimJuceCheck`: RFC 7636 challenge example, sign-in address, callback parsing (wrong or missing state refused, cancel, error), the loopback listener with a pretend browser (ignores stray requests, takes the real one, cancel ends the wait), reading tone and model answers, licence text, file names, creator note. **Not verified:** nothing run against tone3000.com (no key yet): token exchange, model listing and download are written from the docs; whether TONE3000 accepts a loopback redirect is not stated in the docs.

## TONE3000 "Nothing downloaded" (fix)
That message came only from the model choice: the list of models was a pop-up menu, which closes by itself when the app was not the front program just before (the browser was), and a closed menu counted as no choice. Now a window with a model list and Download/Cancel buttons, brought to the front first. Every step is also written to `%APPDATA%\shred-meOff\tone3000.log` (no keys, tokens or codes). Checked live: the authorize address accepts the publishable key and the `http://127.0.0.1:53682/callback` redirect (answers with a redirect to the sign-in page); the rest of the flow needs a signed-in user and was not run by me.

## NAM profiles in the shipped app (fix)
The Standalone and VST3 got most NAM model types dropped by the linker (WaveNet, LSTM, ConvNet, SlimmableContainer register through static initialisers inside the static library AmpSim), so real captures said "No config parser registered for architecture: ...", while the test programs, which link ShredNam directly, loaded them. CMakeLists.txt now adds the ShredNam objects to AmpSim_Standalone and AmpSim_VST3 themselves. Check on the built app: `SHRED_NAM_SELFTEST=<file.nam> SHRED_NAM_SELFTEST_OUT=<result.txt> shred-meOff.exe` loads the profile into channel 1 after start-up, writes "loaded: <name>" or "error: ..." and quits. Also: file names with non-English letters load (path read as UTF-8), and a load error opens a message box with the whole reason.

## NAM library
`Source/NamLibrary.*` (namespace `namlib`): one folder, `%APPDATA%\shred-meOff\NAM Profiles\<amp>\<model>.nam` with a `.t3k.json` note beside each (creator, licence, source, favourite). `SHRED_NAM_LIBRARY` points it elsewhere (the checks do). Every profile loaded from anywhere (file chooser, drop, Load...) is first checked to look like a profile and copied in (original untouched; the same name and size is reused); the copy is what plays, so a saved rig points at the library copy. TONE3000 downloads are saved straight in, one folder per tone. A file left in the old `TONE3000` folder is moved in on the next scan. A saved rig that names a profile that has moved is loaded from the library copy of the same file name. Amp page: **Library...** opens a window: groups by amp, search (amp, name, creator, licence), Favorites filter and stars, Add files / Add folder / drop, Load into CH 1 or 2 (double-click: the channel in use), Move to Recycle Bin (library files only), Open folder. Checks: `SHRED_NAM_UI_TEST` (copy-in, folder add, search, favourites, load, removal, moved-path lookup) and the saved-rig check in `juce_layer_check`; `SHRED_NAM_LIBRARY_SHOT=<folder>` saves a picture of the window.

## TONE3000: download several models at once
The model window after Browse TONE3000 now has a tick box per model (Tick all / Clear) instead of a single drop-down. Every ticked model is downloaded into the NAM library (one folder per tone, creator and licence kept); the first one is loaded into the channel in use, the rest are in the Library window.

### Round 10: Wah (2026-12-31)

**Why this one.** Highest score left after the rescore (V4 C4 S3 = 11, tied, and the only one that also makes the MIDI map from round 9 worth having: CC 11 is the classic expression pedal). The Backlog was rescored first: the Looper (done as the four-track recorder), the extra drives and the Harmonizer were already done on the front branch; two new rows were added (Delay ducking, Reverb pre-delay).

**Shipped.** A Wah block (`Source/dsp/fx/Wah.h`, plain C++; block 21, off and off the board until added, under Tone in the Add menu). A zero-delay state-variable filter: the centre sweeps 350 Hz to 2.2 kHz with **Pedal**, **Peak** sets the Q (2 to 12), **Auto** sweeps the filter by pick strength (a follower, 2 ms attack, 150 ms release, -40 to -10 dBFS), **Level** is plus or minus 12 dB, and Level 5 is matched to the wah off on pink noise at every pedal position. The page draws the live response curve with the heel and toe ghosts, a gold dot for the position and the Auto reach. **MIDI:** control change 11 is a continuous expression pedal (last value in a block wins, channel filter applies, it moves the Pedal knob); CC 42 switches the Wah. The pedal has 3D art (`pedal_wah`, `pedal_wah_off`), a README Controls bullet, and is saved with the rig like every other block (Count is 22).

**Also fixed.** Two stale checks in `tests/juce_layer_check`: they failed identically on the untouched front branch (1046fb5), so they are not from the wah. The IR-at-another-rate search window stopped at sample 1300 but the amp's click now peaks near 1314 (widened to 1500). The open-gate comparison started at 20 ms, but the gate's level step rings in the amp filters for tens of ms (error 2e-3 of peak at 10 ms, 6e-5 at 42 ms, 3e-5 at 100 ms); it now starts at 100 ms.

**Tests.** `tests/wah_check.cpp` (new): 29 pass. Peak within 10% of the formula at 44.1, 48 and 96 kHz at pedal 0, 0.5, 1 (345, 874, 2173 Hz); loudness spread across the pedal travel 0.10 dB at Peak 5, 0.14 at Peak 2, 0.32 at Peak 9; blocks of 1, 64 and 997 give identical output; the page curve matches the measured filter (0.00 dB). `chain_tests`, `midi_tests` (CC 11 incl. channel filter, CC 42, CC 43 is not a control), `fx_tests`, `dsp_tests`, `eq7_check`, `multitrack_tests` pass; `pitch_check` passes. `pedal_check` (real processor, the pictures) 109 ok, 0 fail, incl. CC 11 driving the knob and the heel passing a 470 Hz note louder than the toe. JUCE layer check: all checks pass (839). Page pictures looked at at 1200 and 1100 wide; all 22 pedals fit the two-row board.

**CPU (one core, 64-sample blocks).** 44.1 kHz: wah 0.13%, with Auto 0.19% (amp channel 2 is 8.5%). 48 kHz: 0.13% / 0.23%. 96 kHz: 0.34% / 0.48%.

**Listening clips.** `C:\Users\scott\AmpSim\WahClips` (10 WAVs from a 10 s excerpt of the newest clean guitar take, through amp channel 2 gain 6 and the built-in cab, one shared gain). Level against "1 off": heel -1.7 dB, Pedal 3 +1.3, Pedal 5 +0.5, Pedal 7 +0.3, toe -0.1, Auto gentle +1.0, Auto full +0.6, rocking slow and fast +0.5. Made by `tools/wah_clips`; the files stay out of the repo.

**Learned.** The amp's click delay has grown to about 1314 samples, so fixed windows around it go stale. A gate's level step rings in the amp filters for 40 to 100 ms. The Blender `ONLY` filter needs the block name (`Wah`) and the graphic must already exist. The `pitch_check` CPU check fails while a build is running (load, not a fault). The near-white first render needed a deeper red body.

**Not verified.** Nobody has heard it by ear, in a DAW, or with a real expression pedal; the clip levels are measurements only. The Mac build was not compiled. The Release standalone was only started, not played.

**Next.** Delay ducking (V3 C4 S4 = 11): the delay level dips while you play and blooms in the gaps, the natural follow-up to a block whose feel depends on what the pick does.

### Round 11: Delay ducking (2027-01-01)

**Why this one.** Round 10's recommendation and the lead-playing case: a delay that is loud enough to hear in a solo smears the next note; ducked, the repeats sit under the line and open up in the gaps (V3 C4 S4).

**Shipped.** A fifth Delay knob, **Duck** (`delay.duck`, 0 to 10, default 0 so every saved rig and preset loads and sounds as before). A peak follower on what goes into the delay (2 ms up, 40 ms down) opens from -55 to -35 dBFS; the repeats you hear dip by Duck times 3 dB (30 dB at 10), arriving in about 6 ms; after a 150 ms hold they swell back over about 0.45 s. Only the repeats that reach the output are ducked: the loop keeps running, so after a phrase the tail blooms instead of starting again. Works in all three types (Stereo, Analog, Ping Pong) and in Tempo mode. It is an extra knob on the Delay page, and the page text mentions it. At 0 the gain is exactly 1 and the output is bit for bit the old delay.

**Tests.** `tests/delay_duck_check.cpp` (new): 18 pass at 44.1, 48 and 96 kHz. Dip while playing 30.0 dB at Duck 10; 30.0 dB 50 ms after stopping, 1.0 dB 1.1 s after, 0.1 dB after 2.3 s; a -70 dBFS note is not ducked (0.00 dB); Duck 0 is identical to the old output; blocks of 1, 64 and 997 are identical; +32 dBFS with Duck 10, Repeats 10, Mix 10 is finite in all three types. `fx_tests`, `chain_tests`, `midi_tests` pass. JUCE layer check: all checks pass. `pedal_check` (real processor): all pass, now also draws the Delay page at 1200 and 1100 wide (looked at: Duck sits under MORE CONTROLS, nothing overlaps).

**CPU (one core, 48 kHz, stereo, 64-sample blocks).** Delay 0.15%, with Duck 0.25% (`tools/delay/bench.cpp`; amp channel 2 is about 8.5%).

**Listening clips.** `C:\Users\scott\AmpSim\DelayClips` (7 WAVs from the first 12 s of the newest clean take, through amp channel 2 gain 6 and the built-in cab, delay 420 ms after the cab, one shared gain). Level against "1 off": no ducking +0.8 dB, Duck 3 +0.1, Duck 5 0.0, Duck 8 0.0, Duck 6 long wash +0.1, no ducking long wash +2.1 (ducking removes the part of the repeats that sat on top of the notes). Made by `tools/delay_clips` (on the new `tools/clips_common.h`, which later clip tools share).

**Learned.** The pedal page puts any knob past the pedal's face into MORE CONTROLS by itself, so a fifth knob needs only the table row and the processor line. Ducking from the input, not the output, is what makes the gaps: the follower must not hear the repeats.

**Not verified.** Nobody has heard it by ear or in a DAW; the clip levels are measurements. The Mac build was not compiled.

**Next.** Reverb pre-delay (V3 C4 S5), or a round for the factory presets of the new pedals.

### Round 12: Reverb pre-delay (2027-01-01)

**Why this one.** The smallest high-value item left (V3 C4 S5 = 12) and the natural partner of Duck: a lead note that speaks before the room answers stays clear.

**Shipped.** A tenth Reverb knob, **Pre-delay** (`reverb.predelay`, 0 to 10 = 0 to 120 ms, default 0). `Source/dsp/fx/PreDelay.h` (plain C++): a ring buffer read with a linear-interpolated, smoothed (0.1 s) delay in front of the room's convolution, on the copy the room hears only, so the dry guitar is untouched. At 0 the processor skips it and the room is bit for bit the one that was tuned. The knob shows in ms on the page (under MORE CONTROLS) and the page text mentions it. Saved with the rig and in the plugin state like every knob.

**Tests.** `tests/predelay_check.cpp` (new): 18 pass (the impulse arrives exactly at the set time at 30, 60 and 120 ms at 44.1, 48 and 96 kHz; 0 is a wire bit for bit; blocks of 1, 64 and 997 agree; finite through a sweep). JUCE layer check: all pass, with three new checks through the real processor (no room energy in the first 100 ms at Pre-delay 10, the room is there later, and back at 0 it is exactly the tuned room). `pedal_check` draws the Reverb page at 1200 and 1100 wide (looked at: one more knob under MORE CONTROLS, nothing overlaps). `fx_tests`, `chain_tests`, `midi_tests` pass.

**CPU.** One ring write and one interpolated read per sample per channel, far below the convolution (not separately benched).

**Listening clips.** `C:\Users\scott\AmpSim\ReverbClips` (8 WAVs from 10 s of the newest clean take, through amp channel 2 and the cab). The room is the app's own impulse convolved in the tool with an approximate wet level (compare the clips with each other, not with the app): off, room as it was, Pre-delay 2, 4, 7, hall as it was and with Pre-delay 5, plate with Pre-delay 3. Made by `tools/reverb_clips` (adds a small FFT convolver to `tools/clips_common.h`).

**Learned.** A layer-check window near the click catches its own tail and the room's early part; measure the room as room-on minus room-off. The glide makes the wire exact only about 1.4 s after the knob reaches 0, so a test must run twice.

**Not verified.** By ear, in a DAW; the clips' wet level is approximate. The Mac build was not compiled.

**Next.** Factory presets for the pedals added since round 7 (wah, octave, harmonizer, Duck, Pre-delay), so a new player hears them.

### Round 13: Factory presets for the newer pedals (2027-01-01)

**Why this one.** Seven pedals and controls arrived after the first nine factory presets (Wah, Octave, Harmonizer, Fuzz, Jade, Chorus, Duck, Pre-delay, shimmer), and a new player can only hear them by building a rig. A preset is the fastest way to hear a pedal (V4 C4 S4).

**Shipped.** Seven presets appended to the list, so the first nine and MIDI program changes 0 to 8 are unchanged (9 to 15 are new): **Cocked Wah** (wah parked at 5.5, Peak 6, a slow compressor and a short echo), **Ducked Echo Lead** (the Singing Lead recipe with Delay Duck 6.5 and Reverb Pre-delay 3), **Octave Fuzz** (an octave below a fuzz on a lightly driven channel 2), **Twin Harmony** (a third above in A, single notes), **Chorus Clean**, **Jade Crunch** (Jade into a clean amp) and **Bloom Pad** (shimmer in a big room after a 48 ms pre-delay). Each switches off everything it does not name, uses the built-in cabinet and the default order, and leaves the input, output and metronome alone, like the others. The README and the MIDI header say 16 presets and program change 0 to 15.

**Level match.** Tuned with cab level (2.4 dB a step) on the newest clean take through the real processor: the seven new ones are -29.46 to -29.65 dB RMS (within 0.2 dB of each other); the first nine, left alone, are -28.0 to -31.4 dB. On the stand-in phrase the span of all sixteen is 5.70 dB, the same as before (the check allows 6). Every preset is finite, never clips, and none has a harsh top (fizziest is still Wall Of Gain, -22.2 dB).

**Tests.** The layer check's factory section runs the new ones through every existing check (names unique, ids real, values in range, loads leave the rest on defaults, order and cabinet, Undo, silent in silent out, +32 dB finite, level span, fizz): all checks pass. `midi_tests`, `fx_tests`, `chain_tests` pass.

**CPU.** A preset adds no processing of its own.

**Listening clips.** `C:\Users\scott\AmpSim\FactoryClips` now holds all sixteen presets on the same take with one shared gain (the layer check writes them when `SHRED_DRY_WAV` and `SHRED_FACTORY_CLIPS` are set).

**Learned.** Compressor makeup makes the clean presets louder than they look: Chorus Clean without the compressor was 8 dB under Clean Shimmer. A cab level step is 2.4 dB, so one measuring run and one correction land within 0.2 dB. A layer-check run is about 5 minutes; set both environment variables in the same command as the run (they do not carry over between shell calls).

**Not verified.** Nobody has heard them; the voicings are starting points. The Harmonizer preset needs single notes. The Mac build was not compiled.

**Next.** Preset browser with search and favourites, now that there are sixteen.

### Round 14: Sustainer pedal (2027-01-01)

**Why this one.** Scott plays lead and wants a smooth, singing, sustaining sound. Comp and Boost can hold a note but they change the tone or add grit; a sustainer that only lifts the tail is the direct answer (V5 C2 S2).

**Shipped.** A new block, **Sustainer** (Tone group, off and off the board, + button, MIDI CC 43), with Sustain, Tone, Bloom and Level. The design: a peak follower (3 ms up, 25 ms down) sets a gain that brings a fading note up toward -14 dBFS at a slope of 1 to 12:1 (capped at 6 to 30 dB of lift), smoothed in dB (8 ms down, Bloom up: 0.1 to 1.5 s), then a gentle tanh saturation (softer at higher Sustain) and a low-pass. Hiss under -60 dBFS is lifted far less. Level is matched so the phrase loudness stays within 1.1 dB at every Sustain. 3D pedal art (deep blue), a page with a gain-against-level curve and a live dot, and a chain, strip and Add-menu entry. Saved rigs that lack it load with it off.

**Tests.** `tests/sustain_check.cpp`, 32 checks at 44.1, 48 and 96 kHz: Sustain 0 is a wire (+0.01 dB); phrase loudness within 1.10 dB; a 16 dB/s note falls 30.4 dB untouched and 5.5 dB at Sustain 10; Bloom 0 falls 5.7 dB and Bloom 10 falls 13.9 dB; the pick gets through; -80 dBFS hiss comes out near -92; silence stays silence; the page curve matches a steady note within 0.11 dB; blocks of 1, 64 and 997 are identical; finite at +32 dBFS at the extremes; stereo matches mono. `midi_tests` (CC 43), `chain_tests` (23 blocks), `pedal_check` (CC 43 toggles it; through the whole rig a 20 dB/s dying note falls 15.2 dB off and 5.1 dB on) and the layer check pass. Pictures looked at at 1200 and 1100 wide.

**CPU.** 0.28% of one core at 44.1 kHz, 0.30% at 48 kHz, 0.61% at 96 kHz (the amp's channel 2 alone is 8.1%, 9.7%, 12.7%).

**Listening clips.** `C:\Users\scott\AmpSim\SustainClips`: ten clips on the newest clean take (off, Sustain 3, 5, 7, 10, Bloom 0 and 10, Tone 2, and a clean amp with and without it), one shared gain of +10.8 dB. Against the off clip the Sustain clips are +1.5 to +2.5 dB in level, which is mostly the lifted tails.

**Learned.** Saturation depth tied to Sustain colours Sustain 0 if it is too deep, so the knee is a = 1 - 0.7 Sustain. The reference level (-14 dBFS) matters more than the ratio for how alive the tail sounds. A body colour that is too light renders white in Blender; use a deep one.

**Not verified.** Nobody has heard it; Sustain 7 to 10 on a very high-gain channel may be too much and the Tone default may want to be darker. Not run with a NAM profile in front. The Mac build was not compiled.

**Next.** Preset browser with search and favourites.

### Round 15: Tremolo auto-pan (2027-01-01)

**Why this one.** The Tremolo was left centred on purpose in round 3, and a swinging stereo tremolo is one of the best-loved lead and clean sounds with the delay and reverb after it (V4 C4 S4). It is one knob on an existing pedal, so nothing else on the board changes.

**Shipped.** **Pan** (0 to 10, default 0 = off), the tremolo's fourth knob, in MORE CONTROLS. The right channel's wave runs behind the left by Pan x half a cycle; at Pan 10 with a sine the two sides are opposite. The page draws the right side as a second, blue line. Tempo mode, Host and the note choice work with it unchanged. A one-channel signal ignores it. The knob is saved three ways like every knob (rig, preset, host automation); an old rig without it loads at 0.

**Tests.** `fx_tests` (tremolo section, at 44.1, 48 and 96 kHz): Pan 0 is exactly the plain mono tremolo on both sides; one channel in leaves the second buffer untouched; Pan 10 with a sine and full depth gives left plus right within 0.0000 of 1, each side from 0.0000 to 1.0000; Pan 5 gives uncorrelated sides (correlation 0.000); neither side ever goes above the input. `pedal_check`, through the whole rig with a steady tone: the left and right loudness move together at Pan 0 (correlation 0.979) and against each other at Pan 10 (-0.860). The layer check passes. Pictures looked at at 1200 and 1100 wide (the first caption wrapped onto the More controls label at 1100; shortened and looked at again).

**CPU.** A square wave at full Pan is 0.153% of one core at 44.1 kHz, 0.172% at 48 kHz and 0.458% at 96 kHz (Pan 0: 0.104%, 0.114%, 0.309%); the amp's channel 2 is 7.8%, 8.6% and 11.5%.

**Listening clips.** `C:\Users\scott\AmpSim\TremoloClips`: eight stereo clips on the newest clean take (off, the old tremolo, Pan 3, 6 and 10 at Depth 5, a slow full-depth swing, a triangle, a soft-square ping-pong), one shared gain. Headphones.

**Learned.** Through the real rig the sides at Pan 0 correlate 0.979, not 1, because the amp's stereo output is not exactly two copies; so the rig test compares Pan 0 with Pan 10 and the DSP test holds the exact claims. Pan is a phase offset, not a gain trade, so the loudness of the two sides sums to a constant only for a sine and a triangle.

**Not verified.** Nobody has heard it. In a mono host the effect is a plain tremolo (by design). Not listened to on speakers. The Mac build was not compiled.

**Next.** Preset browser with search and favourites.

### Round 16: CPU with a full board (2027-01-01)

**Why this one.** Nobody had measured the whole board. With every pedal on, a laptop on a small buffer is the place a glitch would come from, and the more pedals the app gets, the worse it gets (V4 C3 S5). A measurement first, then fix what it points at.

**Measured (before).** Through the real processor, 48 kHz, 64-sample blocks, stereo out, one core of a Ryzen 7 7800X3D (MSVC build): the amp's channel 2 and cabinet alone 11.6%; with every pedal on 54.1%; with the reverb's shimmer up 55.6%; with a NAM profile (A2) in place of the preamp 56.4%; a NAM profile with the Octave 22.2%. Per pedal, on top of the amp: Reverb 7.3%, Fuzz 5.6%, Gnaw 4.9%, Octave 4.7%, Lemon 4.5%, Gilt 4.4%, Jade 4.1%, Drive 3.2%, Harmonizer 2.5%; the rest under 1%.

**Shipped.** The cost was one piece of code: the oversampler that every drive, the fuzz and the amp use had a 257-tap filter in each direction, done as one long chain of dependent adds with an index mask on every tap. It is now one dot product over two contiguous arrays (the history is kept newest-first in a mirrored buffer, the taps are split by phase and padded), with eight running sums. Nothing else changed: same taps, same latency, same factors, same bypass. The answer differs from the old loop only by rounding.

**Measured (after).** Same machine, same run: amp and cabinet alone 8.2% (was 11.6%); every pedal on 30.1% (was 54.1%); with shimmer 31.0% (was 55.6%); with a NAM profile 37.2% (was 56.4%); NAM with the Octave 17.7% (was 22.2%). Per pedal: Reverb 5.1%, Octave 3.2%, Fuzz 3.1%, Gnaw 2.4%, Lemon 1.8%, Gilt 1.4%, Jade 1.3%, Harmonizer 1.1%, Drive 0.7%.

**Tests.** `dsp_tests` keeps the old plain loop as a reference and holds the new oversampler to it at 2x, 4x and 8x, stereo, on noise through a tanh: the largest difference is 8.3e-07 of full scale going up and 8.3e-07 coming down (about -122 dB), and both hand back a host sample at the same moments; the existing impulse, passband, stopband and latency checks pass unchanged. `fx_tests`, `chain_tests`, `midi_tests`, `eq7_check`, `multitrack_tests`, `pitch_check`, `sustain_check`, `predelay_check`, `delay_duck_check`, `wah_check`, `pedal_check` and the layer check pass. `pedal_check` gained a Board CPU section (four runs, best of two, a guard that the whole board stays under 45% and under 55% with a profile; set `SHRED_BOARD_CPU=1` for the per-pedal list, a few minutes more). Fixed on the way: `chain_tests` still expected three Tremolo knobs after round 15 (it now expects four).

**Listening clips.** None: the output is the same to 1e-6, so there is nothing new to hear. Scott can listen to any earlier clip folder and find the drive pedals unchanged.

**Learned.** The slow part was not the maths but a single running sum: each add waits for the last (about four cycles), so 514 multiplies per sample per channel ran at a quarter of what the core can do. Eight independent sums is the whole fix. Timing on this machine moves by a few percent between runs (the first Wah figure was 0.8% and later 0.1%), so small numbers in the per-pedal list are noise; the totals are best of two.

**Not verified.** Not measured on a laptop or at 96 kHz, and not with a 1024-sample buffer. The reverb's convolution (5.1% alone) is now the dearest pedal and was not touched. The Mac build was not compiled (the new loop is plain C++ with no intrinsics, so it should compile, and NEON or SSE may turn it into vector code by itself).

**Next.** The reverb's convolution (shorter partitions or a cheaper tail), the Octave filter bank, and a CPU readout in the top bar.

### Round 17: Preset favourites and next/previous (2027-01-01)

**Why this one.** With sixteen factory presets and a player's own, the list is long, and on stage there is no time to open it. A star and a pair of arrows, and the same two as MIDI buttons, make a set list of a few presets and one foot (V4 C3 S4; the footswitch step was named as left over in round 9).

**Shipped.** On every preset bar: **Fav** (marks or unmarks the selected preset), **<** and **>** (step to the previous or next preset). The list shows a **Favourites** section at the top when there are any. Stepping goes through the favourites only once any are marked, else through every preset (yours, then the factory ones), round the end; a pedal's page steps through that pedal's presets. MIDI control change 44 is next and 45 previous (a press; letting go does nothing); the MIDI page lists them and its layout was made room for them. Favourites live in `AmpSim\Presets\favourites.txt` (one `rig|Name` line each; a name with no preset is ignored), not in rigs or sessions. The rig bar on the main screen is 100 px wider (the undo and A/B group moved right) so the list keeps its width.

**Tests.** `midi_tests`: CC 44 and 45 are next and previous, only on a press, and follow the MIDI channel. `pedal_check` ("Preset favourites and stepping", the real processor; it backs up and restores the user's favourites file): stepping with nothing loaded goes to the first preset, on to the second, back round to the last and round to the first; the rig is finite after stepping; two marked favourites come back in list order and a name with no preset is left out; a second processor finds them (the file); next goes first, second, round to the first and previous goes back; CC 44 and 45 through the processor do the same and the MIDI page text says which preset; unmarking leaves nothing. The layer check passes. Pictures looked at: the main screen's bar at 1200 wide, a pedal page at 1100 wide, the MIDI page (its frame had to grow so nothing sits outside it; a "Phaser32" that ran together in the list was fixed too).

**CPU.** None: it is list handling on the message thread.

**Listening clips.** None (no sound change).

**Learned.** The rig bar's width is set in the editor, not by the bar, so a new button there squeezed the list to 40 px in the first picture; the only way to see that was the picture. The MIDI page's text was still saying "program change 0 to 8".

**Not verified.** The popup list with a Favourites section was not opened in a picture (the checks cover what it holds, not how it looks). No search box: with the favourites on top the list is short enough for now. The Mac build was not compiled.

**Next.** Keyboard tap tempo, MIDI learn, or a search box if the list grows.

### Round 18: Harmonizer on chords (2027-01-01)

**Why this one.** The Harmonizer fell silent on any chord, a known gap since it was made (the tracker needs one period), and a twin-lead sound that disappears when the player strums is half a pedal (V4 C3 S3). The fix should leave the single-note voice (which Scott may already like) exactly as it is.

**Shipped.** A sixth knob, **Chords** (0 to 10, default 0 = off, in MORE CONTROLS). When it is up and the tracker has heard no single note for 60 ms while the input is louder than -50 dBFS, a second voice comes in: a phase-vocoder pitch shifter (`SpectralShifter` in `Pitch.h`: 2048-sample frames at 44.1 or 48 kHz, 4096 at 96 kHz, a quarter-frame hop, Hann window, bin remapping with phase running on) moves the whole chord by one fixed interval, the chosen Interval taken from the key's root (A minor, a third up: +3 semitones; an octave: 12). It fades in over 15 ms and out over 25 ms, goes through the same Tone filter and Harmony level as the single-note voice, and is never used while a single note is being tracked. It is 32 ms behind the chord (three quarters of a frame) and the dry sound is not delayed. An energy fix keeps the shifted frame as loud as the one that went in. Saved rigs load with Chords 0. While fixing the page I found that the small caption under the page's picture had been one pedal off from Fuzz on (Octave showed the Harmonizer's text, Harmonizer the Contour's, and so on): the Fuzz line was missing; fixed.

**Tests.** `pitch_check`: on an A2, E3, A3, C4 chord the harmony is silent with Chords 0 (exactly zero) and with Chords 10 each note lands within 1.1 cents of the note three semitones up (130.89, 196.11, 261.53 and 311.05 Hz against 130.81, 195.99, 261.63 and 311.13); a single note gives exactly the same output with Chords 10 as with 0 (difference 0.0); a chord followed by a note hands over with no click (largest sample step 0.138 on a peak of 0.99); -76 dBFS hiss does not start it and silence stays silence. The shifter alone, at 44.1, 48 and 96 kHz: a shift of nothing comes out at 1.000 of the input level, a 220 Hz sine shifted +3, +7, +12 and -12 semitones lands within 0.1 cent, silence in gives silence out; latency 1536 samples (34.8 ms) at 44.1 kHz, 1536 (32.0 ms) at 48 kHz and 3072 (32.0 ms) at 96 kHz. `pedal_check`: a steady chord through the whole rig is 5.5 dB louder with Chords 10 than with 0. `fx_tests`, `dsp_tests`, `chain_tests`, `midi_tests`, `pedal_check` and the layer check pass. Pictures looked at (the page with Chords at 5; the caption was shortened so it no longer runs into MORE CONTROLS).

**CPU (one core, 64-sample blocks, stereo, on a chord; `tools/harmonizer/bench.cpp`).** 44.1 kHz: 0.55% with Chords 0, 1.17% with Chords 10. 48 kHz: 0.53% and 1.21%. 96 kHz: 0.69% and 2.18%.

**Listening clips.** `C:\Users\scott\AmpSim\HarmonizerClips`: seven clips of a strummed Am, F, C, G (made in the tool from plucked notes, not a recording): no harmony, the old behaviour (nothing on chords), Chords 10 and 5 with a third up, a fifth up, an octave up and a third down, through the amp's drive channel and the built-in cabinet, one shared gain.

**Learned.** The first try was a two-tap granular shifter (a delay line whose read point slides, two windows half a cycle apart). It is simpler and has no frame delay, but for a steady tone the two taps beat against each other with a phase that depends on the note, so it lost 2.6 dB and sat 25 cents flat (the strongest spectral line was an amplitude-modulation sideband); a phase vocoder is within a cent. A chord voice must not start on the attack of a single note: a "no note for 60 ms" counter that keeps running through the silence before the note starts would, so the counter only runs while there is sound.

**Not verified.** Nobody has heard it on a real strum. The harmony for a chord is the key's root interval, so a chord that is not in the key can clash (an A minor third up over an F chord is C, which is in F major too, but a G7 over it would not fit). The 32 ms lateness is audible as a slight flam on a hard strum. Not run at 1100 wide (the page layout is in design units). The Mac build was not compiled.

**Next.** Keyboard tap tempo, MIDI learn, or a hover help for every pedal.

### Round 19: T key taps the tempo (2027-01-01)

**Why this one.** The tempo could be tapped on the Delay page, on the Metronome page and by MIDI control change 31, but not from the keyboard while playing with the mouse elsewhere; a guitarist setting a count-in or a delay time with one hand free wants one key that works on every page (V3 C1 S1). Small, so it is done with care and nothing else is touched.

**Shipped.** Press **T** (no modifier keys) anywhere in the editor: it feeds `AmpProcessor::tapTempoFromKeyboard()`, which uses the same `midictl::TapTempo` as control change 31 (average spacing of the last five taps, forgotten after two seconds of quiet, 40 to 240 BPM) and sets `metro.bpm` and `delay.tempo` together. It needs two taps before it answers. A focused text box keeps its own T, and Ctrl+T or any other modifier is left alone. The MIDI button's tooltip and the README mention it.

**Tests.** `pedal_check`, on the real editor: the key is taken; four taps 0.5 s apart give 117.6 BPM on both parameters (the sleeps run a little over 0.5 s; the bar is within 8 of 120 and the two equal within 0.5); Ctrl+T is not taken. `midi_tests` (the shared tap logic) and the layer check pass.

**CPU.** Nothing on the audio thread.

**Listening clips.** None: it changes no sound.

**Learned.** The tap logic already lived in three places (the Delay page, the Metronome page and the processor); the processor one is the tested one, and the new key uses it. The two page copies differ (5 and 6 taps, 40..240 and 30..300 BPM); left alone so that behaviour stays as it was.

**Not verified.** Not tried with a DAW holding the keyboard focus (a plug-in window often does not get the key: the standalone does). The Mac build was not compiled.

**Next.** MIDI learn, or a hover help for every pedal.

### Round 20: CPU readout on the bottom bar (2027-01-01)

**Why this one.** Round 16 cut the whole board from 54% to 30% of a core, but nothing in the window tells a player how close a rig is to crackling, and with NAM, the Octave and the Harmonizer together that is the thing to watch (V4 C1 S2). The first idea on this list, making the reverb's convolution cheaper, I dropped after reading the room impulse: its tail is already 60 dB down at the Decay time and about 80 dB down where the impulse ends, so cutting it would save a few percent of 5% and change the sound for nothing.

**Shipped.** `AmpProcessor::getCpuLoad()`: `processBlock` now times its own work (`processBlockInner` is the old body) and divides by the length of the block in time, smoothed to rise at once (half the difference per block) and fall over about a second. The bottom bar shows "CPU 36%" beside the tool buttons: cream under 60%, amber from 60%, red from 85%. It repaints only when the shown number changes. No saved state and no sound change.

**Tests.** `pedal_check`: the load starts at 0; after 300 blocks of the default rig it is 13.6% (above 0, under 100); the text ("CPU 12%", "CPU 0%", clamps at 999 and at 0); the bar shows 62% after `setCpu (0.62)`. The picture of the full board (looked at) reads "CPU 36%", about what the round 16 measurement of 30% (on an isolated core, 64-sample blocks) plus the drawing and the test's own blocks would give. `pedal_check` now links with a 16 MB stack: three whole processors sit on its stack in the Sustainer section, and the extra frame from the new wrapper took the default 1 MB over (a stack overflow at exactly that check), which looked like a crash in the new code for a while. The layer check already had a big stack and passes.

**CPU.** Two high-resolution clock reads per block (about 50 ns each) and one atomic store.

**Listening clips.** None: no sound change.

**Learned.** A test program that declares processors as locals is one added frame away from a stack overflow; the real plug-in's processor is on the heap and its audio thread frame is unchanged apart from the wrapper's few variables.

**Not verified.** The number is the processor's own time per block, not the host's: a DAW's own load and a slow audio driver do not show in it. Not looked at at 1100 wide (the bar scales with the window). The Mac build was not compiled.

**Next.** Preset search, hover help, or MIDI learn.

### Round 21: Swell on the Sustainer (2027-01-01)

**Why this one.** Scott plays leads and wants a smooth, singing, sustaining sound; a picked note always starts with an edge, and the classic way to take it away and make the guitar sound bowed is a slow-gear volume swell, which the board did not have (V4 C2 S3). It sits naturally beside the Sustainer, which already holds the note once it has started.

**Shipped.** A fifth knob on the Sustainer, **Swell** (0 to 10, default 0 = off, under MORE CONTROLS; saved three ways like every knob). An onset detector (a quick level follower, 0.3 ms up and 10 ms down, against a slow average of the level, 0.1 s, which restarts at the note's own level once a note is found) finds each newly picked note: quick level at least 4 dB over the average and louder than -48 dBFS, and at least 80 ms since the last. The note's start is then faded in with a raised cosine over 0.05 s (Swell just above 0) to 0.8 s (Swell 10, exponentially in between). The audio goes through a 3 ms delay ahead of the gain so that the detector sees the pick before it is heard. The delay is there whatever Swell is (so the latency reported to the host does not change when Swell does): the Sustainer is now 3 ms behind you (132, 144 and 288 samples at 44.1, 48 and 96 kHz), and the page text says so. The Sustainer page's caption was shortened so it does not run into MORE CONTROLS.

**Tests.** `sustain_check` (40 checks, 8 new): on the phrase, the first 8 ms of every one of the eight notes are 47 to 53 dB down on the same note with Swell 0 (Swell 5, 0.2 s), and 300 to 400 ms in they are within 0.0 dB of it; a held tone that changes pitch without a new onset, a held low E for 4 s and a held note with a 5 Hz, 3 dB wobble are all within 0.00 dB of Swell 0 from the first second on; -80 dBFS hiss is unchanged; the look-ahead is 132, 144 and 288 samples; blocks of 1, 64 and 997 samples give identical output with Swell on. `pedal_check` on the whole rig: with Swell 10, 0.1 to 0.4 s into a note it is 10.6 dB below Swell 0, and after 1.6 s it is the same (0.0 dB). All the earlier Sustainer checks pass with the delay in. The layer check, `fx_tests`, `chain_tests` and `midi_tests` pass.

**CPU.** The Sustainer is now 0.31% of a core at 44.1 kHz, 0.34% at 48 kHz and 0.67% at 96 kHz (was 0.28% at 44.1 kHz).

**Listening clips.** `C:\Users\scott\AmpSim\SwellClips`: your own clean take through the Sustainer (Sustain 7, Bloom 7) into the drive channel and cabinet, with Swell off, 2, 4, 6, 8 and 10, and the dry rig first, one shared gain. Listen to 4 and 6 for a bowed attack that is still playable.

**Learned.** A first detector on the 3 ms envelope missed most of the onsets in the phrase (only 1 to 3 of 8 were taken away) because it had already risen to the note's level only after the pick had gone through; a separate quick follower (0.3 ms) gets all of them, and resetting the slow average at each onset stopped it from re-triggering 80 ms later on a loud held note. The whole-rig test first looked as if the rig did not pass the note for 0.4 s: the output of a processor that has just started rises slowly from silence in this test, the same with Swell on or off, so the two are compared window by window.

**Not verified.** Not played with a real guitar in real time: the detector's 4 dB threshold is tuned on one phrase, a held-note wobble and the synthetic cases above, so a very soft note picked while a loud one still rings may not swell (it simply behaves as Swell 0). Mac build not compiled.

**Next.** Preset search, hover help, MIDI learn.

### Round 22: preset search (2027-01-01)

**Why this one.** The rig list now holds the 16 factory presets, a Favourites section and whatever Scott saves; a long drop-down menu is slow to read on stage or while playing (V3 C2 S1). The same list is on every pedal's page.

**Shipped.** Clicking a preset list opens `PresetSearch` in a call-out instead of the plain menu (`SearchableCombo::showPopup`): a text box with the list under it. Every word typed must be in the name (any case, any order); headings stay only over matches; the first match is selected and Up and Down move over the presets (not the headings); Enter or a click loads through the list's own change handling (so favourites, factory presets, the "edited" state and the undo history behave exactly as before); Escape closes. With nothing typed it opens on the loaded preset, shown in gold. Nothing in the list, the Fav and step buttons or the MIDI steps changed.

**Tests.** `pedal_check`: an empty search keeps all 10 test rows; "lead" keeps the three leads with the two headings they sit under and drops the third; "LEAD lea" and "big  lead" (any case, repeated spaces); "cl sp" finds both Clean Sparkles with their two headings and "zzz" finds nothing; the box opens on the whole list; after typing lead, Enter loads the first match; with nothing typed Enter picks the loaded preset; with no match Enter loads nothing. The picture of the box (looked at) is in `preset_search.png`. The layer check passes.

**CPU.** None on the audio thread.

**Listening clips.** None: no sound change.

**Learned.** `juce::ComboBox::showPopup` is virtual, so the bar's whole loading logic can stay as it was; only the way an item is chosen changed.

**Not verified.** The pop-up was drawn and driven from code (the box, the filter, Enter), not clicked with a mouse in the running window, so the call-out's arrow and position at the window edge have not been seen, and keyboard focus inside the call-out has not been tried in a plug-in host. Not seen at 1100 wide (it is a separate small box of fixed size). Mac build not compiled.

**Next.** Hover help, MIDI learn, recorder play-along.

### Round 23: Width on the Chorus, Flanger and Phaser (2027-01-01)

**Why this one.** A lead sound that is wide and smooth is mostly the chorus and the room; the chorus's stereo spread was fixed (the right sweep always a quarter cycle behind the left's) and there was no way to narrow it for a mono PA or widen it for headphones (V3 C3 S4). The same control helps the flanger and the phaser, which share the block's code.

**Shipped.** A **Width** knob (default 5, under MORE CONTROLS; saved three ways) on all three: how far the right side's sweep runs behind the left, 0 = together (no width) to 10 = half a cycle (opposite), 5 = the quarter cycle it always was. It is smoothed over 50 ms so turning it moves the sweep without a click, and it reads in degrees (0 to 180) or "mono". Its page blurbs say so. The three pedals' picture captions were shortened so they do not run into MORE CONTROLS; the Chorus pedal face shows its three knobs as before.

**Tests.** A one-off comparison: the old `Modulation.h` and the new one, run over 400 blocks of stereo input in each of the three modes at the default width, produce the same bytes (`cmp` said identical), so the sound Scott approved is unchanged. `fx_tests` (new): at Width 0 identical sides in give identical sides out (difference exactly 0) in all three modes; the left-right difference grows with Width (Chorus 0, 0.48, 0.98 of the signal's energy for Width 0, 5, 10; Flanger 0, 0.10, 0.24; Phaser 0, 0.44, 1.13) on a shallow sweep of a low note; levels stay under 1.5; moving Width from 0 to 10 while it sounds makes a step of 0.023 against the steady 0.021. `pedal_check` through the whole processor: left-right difference 0.05, 0.49, 0.82 at Width 0, 5, 10; all three parameters default to 5. `chain_tests` knob counts updated (the phaser 5, the chorus 4, the flanger 6). Pictures of the three pedals' pages at 1100 wide were looked at. The layer check passes.

**CPU.** One more smoother and a multiply per sample: ten seconds of stereo takes 0.24% of a core for the chorus and flanger and 0.33% for the phaser (the existing check is under 5%).

**Listening clips.** `C:\Users\scott\AmpSim\WidthClips` (stereo, your own clean take through the amp and cabinet): dry; Chorus at Width 0, 5 and 10; Flanger at 0 and 10; Phaser at 0 and 10. Listen on headphones; 5 against 10 on the chorus is the one to hear.

**Learned.** On a fast sweep the left-right difference is not a measure of width (the two sides decorrelate completely at any offset); the test had to use a shallow sweep and a low note to see the difference grow with the offset.

**Not verified.** Tempo sync for the three is still not there. The Mac build was not compiled. Not looked at at 1200 wide separately (the layout is the same scaled).

**Next.** Hover help, MIDI learn, recorder play-along.

### Round 24: factory presets for the newest controls (2027-01-01)

**Why this one.** Swell, Harmonizer Chords, Tremolo Pan and Chorus Width are invisible until someone builds a rig round them; a preset is the fastest way to hear them (V4 C4 S4, as in round 13). It is also one of the loose ends on the list.

**Shipped.** Four presets appended to the factory list, so program changes 0 to 15 are unchanged (16 to 19 are new): **Bowed Lead** (the Singing Lead recipe with the Sustainer at Sustain 6, Bloom 6 and Swell 4.5 in place of the compressor, so notes fade in over about 0.17 s), **Twin Strum** (a clean amp with the Harmonizer a third above in A minor and Chords at 5), **Auto Pan Clean** (Tremolo at Rate 4, Depth 7 with Pan 10) and **Wide Chorus** (a slow chorus at Width 10 after a gentle compressor). The MIDI page now lists program changes seven to a line so that twenty names still fit in its frame (it held sixteen at six to a line; three lines hold 21).

**Level match.** Tuned with cab level on the real dry take (`shred-meOff 2026-12-29 20-50-42`, 14 s): two passes. The first run put them at -37.0, -24.5, -36.6 and -29.3 dB RMS; after the second correction they are -29.38, -29.51, -29.44 and -29.38 dB, against -29.50 to -29.66 for the seven presets of round 13 (so all eleven newer presets sit within 0.16 dB). The first nine were not touched (-28.0 to -31.4 dB on this take). On the stand-in phrase the span of all twenty is 5.70 dB (the check allows 6) and none has a harsh top.

**Tests.** The layer check's factory section runs the new four through every existing check (names unique, ids real, values in range, a load leaves the rest at defaults, order and cabinet, Undo, silent in silent out, +32 dB finite, level span, fizz): all pass. `midi_tests`, `chain_tests` and `pedal_check` pass; the MIDI page picture (looked at) shows all twenty names inside the frame.

**CPU.** A preset adds no processing of its own.

**Listening clips.** `C:\Users\scott\AmpSim\FactoryClips` now holds all twenty presets on the same take with one shared gain (written by the layer check when `SHRED_DRY_WAV` and `SHRED_FACTORY_CLIPS` are set). Start with 17 (Bowed Lead).

**Learned.** The cab level step is closer to 2.1 to 2.8 dB than a flat 2.4 in this range (a loud preset with compression and feedback in front moves more), so two measuring passes landed within 0.1 dB where one left 2 dB. The layer-check build sometimes fails to write `main.obj` ("Permission denied", something else holding the file for a moment); building again succeeds.

**Not verified.** Nobody has judged the voicings by ear; they are starting points. Bowed Lead's 32 ms relative (3 ms) delay from the look-ahead is not audible on a dry note but has not been played; Twin Strum's 32 ms chord delay will flam a hard strum. The Mac build was not compiled.

**Next.** Hover help, MIDI learn, recorder play-along.

### Round 25: A cheaper Reverb (2027-01-01)

**Why this one.** The Reverb was the dearest block on a full board (7.4% of a core, more than the Octave's 3.9%), and a NAM profile with everything on took 50% (V3 C4 S4, a loose end from earlier rounds). Round 16 left it because the impulse is long; this time the convolver's own setting was measured.

**Shipped.** The room convolution now runs with a 256-sample head block (`amp::roomConvolutionLatency`). The partitioned convolver is then 2.6 times cheaper, and its output is 256 samples (5.3 ms at 48 kHz) late. The impulse is trimmed by its own leading silence to pay that back (`amp::roomLeadingSilence`), so the room starts exactly where it did. Measured on the convolver alone, 48 kHz, 64-sample blocks, stereo: head block 0 gives 7.05%, 64 gives 7.09%, 128 gives 4.28%, **256 gives 2.76%**, 512 gives 1.68% (512 was not taken: it needs more silence than any room has).

**Where it is exact, and where it is not.** The leading silence of the impulse is 576 samples at the default Room type and Size, and 144 samples at Size 0. So the default room (type 0) is exact for every Size above about 0.2 (worst error -123.6 dB against the old convolver on noise). Where the silence is shorter than 256 the room starts late by the difference: type 0 at Size 0 by 112 samples (2.3 ms); types 1 and 4 (which start at once, or after 7 to 115 samples) by up to 256 samples (5.3 ms). For a reverb tail that is about a pre-delay of 5 ms on those types; it is the one thing in this round that changes a sound, and only for those types.

**Tests.** `pedal_check` "Reverb convolution latency": each of the five types at three Sizes is rendered both ways on noise, and where the silence covers the latency the two agree to below -90 dB (worst -123.6 dB); it prints each leading silence. The layer check (all reverb, rig and preset checks) passes. `midi_tests`, `chain_tests` and the Reverb page picture are unchanged.

**CPU.** `SHRED_BOARD_CPU=1 pedal_check` (one core, 48 kHz, 64-sample blocks): Reverb 7.36% to 2.14% more; every block on 38.40% to **32.16%** (shimmer up 39.34% to 33.34%); with a NAM profile in place of the preamp 49.98% to **38.82%**. (The second run overlapped a layer-check run, so the new figures are if anything a little high.) `SHRED_CONV_BENCH=1` prints the convolver table above.

**Listening clips.** None: the default room is identical to -123 dB, so there is nothing new to hear.

**Learned.** The head block is the lever, not the impulse length: 64 was no cheaper than 0, and every doubling after 128 roughly saved a third. The silence the synthesised impulse already has in front of its first reflection is free latency budget.

**Not verified.** Nobody has listened to types 1 and 4 at small Sizes for the 5 ms later start. Reported latency to a host is unchanged (the room is a parallel wet path). The Mac build was not compiled. CPU on the user's own machine under real load was not measured.

**Next.** Hover help, MIDI learn, recorder play-along.

### Round 26: Search and favourites for the cabinet files (2027-01-01)

**Why this one.** The Cab page's two IR lists are plain menus, which stop being usable with a few dozen impulse responses (V3 C4 S3). The search box from round 22 and the favourites file from round 17 were both waiting to be reused. (I had planned hover help for the pedals first; it turned out to be built already, so that row is corrected instead.)

**Shipped.** Both IR drop-downs now open as the search box ("Type to find a cabinet file"): type any words of the file name, Up and Down, Enter, Esc. A file can be starred from the "..." menu beside each list (Add to favourites / Remove from favourites, for the file that list is on); starred files are listed first under a **Favourites** heading, in the order they were marked, and the whole list follows under **All**. They are kept in `AmpSim/Presets/favourites.txt` on lines of their own (`ir|<full path>`), so the preset favourites, the arrows and MIDI control change 44 and 45 do not see them, and the old builds ignore them.

**Tests.** `pedal_check`: two IR files marked, rig favourites untouched, a second processor finds the mark, preset stepping ignores the IR lines, unmarking one leaves the other; the list with a Favourites section on top (order, the All heading, unchanged when there are none or none are listed); a search keeps a file under both headings; both Cab page lists are searchable (found by walking the page). The layer check passes. The popup picture `ir_search.png` was looked at.

**CPU.** None (interface only).

**Listening clips.** None.

**Learned.** The favourites file already had a key per list, so a new key needed one line in its key function and nothing else. Rows of the popup that appear twice (a favourite and its place in the list) work because the search filters on the text, not the id.

**Not verified.** The "..." menu item and the real drop-down were not clicked by hand in a running window (the popup was tested as a component and the list as data). The hit on a missing file (listed as "(missing)") when starred was not tried.

**Next.** MIDI learn, tempo sync for Chorus/Flanger/Phaser, recorder play-along.

### Round 27: Tempo mode for the Chorus, Flanger and Phaser (2027-01-01)

**Why this one.** The tremolo and the delay can lock to the tempo; the three sweeping pedals were the last that could not (V3 C4 S4). A slow sweep that lands on the bar is one of the things a lead player hears in a record.

**Shipped.** Each of the three pedals has **Tempo**, **Host** and a **sweep length** box on its page (the same controls, in the same place, as the Tremolo's): 2 bars, **1 bar** (the default), 1/2, 1/4, dotted 1/8, 1/8. In tempo mode one sweep lasts that length at the Metronome page's tempo, or the DAW's with Host on and a host tempo present; the Rate knob is greyed and the page's Hz readout shows the speed in use (1/2 at 90 BPM reads 0.75 Hz). The block's DSP gained one field, `ModulationParams.hz` (above 0 it replaces the Rate knob's speed; at 0, the default, nothing changes, so every saved rig and the earlier tests are bit for bit as before). Nine new parameters (`mod|chorus|flanger` `.sync`, `.host`, `.division`), so a session from before loads in rate mode.

**Tests.** `fx_tests`: the lengths give 0.25, 0.5, 1, 2, 2.67 and 4 Hz at 120 BPM; for each of the three modes a set speed equal to the knob's own Hz is bit for bit the knob, and a different one sounds different. Layer check (each of the three): starts in rate mode; 1/2 at 90 BPM reads 0.75 Hz through the real processor, back to the knob's speed with Tempo off; the settings come back from saved state; a session without the new ids loads in rate mode; a page preset saves, loads back with tempo mode and the length, and is removed. `pedal_check`: the page's Hz is 0.75 for each pedal; pictures of each page in tempo mode at 1100 and 1200 wide were looked at (the Tempo chip lit, Rate greyed, the Hz on the glass, the three controls under MORE CONTROLS, nothing overlapping; the help text on the left grew by one line).

**CPU.** None added: tempo mode only changes the speed the existing sweep runs at (one comparison a block).

**Listening clips.** `C:\Users\scott\AmpSim\SweepClips` (from `tools/sweep_clips`): the same take through each pedal at its free Rate and with one sweep a bar (two bars for the flanger) at 100 BPM, one shared gain.

**Learned.** Putting the new field after Width in the parameter struct matters: the three call sites fill it by position, so a field slipped in before Width would have silently become the Width. The page's Hz readout is the audio thread's number, so a picture test must run a few blocks first.

**Not verified.** Host tempo from a real DAW (the standalone app has none; the check covers Host on with no host tempo falling back to the Metronome). Whether "1 bar" is the right default length, and whether a 4/4 bar is right for a song in 3/4 (the lengths are in quarter notes). The Mac build was not compiled.

**Next.** MIDI learn, recorder play-along, Metronome loop of N bars.

### Round 28: MIDI learn (2027-01-01)

**Why this one.** The MIDI map was fixed to numbers that a footswitch board or a keyboard may not be able to send (most controllers have a handful of their own). Learn lets the player's own numbers do the jobs (V4 C3 S3; the backlog row said "learn mode is left" since round 9).

**Shipped.** **Learn...** and **Clear mine** sit in the MIDI page's top box. Learn opens the searchable list of the 26 jobs that can be taught (each block's switch except the amp, the Wah pedal, tap tempo, next and previous preset; a job already taught shows "(your CC n)"); pick one, the box says "Learning: move a control on your device now, it will do ...", and the next control change on the channel being listened to (a press of 64 or more for a switch, any value for the pedal) is taught; the button reads Cancel while it waits. The audio thread turns a taught number into the one it stands for before the existing parser reads it (`midictl::CcRemap`, a table of 128 atomics), so nothing else in the MIDI path changed; a number with no entry does what it always did. Teaching a job again releases the earlier number. The table is kept in `shred-meOff/midi-map.txt` under the application data folder, not in the AmpSim folder, not in a rig or a session, and loaded by every processor on start; Clear removes the file.

**Tests.** `pedal_check` "MIDI learn" (24 checks, with the user's file backed up and restored): the waiting text; the teaching control is not also a press; CC 70 then switches the Wah on and off and a release does nothing; the old number still works; other numbers are as they were; a second processor finds the table in the file; teaching the job a second number lets the first go; a pedal is taught by any value and then moves the knob across its whole travel; a value under 64 and another channel do not teach a switch, the right channel does; cancel; one mapping forgotten; Clear removes everything and the file; every one of the 26 jobs has a name. `midi_tests` and the layer check pass. Pictures looked at: the page, the page while waiting (Cancel), and the list.

**CPU.** A table lookup per control change message; nothing per sample.

**Listening clips.** None.

**Learned.** The existing parser took numbers, not jobs, so translating the number first made the whole feature a table and two lines in the audio thread. The learning check has to sit before the lookup, or a number already taught could never be taught a new job.

**Not verified.** No physical controller or footswitch was connected (messages were sent as MIDI buffers through the real processor, as the existing MIDI checks do). The Learn button and its list were not clicked by hand in a running window (the list was tested as a component, the page as a picture). The page at 1100 wide was not looked at (it scales from 1200). The file is shared by all copies of the plugin, which two instances in one DAW would both read only at start.

**Next.** Recorder play-along, Metronome loop of N bars, Delay extras.

### Round 29: play-along player with slow-down and loop (2027-01-01)

**Why this one.** The backlog's top open row (V5). A lead player learns a solo by slowing it down without it going down in pitch, and looping the hard bar. The app had a recorder and a metronome but no way to practise against a song.

**Shipped.** A **Play along** page and a button for it in the tools bar (the CPU figure moved 120 px right). Open a track (file chooser, or drop a file on the page; WAV, AIFF, FLAC, OGG, up to 10 minutes; mono plays on both sides; it is resampled to the running rate, and made again if the rate changes), see its picture, Play and rewind, click to move, drag across the picture to loop a passage, and the Loop and Whole track buttons. Speed 25% to 100% in seven steps with the pitch kept. The track has its own level (starts at 7 of 10) and is added to the output after the take has copied it and after the meter, so it is never recorded, never reaches the amp, and does not move the output meter; the tuner quiets it. It is not part of a rig, a preset or the session.

**How the slow-down works.** `Source/dsp/fx/PlayAlong.h`, plain C++: waveform-similarity overlap-add. Frames of 2048 samples (4096 at 96 kHz), Hann windows, half overlap. Each frame is cut from the track `speed` times as far on as the last, then moved by up to a quarter of a frame to where its waveform best continues the last one (normalised cross-correlation on a mono mix, coarse every 4th sample then refined). At speed 1 the search is off and the windows add up to exactly 1, so the output is the track. The loop goes back through the same overlap. The track is handed to the audio thread as a shared pointer and the old one is let go on the message thread, so nothing is freed in the audio callback.

**Tests.** `tests/playalong_check.cpp` (44.1, 48 and 96 kHz, 69 checks): speed 1 differs from the track by 1.2e-7; a 440 Hz tone at 0.9, 0.75 and 0.5 speed stays within 0.1 Hz of 440 and within 0.01 dB of its level; a made-up piece at half speed keeps its level to 0.01 dB; the position after 4 s at half speed is 2.0 s; block sizes 1, 64 and 997 give identical samples; a loop of 1.0 to 2.5 s at speeds 1.0 and 0.6 stays inside it, its join makes no larger a step than the sine's own, and it keeps its level; a track that ends stops by itself; paused, seek, mono output, and Level 0. `pedal_check` "Play along" (real processor at 48 kHz, a 44.1 kHz file): bad and missing files are refused with a reason; length 12.00 s; left 440 Hz and right 660 Hz at their own levels times 0.7 (0.00 dB off) and the right frequencies; silent when not playing, with the tuner open and after Remove; the output meter does not move; half speed keeps 440 Hz; a loop holds the position; a rate change keeps the track; the page loads, explains failures, sets the speed chip and maps the picture's width onto the length. Pictures looked at at 1200 and 1100 wide (empty, and a track playing at 70% with a loop).

**CPU.** At half speed, 0.28% of a core at 44.1 kHz, 0.30% at 48 kHz, 1.1% at 96 kHz (frames are twice as long there). Not playing: nothing.

**Listening clips.** None (the checks measure pitch and level on tones; whether slowed music sounds clean is for ears, and is the first thing to try).

**Learned.** The length of a track has to be known the moment it is loaded, not when the audio thread next runs, or the page shows 0:00 until the first block. At 96 kHz the frame has to double or the search window is only half as long in time and the speed-1 match breaks.

**Not verified.** Nothing was heard: slowed real music (drums, chords) is the case WSOLA is weakest on and may sound a little phasey at 25% to 50%; the file chooser, drag and drop and the mouse loop were not used by hand in a running window; MP3 is offered in the chooser but depends on the system's reader and was not tested; no long track was loaded (10 minutes of stereo is about 220 MB of floats at 48 kHz); the Mac build was not compiled.

**Next.** Listen to it on a real song; a count-in or bar counter; pitch shift without speed change for tuning down.

### Round 30: Return time for the Delay's Duck (2027-01-01)

**Why this one.** A small, sure change for the sound Scott is after: how fast the echoes swell back after you stop is the difference between a delay that stays out of a fast run and one that blooms behind a held note, and round 11 fixed it at 0.45 s. The rest of the backlog is either done or wants ears first (amp voices), so this closes the list with something finished rather than something half-checked.

**Shipped.** A **Return** knob in the Delay's MORE CONTROLS (0 to 10, starts at 5). The swell-back time constant is 0.45 s times 4 to the power of (Return - 5) / 5: 0.11 s at 0, 0.45 s at 5, 1.8 s at 10. It does nothing while Duck is 0. Saved with the rig, the page preset and the plugin state like every knob; a rig from before has no Return and loads it on 5, which is the time it always had. The page blurb gained a clause.

**Tests.** `tests/delay_duck_check.cpp` (44.1, 48, 96 kHz): Return 5 is bit for bit the output the Delay gave before the knob; 0.6 s after stopping, the repeats are 0.2 dB, 3.8 dB and 12.1 dB under the untouched ones at Return 0, 5 and 10; 2.4 s after, 0.0, 0.1 and 2.8 dB; all 27 checks pass. `fx_tests` and `pedal_check` (the page picture was looked at, the knob sits beside Duck) pass, and the JUCE layer check passes (including the save and reload of every knob).

**CPU.** One more exponential at setParams; nothing per sample.

**Listening clips.** `C:\Users\scott\AmpSim\DelayClips` (made again, with three new at the end): 8 is Duck 6 with Return 0, 9 with Return 5 (as before), 10 with Return 10, on the real take through the drive channel and built-in cabinet; one shared gain for the set. Whether the slow swell sounds musical or just late is for ears.

**Learned.** Choosing the curve so the knob's middle is the old constant means no factory preset, saved rig or test had to change, and the new knob costs nothing in sound until it is turned.

**Not verified.** Nothing was heard. The Return knob was not turned by hand in a running window. The Mac build was not compiled.

**Next.** A sidechain from the dry guitar for the duck (it now follows what goes into the delay, which is after the cabinet).

### Fix after round 30: the preset list opened only once (2027-01-01)

**Reported.** Scott: the drop-down to select a preset is not working (the pointer on the list button, no list open).

**Cause.** Found by clicking in the running app with a real mouse (round 22 to 30 had only driven the list from code). A JUCE ComboBox marks itself "menu active" when it is clicked and clears that only when its own PopupMenu closes. The search box that replaced the menu is a call-out, not a PopupMenu, so after the first click the flag stayed set and every later click did nothing. The first click after the app starts worked, which is why it slipped through. It hit every list built on `SearchableCombo`: the preset lists and the two cabinet IR lists (the Learn list on the MIDI page is opened from a button and was never affected).

**Fixed.** `SearchableCombo::showPopup` clears the flag first, opens only one box at a time, and the click that closes the box does not open it again. The list also opens scrolled to the loaded preset instead of the top. In the real app: open, pick Wide Chorus by typing, open again, open again after Escape: the list opens every time and a click on the button while it is open closes it.

**Tests.** `pedal_check` "Clicking the search lists": real mouse-down and mouse-up events on a `SearchableCombo`, three opens in a row, closing in between, a click while open never stacks a second box, and it opens again afterwards.

**Learned.** A list that is only ever driven from code passes every check and can still be dead under a mouse. The check now sends mouse events.

### Round 31: Set level for the Input (2027-01-01)

**Why this one.** Everything downstream (the gate thresholds, the compressor, the drives, the factory presets) was balanced on a real dry take that peaks near -7 dBFS, and the only way to get a different guitar or interface there was to turn the In knob by eye against the ladder (V4 C4 S5).

**Shipped.** A **Set level** button left of the INPUT knob. Press it, play your loudest chord or hardest notes for five seconds (the status line under the board counts down), and the Input level is set so the loudest peak of the raw guitar lands at -8 dBFS (`Source/dsp/fx/InputLevel.h`). It listens before the Input knob, so where the knob was does not matter. Under -60 dB it says no guitar was heard and leaves the knob alone; at the knob's own +18 or -18 dB it stops there and says so. **Cancel** stops it. The processor only measures (one peak per block); the editor's timer does the setting, as one change gesture, so it is one Undo step. Nothing is added to the sound, nothing is saved but the knob, no MIDI control.

**Tests.** `tests/inputlevel_check.cpp` (the rule: 6 in-range peaks land on the target, the 0.1 dB step, silence, -59 dB limited at +18, a +6 dB peak brought down 14 dB). `pedal_check` "Set level" (26 checks through the real processor at 48 kHz): 5.00 s of listening, 3.00 s left after 2 s, a 0.25 peak heard as -12.04 dB whatever the knob was at, Input set to 4.0 dB, and the same playing then reaches the chain at -8.04 dB; a 0.9 peak gives -7.1 dB; silence leaves the knob at 3.0; a -40 dB signal stops at +18; cancel leaves the knob; the button, countdown, result text and Cancel on the real editor, pictures looked at at 1200 and 1100 wide. The JUCE layer check and all of `pedal_check` pass.

**CPU.** One peak search per block, only while listening.

**Listening clips.** None (no sound change).

**Learned.** The status line under the board is the only place with room on the top bar's row; text drawn next to the buttons overlapped Undo and Redo.

**Not verified.** Not tried with a guitar: the 5 s window, the target and the words were set against synthetic tones and against the levels of the existing takes. The button was clicked by hand only through the layout picture, not in a running window with sound.

**Next.** Round 32: the Play along page's practice controls (skip back and forward, Space, rewind to the loop start).

### Round 32: Play along practice keys (2027-01-01)

**Why this one.** Learning a passage from a song is a loop of "play, miss, go back a few seconds". The page had rewind-to-start and a mouse drag, nothing to step back with a guitar in both hands (V4 C5 S5).

**Shipped.** **-5 s** and **+5 s** buttons beside Play, and keys while the page is open: **Left** and **Right** skip 5 s (1 s with Shift), **Space** plays and stops, **Home** goes to the start of the loop (or the track). `PlayAlong::skipTarget` (plain C++): inside the track it clamps to 0 and just before the end; with a loop on, a skip past the loop's end goes round to its start and one before its start stays on the start, so you cannot skip out of the passage you are drilling. The caption under the picture says so. Nothing is saved.

**Tests.** `playalong_check` (78 checks, 8 new): +5 s from 4 s is 9 s; back from 4 s stops at 0; forward from 10 s stops at 11.95 of 12; in a 2 to 6 s loop +5 s from 5.5 goes to 2.0, -5 s from 3 stays on 2.0, +1 s from 3 is 4; a loop under 0.05 s or switched off is ignored; `skip()` moves the player's own position. `pedal_check` (14 new): Space starts and stops, Right 4.0 to 9.0, Left back, Shift+Right 1 s, both buttons, the start and the end, loop wrap, Home, and Ctrl+Z and other keys are left alone. JUCE layer check and the whole of `pedal_check` pass; the page picture at 1144 wide was looked at.

**CPU.** Nothing.

**Listening clips.** None.

**Learned.** The first block after a load takes the new track over and puts its position at 0, dropping a seek that came in before it: a test (or a quick key press right after Open) needs one block in between.

**Not verified.** The keys were not pressed in a running window (the page's handler was called directly, and the editor forwards to it). The page at 1100 wide was not looked at.

**Next.** A Delay wobble (tape wow and flutter on the repeats).

### Round 33: Delay Wobble (2027-01-01)

**Why this one.** The Analog delay type has always had a fixed slight wobble in its echo time (0.7 ms at 0.55 Hz). Whether that sounds like warm tape, a chorus smear on a lead, or a steady digital echo is a matter of taste that the player could not reach (V4 C4 S5).

**Shipped.** A **Wobble** knob in the Delay's MORE CONTROLS, 0 to 10, starting at 5. It scales the depth of the Analog type's drift: 0 holds the echo time steady, 5 is the 0.7 ms it always had, and each step above is 1.32 times the last up to 2.8 ms at 10 (about 17 cents of pitch wobble on the repeats; 0.55 Hz throughout). Below a knob value of 2 the depth is also faded towards zero so the first notch is not a jump. It does nothing in the Stereo and Ping-pong types (they have no wobble). Saved with the rig, the page preset and the plugin state like every knob; an older rig has no Wobble and loads it on 5, which is what it sounded like. The page blurb gained a clause.

**Tests.** `tests/delay_wobble_check.cpp` (44.1, 48, 96 kHz, 28 checks): the default is the Analog delay bit for bit (the 48 kHz output's hash equals the hash taken from the code before the knob existed, 15797911695329913746); Wobble 5 equals the default; the echo time of impulses moves 0.29, 1.40 and 5.56 ms peak to peak at Wobble 0, 5 and 10 (the 0.29 is how exactly a peak can be placed after the loop's filters); no effect in Stereo or Ping-pong; blocks of 1, 64 and 997 give identical samples; Wobble 10 at 20 ms with full repeats stays finite. `delay_duck_check` and `fx_tests` pass. `pedal_check` "Delay Wobble" (through the processor): starts at 5, Analog echoes differ between 0 and 10 and 5 is neither, none in Stereo; the page picture was looked at at 1100 wide (the knob sits beside Duck and Return). The JUCE layer check passes (every knob saved and reloaded).

**CPU.** One multiply per sample in the Analog type; nothing otherwise.

**Listening clips.** `C:\Users\scott\AmpSim\WobbleClips` (`tools/wobble_clips`): 1 off, then the Analog delay at Wobble 0, 3, 5 (as it was), 7, 10, and 10 with Repeats 7, on the real take through the drive channel and built-in cabinet; one shared gain of +9.8 dB for the set, the delay clips within 1.3 dB of each other. Whether 10 sounds like worn tape or a broken machine is for ears.

**Learned.** A bit-for-bit claim is cheap to keep when the new factor is exactly 1.0f at the default and the hash of the old output is pinned in the test before the code changes. An impulse's echo time is a cleaner way to measure a wobble than the pitch of a tone (zero crossings of overlapping repeats gave nonsense).

**Not verified.** Nothing was heard. The knob was not turned by hand in a running window. The Mac build was not compiled.

**Next.** A bar counter and a count-in for Play along, or a reverb low cut.

### Round 34: Reverb Low cut (2027-01-01)

**Why this one.** A low note into a hall or a plate turns the tail to mud, and the only fix was the Tone knob, which darkens everything. A highpass on what the room hears is the usual answer (V3 C5 S5).

**Shipped.** A **Low cut** knob in the Reverb's MORE CONTROLS (beside Pre-delay), 0 to 10, starting at 0. 0 is off and the room is bit for bit what it was; 1 is 64 Hz, each step up is 1.27 times the last, 566 Hz at 10; second-order highpass (`Source/dsp/fx/LowCut.h`), per channel, on the copy the room is fed, after the Pre-delay and before the shimmer loop. The dry sound is untouched. The cutoff glides in pitch when the knob moves (a quarter of the way each block) and, going back to 0, glides to 20 Hz and then leaves the signal path. The first block after a start begins where the knob is. Saved with the rig, the page preset and the plugin state; a rig from before has no Low cut and loads 0. Page blurb and a "Hz" readout added.

**Tests.** `tests/lowcut_check.cpp` (44.1, 48, 96 kHz, 36 checks): 0 is not in the path and the samples are equal bit for bit; 64 Hz at 1, 566 Hz at 10; at knob 5 (168 Hz) the gain is -3.0 dB at 168 Hz, -25.0 dB at 40 Hz, 0.00 dB at 1 kHz and 4 kHz; knob 10 is 3 dB down at 566 Hz; blocks of 1, 64 and 997 settle to the same gain to 1e-6; turning 8 to 0 makes no step bigger than 0.03 to 0.06 (the tone's own step is 0.06) and ends exact; a +30 dB step stays finite. `pedal_check` "Reverb Low cut" (through the real processor, reverb Room 10): starts at 0; the tail of an 82 Hz note falls by more than 6 dB at Low cut 10 and a 1 kHz note's tail by under 0.8 dB. The page picture was looked at at 1200 and 1100 wide; the JUCE layer check passes.

**CPU.** 0.063% of a core (stereo, 48 kHz, blocks of 64), and nothing at 0.

**Listening clips.** `C:\Users\scott\AmpSim\LowCutClips` (`tools/lowcut_clips`): 1 off, 2 to 5 a hall at Low cut 0, 3, 5, 8, 6 and 7 the room at 0 and 5, 8 and 9 the plate at 0 and 5; one shared gain of +10.9 dB for the set, within 0.6 dB of each other. The clips use the tool's own copy of the room convolution (as the Pre-delay clips did), so they compare against each other, not against the app.

**Learned.** The clips tool and the processor must share the filter's header, not copies of it: the first version of the clips tool had its own line for the filter and was wrong by a step in the knob labels.

**Not verified.** Nothing was heard. The knob was not turned by hand in a running window. The shimmer feed also loses the low end when Low cut is up (it takes the room's input); that was not listened to. The Mac build was not compiled.

**Next.** Compressor Blend back on the page, or the Play along bar counter.

### Round 35: Delay Low cut (2027-01-01)

**Why this one.** A delay on a low chord piles mud up with every repeat, and the loop only had a fixed 60 Hz rumble filter. Compressor Blend was considered first and dropped: it was taken off the screen on purpose, and saved rigs may hold a Blend below 10 that would start to sound different (V3 C5 S5 for the delay instead).

**Shipped.** A **Low cut** knob in the Delay's MORE CONTROLS, 0 to 10, starting at 0. It moves the highpass inside the repeat loop from 60 Hz (0, exactly what it was) up to 60 Hz x 10^(knob/10), 600 Hz at 10, all three types. Each pass through the loop filters again, so each repeat is thinner than the last. The dry sound is untouched. Saved with the rig and page presets like any knob (appended as `delay.lowcut`, no id renamed); a rig from before loads 0. Readout in Hz; page blurb updated.

**Tests.** `tests/delay_lowcut_check.cpp` (44.1, 48, 96 kHz, 21 checks): 0 equals the default and is independent of block size; a 100 Hz tail falls from -45.8 to -93.6 dB at 10 and a 3 kHz tail moves by 0.02 dB; 5 is in between; the dry note is unchanged; turning it up in the middle of the repeats makes no step over 0.0041. The old delay pins still pass with no change to their numbers (`delay_wobble_check` hash 15797911695329913746, `delay_duck_check`, `fx_tests`), which is the bit-for-bit claim at 0. `pedal_check` "Delay Low cut" through the real processor (a short burst of 82 Hz versus 1 kHz at 0 and 10: the low tail falls 11 dB, the 1 kHz tail moves 0.3 dB); the layer check passes; the delay page picture at 1100 wide was looked at.

**Not verified.** Nothing was heard and the knob was not turned in a running window. No clips this round (the effect is a plain highpass in the loop; the tail numbers say what it does). The CPU cost was not measured separately: the filter was already running and only its cutoff changes, so it is the same cost as before. The Mac build was not compiled.

**Next.** Play along bar counter, or the output limiter.

### Round 36: Gate Hold (2027-01-01)

**Why this one.** The gate's 40 ms hold was fixed. A lead player wants it longer so a ringing note is not chopped, a chug player wants it shorter (V3 C5 S5).

**Shipped.** A **Hold** knob in the Gate's MORE CONTROLS (fourth knob, `gate.hold`, appended), 0 to 10, starting at 5: 10 ms at 0, 40 ms at 5 (exactly as it was), 160 ms at 10 (40 ms x 4^((k/10 - 0.5) x 2)). The open and close lines, the attack and the fade are not changed. Saved with the rig and page presets; a rig from before loads 5. Readout in ms; blurb updated.

**Tests.** `tests/gate_hold_check.cpp` (44.1, 48, 96 kHz, 18 checks): **the output at the default is bit for bit what the gate made before the knob** (three hashes taken with the old header from git before the change: 11664915199000449881, 2569083086043644410, 12259813081357199660); block size makes no difference; after a note, the gate reports shut 30.0 ms later at Hold 5 than at 0 and 120.0 ms later at 10 than at 5 (51.4, 81.4, 201.4 ms after the note in all three rates). `pedal_check` "Gate Hold": starts at 5 and is the fourth knob. The page picture at 1100 wide was looked at (Hold sits under MORE CONTROLS). The layer check passes. No CPU change (one integer is worked out when a knob moves).

**Not verified.** Nothing was heard and the knob was not turned in a running window. No clips this round. The Mac build was not compiled.

**Next.** Play along bar counter, or the output limiter.

### Round 37: Chorus Low cut (2027-01-01)

**Why this one.** A chorus on a low chord makes the low end wobble and thick; pedals deal with it by filtering the copy (V3 C5 S5).

**Shipped.** A **Low cut** knob in the Chorus's MORE CONTROLS (`chorus.lowcut`, appended), 0 to 10, starting at 0. It is a highpass on the chorused copy only, before it is mixed under the dry: off at 0 (the chorus exactly as it was), 64 Hz at 1 up to 566 Hz at 10 (the same map as the Reverb's Low cut, and the same filter class: `ReverbLowCut` got a one-sample call). The dry sound is never filtered. It glides when turned and leaves the path when it is back at 0. Saved with the rig and page presets; a rig from before loads 0. The same `ModulationParams` field is there for the Flanger and Phaser but they do not show the knob (left for another round).

**Tests.** `tests/chorus_lowcut_check.cpp` (44.1, 48, 96 kHz, 24 checks): **at the default the output of all three modes (chorus, flanger, phaser) is bit for bit what it was** (six hashes taken with the old header from git); block size makes no difference at 0; at mix 10 an 82 Hz tone loses 2.6 dB (the effect half of it) and a 3 kHz tone moves 0.08 dB; at mix 0 the knob changes nothing; turning it from 10 to 0 in the middle of a note makes no step beyond twice the tone's own. `lowcut_check` (36) and `fx_tests` still pass. `pedal_check` "Chorus Low cut" through the real processor (82 Hz at mix 10 falls to within 0.15 dB of the dry half, 6.02 dB under the no-chorus level; 3 kHz moves 0.27 dB). The layer check passes. The chorus page picture at 1100 wide was looked at (Low cut sits beside Width).

**Not verified.** Nothing was heard and the knob was not turned in a running window. The chorus page's "gain by pitch" picture does not show the Low cut (it draws the copy's comb as it was). No clips this round, and no CPU measurement (one filter per side, only while the knob is up, about the same as the reverb's 0.06%). The Mac build was not compiled.

**Next.** Play along bar counter, or the output limiter.

### Round 38: Output limiter (2027-01-01)

**Why this one.** The Output knob goes to +12 dB and nothing stops a hot rig from going over full scale into a DAW or a recording. A safety ceiling is the usual answer (V4 C3 S5).

**Shipped.** A **Limiter** switch in the bottom bar beside the CPU readout (`limit.on`, off). On, no sample leaves the processor over -1 dBFS; quieter signals are not touched at all. It sits after the Output level and before the tuner mute and the recorder, so a take (and the four-track recorder's mix) has it. No look-ahead, so no latency: when a peak would go over the gain drops at once to bring exactly that sample to the ceiling and comes back over about 120 ms (a time constant); both channels share the gain. Off, it is not in the path; switching off while it is limiting lets the gain recover, with no step. The switch stays as it is when a preset loads (like the levels and the metronome). New file `Source/dsp/fx/Limiter.h`. Saved with the session as any parameter.

**Tests.** `tests/limiter_check.cpp` (44.1, 48, 96 kHz, 33 checks): off is bit for bit untouched even over full scale; on and under -1 dBFS is bit for bit untouched; sines of 0.95, 1.2, 2 and 8 never leave more than 0.89125; block size makes no difference; the channels keep their ratio; after one 3.0 peak in quiet playing the peak is at the ceiling and about two seconds later the playing is bit for bit untouched again; switching off mid-limit makes no step beyond the tone's own. `pedal_check` "Output limiter" through the real processor (Output +12 dB: off goes over, on stops at the ceiling; a quiet signal is bit for bit the same on or off). The layer check now also has the limiter switch kept across a factory preset load. The bottom bar picture was looked at (Limiter sits beside the CPU readout). Found on the way: the pedal check's CPU limit and readout are timing based and failed once (35.4% against the limit, a picture reading 787%) when run straight after a build while MSBuild's helper processes were still busy; the next two runs read 33.6% and 32%. A float release step stalls short of 1.0, so the gain snaps to 1 inside 0.009 dB.

**Not verified.** Nothing was heard, and the switch was not clicked in a running window. The click of distortion a big overshoot makes was not listened to (it is one sample of gain change; the limiter has no look-ahead by design). No meter shows when it is limiting; the tooltip says what it does. The Mac build was not compiled.

**Next.** Play along bar counter, or a limiter light.

### Round 39: Flanger and Phaser Low cut (2027-01-01)

**Why this one.** Round 37 put a Low cut on the Chorus's copy and left the same field in `ModulationParams` for the other two; a flanger or phaser at full mix on a low chord has the same problem (V3 C5 S5, and the code already existed).

**Shipped.** A **Low cut** knob in the MORE CONTROLS of the Flanger (`flanger.lowcut`, seventh knob) and the Phaser (`mod.lowcut`, sixth), 0 to 10, starting at 0: the same highpass on the effect only, 64 Hz at 1 to 566 Hz at 10, off at 0 (bit for bit as before, covered by the six pinned hashes of all three modes in `chorus_lowcut_check`). Saved with the rig and presets; older rigs load 0. Readout in Hz, blurbs updated.

**Tests.** `tests/modulation_lowcut_check.cpp` (44.1, 48, 96 kHz, both modes, 24 checks): 0 is the default; block size makes no difference; at mix 10 an 82 Hz note is left with only the dry half (-23.0 dB for a 0.2 sine) at Low cut 10 while the effect made a 1.5 dB to 3.5 dB difference without it; 3 kHz moves under 0.4 dB in the flanger and the phaser. `chorus_lowcut_check` (24) and `lowcut_check` (36) still pass. `pedal_check` "Flanger and Phaser Low cut" through the real processor. The layer check passes. The flanger and phaser page pictures were looked at.

**Not verified.** Nothing was heard; the knobs were not turned in a running window; the flanger and phaser pages' "gain by pitch" pictures do not show the Low cut. The Mac build was not compiled.

**Next.** Play along bar counter.

### Round 40: Play along [ and ] mark the loop (2027-01-01)

**Why this one.** The only way to pick a passage to loop was to drag on the picture, which is awkward with a guitar in your hands. Round 32 gave the page keys for skipping; this adds the two that musicians' loopers use (V3 C4 S5).

**Shipped.** While the Play along page is open, **[** sets the loop's start at the play position and **]** its end, and both switch Loop on (and the button follows). The end you did not press is kept if it still leaves at least half a second, otherwise it goes to the track's start (for `]`) or end (for `[`); a loop shorter than half a second is not made. Static `PlayAlong::markLoop` in `Source/dsp/fx/PlayAlong.h` holds the rule; the page's caption says so. Nothing changes without the keys.

**Tests.** `playalong_check` now has 86 checks (8 new on `markLoop`: no loop then `[`, `]` after it, `[` inside, `[` after the old end, `]` before the old start, `]` under half a second after the start, a position past the end, and applied to the player). `pedal_check`: `[` and `]` through the page's key handler set 3 to the end, then 3 to 8, and the Loop button shows on. The layer check passes. Picture `playalong_skip.png` was made as before.

**Not verified.** Nothing was heard and the keys were not pressed in a running window (the handler is driven directly, as for round 32). Other keyboard layouts where [ and ] need a modifier were not tried; the handler reads the typed character. Long tracks were not tried. The Mac build was not compiled.

### Request after round 40: Recorder keyboard shortcuts (2027-01-01)

Asked for by Scott. **Shipped:** `RecorderPanel::handleKey`, handed the keys by the editor while the Recorder page is open (ahead of the rig's undo so Ctrl+Z undoes the last take there, and ahead of the Play along and T keys, which only work on their own page or anywhere else): Space play and stop, R record and stop, Escape stop, Home or Enter to the start, Left and Right a bar while stopped, L, C, I for Loop, Click and Count-in, 1 to 4 arm, M and S mute and solo the armed track, Ctrl+Z undo (a second press brings the take back; with nothing to undo the key goes on to the rig's undo). Buttons are set not to take keyboard focus, so a click on Play no longer makes Space press Play again. Tooltips name the keys; README has a bullet.

**Tests.** `juce_layer_check` `checkRecorderKeys` (34 checks on a real processor and the real page): the page ignores keys until opened; Space starts and stops; R arms, records and stops with the take kept; Ctrl+Z undoes and redoes a take and is left alone with none; Escape; Right, Left and Enter move exactly a bar at a time; L, C, I; 1 to 4 arm and disarm; M and S; other keys and Ctrl held are left alone. The whole layer check passes.

**Not verified.** The keys were driven through the page's handler, not pressed in a running window; that a click on a button really leaves the keyboard to the window (the focus change) was not checked by hand. Shift and Alt combinations are not used. The Mac build was not compiled.

### Round 41: Limiter light (2027-01-02)

**Why this one.** Round 38's Limiter is silent about what it does: a hot Output knob just sounds a little squashed, and the only way to tell was a recording (V3 C5 S5).

**Shipped.** A light beside the Limiter switch in the bottom bar. With the limiter on and nothing to do it is an empty ring; while it is limiting it is a red dot with how far the peak was turned down ("-3.2 dB"), the most in the last 0.4 s; it goes out 0.4 s after the last limited peak. Off, nothing is drawn. Nothing in the sound changed (the limiter already returned its lowest gain for each block; the processor now keeps the lowest since the window last looked, one atomic compare per block, and `takeLimiterGain()` reads and resets it). `ToolBar::setLimiterGain` is called from the window's 30 a second timer.

**Tests.** `pedal_check` "Output limiter" (through the real processor): a hot rig (Input +18, Output +12) reports a lowest gain of 0.559 (5.0 dB), off and quiet report exactly 1, a second read is after the loudest block only; the tool bar's light shows 6.02 dB for a gain of 0.5, rises to 12.04 dB for 0.25, is not lowered by a shallower dip while lit, stays lit for 11 quiet ticks and is out on the 12th. The picture `limiter_light.png` was looked at. The layer check passes (all of it); the earlier limiter checks (bit for bit off and under the ceiling) are unchanged.

**Tried by hand.** The standalone (build-41) was started, stayed up, and a real mouse click on Limiter turned it on and drew the ring.

**Learned.** A real click through `SetCursorPos` and `mouse_event` works on the standalone from PowerShell (the window is DPI scaled; screenshots by `CopyFromScreen` are in physical pixels): `tools/`-less script kept in the scratchpad, not the repository.

**Not verified.** The red dot was drawn in a test picture, not seen with real loud guitar in the running app (no audio was played). The Mac build was not compiled.

**Next.** A gain-reduction meter on the Compressor page.

### Round 42: Compressor gain-reduction meter (2027-01-02)

**Why this one.** The Compressor page drew a fixed picture of a sine and gave no sign of how hard the pedal was working on the real guitar; a reduction meter is how everyone sets a compressor (V4 C5 S5).

**Shipped.** A **Gain reduction** meter under the Compressor page's picture: a bar from 0 to 24 dB (ticks at 6, 12, 18) that shows how far the compressor is pulling the level down now, a mark for the most in the last 1.2 s, and the number ("-6.3 dB"); "off" while the pedal is off. The bar rises at once and falls at 30 dB a second; the mark holds 36 ticks (1.2 s) and then falls the same way. `Compressor` keeps the largest reduction per block (`takePeakReductionDb()`, one `max` per sample; nothing in the sound reads it), the processor stores it per block (`getCompReductionDb()`, 0 while the block is off) and the page steps its meter 30 times a second. README: a sentence in the Compressor bullet.

**Tests.** `pedal_check` "Compressor gain-reduction meter" (through the real processor, default knobs, threshold -27 dB and ratio 7): a 220 Hz sine at -16.5 dBFS reads 8.88 dB (the curve says 9.0 for a steady level), at -6 dBFS 17.8 dB, at -40 dBFS 0.000 dB, off exactly 0; the page's meter rises at once, falls 1 dB a tick, the mark stays for 36 ticks and both settle at 0. Picture `comp_page_1100.png` was looked at (bar, ticks and number sit under the waveform at 1100 wide). `fx_tests` and the whole JUCE layer check pass (the sound is unchanged).

**Tried by hand.** The standalone (build-42) was started and a real click on Pre-Effects and then on the Comp pedal's name opened the page; with the real input the bar sat at "-4.0 dB" and the page matched the picture.

**Learned.** `drive.ps1` (scratchpad, not in the repo) starts the exe, clicks at window pixels with `mouse_event` and saves screenshots: the window is 2365 physical pixels wide here, so a click is at window-pixel coordinates from the screenshot.

**Not verified.** The meter was not compared with a hardware meter or watched while playing; the bar's 30 dB a second fall was chosen by eye. The Sustainer page has its own live gain dot and was not changed. The Mac build was not compiled.

**Next.** MIDI control for the amp channel.

### Round 43: MIDI for the amp channel, the Doubler and the Limiter (2027-01-02)

**Why this one.** A footswitch board could switch every pedal but not the thing a lead player reaches for most, clean to gain on the amp; the Doubler and the Limiter had no switch either (V4 C5 S5).

**Shipped.** Three more control changes, a press (64 or more) each, letting go does nothing: **46** switches the amp channel (Channel 1 clean to Channel 2 gain and back), **47** the Doubler, **48** the Limiter. They follow the MIDI channel choice, show in the page's "last message" line ("CC 46 = 127: Amp channel 2 (gain)") and can be taught with **Learn...** (29 jobs now, each named in the list). `Source/MidiControl.h` has the new `Kind::ToggleSwitch` (index 0, 1, 2) and `isTarget`; the processor flips the parameter with a change gesture, so a host sees it and Undo records it as any knob turn. The MIDI page lists them (one row in the first section) and its text box is taller and closer-set: at 20 factory presets the old box was already overflowing (the last lines ran under the bottom bar), now everything sits inside the frame at 1200 wide.

**Tests.** `midi_tests` (plain g++): 46 to 48 parse as `ToggleSwitch` with index 0 to 2 on a press of 64 or more only, follow the MIDI channel, are targets for learn, 49 and 50 are not controls (the old "46 is not a control" check moved to 49). `pedal_check` "Sustainer" section (through the real processor, MIDI in a block): each of CC 46, 47, 48 flips `channel`, `double.on`, `limit.on`, letting go leaves it, a second press flips it back, and the page's message names it. The MIDI page picture was looked at. The whole layer check passes.

**Tried by hand.** The standalone (build-43) opened and a real click on MIDI shows the new rows and a tidy box. No MIDI device was connected, so no real message was sent.

**Not verified.** No physical footswitch or MIDI device was used: the messages were injected in a processor block. Whether the channel flip is click-free on a live NAM profile was not listened to (the channel switch has always been the same parameter the front panel toggles). The Mac build was not compiled.

**Next.** Clip lights on the Input and Output ladders.

### Round 44: Clip lamps on the Input and Output ladders (2027-01-02)

**Why this one.** The ladders stop at 0 dBFS with no sign that the top was hit, and a guitar that clips at the interface is the commonest way to get a harsh, fizzy sound that no knob in the app can fix; the NAM calibration work made that more important (V4 C5 S5).

**Shipped.** A small lamp at the end of each ladder in the top bar: dark while all is well, red with a glow for 3 s after a clip. **Input** lights when the guitar reaches -0.1 dBFS or more as it arrives, measured before the Input knob (so it is the interface clipping and turning the Input knob down does not hide it); **Output** lights when the finished output reaches full scale (the Limiter keeps it dark when it is on). The processor now keeps the loudest raw sample per block (`takeRawInputPeak()`, the loop "Set level" already ran for its own peak is shared), the editor's timer hands it and the output peak to `TopBar::setClipPeaks`. No change to the sound. README: a sentence in the Controls paragraph on the ladders.

**Tests.** `pedal_check` "Clip lamps": through the real processor a 0.2 sine reads 0.2 raw and a second read gives 0; a full-scale note reads 1.000 with the Input knob at -18 dB; a 0.2 sine reads 0.2 with the knob at +18 dB (the knob does not change what is measured); the bar: dark at the start, 0.5 lights nothing, 0.99 at the input lights only the input lamp, full scale at the output lights that one, both stay lit 88 ticks, the input lamp goes out on tick 90 and the output lamp one tick after, then both dark. Picture `clip_lamps.png` was looked at. The whole layer check passes.

**Not verified.** Not looked at in the running app this round: a game was in front of the app window when I tried, so I did not click (the drive script now skips a click unless the app's window is in front). No real clipping signal was played, and the -0.1 dBFS threshold was not compared with what the Volt 476's own clip light does. The Mac build was not compiled.

**Next.** MIDI control for the A/B compare slots.

### Round 45: MIDI control for the A/B rig slots (2027-01-02)

**Why this one.** Round 6's A/B slots are the natural live tool (rhythm on A, lead on B) but needed a mouse; round 43 left it as the next MIDI job (V4 C5 S5: the slot switch already existed in the processor).

**Shipped.** **Control change 49** flips the whole rig between slot A and slot B on a press (64 or more; letting go does nothing), the same as pressing the other of the A and B buttons: the first flip makes B a copy of A, each slot keeps its own settings and history. It follows the MIDI channel choice, shows in the page's last-message line ("CC 49 = 127: rig B"), can be taught with **Learn...** (30 jobs, named "Flip rig A / B") and is on the MIDI page with the other switches. `Kind::ToggleSwitch` index 3 in `Source/MidiControl.h`; the processor calls `switchRigSlot` from the same place the block switches are applied.

**Tests.** `midi_tests`: 49 parses as `ToggleSwitch` index 3 on a press only, is a learn target, 50 and 51 are not controls. `pedal_check` (real processor, MIDI in a block, `applyMidiActions`): a fresh rig is on A; CC 49 with value 0 does nothing; 127 goes to B with B a copy of A (Output -6 dB); after setting B's Output to +3 dB the next press is back on A at -6 and the next at B at +3; the page's message reads "rig B". MIDI page picture looked at. The whole layer check passes.

**Not verified.** Not clicked in the running app this round either (a game window was in front of it and my drive script, which now checks that, skipped the click). No MIDI device was used (messages injected in a block). The flip loads a whole rig on the message thread, the same work a click on A or B does; how it feels mid-song on a big rig (a NAM profile load, if B uses another) was not timed. The Mac build was not compiled.

**Next.** Preset rename, or the play-along bar counter.


### Round 46: Gate Set threshold (2027-01-02)

**Why this one.** The Gate's Threshold is the knob players most often get wrong by eye: too low and the hiss gets through, too high and notes are chopped. The same idea as Set level (listen, then set) fits it (V4 C5 S5).

**Shipped.** A **Set threshold** button under MORE CONTROLS on the Gate page (170 by 34, labelled). Mute the strings and press it: for two seconds it listens to what reaches the chain after the Input level, then sets Threshold 6 dB above the loudest noise heard, rounded up to a whole dB (one knob step). The words under the button count down, then say what it heard and set. Louder than -40 dB (that is playing) or nothing at all (under -100 dB): it says so and leaves Threshold alone. Pressing it while it listens cancels. Rule in `Source/dsp/fx/GateSet.h`; the processor keeps one peak while it listens (one atomic flag read per block, nothing else runs otherwise).

**Also fixed.** The Gate page's picture drew the opening line from an old formula (-75 + 4.5 per knob unit), so at the default it sat 2.5 dB away from the knob's own readout (-59 dB). It now uses the knob's scale (-100 dB at 0, 0 dB at 10). README said the range was -75 to -30 dB; corrected.

**Tests.** `tests/gateset_check.cpp` (plain g++, 37 checks): 6 dB over the noise and whole dB for noise from -90 to -45, knob 4.1 is -59 dB, -20 dB is TooLoud, -41 dB still sets -35, silence and under -100 dB are Silent. `pedal_check` "Gate Set threshold" (real processor, 64-sample blocks, 13 checks): 2.0 s of listening, Input +6 dB is included, noise at -60 dB at the gate gives -54 dB and knob 4.6; playing at 0.5 and digital silence leave the knob alone; cancel leaves it; with the gate on and noise at -54 dB set to -47 dB the noise is shut to 0.002 of what passes with the gate off and a note 12 dB louder passes at 1.000. The page (button, countdown, result words) was driven by clicking the real editor; pictures looked at at 1200 and 1100 wide. Whole `pedal_check` run passes (354 ok), the JUCE layer check passes (1179 ok).

**CPU.** Nothing while it is not listening beyond one atomic flag read per block; while listening, one peak compare per block for two seconds. Not measured separately (too small for the bench to see).

**Learned.** A component in `pedal_check` is never `isShowing()` (no desktop window): look for `isVisible()`. PowerShell 7 cannot compile System.Drawing helpers with Add-Type; use Windows PowerShell 5 for a drive script, and make it DPI-aware or the window's size and the clicks disagree.

**Not verified.** Not clicked on the Gate page in the real standalone: my copy launched and the Pre-Effects tab clicked, but the **+** menu that puts the Gate on the board is a popup I could not drive without moving the real mouse over Scott's desktop, so I stopped. Not heard or used with a real guitar; the 6 dB margin is a guess that hiss in practice rarely exceeds, and a hum that swells later would still open it. Measures at the front of the chain, so it is approximate if the Gate is moved later in the order. The Mac build was not compiled.

**Next.** Output Mono switch.

### Round 47: Output Mono switch (2027-01-02)

**Why this one.** Playing into one speaker, a PA or a phone with a stereo rig (Doubler, Chorus, Space, stereo delay) can make the two sides cancel and the tone thin out; a Mono switch lets you hear what that listener hears (V3 C5 S5).

**Shipped.** A **Mono** button on the bottom bar after the Limiter (72 by 32, labelled, off by default). On, both outputs play the average of left and right. It sits after the Output level and before the limiter, the tuner mute and the recorder, so a take has it too. New parameter `output.mono` (appended; nothing renamed), kept when a preset or Reset loads (like the levels and the limiter), saved with the session. It glides in over 20 ms.

**Tests.** `pedal_check` "Output Mono" (real processor, Doubler on 10 ms so the sides differ): starts off; off the sides differ by up to 0.100; on they are identical sample for sample (difference 0.00000000) and not silent; off again they differ again; the mono side equals the average of a reference rig's two sides to 0.00000000; the button is 72 by 32 and labelled, a click switches the parameter on and off; pictures looked at at 1200 and 1100 wide. Layer check: the switch is kept when a factory preset loads (1199 ok, all pass). Whole `pedal_check` passes.

**CPU.** Off: one atomic read and one branch per block, no per-sample work. On: one multiply-add per sample per side, too small to show in the bench (not measured separately).

**Not verified.** Not heard on a speaker. The click in the real standalone did not land: the posted mouse click at the bar's bottom edge did nothing in my copy (the same method worked on the tab buttons), so the real-app pass covers launch and the button being drawn, not the toggle; the toggle is covered through the real editor in `pedal_check`. No MIDI control was added on purpose (it is a set-up switch, not a live one). The Mac build was not compiled.

**Next.** Play along bar counter.

### Round 48: Play along bar counter (2027-01-02)

**Why this one.** "Go back to bar 17" is how players talk about a song; the page only showed minutes and seconds. It had been the recommended next job for seven rounds (V3 C4 S4).

**Shipped.** A **BAR COUNTER** group right of the transport buttons on the Play along page, all visible and labelled: **-** and **+** (44 by 44, 1 BPM a press), a tempo readout, **Tap** (132 by 44), **Beat 1 here** (190 by 44) and **4 beats** (steps 2 to 7), and a 30-point reading under them: "Bar 12  beat 3", or "Count-in" before the marked beat. Rule in `Source/dsp/fx/BarCounter.h` (tempo 40 to 240, 2 to 7 beats); the state lives in the processor, so it survives closing and reopening the window, and a new track or Remove puts it back to 120 BPM, four beats, beat 1 at 0. It counts in the file's own time, so the speed chips do not change the bar. The page only reads the position it already had; nothing new runs in the audio thread.

**Also fixed.** On the same page the hint under the picture was cut off at "mark the loo" (its box was 700 wide; now 1016), and "Slower keeps the pitch." moved under the speed chips, where it no longer runs into the counter.

**Tests.** `tests/barcounter_check.cpp` (plain g++, 21 checks): count-in before the first beat, bar 1 beat 1 at the mark, beat 2 at +0.5 s at 120 BPM, bar 2 at +2 s, bar 100 beat 2 far in, 3/4 bars, limits (2 to 7 beats, 40 to 240 BPM), `startOfBar` and `locate` agree, a hair before a bar is the last beat before it. `pedal_check` "Play along" (real processor and page, 14 new checks): starts at 120 BPM/4/0; 0.1 s is bar 1 beat 1; 5.2 s at 120 BPM is bar 3 beat 3; the + and - buttons step 1 BPM; at 60 BPM 9.0 s is bar 3 beat 2; the beats button goes 4, 5, 7, 2 and says so; Beat 1 here marks 3.00 s, before it reads Count-in, 11 s is bar 3 beat 2; loading a track resets everything. Pictures looked at at 1144 and 1100 wide. Whole `pedal_check` passes (376 ok); the JUCE layer check passes (1199 ok); Release standalone and VST3 build.

**CPU.** None beyond a text redraw of the page while it is open (the page already repainted on every position change).

**Not verified.** The **Tap** button uses the wall clock and was not tapped (the tap rule itself is the one the metronome's tap uses, tested in `midi_tests`). Not used on a real song, so the "count stays right over a long song" claim rests on the arithmetic test, not on ears; a song whose tempo drifts will drift from the counter. Not clicked in the real standalone (see round 47: posted clicks near the bottom of the window did not land, and the Play along page needs a track file chosen in a dialog). The Mac build was not compiled.

**Next.** Loop by bars: **Loop bars from / to** fields that set the loop from the counter.

### Round 49: Play along loop from this bar (2027-01-02)

**Why this one.** Round 48's Next: with a bar counter, the way players practise a hard passage is "bars 17 to 20 again and again", and the page still made them drag across a picture to find it (V4 C5 S4).

**Shipped.** Four labelled chips under the bar counter, **LOOP FROM THIS BAR**: **1 bar**, **2 bars**, **4 bars**, **8 bars** (84 by 38). One press loops that many bars from the start of the bar the song is in now (bar 1 while it is in the count-in), ends at the track's end at the latest, turns Loop on and lights the Loop button; the drag on the picture and [ and ] still work and can refine it. If the bar is at the very end of the track it says so on the page and leaves the loop alone. No new parameter or saved state.

**Also fixed.** The caption under the Track level slider moved under the slider (it ran across the counter's new chips).

**Tests.** `pedal_check` "Play along" (real processor and page, 6 new checks): at 120 BPM with the song in bar 3 (4.0 s), 2 bars loops 4.0 to 8.0 s and turns Loop on, 1 bar is 4.0 to 6.0, 8 bars stops at the 12.0 s end of the track; in the count-in (beat 1 marked at 3.0 s) 4 bars loop 3.0 to 11.0; at 60 BPM, 9.5 s is bar 3 and 1 bar is 8.0 to 12.0. Picture looked at at 1144 and 1100 wide. Whole `pedal_check` passes (382 ok); layer check passes; Release standalone and VST3 build.

**CPU.** None (a button that sets the existing loop).

**Not verified.** Not heard on a song; a song whose tempo moves away from the counter's will put the loop off the bars. The end-of-track refusal message is in the code and was run but not asserted or looked at. Not clicked in the real standalone (file dialog needed). The Mac build was not compiled.

**Next.** Save the counter's tempo and beat 1 per track file, so reopening a song does not need setting up again.

### Round 50: Play along remembers the bar counter per track (2027-01-02)

**Why this one.** Round 48 and 49's Next: a song's tempo and first beat are found by ear once; asking the player to set them again every time the song is opened is the kind of chore that makes a feature unused (V3 C5 S4).

**Shipped.** The bar counter's tempo, beat 1 mark and beats in a bar are kept per track file, in `%APPDATA%\shred-meOff\playalong-bars.txt` (one line per file: full path, tempo, first beat, beats in a bar; the newest 200 files). Every change (the + and - buttons, Tap, Beat 1 here, the beats button) writes the file at once, so closing the app or the plugin in any way loses nothing. Opening a file the app knows brings its counter back; a file it has not seen starts at 120 BPM, four beats, beat 1 at 0; Remove puts the counter at the start. Lines with nonsense are skipped on reading. No control, no look change, no parameter; the existing sessions are untouched. The rule is in `Source/dsp/fx/BarCounter.h` (`BarCounterStore`).

**Tests.** `tests/barcounter_check.cpp` (plain g++, 29 checks in all, 8 new): two tracks write and read back to the same values, putting a track again replaces it, nonsense lines (no tabs, 999 BPM, negative first beat, 9 beats) are skipped, only the newest 200 of 250 are kept, a tab inside a path is fine. `pedal_check` "Play along" (real processor and page, its own temp file, never the real one): the file is written once the counter is set; a track not seen starts at the defaults; the first track comes back with 97 BPM, 1.25 s and three beats after opening another; the other keeps its own 121; after the file is read again (as after a restart) the first track still has 97 BPM and three beats; Remove goes to the start. Whole `pedal_check` passes (387 ok), the JUCE layer check passes (1199 ok), Release standalone and VST3 build. The real `playalong-bars.txt` was not created by the tests.

**CPU.** None: one small text write when a counter button is pressed.

**Learned.** A test that presses a page's buttons writes a real file unless the processor's file is pointed at a temp one first; `setBarCounterFile` exists for that, and the tests check the real file was never made.

**Not verified.** Not tried with a real restart of the app (the restart is simulated by reading the file again). Two copies of the app open at once each read the file when they first need it and then write their whole list, so the later writer wins for tracks they both touched; not guarded. Moving or renaming a song file loses its counter (it is keyed by the full path). The Mac build was not compiled.

**Next.** Show the bar and beat on the waveform (a tick for each bar) so the loop edges can be dragged to bars.
