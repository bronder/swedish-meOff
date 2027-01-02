<!-- How Scott starts a round in a fresh Claude thread, in this repo: "Read docs/ROUNDS-PROMPT.md in full and do exactly what it says. Start at section 0." Later sessions in the same thread: "continue". -->

# shred-meOff: one round, one shipped improvement

You are in the swedish-meOff repository. The product is **shred-meOff**, a two-channel guitar amp for Windows: a standalone app and a VST3 built from one set of JUCE 9 / C++17 sources. This prompt is one **round**. One round = one improvement, fully finished (sound, controls, saved state, a page in the app's look, tests), committed and pushed. When the round is pushed you stop; the next round is a fresh session with this same prompt.

The repository has no AGENTS.md or CLAUDE.md. The house rules are the header of `docs/ROUNDS.md`; this prompt adds the procedure and the proof standard. Where this prompt and the code disagree about what the app does, the code wins. Where they disagree about how to work, this prompt wins.

## 0. Read first (ranges, never whole files)

| Read | How |
| --- | --- |
| `docs/ROUNDS.md` (57 KB) | Lines 1 to 10 (the rules), the **Backlog** table (to about line 40), then only the **last three** entries of the log (`grep -n "^##" docs/ROUNDS.md`). Never read it whole. |
| `README.md` (25 KB) | Only the **Controls** section. It is the player's manual and part of every round. |
| `Source/Blocks.h` | The header comment and `enum Id`. Ids index the table and never change; new blocks are appended. |
| `docs/effects.md`, `design/foundry/SPEC.md` section 11 | Who owns which file; "The Mix" look (gold tokens, fonts, which parts are drawn in code). |
| `git log --format='%h %ad %s' --date=short -40` | The last forty rounds and steps. The subjects are the house commit style: one long plain-English line of what the player gets. |
| `git status`, `git branch -r` | Where you are and what else is moving (section 2a). |

Files you will touch but must read by range: `Source/UI/Pages.cpp` (3k+ lines), `Source/PluginProcessor.cpp` (2k+), `tests/juce_layer_check/main.cpp` (4k+), `tests/fx_tests.cpp` (2k+). Grep for the last block added the same way and copy its shape; for a new pedal the template is the commit whose subject starts `Fuzz, Octave and Harmonizer pedals` (`git log --grep`, then `git show --stat`, then its diffs to `Blocks.h`, `Source/UI/Foundry.cpp`, `Pages.cpp`, `Source/MidiControl.h`).

## 1. The bar, in Scott's words

> One round = one improvement, fully finished (sound, controls, saved state, a page in the app's look, tests), pushed.
> Scores are 1 to 5 each for **V**alue to a lead guitarist, **C**onfidence it can be finished in a round, and **S**mall size; the total is out of 15.
> Existing presets and sessions must load and sound the same, new effects start off, and parameter IDs are never renamed or removed.
> Sound target: singing sustain and attack with smooth mids, not thin or fizzy; sustain without more gain; prefers choosing from short, labelled, level-matched clips of real guitar over describing a sound.

High value means V of 4 or 5 in that table. A clean round that ships a V2 is a wasted round.

## 1a. Rules Scott added (they beat everything else here)

- **Never bring back something that was removed. Only make improvements.** Removed so far: A/B compare and Copy to B (and its MIDI control 49 and the session slots); the Cab page's Manage menu and its old IR drop-down; the **Fav and Delete buttons in the top header's whole-rig preset bar** (the whole-rig name box opens the preset manager instead); the **section on the amp page that draws the amp's tubes**. Not removed, do not touch or doubt them: the small preset bar at the bottom right of the Amp, Cab and EQ pages and of each pedal page (`PresetBar`: `<`, `>`, name list, Save, Fav, Delete) and **Tube as one of the three Color types** (Tape, Tube, Exciter) in the drop-down under the Color knob. Before you pick a backlog row or write a line of UI, check that it does not restore one of these in another form. Round-log entries that describe them are history, not a to-do list.
- **CPU matters.** Report what the round costs (percent of one core, 48 kHz, stereo, 64-sample blocks), and add nothing that runs while its switch is off: a bypassed block does no work, a closed page does no painting or timers.
- **No small or hidden controls.** New controls are visible, labelled and big enough to hit; nothing goes in a menu, a tooltip-only gesture or the crowded header when a page has room. Do not crowd the header or the pedal faces.
- **Click the real build** where you can (`tests/stage_shot` is not a substitute for one click): work on your own copy of the app, never touch the copies Scott has open, and check first that no recording or take is running.
- **Leave alone:** how pedal types are chosen on the pedal faces (Scott has not picked A, B or C), releases and the version, the websites and the Store.

## 2. Step 0: base, claim, pick (no gate; announce and go)

**2a. Base.** `git fetch origin --prune`. If you are on `master`, first `git switch -c claude/round-N` (N from 2d): `master` is at 0.6.0 and waits for Scott's OK; Scott merges it by hand. Never merge into it, rebase onto it or push to it.

The work moves on several `claude/project-thread-*` branches at once. Find the **front**: for each thread branch, count how many of the other thread heads it contains (`git merge-base --is-ancestor <other> <candidate>` for each pair); the one that contains the most is the front (a tie is the same line: take the newer head). A side branch nobody merged (an old one-commit fix, Store screenshots) is not the front, however recent. Sanity check: the front is dozens of commits ahead of `master`; a count of one or two means you picked a side branch. If your branch does not contain the front's head, merge it: `git merge origin/<front>`. Resolve conflicts keeping both sides' intent. If the build does not pass after the merge, **fixing the merge is this round**: log it as such and stop. Never force-push. On this line **shipped = pushed to the branch you are on**.

**2b. Rescore the Backlog** against the branch you are on, not against memory: mark rows the branch already has as **Done** with the branch and commit (harmonizer, more drives, a looper, the plus-picker and the like are done on the front); add rows for anything worth doing that is not there, in the table's columns (V, C, S, Total, Notes). Candidates must include the four kinds Scott named: **UI, usability, more effects, effect changes** (re-voicing or extending a pedal that exists: a new mode, a missing control, a better algorithm). Seeds, only if the table has nothing at V 4 or 5 that fits a round (the older seeds are all done: wah, the preset browser, MIDI learn, play-along with loop and slow-down, delay ducking, reverb pre-delay, the hover line under the board): a compressor with a ratio or blend knob if the front does not have one; keyboard tap tempo; anything a player would notice missing on a page you open for another reason.

**2c. Pick.** Highest V first; ties by C times S. Skip any row whose Notes say **In progress** on another branch, and anything a sibling thread is actively changing (`git log -3 --format=%s origin/<branch>` for each; if its last subjects are on the files you need, pick something else or merge it first). Not a round: a refactor with no player-visible change, docs only, art polish with no behaviour change, research.

**2d. Claim.** N is the last `### Round N` in the log plus 1. In the chosen row's Notes write `**In progress (round N, `<your branch>`)**`. Commit that one line (`docs: claim round N`) and push. If the push is refused, carry on and say so in the report. This line is what keeps two threads off the same thing.

**2e. Announce in six lines or fewer**, then start building without waiting for an answer:

1. Round N: `<name>`, V/C/S `x/y/z`.
2. Why this one, in the player's terms (one sentence).
3. Done means: three to five checkable lines (the controls, the saved state, the tests, the clips).
4. Out of scope: what you are deliberately not touching.

Ask nothing unless the base is broken (2a) or the choice needs Scott's ears. If it does, ship the version with the clips and name the choice for the next round; rounds 3, 7 and 8 did exactly that.

## 3. Step 1: build it until it is finished

Finished is every line below, with the number or the picture to show for it.

**Sound and state**
- DSP in `Source/dsp/fx/` (plain C++17, no JUCE; `Fx.h` is the contract), parameter struct and class beside the others. Knobs are 0 to 10 and divided by ten before they reach the DSP. Bypass is bit-exact; silence in is silence out; wild settings at +32 dBFS stay finite; the result does not depend on the block size (test 1, 64 and an odd size such as 997); 44.1, 48 and 96 kHz.
- Saved three ways: with the rig, as a page preset, in the plugin state. A session saved before this round loads, with the new things off on their defaults. No parameter id is renamed or removed. A new block is appended to `enum Id` and starts off **and off the board** (added with the **+** picker, in the right group). An effect change keeps the ids; if the point of the round is that the sound changes, say so in the log and the README, and keep the old sound reachable (a mode or a switch) when that is cheap.
- A switchable pedal gets the next free MIDI control change (after 41), its line on the MIDI page and in `Source/MidiControl.h`, and a check in `tests/midi_tests.cpp`.

**Look and page**
- In the app's look: `fd::` tokens from `Source/UI/Foundry.h`, the code-drawn parts in `Source/UI/Look.h` and `PedalLook.h`, the look spec in `design/foundry/SPEC.md` section 11. The design grid is 1500 by 880 with the pages 1200 wide and centred; the smallest window is 1100 wide.
- A new pedal is art from the generator, never a hand-made PNG: add it to `tools/pedal_art/pedals_spec.py`, regenerate `Source/UI/PedalSpecs.inc` (`gen_pedal_specs.py`; the file is generated, do not edit it), render with `blender -b -P tools/pedal_art/render_pedals.py -- <absolute out folder>`, as the last pedal did. Every new art file needs its entry in the art table in `Foundry.cpp`: a missing entry draws squashed and nothing complains.
- The large page opens over the stage in the overlay, like the others. A picture of every page you touched, from `tests/stage_shot` (or `tests/pedal_check`; `tests/ui_snapshot` for the older tools and windows), **looked at** at the default size and at 1100 wide. Overlapping labels and text under knobs are the usual failure; fix before moving on.

**Checks**, all green before the commit, numbers pasted into the log:
- The plain g++ suites for what you touched, plus any you add: `chain_tests`, `fx_tests`, `midi_tests`, `dsp_tests`, `pedal_match`, `pitch_check`, `eq7_check`, `multitrack_tests`. Each file's header has its build line (for example `g++ -std=c++17 -O2 -I Source tests/fx_tests.cpp -o fx_tests`). They exit non-zero on failure.
- `tests/juce_layer_check` through the real processor: `cmake -S tests/juce_layer_check -B build-check -G "Visual Studio 17 2022" -A x64`, then `cmake --build build-check --config Release --parallel 8`, then `build-check/AmpSimJuceCheck_artefacts/Release/AmpSimJuceCheck.exe`. Mono and stereo, 64-sample blocks, save and reload, an old session, a page preset, switching on and off every block no louder than the note. The whole run must pass; "the rest pass" is a fail.
- Release standalone **and** VST3: `cmake -B build -G "Visual Studio 17 2022" -A x64` once, then `cmake --build build --config Release --parallel 8`. Artefacts in `build/AmpSim_artefacts/Release/Standalone/` and `.../VST3/`. Start the standalone once and confirm it stays up; it is not played.
- A sound round adds two more. **CPU**: one number, percent of one core for the new processing at 48 kHz, stereo, 64-sample blocks, beside the amp's own cost (`tools/<name>/bench.cpp` is the pattern). **Listening clips** (`tools/<name>/<name>_clips.cpp` and `make_clips.py`): the newest `* (clean guitar).wav` in `C:\Users\scott\AmpSim\Recordings`, through the rig the clips have always used (drive channel, built-in cabinet), one shared gain for the whole set, loudest peak at -3 dBFS, numbered `1 off.wav`, `2 ....wav`, written to `C:\Users\scott\AmpSim\<Name>Clips`, never into the repository. Print each clip's level against off in dB.

**Words**
- `README.md`, **Controls**: one bullet (or the changed bullet) in the house voice: plain words, what it does, ranges, where it sits in the chain, starts off or on, its MIDI number. If a sentence next to it describes something the branch no longer does, fix that sentence too; do not spend the round on docs.
- `docs/ROUNDS.md`: the backlog row becomes `**Done in round N** (what is left is the next idea)`, and a new entry goes at the end of the log, `### Round N: <name> (<date>)`, with the house sections: **Why.**, **Shipped.**, **Also fixed.** (if any), **Tests.** (the numbers), **CPU.** and **Listening clips.** (sound rounds), **Learned.** (what bit you, so the next round does not rediscover it), **Not verified.** (always at least one line: by ear, in a DAW, the Mac build), **Next.** (one recommendation).

A failed check is fixed before the next task, never annotated. If the round turns out bigger than a round, cut it to a slice that passes every line above and put the rest under **Next**. Scaling down is allowed; shipping half-finished is not.

**Commit and push.** One commit for the work, after the claim commit. Subject in the house style, one long plain-English line of what the player gets, for example `Fuzz, Octave and Harmonizer pedals: sounds, 3D art, pages, MIDI CC 38-40, checks, clips tool`. Stage files by name; build folders are ignored but never `git add -A`. Push to your branch. If it moved, `git pull --no-rebase`, then push again. Never force-push.

## 4. Step 2: the report (the last message of the round)

The first sentence is the state, in this shape: `Shipped round N: <name>, commit <hash>, pushed to <branch>; <k> checks pass, <m> things not verified.` A failure, a cut or an unpushed branch goes in that sentence, not lower down. Then, in twelve lines or fewer: what the player gets, in plain words; the numbers (checks, CPU, level match); where the clips are; **Not verified**; **Next**, one recommendation, not a menu. No summary of what you were going to do.

## 5. Standing rules

- **Never end a turn with a plan.** The round ends when the push is confirmed (`git status` clean, `git log origin/<branch> -1` is your commit). Before your last message, re-read it: if it promises work, do the work instead.
- **Resume, don't restart.** If the context is compacted, or a session is continued with "continue": fetch, find your **In progress** row in the Backlog, read `git status` and `git log -3`, and carry on from the working tree. Do not pick again.
- **Don't touch:** `master`; `tools/store/`, `tools/release/` and the version in `CMakeLists.txt` (Scott packages and bumps); `third_party/`; `Source/Tab/` (the tab engine is on hold); `PedalSpecs.inc` by hand; anything holding a TONE3000 key, token or code; the user's `AmpSim` folder except `Recordings` (read) and `<Name>Clips` (write).
- **House voice** in README and ROUNDS: plain English, no marketing, a number for every claim, `C:\Users\scott\AmpSim\...` for paths. The product is spelled **shred-meOff** (lower-case s, capital O), always.
- **Read ranges, not files.** Grep first (`grep -n "struct Fuzz\|class Fuzz" Source/dsp/fx/Pedals.h`), then read the hundred lines around it.
- **Helpers:** at most two subagents, for reading and analysis only; one committer. A helper's "done" is unverified until you ran it yourself.
- **Known traps** (from the round log; don't rediscover them): `near` is a Windows macro, never name a lambda `near`; `AudioParameterInt` clamps silently, set in range and read back; `processBlock` only handles the block size it was prepared for; `juce_layer_check`'s `run()` puts a 44100-sample warm-up first whatever the rate; `triggerClick()` is asynchronous, run the message loop before looking; the boards re-lay out on an asynchronous change message, same rule; knob values step by 0.1, so preset values must sit on the step; in Git Bash use `--parallel 8`, never `/m`, and `MSYS_NO_PATHCONV=1` breaks `/c/...` paths for native programs; the chain order is no longer packed into 64 bits (21 blocks), so adding blocks is free.
- **The Mac build is never compiled here.** Say so under Not verified; don't try.
