# The Tab page (in the app)

Built only with `-DSHRED_TAB_ENGINE=ON` (see `docs/tab-engine-interface.md`). The bottom Tools bar then has a **Tab** button after Metronome.

**Files.** `Source/UI/TabPage.*` (the page), `Source/UI/TabVideo.*` (video shown on request, on a thread of its own), `Source/Tab/TabJob.*` (the engine on a worker thread, below-normal priority, one job at a time), `Source/TakePlayer.h` (plays the take, or a test note, into the amp's output after the recording has taken its samples, so it is never in a take).

**Per take**, in `AmpSim/TabWork/<take>/`: `neck.json` (the four taps), `tab.json` (engine result, replaced on every run), `edits.json` (the person's fixes: never replaced by a run, copied to `edits.backup-<time>.json` before each run, matched to notes by start time within 30 ms; a fix whose note moved shows under *Please check* as "an earlier fix of yours").

**What the person can do.** Pick a take (newest first, a tick marks tabbed ones); *Mark the neck* (four taps on a still, gold fret lines and red string lines drawn so the fit can be checked); *Tab it* (progress, Cancel; refused while recording, and stopped if a recording starts); play with the tab moving under a fixed playhead (0.5x, 0.75x play like a slowed tape, pitch drops); click a note to select it, then change string, fret or finger, hear it, remove it (and bring it back) or undo the change; *Add a note here* at the current time; work down *Please check* (Fix goes to the note, Right confirms it); *Save tab (.txt)* writes `<take> (tab).txt` next to the take. The wheel over the tab zooms it. Bends, vibrato, slides, hammer-ons and pull-offs from the engine are written in the cell text (`12bfullr`, `h9`, `13\10`).

**Licences.** The build puts `models/` and `licenses/` (the Basic Pitch, MediaPipe, ONNX Runtime and OpenCV notices) next to the program; the page's *Licences* button opens that folder.

**Tests.** `tests/ui_snapshot` with `-DSHRED_TAB_ENGINE=ON` runs the page end to end on copies of a take (`SHRED_TAB_SHOT`, `SHRED_TAB_META`, `SHRED_TAB_RECORDINGS`, `SHRED_TAB_WORK`, `SHRED_TAB_MODELS`; `SHRED_TAB_HIDE_PICTURE=1` keeps the camera picture out of the screenshots): mark, tab, fix, re-run, text, and that the amp's blocks are never late meanwhile. `tests/juce_layer_check` covers the take player.
