shred-meOff 0.6.0 for Windows (64-bit)
======================================

A two-channel guitar amp (or Neural Amp Modeler profiles) with twenty pedals, a
cabinet that loads your own impulse responses, EQ, tuner, metronome, play-along
practice, a four-track recorder with drums and keys, and a take recorder (sound,
or webcam video with the amp as the soundtrack, up to 1080p at 60 frames a
second).  https://shred.meoff.dev

WHAT IS IN THIS ZIP
  shred-meOff.exe            the standalone app. Run it from anywhere.
  shred-meOff.vst3\          the VST3 plugin, for your DAW.
  LICENSE                    GNU Affero General Public License, version 3
  THIRD-PARTY-NOTICES.txt    what it is built with, and their licences

FIRST RUN
  1. Run shred-meOff.exe.
  2. The app starts with its audio input muted, so a live guitar cannot feed
     back. Click "Settings..." on the yellow banner, choose your audio
     interface (an ASIO driver gives the lowest latency) and untick
     "Mute audio input".
  3. Play. The built-in cabinet is loaded, so no extra files are needed.

THE WINDOWS WARNING
  This build is not code-signed. Windows SmartScreen may say it "prevented an
  unrecognized app from starting". Choose "More info", then "Run anyway".
  The source code is public, and the SHA-256 of this zip is on the download
  page, so you can check what you have.

VST3
  Copy the shred-meOff.vst3 folder to C:\Program Files\Common Files\VST3 and
  rescan plugins in your DAW.

YOUR FILES
  The app keeps presets, impulse responses, recordings and the recorder's mixes
  in an "AmpSim" folder in your user folder (C:\Users\<you>\AmpSim). Put impulse response files
  (WAV, AIFF, FLAC, Ogg, Opus, MP3, WMA) in its IRs folder (made the first time you open the Cab page). No impulse
  responses are included. Every recording also keeps the raw guitar, before the
  amp, as a separate "(clean guitar)" WAV next to the take. To remove everything, delete the app files and that
  folder; settings and any NAM profiles are in %APPDATA%\shred-meOff.

NAM PROFILES
  No profiles are included. Load a .nam file from the amp page, or use Browse
  TONE3000: your web browser opens TONE3000's site, you sign in there and pick a
  tone, and the app downloads the model you choose. That is the only time the
  app connects to the internet.

SOURCE
  https://github.com/bronder/swedish-meOff
