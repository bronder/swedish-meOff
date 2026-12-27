# Tab from my take: plan for building it into shred-meOff

A plan only. No app code has been written. Written 2026-12-26. Numbers marked "measured" were measured on this PC with the prototype viewer; numbers marked "estimate" were not.

## 1. What Scott would see and do

1. Record a take as today (camera, count-in clicks, guitar). The take already saves the video, the amp sound and the raw guitar track.
2. Press **Tab** on the take. The first time for a guitar and camera position, a frozen frame appears: tap four points on the neck (both edges at the nut and at fret 12). The app draws the predicted fret lines over the picture. If they sit on the wires, press OK. The setup is saved with a name ("Strandberg, desk camera") and reused.
3. A **quick tab from the sound alone** appears within seconds. The camera pass then runs in the background (a progress bar; the app stays usable) and fills in strings, frets and fingers.
4. The viewer shows video, tab in time, click-a-note-to-hear, the technique editor, the Right button and the "Please check" list, as in the prototype. Corrections are saved next to the take. Export: text tab (later a printable page).
5. Everything stays on the PC. No upload, no account.

## 2. What runs inside the app, and what replaces the 830 MB Python setup

The prototype's Python setup is 831 MB (measured): OpenCV 162 MB, llvmlite 117, SciPy 115, MediaPipe 89, ONNX Runtime 54, scikit-learn 47, NumPy 34, matplotlib 33, numba 30, and more. Most of that is not needed once the work is done in C++.

| Job | Prototype | In the app |
|---|---|---|
| Find notes in the guitar sound | Basic Pitch (ONNX model, 0.23 MB) + Python tidy-up | Same model through ONNX Runtime; the tidy-up, repeat and legato rules ported to C++ |
| Pitch curve (bends, vibrato) | librosa pYIN | Own pYIN/YIN in C++ (the method is published; about 300 lines) |
| Find the hand | MediaPipe hand landmarker (7.8 MB, two small models) | The two models converted once to ONNX, run through ONNX Runtime; the box and landmark steps ported to C++ |
| Read the video | OpenCV | Windows Media Foundation (the app already uses it to write MP4) |
| Follow the neck frame by frame | OpenCV ORB features | A small statically linked OpenCV subset (core, imgproc, features2d, calib3d), or phase-correlation tracking if we want zero OpenCV |
| Fan geometry, fusion, techniques | NumPy | Ported to C++ (about 1,500 lines of Python today) |

**Download size added (estimate, to be measured):** ONNX Runtime CPU about 12 MB, hand models about 8 MB (maybe smaller), Basic Pitch 0.2 MB, OpenCV subset about 8 to 12 MB. Total about 30 to 35 MB on top of today's 10.6 MB app. Nothing like 830 MB. A fallback, if the port stalls, is to ship the Python tool as an optional add-on, but I do not recommend it.

**Risk:** the C++ ports must give the same answers as the Python. Every stage can be tested against the prototype's saved outputs on our five takes, so a port is accepted only when it matches.

## 3. Licences against AGPLv3

shred-meOff is AGPLv3 and already uses JUCE under its AGPL option.

| Part | Licence | OK with AGPLv3? |
|---|---|---|
| ONNX Runtime | MIT | Yes |
| Basic Pitch code and model weights | Apache-2.0 (Spotify; the weights are stated under the same licence) | Yes. Apache-2.0 is compatible with GPLv3 and AGPLv3. Keep its LICENSE and NOTICE in THIRD-PARTY-NOTICES |
| MediaPipe code | Apache-2.0 | Yes, same conditions |
| MediaPipe hand landmarker model file | **Not verified.** I could not confirm the model's own licence from public pages. I believe it is Apache-2.0, but that must be checked on Google's model card before shipping | Verify first |
| OpenCV (4.5 and later) | Apache-2.0 | Yes |
| Windows Media Foundation | Part of Windows, already used | Yes |
| Python-only parts (librosa ISC, NumPy and SciPy BSD, numba BSD, etc.) | Permissive | Not shipped in the app, so nothing to carry |
| Guitar Clip to Tab (MrDees) | Free use, **no selling or including in something sold** | **No.** Ideas only |
| video-to-guitar-tab | MIT code; its guitar model's training data licence is unknown | Not used |

## 4. Lining up the neck without marking it by hand

