# Tab viewer (prototype, outside the app)

Plays a take's video with guitar tab in time and lets you fix any note's string and fret.
The sound (the take's "(clean guitar)" WAV) gives pitch and timing; the camera shows which string and fret.

One-time: `powershell -ExecutionPolicy Bypass -File setup.ps1`
Each time: `powershell -ExecutionPolicy Bypass -File run-tab-viewer.ps1`  (newest take, or `-Video path`)

Everything runs on this PC; the page is served from 127.0.0.1. Per-take files (notes, hands, your marks and corrections)
are kept in `%USERPROFILE%\AmpSim\TabWork\<take name>\`, never in this repo.

First use on a take: press "Mark the neck", scrub to a moment where the neck is clear, and click 6 points.
