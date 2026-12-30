# Rig redesign ideas (design only, nothing built)

Open `rig.html?v=<view>` in a browser, or run `python render.py` (needs Edge) to rebuild `out/*.png`.
Views: A-main, B-main, C-main, A-cab, A-cab-bypassed, A-pre-picker, A-post-picker, A-nam, A-legacy. Look is "The Mix" (SPEC section 11); original artwork only (the plate lettering is the app's own wordmark).

## Directions
* **A, Tile rail (recommended).** One strip, five labelled sections: Before the amp (Gate, Comp, Boost, Drive, later Distortion), Amp, Cab, EQ, After the cab (Trem, Mod, Delay, Reverb). Several slots per section, one `+` per section, one wire with In and Out jacks.
* **B, Pedalboard strip.** Same sections, slots drawn as little enamel pedals. Rejected: the on/off footswitch is a tiny target, off pedals turn to brown blobs, and amp/cab/EQ pictures hide their state.
* **C, One choice per section.** Five cards with a dropdown each. Rejected: cannot run chorus + delay + reverb together, and it hides the chain.

## Slots
Several slots per section. A slot is a view over the existing chain order (`blocks::Order`), so saved rigs load unchanged: blocks before the Amp show in the first section, after the Cab in the last. A block that is not shown ("removed") keeps its settings and is only hidden. A rig with something in an odd place (delay before the amp) keeps its audio order and shows the slot with a Custom badge; Tidy up moves it. Each effect still exists once (parameter ids belong to the block), so the picker greys out ones already placed. Two of the same effect later needs per-instance ids (additive).

## Mod block
Round 8's Mod is one block with a Mode. The tile is named after the mode (Chorus, Flanger, Phaser). The picker lists it as one Modulation entry with three mode buttons and says plainly that switching changes the existing slot. Two at once later = a second Mod block (new ids, small).

## What the UX review changed
Tiles bigger (68 x 82) with bigger lamps and a struck-through name when off; only one `+` per section; real signal wire; section names in plain words; tube bay cut from about 150 to 90 design px and behind a mesh, glow follows the Gain; power lamp now labelled; channel switch shows the active channel with a gold ring; numerals bigger; Input knob gets a dB scale in NAM mode; Match level and Includes cab are visible controls; drop zone bigger; "resampled" chip; cab bypass is an inline banner; picker notch points at the clicked slot; custom-position badge for old rigs.

## NAM feasibility (primary sources, checked 2026-12-29)
* **Licence.** NeuralAmpModelerCore is MIT (its LICENSE). Its bundled dependencies: AudioDSPTools MIT, nlohmann/json MIT, Eigen MPL 2.0. MIT and MPL 2.0 files can be combined into an AGPLv3 program (MPL 2.0 section 3.3 allows a GPL-family larger work). This is my reading, not legal advice. `.nam` model files carry their own licences; do not bundle any without checking.
* **CPU.** I built Core's own `benchmodel` (g++ 15 -O3 -march=native, Ryzen 7 7800X3D, 64-sample blocks, mono, 2 s of 48 kHz audio): standard WaveNet example 77 ms (3.9 % of one core, 0.05 ms per 1.33 ms block), the newer A2 example 104 ms (5.2 %), small WaveNet 11 ms (0.6 %), LSTM 7 ms (0.35 %). Different compiler and weaker CPUs will be slower; re-measure in the real build before promising anything.
* **Sample rate.** Models store the rate they were trained at (48 kHz; older files omit it and the official plugin assumes 48 kHz). Core exposes it; the official plugin wraps the model in a resampler when the device rate differs. At 48 kHz nothing is resampled. At 44.1/96 kHz we would resample (extra CPU and a little latency), hence the orange "44.1 -> 48 kHz" chip.
* **Cab.** The file spec has an optional `gear_type` ("amp", "amp_cab", "amp_pedal_cab", ...); many files leave it out. The official plugin keeps cab/IR as a separate toggle and does not auto-handle it. Our idea: read `gear_type`, bypass Cab per channel when it says the cab is inside, and always give a manual "Includes cab" tick.
* **Level.** Files can carry `loudness` and `input_level_dbu`; the official plugin normalises toward -18 dB. We would do the same ("Match level").
* **Knobs.** A capture is one fixed setting. In NAM mode Gain becomes Input (trim, -12..+12 dB), Volume stays, Bass/Mid/Treble/Presence run after the profile, tubes idle. Each channel picks Built-in or its own profile, so the channel switch flips between two profiles.
* **Engineering notes.** Load on a worker thread and swap the model in; keep the old one on a bad file. Eigen alignment is a known sharp edge in Core's README. Core is C++20.

## Proposed build order (each step shippable)
1. Strip v2 on the existing 11 blocks: sections, captions, wire, bigger slots, drag inside a section. No new behaviour, saved rigs identical. Check: order round-trip tests.
2. Show/hide a block (slot `+` and picker, Custom badge and Tidy up). One hidden flag per block in the saved state.
3. Amp head page (art and layout only, same parameters).
4. Cab page polish (drop zone, IR chips and thumbnails, Library button, Clear on IR 1).
5. NAM core in `third_party`, loader thread, per-channel source and Input trim, level match, tests (render a known model against the reference, CPU, 44.1/48/96 kHz, bad file).
6. NAM UI (Voicing panel, Includes cab, auto-bypass per channel).
7. Mod names and picker modes; Distortion block; optional second Mod.
8. Small-window pass (the UI scales one factor, so check text at 900 x 660, 0.75x).
