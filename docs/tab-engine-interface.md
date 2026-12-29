# Tab engine: how to use it from the app

For whoever builds the Tab page (design: `design/foundry/SPEC.md` section 11, reference page `tab`). The engine is finished as far as version 1 goes and is **not wired into anything visible**. Everything here is in `Source/Tab/`, plain C++17, no JUCE.

## Turning it on in the build

`cmake -DSHRED_TAB_ENGINE=ON ...` adds the static library `TabEngine`, links it to the app, defines `SHRED_TAB_ENGINE=1` and copies `onnxruntime.dll` next to the program. It is off by default, so the normal build does not change. When on, it needs two things kept out of git (`third_party/onnxruntime`, `third_party/opencv/install`), described in `third_party/DEPENDENCIES.md`; configure stops with a message if they are missing. Guard UI code with `#if SHRED_TAB_ENGINE`.

The three model files are in git: `Source/Tab/models/basic_pitch.onnx`, `hand_detector.onnx`, `hand_landmarks_detector.onnx`. Ship them in a `models` folder next to the program (or anywhere) and pass their paths in `EngineModels`.

## The call

```cpp
#include "TabEngine.h"
tab::EngineModels models { dir + "basic_pitch.onnx", dir + "hand_detector.onnx", dir + "hand_landmarks_detector.onnx" };
tab::NeckMarks neck;  neck.pts = { nutBass, nutTreble, fret12Bass, fret12Treble };  neck.refTime = secondsOfTheStill;
std::optional<tab::TabResult> r = tab::analyse (models, mono, numSamples, sampleRate, videoSource, neck, progressFn, &cancelFlag);
```

- **Sound:** the take's *clean guitar* track as mono floats at any sample rate (the recorder already writes it as `<take> (clean guitar).wav`).
- **Video:** give it a `tab::FrameSource` (width, height, fps, a rough frame count for the progress bar, `rewind()`, `next(rgb)`). `Source/Tab/VideoReaderMF.h` is a ready Windows Media Foundation reader (class `VideoReader`); wrap it as `tests/tab/tab_engine_check.cpp` does (about 10 lines). Frames are 8-bit RGB, rows packed.
- **Result:** `std::optional<TabResult>`: empty when cancelled. Failures throw `std::runtime_error` whose text is a sentence for the person ("The video could not be opened.").

## Progress and cancel

`progressFn(stage, fraction)` is called from the working thread. `stage` is `"notes"`, `"hands"`, `"track"`, `"fuse"` or `"done"`; `fraction` is 0 to 1 over the whole job and only goes forward. Cancel by setting the `std::atomic<bool>` you passed: it is looked at every frame, so the call returns within a fraction of a second (about 5 s measured when cancelled during the first model run). Do not touch UI from the callback; post to the message thread (`juce::MessageManager::callAsync`).

## Threading

`analyse` blocks. Run it on its own `std::thread` / `juce::Thread`, **one analysis at a time** (the hand finder and neck tracker are not shared, but ONNX Runtime will use several cores; two at once only slows both). Nothing is global and nothing needs the message thread. It uses plenty of CPU: expect roughly 75 ms a frame at 1080p on this PC (a 9-second 60 fps take took 40 s; the 23-second gate take about 2 minutes), so say so in the UI and keep it off while recording. Memory stays small: frames are not kept, only hand points and the neck's placement per frame.

## The four-tap neck step

Show one still of the video (any frame where the neck is clear and the fretting hand is not covering the nut or 12th fret) and ask for four taps, in this order, in **picture pixels of the video frame** (scale from the on-screen position):

0. the nut, at the bass (thick string) edge of the fingerboard
1. the nut, at the treble edge
2. the 12th fret wire, bass edge
3. the 12th fret wire, treble edge

`refTime` is the time in the video of that still. Two optional extras improve accuracy: taps 4 and 5 (the low E and the high e string where they cross the 12th fret), and for a fanned-fret guitar taps 6 and 7 (bass and treble edge at a fret near the middle of the fan) with `fanFret` set to that fret number. With fewer than four taps `analyse` throws. A neck that is marked once can be reused for later takes only if the camera did not move: keep it per take.

## The result

`TabResult` holds `fps`, `width`, `height`, `frames`, `framesTracked` (frames where the neck was found; low means a poor mark or the guitar left the picture) and `notes`, in time order. Each `TabNote`: `start`, `end` (seconds), `midi` (the pitch the note starts from), `strength`, `string` (0 = low E up to 5 = high e), `fret` (0 = open), `decided` (false: draw it dashed with a `?`), `finger` (0 open, 1 index to 4 little finger, -1 unknown), `fingerSure`, `score`/`margin` (how clear the choice was, lower score and larger margin are better), `fromCamera` (false: the hand was not on the neck and the place is a guess from the pitch). The thumb is never tracked.