What exists today: eight hand-placed points, a fan-fret correction (Scott's guitar has parallel frets at one position and fans out on both sides), and per-frame tracking that follows a moving guitar or camera. On the newest take the camera had moved and the old marks gave zero finger readings, so a move still needs a re-mark.

Plan in two steps:
- **First version, four taps plus a guitar profile.** A profile stores scale lengths (for example 25.5 to 27 inches), the parallel fret number and the string spacing. With that, the app predicts every fret wire from four taps, draws them, and Scott checks by eye. This replaces the two extra wire taps and the eight-point marking.
- **Later, automatic.** Detect the fret wires, the nut and the 12th-fret inlay in a cropped neck region and fit the profile to them. A moved camera is handled by matching each take against the last good frame of the same guitar and asking for a re-tap only if the match is poor. This is not built and not proven. Treat full automation as research, not a promise.

## 5. Processing time for a 30-second take on this PC

Measured on the 38-second 1080p 60 fps take, in Python, CPU only: sound 4 s, hand finding 48 s, neck tracking 101 s, techniques and fusion about 4 s. Total **160 s**, so about **125 s for a 30-second take**.

Estimate for the app: the camera work is the cost. Tracking at 720p and every second frame, and finding the hand at 30 fps, should cut it to about 30 to 50 s. Not measured. The quick tab from the sound alone needs about 5 s, so Scott gets something to look at at once.

## 6. Rhythm from the count-in tempo

The record window already has a sample-accurate metronome and a 4-beat count-in (the clicks are not recorded) at a known tempo, and the beat grid starts at a known sample. So the app knows where every beat is. Notes can be snapped to a grid of 16ths, triplets or 32nds, bars and a time signature can be drawn, and note lengths follow. This is simple compared with guessing tempo from the sound, which the other tools did badly (their guesses ranged from 71 to 207 beats a minute on Scott's takes). Takes played without a click stay as tab with no rhythm.

## 7. Leave out of a first version

- Automatic neck finding (use the four-tap setup).
- Printable PDF and lesson-video or overlay export.
- Loading videos from YouTube or other people's footage.
- Chords, two guitars, left-handed guitars, 7 strings and alternate tunings (start with standard tuning).
- Automatic harmonic, trill, tap and palm-mute detection (Scott sets these by hand, as now).
- Using the GPU.

## 8. Recommended first version

"Tab from my take": four-tap neck setup saved per guitar, quick tab from sound, camera pass in the background, the viewer with Right, Fix and the technique editor, text export, count-in rhythm if the take was recorded with the click. Order of work:
1. **Gate first:** record one new take, freeze v6, and score it. This is the fair test. Do not start the port if the camera-sure notes are not clearly right (the target I suggest is over 90 percent).
2. Port the note finder to C++ and match it against the Python on all five takes.
3. Port the hand finder through ONNX and match it.
4. Port the neck geometry, tracking and fusion; match the fingers and strings.
5. Build the page in the app; then the rhythm.

## 9. Decisions only Scott can make

1. Ship it inside the app (about +30 to 35 MB) or as an optional download within the app?
2. Accept four taps per guitar and camera position in version 1, or wait for automatic neck finding?
3. Standard tuning only to begin with?
4. Page built natively in JUCE (matches the rest of the app), or an embedded web page (faster to build from the prototype, but needs the Microsoft Edge WebView2 component)?
5. Is a 30 to 50 second wait for the camera pass acceptable if the quick tab appears at once?
6. Is rhythm wanted in version 1, and does Scott play to the click?
7. Agree that I verify the hand model's licence before anything ships?
8. Keep the Python prototype as a developer tool until the C++ matches it?

## 10. Port progress

- **Stage 1, note finder (done):** C++ matches the Python on five takes, 333 of 333 notes.
- **Stage 2, hand finder (done within tolerance):** `Source/Tab/Hands.*`, check program `tests/tab/hands_check.cpp`. The two MediaPipe hand models are converted once to ONNX (`tools/tab-viewer/scripts/hand_models`, weights kept as 16-bit, 7.7 MB together, results identical to the TFLite files) and run through ONNX Runtime. Against the prototype's `hands.json` on seven takes: median distance 1.2 to 8 pixels, hand count the same on 94 to 99.9 percent of frames, 12 to 21 ms per frame (single thread pair, 720p and 1080p). The remaining differences are hands whose palm score sits right at MediaPipe's 0.3 bar. The decisive test is stage 4, where the fingers and strings found from these points are compared with the Python's.
  - Two things matter for matching MediaPipe: it shrinks the picture by point sampling, with no smoothing first (smoothing made the gate take's hand score 0.18 instead of 0.32 and lose it), and a new palm box that lands on a hand already followed reads the same hand twice, so the second reading is dropped.


**Stage 3 (neck geometry and fusion): done.** `Source/Tab/Geometry.*` and `Fusion.*` reproduce the prototype's string, fret, "decided", finger and "finger sure" for all 362 notes on six takes (every take except the first, which has no saved result), and the scores, margins and finger distances agree to 0.005. The same hand points and per-frame registration are fed to both, so this isolates fusion itself. `tests/tab/fusion_check` runs it; `tools/tab-viewer/scripts/dump_fusion_ref.py` writes the reference. One trap found: numpy's `arange` steps by `(start+step)-start`, which moves a few sample times by one ulp and flipped one frame vote, so the C++ copies that. Left for the next stage: the per-frame registration (guitar tracking, ORB features), which still comes from the saved results.

**Stage 4 (guitar tracking and the whole chain): done within tolerance, finger choice still short of the Python.** `Source/Tab/Tracker.*` ports `vt/register.py` on a small static build of OpenCV 5.1.0 (the version the prototype uses; about 60 ms per 1080p frame, in the same range as the Python). `tests/tab/engine_check` runs video, hands, tracking and fusion and compares with each take's saved result. Totals over six takes (362 notes):

| | string and fret | finger |
|---|---|---|
| prototype's own hand points fed in (tracker alone) | 359 of 362 | 352 of 362 |
| C++ hand finder, whole chain | 354 of 362 | 311 of 362 |

Whether a note counts as "decided" or the finger as "sure" flips more often (those are cut-offs on borderline scores). The tracker alone agrees on found-or-not for every frame; where the placement differs by tens of pixels it is in a few frames, and the video decoder (Windows Media Foundation here, ffmpeg in the Python) hands ORB slightly different pixels. The loss in finger choice comes from the hand finder (hand points a few pixels off on borderline frames, worst on the gate take), so the next step is to measure how much of that is the decoder and how much the 0.3 hand score cut-off.

**Stage 4, scored against Scott's corrected takes** (four takes with corrections, `tools/tab-viewer/scripts/score_engine.py`; the prototype's v6 result and the C++ chain scored by the same script):

| | position (string and fret) | finger |
|---|---|---|
| prototype v6 | 226 of 236 | 194 of 194 |
| C++ chain | 226 of 236 | 169 of 193 |

Position is level (the same notes are wrong in both, so those are the camera-or-sound limits and not the port). Fingers are not: on stretches where the hand turns around the neck the C++ hand finder reads the hand back to front (index labelled as little finger, middle as ring) while MediaPipe keeps the right labels, e.g. the gate take at 8.9 to 12.8 s and 08:49 at 1.9 to 2.4 s. Findings so far: the same model weights read the same crop both ways depending on the box; the box rotation formula is right (the other joint pairs tried were worse); mirroring the input does not help; keeping the labelling consistent with the previous frame fixes some stretches and breaks others, because the hand really does turn over there; at gate frame 533 there is one reading with the points squashed together (presence still 0.9) just before the wrong labelling starts, which looks like the trigger, but dropping such readings did not fix it, so that is a lead and not a confirmed cause. Not fixed yet.

**Stage 4, finger gap: the prototype is the one that is wrong.** Checked frame by frame against real MediaPipe: the box formula in `Hands.cpp` reproduces MediaPipe's readings to a few pixels on almost every frame (feeding MediaPipe's own points of frame n-1 in and reading frame n), so the port is faithful. The disagreement in finger labels is on stretches where Scott's hand turns around the neck, and there it is MediaPipe, hence the prototype, that reads the hand back to front. Two frames settle it by eye (gate take frame 557, 08:49 take frame 130): the wedding ring is on the finger the C++ calls the ring finger, and the finger the prototype calls the index is the little finger. Independent check that needs no picture: the four fingertips of a fretting hand lie in order along the neck, index nearest the nut. Notes where they run the other way round: prototype 19 of 169 notes on the gate and 08:49 takes (12 and 7), C++ 6 (4 and 2), none on the other two takes for either. So the earlier "fingers right 194 of 194 against corrections" was not an independent score: Scott edited the finger on only 4 notes in these four takes (all on 19:03, both versions get all 4 right), and every other "true" finger is the prototype's own output. The fusion now also turns a clearly reversed reading back (`Fuser::state`, on the median of the few frames around the note). With the prototype's own hand points fed in, `fusion_check` now differs from the prototype on 31 of 362 notes, all of them finger labels (strings, frets, scores and margins unchanged): those are the notes where the prototype's fingers run against the neck's order. Strings and frets on the four corrected takes stay 226 of 236.

For the app this means: do not chase agreement with the prototype's finger labels. The prototype's v6 has this fault too and should get the same fix (the reversed-order check) before its fingers are trusted.

**Stage 5 (done): one call.** `Source/Tab/TabEngine.h` runs everything (notes, hands, neck following, fusion) with progress, cancel and error sentences; `tests/tab/tab_engine_check.cpp` runs it on a real take. It is built into the app only with `-DSHRED_TAB_ENGINE=ON` and nothing in the UI uses it yet. How to call it, where files go and the licence notices: `docs/tab-engine-interface.md`. The fusion references for the checks are now written from the current (v7) prototype (`DUMP_FRESH=1`, folder `_engine_ref_v7`); fusion_check matches them on all 362 notes.

**Techniques (done).** `Technique.cpp` ports `technique.py` (v7: bends, vibrato, slides, hammer-ons, pull-offs, with the viewer's step for soft notes and its playability filter). `tech_check` runs it on six takes against the prototype's own output (`dump_tech_ref.py`): 362 of 362 notes agree on hidden, picked, pitch and marks (vibrato rate within 0.1 Hz on two notes); an internal 'sound only / video' flag differs on three notes that carry no bend or slide and is not shown anywhere. It is part of the one call (`TabNote::tech`).
