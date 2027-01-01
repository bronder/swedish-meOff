# Recorder sounds

The recorder's backing drums and keys play these recordings (everything in this folder is built into the program by `cmake/FoundryArt.cmake`; `sounds.json` lists what is what). The organ and the pad are synthesised in code.

| Instrument | Recorded by | Licence | Source |
| --- | --- | --- | --- |
| Drums (kick, snare, hi-hats, toms, ride, crash) | Scott McLean, Tod Stillwell and Suleiman Ali: **SM Drums** | Public domain | https://github.com/sfzinstruments/SMDrums |
| Piano (a Steinway grand, mezzo-piano layer) | Akai, released into the public domain: **Splendid Grand Piano** (fixed and mapped by kinwie) | Public domain | https://github.com/sfzinstruments/SplendidGrandPiano |
| Electric piano (Wurlitzer EP200, soft and medium layers) | Greg Sullivan: **Greg Sullivan E-Pianos** (mapped by kinwie) | Creative Commons Attribution 3.0 Unported (credit Greg Sullivan, http://www.sullivang.net/) | https://github.com/sfzinstruments/GregSullivan.E-Pianos |

Only a few recordings of each are kept (a hit or a note every few semitones, two or three velocity layers, trimmed and faded at the end, 16-bit FLAC), so the program stays small; the others are played by changing the pitch of the nearest one. `tools/recorder_sounds/build_sounds.py` makes this folder from the originals (`fetch_keys.py` and `fetch_drums.py` downloads the files it needs), giving every instrument a gain that brings it to a common loudness.

Every source above allows redistribution with this program (AGPL-3.0, and the Microsoft Store): the public domain ones without conditions, the Greg Sullivan one as long as he is credited, which this file and the program's README do.
