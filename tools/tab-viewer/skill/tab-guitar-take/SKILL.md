---
name: tab-guitar-take
description: Tab a recorded guitar take on Scott's PC (notes, strings, frets, fingers, techniques from the sound plus the camera), open it in the tab viewer, score a method version against Scott's corrected takes, and test a change fairly without losing Scott's answers. Use for "tab my newest take", "score v6", "test this change on the takes", "line up the neck", "is this version better".
---

# Tab a guitar take (shred-meOff, this PC)

Everything here runs locally. **Recordings and anything made from them never leave the PC**: no uploads, nothing from a take in the public repo, only tab text/numbers may be quoted in chat. Scott plays a fanned-fret (multiscale) Strandberg, right-handed, standard tuning, one note at a time.

## Where things are

| What | Where |
|---|---|
| Tool folder (the "tab branch", worktree) | `C:\source\github\swedish-meOff-tab\tools\tab-viewer` (branch `tab-transcribe`; run every command below from this folder) |
| Python (has OpenCV, MediaPipe, Basic Pitch, librosa) | `.venv\Scripts\python.exe` in that folder. If missing: `powershell -ExecutionPolicy Bypass -File setup.ps1` (one time, ~830 MB) |
| Takes | `C:\Users\scott\AmpSim\Recordings\shred-meOff YYYY-MM-DD HH-MM-SS.mp4`, with `... (clean guitar).wav` (raw guitar, sample-aligned) and `.wav` (amp sound) next to it |
| Per-take work folder | `C:\Users\scott\AmpSim\TabWork\<take name without extension>\` (never in a repo) |
| Viewer pages | `http://localhost:8765` is **Scott's own viewer on take 19-03-26: never stop or restart it**. Use another port (8766 and up) for anything of yours. 8767 = gate take 21-14-10 (Scott may be working in it) |
| Method versions (git tags) | `tab-method-v1` … `tab-method-v6`. **v6 = 8c23cd0, the current frozen method.** A frozen tag is never moved; new work is added on top and reported separately |
| Engine port to C++ (the app's own version) | branch `tab-engine`, worktree `C:\source\github\swedish-meOff-engine`, `Source\Tab\`; the viewer stays the reference it is checked against |
| Plan | `docs\tab-in-app-plan.md` |

Rules that never bend: **don't turn on the cameras; don't close or relaunch Scott's running shred-meOff app; don't process takes nobody OK'd; stop only processes you started** (find them by their command line, e.g. `--port 8767`, never by name alone); no pull requests; Scott's finished work goes straight to master.

## 1. Tab a take

1. **Find it.** "Newest take" = newest `.mp4` in `C:\Users\scott\AmpSim\Recordings` whose name has no `(louder)`; check that the `(clean guitar).wav` exists. Check size/rate: `ffprobe -v error -select_streams v:0 -show_entries stream=width,height,r_frame_rate,nb_frames,duration -of default=nw=1 "<take>.mp4"` (recent takes: 1920x1080, 60 fps).
2. **Choose the method.** Default: the frozen current tag. For a fair test on a new take use the tag unchanged (`git describe --tags --exact-match` in the tab worktree must print a method tag, or check `git diff tab-method-v6 -- vt` is empty). To run an older version: `git worktree add ..\swedish-meOff-tab-vN tab-method-vN`, install nothing, point its `tabviewer.py` at this folder's `.venv` python.
3. **Start the viewer for the take** (in the background, one process per take; wait until it prints nothing more or `api/state` says stage `mark`):
   `.venv\Scripts\python.exe tabviewer.py --video "<take>.mp4" --clean "<take> (clean guitar).wav" --port 8767 --no-browser`
   (`--work <folder>` overrides the work folder; `--lag 0.05` is the picture-behind-sound lag in seconds.) Sound analysis (~1 s in C++, ~4 s in Python) and hand finding run first. Check state any time: `curl localhost:8767/api/state` → `status.stage` (`mark` waiting for the neck, then tracking, then `done`).
4. **Line up the neck** (the step done by eye; see the section below). Post the points; the viewer then tracks the neck frame by frame (~100 s for 38 s of 1080p60) and fuses fingers.
5. **Check the fret lines.** Look at the viewer with "show frets" on, or `neck_tools.py draw`. The green/amber lines must lie on the real fret wires from the nut to about fret 22 across the whole width, on several frames (scrub video). Also confirm `status.text` says "followed in N of N frames".
6. **Save the untouched output before anyone opens or edits it:**
   `.venv\Scripts\python.exe scripts\save_untouched.py "<work folder>" v6 8767`
   → `*_untouched_v6.json`, `state_untouched_v6.json`, `tab_untouched_v6.txt` (refuses to overwrite).
7. **Put doubtful notes on the "Please check" list**: write `<work folder>\checklist.json` (the page reads it on refresh). A list of items: `{"id":"c1","kind":"note","t":4.12,"start":4.124,"base":"{}","text":"..."}` for notes the camera was unsure of (`decided` false in `state_untouched`), clearly odd ones (e.g. fret 19 with no finger), and `{"id":"c9","kind":"listen","t":3.4,"text":"Listen for a missing note ..."}` for long gaps. `start` is the note's start time as in `notes`; `base` must be `"{}"` for an unanswered note. Item status (right / fixed / nothing / added) is derived by the viewer from Scott's answers.
8. **Report**: video size, how much of the hand was lost (frames with no hand in `hands.json`), number of camera-sure notes vs guesses, anything clearly broken, the viewer address. Do not tune on a take that is the gate/test take.

### The neck step, for a session that has never seen it

The viewer needs 8 pixel points on one clear frame (neck visible, hand away from the nut and fret 12 if possible), in the video's pixel coordinates (1920x1080 frame):
1. nut, bass (low E) edge; 2. nut, treble edge; 3. 12th-fret wire, bass edge; 4. 12th-fret wire, treble edge (the 12th fret has the double inlay dots);
5. 6. the low E and high e string where they cross the 12th fret wire (or 10% and 90% across the 12th fret line);
7. 8. fan fret: the wire of fret 2 at the bass and treble edge (`"fan_fret": 2`) — it fixes how each edge is foreshortened. Scott's fanned guitar has parallel frets near the 7th–8th fret and fans out both ways.

Workflow: `scripts\neck_tools.py frame "<take>.mp4" 4 f.png` then read the picture; `crop f.png x0 y0 x1 y1 2 c.png` gives zoomed crops with a pixel grid every 50 px so you can read exact positions of the nut, fret 12 and fret 2 wires (do this for the headstock end and the body end). Write `pts.json` with the first four taps, then `autofit f.png pts.json` fits the fan from the real wires and writes `pts_8.json` with all 8 points (it prints the match score: at least ~1.5x better than "no fan", else don't trust it and tap the fan fret by hand). `draw f.png pts_8.json d.png` draws fret 0–22 and the strings; look at it zoomed. `post 8767 pts_8.json` sends the points. Measured: four taps + automatic fan fit lands within ~0.4–3 px of hand-marked fan wires on all four fanned takes (1280x720 and 1920x1080); it **failed on take 15-24-56 (720p, frets only ~25 px apart)**. The camera moves between takes, so each take needs its own points (the earlier take's points are not valid).

## 2. Look after Scott's answers (do this before every re-run)

Scott's answers live in the work folder: `corrections.json` (keyed by note start `"4.124"`: string, fret, finger, tech, hidden, `ok` = pressed Right), `extra_notes.json` (notes he added), `checklist.json`.
- Before ANY re-run/reload with a changed method: `.venv\Scripts\python.exe scripts\answers.py backup "<work folder>" before_<what>`
- After: `.venv\Scripts\python.exe scripts\answers.py verify "<work folder>" "<the backup corrections file>"` — must say nothing lost or altered.
- Never edit `corrections.json` by hand while a viewer for that take is running (it rewrites the file from memory). To change an answer use the viewer or `POST /api/correct` `{"start":7.063,"string":2,"fret":6,"tech":[{"type":"slide","semis":1}]}` (also `ok`, `finger`, `hidden`, `clear`).
- Before relaunching or "Rerun", save Scott's work and tell Scott; don't restart a viewer he is working in. Page changes (static/index.html) are served from disk: a browser refresh is enough, no restart.
- An unchanged note counts as right only for what Scott actually reviewed (`review` = `confirmed` or `edited` in `/api/state`; "" = only seen). Keep those apart in every score.

## 3. Score a version, and test a change fairly

`.venv\Scripts\python.exe scripts\score_version.py "<work folder>" --truth <state file saved after Scott reviewed the take> [--result result_untouched_v6.json --tech tech_untouched_v6.json] [--limit 25]`
Prints missed/extra notes, position right for camera-sure vs guesses, each split into *checked* (confirmed/edited) and *only seen*, fingers, techniques, false bends, and every mismatch. Save a truth state first: `curl localhost:<port>/api/state > <work>\state_final_<timestamp>.json` (after backing up answers).

Fair-test rules:
1. **Freeze first.** Tag the method (`git tag tab-method-vN <commit>`); the code under test never changes during the test.
2. **Never tune on the test take.** A new take is the test; takes Scott already corrected are tuned on, so their scores are optimistic — say so.
3. Report checked and only-seen separately; "left alone" is not "confirmed".
4. Compare against the previous version on the same take with the same truth, and show what each change fixed and broke (false bends, extra notes).
5. Fix things additively (a new tag), keep the old tag and its outputs, never rewrite history of a method.
Past results for orientation: gate take 21-14-10 with v6 (untouched): 52 of 52 camera-sure notes right (51 only seen, 1 confirmed), 13 of 14 reviewed guesses right in position, 2 technique errors (7.06 slide called vibrato, 9.43 slide that isn't there).

## Known weak spots (v6)

Harmonics, vibrato and trills are mostly not detected (Scott sets them in the viewer); slide size can be off; a hard-picked open low E reads sharp (F) with a false hammer; positions are ambiguous when the hand covers the board; hand cropping constants are tuned for 720p; "camera-sure" positions can still be wrong near frets 13+; the Please-check list is written by hand per take; a moved camera or guitar needs a new neck lineup. Second-finder tests: other note finders (video-to-guitar-tab, Guitar Clip to Tab) were worse or licence-blocked; their ideas, not code, are in v6.

## Engine port (if asked to compare with the app's C++ version)

`C:\source\github\swedish-meOff-engine\build-tab\Release\notes_check.exe Source\Tab\models\basic_pitch.onnx C:\Users\scott\AmpSim\TabWork\_engine_ref <take ids...>` compares the C++ note finder with the Python on saved dumps (`_engine_ref`, made by the Python reference). Build: `cmake -S tests\tab -B build-tab` then `cmake --build build-tab --config Release`. Needs `third_party\onnxruntime` (see `third_party\DEPENDENCIES.md`, not in git).
