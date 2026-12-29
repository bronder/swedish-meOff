# Microsoft Store listing draft (shred-meOff)

Name: shred-meOff (version 0.5.0)
Category: Music (or Photo & video if Music is refused for a recorder); Free

Short description (under 100 chars):
A guitar amp with ASIO support, pedals, your own cabinet IRs, a tuner, metronome and recorder.

Description:
shred-meOff is a guitar amp for your PC, with ASIO support for low-latency playing through your audio interface. Play through a two-channel amp and a row of pedals,
load your own cabinet impulse responses, and record yourself in sound or with your webcam.

- ASIO driver support: pick your interface's ASIO driver in the app's audio settings
- Two amp channels with pedals, EQ and a doubler
- Cabinet section that loads your own impulse response files (a built-in cabinet is included)
- Tuner, metronome and a recorder with a four-click count-in
- Records audio, or webcam video up to 1080p at 60 frames a second, with the amp as the soundtrack
- Your presets, IRs and recordings live in the AmpSim folder in your home folder

Open source (GNU AGPL v3): https://github.com/bronder/swedish-meOff
Website: https://shred.meoff.dev

ASIO is a trademark and software of Steinberg Media Technologies GmbH.

Notes for certification:
- Full-trust desktop app; it needs the microphone/audio input and optionally the webcam.
- Needs an audio input to be useful; the app starts with input muted until you enable it in Settings.
- No account, no network use, no collected data. A privacy policy URL is required for Win32 apps (policy 10.5.1).
- Cabinet IRs are the user's own; none ship in the package.

Screenshots: out/store-screenshots/ (amp, cab, drive, delay, tuner pages, drawn by tests/ui_snapshot with no camera and no personal files; shred-meOff-record.png (Video + audio mode) and shred-meOff-metronome.png (running) were added later; the Record shot has its folder path replaced by C:\Users\you\AmpSim\Recordings).

License terms (Partner Center "License terms" field):
Without our own terms the Store's Standard Application License Terms apply, which forbid reverse engineering and
extra copies and contradict the AGPL. So set custom terms: "shred-meOff is free software under the GNU Affero
General Public License, version 3. The licence text and the complete source code are at
https://github.com/bronder/swedish-meOff (LICENSE). Third-party notices: THIRD-PARTY-NOTICES.txt in the app."
(Microsoft requires a custom licence to be no more restrictive than the Microsoft Usage Rules; the AGPL is not.)

Privacy policy facts (for the website page): no network connections, no account, no telemetry; audio input is
used only to play through the amp; the webcam only in Video + audio mode, where the page shows a live camera preview before recording starts, and the picture is only written to a video file when a take is recorded; everything stays on the PC in the
AmpSim folder of the user's home folder, which uninstalling does not delete.

Search keywords (as submitted, ASIO included): see the Partner Center submission; wording was set there.