**Techniques are in version 1** (ported from the prototype's v7, `Source/Tab/Technique.cpp`). Each note has `tech`, a list of marks, already cleaned of marks that cannot be played at that fret (no bend or hammer-on on an open string, no slide of nothing):

| `type` | fields | meaning |
|---|---|---|
| `bend` | `semis` (0.5, 1, 1.5, ... whole and half steps), `release` (let back down), `riseSeconds` | drawn like `b½`, `bfull`, `b1½`; `release` adds `r` |
| `vibrato` | `depthCents`, `rateHz` | `~~~` |
| `slide` | `semis` (whole semitones, positive = up) | `/` or `\` before the number, from fret `fret - semis` |
| `hammer`, `pull` | `semis` (the interval from the note before) | `h` or `p` before the number |

Related fields on a note: `picked` (false: the fretting hand alone sounded it), `hidden` (true: a piece of another note's gesture, for example the higher part of a bend; keep it in the list but do not draw it as a note), `midiHeard` (for a bent note, the pitch the sound model locked on to part-way up; `midi` is then the pitch the bend started from, which is where the finger sits). A slide or hammer-on is attached to the note it arrives at.

Still **not** in version 1 and not to be offered as found: harmonics, trills (the person sets these by hand), palm muting, tapping, rhythm (note lengths in beats) and time signatures. Notes the sound model could not hear (very fast or very quiet runs) are missing; the person adds them by hand.

`tab::toJson(result)` gives this as JSON text: `{"format":1,"fps":..,"width":..,"height":..,"frames":..,"framesTracked":..,"notes":[{"start":..,"end":..,"midi":..,"string":..,"fret":..,"decided":true,"finger":..,"fingerSure":true,"strength":..,"score":..,"margin":..,"fromCamera":true,"hidden":false,"picked":true,"midiHeard":-1,"tech":[{"type":"bend","semis":2,"release":true,"riseSeconds":0.21}]}, ...]}`. Read it back with `juce::JSON::parse`.

## Where a take's tab and edits are saved (recommended)

Beside the existing prototype's folder, one folder per take: `%USERPROFILE%\AmpSim\TabWork\<take name>\` (the take is `AmpSim\Recordings\<take name>.mp4`). In it:

- `neck.json`: the taps (`pts`, `refTime`, `fanFret`). Written when the person finishes the neck step.
- `tab.json`: the engine's result, exactly `toJson`. **Disposable**: the engine may overwrite it on a re-run.
- `edits.json`: **the person's work; the engine never writes it and nothing may overwrite or delete it** (back it up before any re-run, as the prototype's `scripts/answers.py` does). A list of `{ "start": <time of the note it applies to>, "string":.., "fret":.., "finger":.., "confirmed": true|false, "removed": false }` for notes changed, confirmed or removed, plus `{ "added": true, "start":.., "end":.., "midi":.., "string":.., "fret":.. }` for notes the person added. Apply them on top of `tab.json` when showing, matching a note by `start` within 30 ms (after a re-run, edits whose note moved more than that are shown as "please check", never dropped silently).

The prototype's viewer already uses this idea (`corrections.json`, `extra_notes.json`); its takes are not converted automatically.

## Licence notices to ship

The program must carry these notices (all permissive; files are in the repo or the unpacked libraries):

| What | Licence | Where the text is |
|---|---|---|
| Basic Pitch model (Spotify) | Apache-2.0 | `Source/Tab/models/BASIC_PITCH_LICENSE.txt`, `BASIC_PITCH_NOTICE.txt` |
| MediaPipe hand models (Google), converted to ONNX | Apache-2.0 | `Source/Tab/models/MEDIAPIPE_LICENSE.txt`, `MEDIAPIPE_NOTICE.txt` |
| ONNX Runtime (Microsoft), `onnxruntime.dll` | MIT | `third_party/onnxruntime/LICENSE` and `ThirdPartyNotices.txt` (the dll bundles other notices; ship `ThirdPartyNotices.txt` whole) |
| OpenCV 5.1.0 (linked statically) | Apache-2.0 | `LICENSE` at the top of the OpenCV source (`third_party/opencv/opencv-5.1.0/LICENSE`) |

Put them in the About page or a `licenses` folder next to the program. The app itself is AGPLv3 (`LICENSE`).

## How it was checked

`tests/tab/` has the checks (build with `cmake -S tests/tab -B build-tab`): note finding against the prototype (333 of 333 notes), hand finder, fusion (strings and frets), techniques (`tech_check`: all 362 notes of six takes match the prototype in hidden flag, picked flag, pitch and marks; a vibrato rate can differ by 0.1 Hz), neck tracking, the full chain, and `tab_engine_check` which runs the single call above on a real take and also tests progress, cancel and the error message. Strings and frets match the Python prototype's v6 on every note of the takes tried; finger numbers differ only where the prototype read the hand back to front (see `docs/tab-in-app-plan.md`).
