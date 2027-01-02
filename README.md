# shred-meOff

A two-channel guitar amp that builds as a standalone app and as a VST3 from
one set of sources. It was called AmpSim at first: the build target, the CMake
project and the `AmpSim` folder in your home folder (presets, IRs, recordings,
window size) keep that name so nothing already saved is lost. The VST3 keeps its
manufacturer and plugin codes, so sessions saved by a host still find it.
The app's own settings (audio device, last-used state) live in
`%APPDATA%\shred-meOff\shred-meOff.settings`; copy the file from
`%APPDATA%\AmpSim\AmpSim.settings` if you are moving from an older build.

## Controls

The window shows the signal chain as a strip of blocks across the top, in two rows that follow the signal: the top row, **Before the amp**, is the
input and the blocks up to and including the amp (today **Gate, Comp, Boost, Drive, Amp**), and the bottom row, **After the amp**, the blocks after it
(**Cab, EQ, Trem, Delay, Reverb**) and the output. The signal runs left to right along the top, wraps round the right-hand end and carries on left to right along the bottom. Click a
block to open its page. Click the light on a block to switch it on or off. Drag an
effect to move it, within a row or across the amp (drop it in the other row and it moves to the other side of the amp); the amp and the cabinet stay where they are
(the cabinet is always after the amp). The window can be resized (the shape stays 1200 x 1006;
the size is remembered in `AmpSim/window.txt`; a window saved by an older build keeps its width and is just a little taller), and the **In** and **Out** knobs in the top
bar trim the level going in and out, with a level ladder each. A small **clip lamp** sits at the end of each ladder and glows red for 3 seconds after a clip: the Input one when the guitar reaches the top of the scale as it comes in (-0.1 dBFS or more, measured before the Input knob, so it is your interface clipping and no knob here can cure it: turn the interface's gain down), the Output one when the finished output reaches full scale (a recording would clip; the Limiter keeps it from lighting). **Set level** (beside the In knob) does the In knob for you: press it, play your loudest chord or hardest notes for five seconds (the bar counts down), and the In knob is set
so the loudest peak of the raw guitar lands at -8 dBFS, which is where a real dry take peaks when the factory presets were balanced on it. It listens before the In knob, so where the knob was
does not matter, and it says what it heard ("Peak -12.0 dB: Input set to 4.0 dB"). Under -60 dB it decides there is no guitar and leaves the knob alone; it stops at the knob's own +18 or -18 dB and says so. **Cancel** stops it. It sets the knob once and then gets out of the way; nothing is added to the sound.

The bar under the presets has **Record**, **Tuner** (mutes the output while open) and **Metronome**.
The **Whole rig** preset list ends with twenty **Factory** presets (under their own heading): Clean Shimmer, Warm Blues, Edge Of Breakup, Tight Rhythm, Singing Lead, Creamy Solo,
Wall Of Gain, Open Space and Surf Tremolo, then seven that show the newer pedals: Cocked Wah, Ducked Echo Lead (Delay Duck and a Reverb Pre-delay), Octave Fuzz, Twin Harmony, Chorus Clean, Jade Crunch and Bloom Pad (shimmer), then four for the newest controls: Bowed Lead (the Sustainer with Swell), Twin Strum (the Harmonizer with Chords up, in A minor), Auto Pan Clean (Tremolo Pan at 10) and Wide Chorus (Chorus Width at 10). They are starting points aimed at sustain, a clear pick attack and smooth mids without a thin or fizzy top, and they are level-matched to each other
(on a real dry take the first nine sit within 3.4 dB of each other and the eleven newer ones within 0.2 dB of -29.5 dB). They use the built-in cabinet and the default order of the blocks, switch off everything they do not use, and leave your Input and Output levels and the
metronome alone. They cannot be deleted; tweak one and the list reads "(edited)"; **Save** under any name makes a preset of your own (a name the same as a factory one is just yours). Undo takes a load back.

**Fav** marks the selected preset (yours or a factory one) as a favourite: it is listed again at the top of the list under **Favourites**, and the **<** and **>** buttons beside the list step to the previous and next preset, round the end of the list. Once you have marked any rig favourites, the arrows (and MIDI control change 44 and 45) step through those only, in list order, so a live set is a handful of presets and one foot. With nothing loaded yet, **>** goes to the first and **<** to the last. Every preset bar has them (each pedal's page steps through that pedal's own presets); the favourites are kept in `AmpSim\Presets\favourites.txt`, not in a rig, and a name with no preset behind it is ignored.

The bottom bar also has a **Limiter** switch (off unless you turn it on; it keeps its setting when you load a preset, like the levels): a safety limiter on the finished output, after the Output level, so a hot Output knob or a loud chord into a recording is held at -1 dBFS (nothing louder gets through) and anything quieter is not touched at all, bit for bit. It has no look-ahead, so no latency and a take lines up with one made without it; when a peak would go over, the gain drops at once by exactly what it takes and comes back over about 120 ms, both sides together. What you record is what you hear, so a take has it too. It is a seat belt, not a mastering limiter: a peak far over the ceiling is turned down in a single sample, so the fix for a rig that is too loud is still the Output knob. Off, it is not in the path. A light beside the switch shows what it is doing: an empty ring while it is on with nothing to do, and a red dot with how far it turned the peak down ("-3.2 dB", the most in the last 0.4 s) while it is limiting, so you can see a hot Output knob without a recording. The bottom bar shows a **CPU** readout beside the tool buttons: the share of each audio block's time the processor spends on it (quick to rise, about a second to fall). Cream is comfortable, amber from 60%, red from 85%, where the sound can start to crackle (switch a pedal off, or raise the audio buffer). The **Chorus**, **Flanger** and **Phaser** each have a **Width** knob under More controls: how far the right side's sweep runs behind the left's (0 = together, so no width; 5 = a quarter of a cycle, which is how they always sounded and is the default, checked bit for bit; 10 = half a cycle, opposite; the knob reads in degrees, 0 to 180). It is smoothed over 50 ms, so turning it while you play makes no click. Clicking a **preset list** (on the rig bar or on any pedal's page) opens a search box with the list under it, in place of a plain menu: type part of a name (several words work, in any order and any case) and the list narrows to the matches with their Favourites, Yours and Factory headings; the first match is selected, Up and Down move, Enter or a click loads it, Escape closes. With nothing typed it opens on the preset that is loaded. Press **T** anywhere in the window to tap the tempo (four taps or so; the Metronome and the Delay follow, as for MIDI control change 31; the taps are forgotten after two seconds of quiet, and it does nothing while you are typing in a box).

Next to it (after the limiter's light) is a **Mono** switch (off unless you turn it on; it keeps its setting when you load a preset, like the levels): both outputs play the average of left and right, for a single speaker, a PA or a phone. It sits after the Output level and before the limiter, so it is heard in recordings too, it glides in over 20 ms so the switch does not click, and with it off nothing runs. It has no MIDI control.

At the right end of the same bar are **Undo** and **Redo** (also Ctrl+Z and Ctrl+Y, or Ctrl+Shift+Z). Undo steps back through
what you changed in the rig: knobs, switches, the order of the blocks, the cabinet files (the last 200 changes; a knob you keep turning is one step, and a preset load is one step).
It leaves the metronome and the other tools alone. The history is kept while the app or plugin is open, not saved with a session.
**Record** opens a recording window with its own Record / Stop button, a level meter, and the time and size of the take.
It starts straight away, after a 3-second countdown, or after a 4-beat count-in (clicks at the metronome's tempo, which you
can type, nudge or tap there; the take starts on the beat after the fourth click, to the sample, and the clicks are not
recorded). It records the mixed output to a 24-bit WAV in `AmpSim/Recordings`, or with **Video + audio** the webcam to an
MP4 (H.264 and AAC, through Windows' own encoders) with the amp's sound, not the camera's microphone, as the soundtrack.
The two are tied to the same sample clock; a Sync control nudges the picture against the sound. The camera is open only
while the recording window is showing it, and the take's WAV is kept next to the MP4.
Every take, audio or video, also keeps the raw guitar (before the input level, effects and amp) as `<take> (clean guitar).wav`: mono, 24-bit,
starting and ending on the same samples as the take. Normalizing leaves it alone. The window's choices are in `AmpSim/record.txt`.
Video + audio works like a small OBS: **Add camera** puts another camera on the canvas as a small picture; drag a picture to move it,
drag a corner to resize it, **Forward** and **Back** change which is in front, **Remove** takes it off. The take is one MP4 that looks like
the canvas, and the arrangement is remembered. The selected picture is the one the camera choice, Pan, Tilt and Zoom act on.
A camera that offers them gets **Pan**, **Tilt** and **Zoom** sliders and a **Centre** button under the picture (only the axes it reports; the
two cameras are told apart by their place in the list, so identical names are fine).
At the bottom, the left preset group saves and loads the page's block, the right one the whole
rig, as files in `AmpSim/Presets`.

- **Amp** has **Channel 1 (clean)** and **Channel 2 (gain)**, each with its own **Gain**
  and **Volume**, and shared **Bass**, **Mid**, **Treble** and **Presence** (5 is flat).
- **Gate** (noise gate) sits first, before everything else, so the hiss and hum in front of a high-gain amp are not turned up. **Hold** (under MORE CONTROLS, 0 to 10, starts at 5) is how long it stays open after you go quiet before it starts to close: 10 ms at 0, 40 ms at 5 (as it always was), 160 ms at 10, each step 1.15 times the last. A longer hold keeps a note that rings down near the threshold from being chopped; a shorter one shuts the door faster between fast palm-muted chugs.
  **Threshold** is how loud a note must be to open it (-100 dB to 0 dB, 1 dB to a step, starts at -59 dB; the page draws the last few seconds of your level with the line
  where it opens, so set it just above the hiss between notes). **Set threshold** (under MORE CONTROLS on the Gate page) does that for you: mute the strings, press it, and for two
  seconds it listens to what reaches the chain after the Input level, then puts Threshold 6 dB above the loudest hiss or hum it heard (rounded up to a whole dB); the words under the button
  say what it heard and set. If it heard playing (louder than -40 dB) or nothing at all, it says so and leaves Threshold alone, and pressing it again while it listens cancels. It
  measures at the front of the chain, so it is right where the Gate sits first (the default order). **Release** is how slowly it fades shut once a note has died away
  (30 ms to 1.2 s for 60 dB), and **Depth** is how far down it goes (12 dB to silence). It opens in about half a millisecond, so the
  pick is kept, it shuts only after the level has stayed 6 dB under the threshold for 40 ms (a note dying near the threshold does not
  flutter), and it adds no latency. Drag it anywhere in the chain; after the amp it listens to both sides together. Starts off.
- **Trem** (tremolo) sits after the EQ and before the delay, so the repeats are tremolo'd too (drag it anywhere). **Rate** runs 0.4 to 14 Hz,
  **Depth** is how far the level falls (0 not at all, 10 to silence) and **Shape** goes from a sine through a triangle to a soft square (the corners are
  rounded over a few milliseconds, so even the square does not click). The top of the wave is always full level, so it never makes the guitar louder:
  depth only takes level away. **Tempo** makes one cycle one note (1/2, 1/4, dotted 1/8, 1/8, 1/8 triplet or 1/16) at the Metronome page's tempo, or at your
  DAW's tempo with **Host** (plugin only; with no host tempo it uses the Metronome's); the Rate knob steps aside while Tempo is on. It starts at the top of
  the wave when you switch it on, runs free (it does not lock to the DAW's bar position), adds no latency and starts off. The page draws two cycles of the wave
  as you have set it, with a dot where it is now. **Pan** (under More controls, 0 = off) is an auto-pan: the right side's wave runs behind the left by up to half a cycle, so at 10 (with a sine) the two sides are opposite, left plus right stays at full level, and at Depth 10 each side goes from silent to full while the other does the reverse; at 5 the sides are a quarter cycle apart. It does nothing to a one-channel signal, and at 0 the sound is bit-for-bit what it was. The page draws the right side as a second, blue line.
- **Jade, Lemon, Gilt, Gnaw** are four more drive pedals next to Drive (which is unchanged). Each is modelled on how a well-known kind of circuit works, and each starts
  off the board: add one with the + button on the Pre-Effects tab. **Jade** is a mid-hump overdrive (a 720 Hz highpass in the gain leg, diodes in the feedback, a 723 Hz lowpass, then a
  tone shelf); **Lemon** is a bare two-knob op-amp overdrive (gain 2x to 100x, silicon diodes to ground); **Gilt** keeps the clean signal in the mix while a germanium-style gain
  path is added (4.6x to 25.8x), with a treble control; **Gnaw** is a hard-clipping distortion with a slow op-amp (up to 67 dB of gain, a gain-bandwidth limit and a slew limit,
  a filter control from 32 kHz down to 475 Hz). The top of each class in `Source/dsp/fx/Pedals.h` says which numbers come from published analyses and which were set by ear.
  Level 5 is matched (a guitar-level signal comes out about as loud at every setting of the main knob); MIDI control changes 34 to 37 switch them. `tests/pedal_match.cpp` measures the
  level tables and `tools/pedal_clips` renders level-matched listening clips from a dry recording.
- **Fuzz, Octave, Harmonizer** are three more pedals, off and off the board until you add them (the + button: Fuzz under Drive, the other two under Pitch). **Fuzz** is a
  two-transistor fuzz (Fuzz, Tone, Level; level matched like the drives). **Octave** is a filter bank: about forty narrow filters split what you play and each piece is played at half or double its frequency,
  so there is no pitch tracking, chords come out as chords, and it has about 2 ms of delay (the dry signal is held back to match). **Harmonizer** adds a second voice in the key and scale you pick, at the interval you pick (3rd, 4th, 5th, 6th or octave, up or
  down), for twin-guitar leads. It tracks the pitch of the note you play and re-sings it at the right scale step, so it needs a single note at a time and it is silent on chords, unless you turn up **Chords** (under More controls, 0 = off): then, once it has heard sound louder than -50 dBFS with no single note in it for 60 ms, it moves the whole chord by one fixed interval (the one from the key's root: in A minor a third up is three semitones, an octave 12) with a phase-vocoder pitch shifter that does not listen for a note (each note of a strummed chord lands within about a cent of the right pitch), fades it in over 15 ms and out over 25 ms when a single note comes back, and never uses it while it can hear one note. Chords is the level of that voice (10 is as loud as the single-note harmony); it is 32 ms behind the chord at 44.1 or 48 kHz and a little soft on the attack. At 0 nothing differs from before.
  It takes about 5 ms to lock on a high note and up to about 30 ms on the low E (your own note is never delayed); a bend of up to a tone or so is followed in tune, a bigger step
  counts as a new note; a run of very short notes can get late or missing harmonies. MIDI control changes 38, 39, 40 switch them. `tests/pitch_check.cpp` checks the tuning and
  timing on synthetic notes and `tools/pitch_clips` checks it against, and renders level-matched clips from, a real dry recording (kept out of the repository).
- **Contour** is a seven-band EQ pedal with real sliders on its face (off and off the board until you add it: the + button, under Tone). Its sliders sit at 100, 200, 400 and 800 Hz,
  1.6 and 3.2 kHz as bells and 6.4 kHz as a high shelf, plus a Level slider, each moving plus or minus 15 dB (the centre is flat; with every slider centred it passes the sound through
  unchanged, bit for bit). Those centres and that range are the familiar seven-band guitar EQ pedal's; the bell width (Q 1.2) was set by ear. Unlike the 10-band EQ page it is a
  pedal: drag it anywhere in the chain, before the amp to shape what the amp hears or after the cabinet to shape what comes out. Its page draws the curve the sliders make. MIDI
  control change 41 switches it. `tests/eq7_check.cpp` checks the gains and that the page's curve is the real response.
- **Wah** is a filter pedal (off and off the board until you add it: the + button, under Tone). A narrow, resonant band-pass filter sweeps up and down your sound: **Pedal** is where
  the treadle sits, from heel (0, centre 350 Hz) to toe (10, 2.2 kHz), moving in equal musical steps; **Peak** is how sharp the filter is (Q 2 at 0, a broad quack, to Q 12 at 10, a vocal cry; 5 is
  about Q 4.9); **Auto** lets how hard you pick open the filter by itself, from wherever Pedal sits up toward the toe (a level from -40 to -10 dBFS at the wah's input is the whole
  range; the follower takes about 2 ms to attack and 150 ms to let go; 0 is a plain manual wah and the input level changes nothing, 10 is the whole distance, and at Pedal 10 there is nothing left
  to sweep); **Level** runs -12 to +12 dB, and at 5 the wah comes out about as loud as it went in, wherever the pedal is (within 1 dB on guitar-like noise). A little of the unfiltered low end
  leaks through, as on a real pedal. The pedal can be moved by hand, by an **expression pedal on MIDI control change 11** (0 is heel, 127 is toe, any value; the knob on the page follows it, and the
  last value in a block wins), or by Auto. It works in front of the drives (its default place, after Octave and Harmonizer) or anywhere else you drag it. Switched on it costs no latency; the Pedal, Peak, Auto and
  Level moves are smoothed over 20 ms, so rocking it does not click. The page draws the filter's gain by pitch, with a gold dot where the peak is now (it follows Auto and MIDI), the heel and toe
  faint, and a bar under the curve for how far Auto can open it. Saved with the rig, as a page preset and in the plugin state; starts off, at Pedal 5, Peak 5, Auto 0, Level 5. MIDI control change 42 switches it.
  `tests/wah_check.cpp` checks where the peak sits at 44.1, 48 and 96 kHz, the Q, the loudness over the whole travel, Auto, block-size independence and that the page's curve is the real filter;
  `tools/wah_clips` renders level-matched clips from a real dry recording (kept out of the repository).
- **Sustainer** keeps a note singing as it dies away, without adding gain or grit (off and off the board until you add it: the + button, under Tone). **Sustain** is how hard it holds (0 is a wire, within 0.01 dB; 10 is a 12:1 squeeze that lifts a fading note by up to 30 dB and falls only 5.5 dB where an untouched note at 16 dB a second falls 30 dB); **Tone** is a low-pass on what it adds (2 kHz at 0 to 9 kHz at 10); **Bloom** is how slowly the lift lets go (0.1 s at 0, a plain compressor, to 1.5 s at 10, a slow swell); **Level** is the output, and at 5 the phrase comes out within 1.1 dB of how it went in at every Sustain. The pick still gets through (the first 10 ms of a hard note are about 9 dB above the settled level), hiss is not pumped up (-80 dBFS in comes out near -92), and silence stays silence. **Swell** (under More controls, 0 = off) is a volume swell, as on a slow-gear pedal: each newly picked note (found when its level jumps 4 dB over the recent average) has its start taken away and fades in over 0.05 s (Swell just above 0) to 0.8 s (Swell 10), like a bowed note; a note joined by a hammer-on or slide, a held note and a vibrato wobble are left alone (checked). To catch the pick the audio runs 3 ms behind the detector, so the pedal has 3 ms of delay whatever Swell is (the host is told). The page draws the gain against the level with a live dot. MIDI control change 43 switches it on and off. It costs about 0.3% of one core at 48 kHz.
- **Mod** (chorus, flanger, phaser: one block, picked with the **Mode** box) sits after the tremolo and before the delay (drag it anywhere). One slow sine sweep moves a copy of the sound
  (the right channel's sweep runs a quarter of a cycle behind the left's, so a stereo signal gets width). **Chorus** is the copy delayed 8 to 20 ms, which thickens the note; its **Low cut** (under More controls, 0 to 10, starts at 0 = as it always was, checked bit for bit in all three modes) is a highpass on the copy only, 64 Hz at 1 up to 566 Hz at 10, so the low strings stay solid while the top swirls (the **Flanger** and the **Phaser** have the same Low cut, on their effect only); **Flanger** delays it 0.5 to 5 ms and feeds it back on
  itself (a fixed 50 percent), the jet-like comb; **Phaser** is four all-pass stages sweeping up from 300 Hz (up to 4.5 octaves) with a fixed 40 percent fed back, two moving notches. **Rate** runs 0.1 to 8 Hz, **Depth** is how far it
  sweeps (0 holds it still), **Mix** is how much is added (at 10 it is half dry, half effect, so low notes stay at the same level and the comb or notches do the work; on broadband sound the level falls about
  2 to 3 dB). Mix 0 passes the sound bit for bit; changing the Mode fades from the old effect to the new over 30 ms. No latency, saved with the rig, as a page preset and in the plugin state, starts off and in Chorus.
  The page draws the gain by pitch with the sweep where it is now. **Tempo** (Chorus, Flanger and Phaser each have it, beside **Host** and a **sweep length** box: 2 bars, 1 bar, 1/2, 1/4, dotted 1/8, 1/8) locks the sweep to the Metronome page's tempo (or your DAW's with Host; the Rate knob steps aside): one sweep lasts that length, so at 120 BPM a 1 bar sweep is 0.5 Hz. `tools/sweep_clips` renders clips of each free and tempo-locked.
- **MIDI** (the **MIDI** button in the tools bar) is a fixed map for a footswitch board or a keyboard's buttons, the same in the standalone app (pick the MIDI input in its audio settings) and in a DAW (send a MIDI track to the plugin):
  **control change 20 to 30 and 32 to 43** switches a block on or off on a press (value 64 or more; letting go does nothing): 20 Comp, 21 Boost, 22 Drive, 24 Cabinet, 25 EQ, 26 Delay, 27 Reverb, 28 Gate, 29 Tremolo, 30 Mod
  (23 is the amp, which has no switch), then 32 Chorus, 33 Flanger, 34 Jade, 35 Lemon, 36 Gilt, 37 Gnaw, 38 Fuzz, 39 Octave, 40 Harmonizer, 41 Contour, 42 Wah, 43 Sustainer; **control change 11** is the expression pedal for the Wah's Pedal knob (every value counts, not just a press); **control change 31** taps the tempo (the Metronome's and the Delay's tempo follow the average of the last five taps, 40 to 240 BPM); **control change 44 and 45** step to the next and previous preset (your favourites if you have marked any, else all of them); **control change 46** switches the amp channel (a press goes from Channel 1, clean, to Channel 2, gain, and back), **47** switches the Doubler and **48** the output Limiter, on or off, and **49** flips the whole rig between the **A** and **B** slots on the preset bar (a press, 64 or more, and letting go does nothing for all four; the first flip makes B a copy of A, as the B button does); **program change 0 to 19** loads the factory presets in the order of the list.
  The **MIDI channel** (Any, or 1 to 16) is chosen on the page and saved with the session but never with a rig, a factory preset or an Undo step. Notes and everything else are ignored and the audio is untouched. The page shows the last message and what it did.
  **Learn...** (top of the page) teaches a control on your own device any of 29 jobs (the block switches, the amp channel, the Doubler, the Limiter, the Wah pedal, tap tempo, next and previous preset): pick the job from the searchable list, then move the control; the next control change it sends does that job from then on (a switch needs a press of 64 or more, the pedal any value; only the channel you listen on counts). Teaching a job again releases the earlier number, **Cancel** stops waiting, **Clear mine** forgets everything. What you taught is kept in `shred-meOff/midi-map.txt` in your application data folder (for every copy of the plugin on the computer, not in a rig or a session); the numbers listed above keep working unless you have given that number another job.
  It works with the editor closed. The plugin now declares MIDI input, so a host may show a MIDI input for it.
- **Play along** (the **Play along** button in the tools bar) plays a song or backing track of your own after your sound, so you can practise with it. **Open track...** (or drop a file on the page) takes a WAV, AIFF, FLAC or OGG file of up to 10 minutes; it is read into memory and a picture of it is drawn. **Play** and **|<** start and rewind; a click on the picture moves the play position, and a drag across it picks a passage that **Loop** then repeats (**Whole track** forgets the passage). **-5 s** and **+5 s** skip back and forward (the Left and Right arrow keys do the same, 1 s with Shift; **Space** plays and stops and **Home** goes back to the start of the loop or track; **[** marks the start of the loop at the play position and **]** its end, and switch Loop on, so you can loop a passage while it plays without reaching for the mouse; all while this page is open); inside a loop a skip stays inside it: past the end it goes round to the start of the loop, before the start it stays on the start. **Speed** plays it at 25%, 50%, 60%, 70%, 80%, 90% or 100% of its speed with the pitch unchanged (waveform-matched overlap, so notes do not flutter; at 100% the track is exactly as it was). **Track level** is the track's own volume: the Output knob does not move it, the tuner quiets it, and it is never in a recording, a take, or the amp's sound. The track is not saved with a rig or a session. **Bar counter** (right of the buttons under the picture): set the song's tempo with **-** and **+** (1 BPM a press, 40 to 240, starts at 120) or by tapping **Tap** along with it (two taps or more; it forgets taps after two seconds of quiet), play or pause on the song's first beat and press **Beat 1 here**, and the page reads the position as **Bar 12  beat 3** (or **Count-in** before that beat). **4 beats** steps the beats in a bar through 2 to 7. Under the reading, **1 bar**, **2 bars**, **4 bars** and **8 bars** (LOOP FROM THIS BAR) loop that many bars from the start of the bar the song is in now (bar 1 while it is still in the count-in; never past the end of the track) and turn **Loop** on, so "go round bars 17 to 20 again" is pause in bar 17 and press 4 bars. It counts in the song's own time, so the speed chips do not change it, and a new track puts it back to 120 BPM, four beats, beat 1 at the start. The counter is remembered for each track file: the tempo, beat 1 and beats in a bar are written to `%APPDATA%\shred-meOff\playalong-bars.txt` (the newest 200 tracks, keyed by the file's full path) each time you change one, and come back when you open that file again, even after closing the app. A file the app has not seen starts at 120 BPM, four beats, beat 1 at the start. It only runs while the page is open.
- **Recorder keys.** While the Recorder page is open: **Space** plays and stops, **R** records on the armed track (the first empty one if none is armed) and stops, **Escape** stops, **Home** or **Enter** goes to the start, **Left** and **Right** move a bar while stopped, **L** Loop, **C** Click, **I** Count-in, **1** to **4** arm (or disarm) a track, **M** and **S** mute and solo the armed track, and **Ctrl+Z** undoes the last take (pressed again it brings it back, like the Undo button; with nothing to undo it is the rig's undo as before). The tooltips on the buttons say which key. Buttons no longer keep the keyboard after a click, so Space and Enter always reach these keys. Typing in a box is never taken.
- **Metronome** (the **Metronome** button in the tools bar) has **Tempo**, **Beats in a bar**, **Click level**, **Tap** and an accent on beat 1.
  Its **Speed trainer** starts at the Tempo and makes the click faster by **Faster by** BPM (1 to 20) every **Every** bars (1 to 32), up to **Up to**
  (30 to 300 BPM), and then stays there. The tempo changes only on the first beat of a bar, to the sample, so the click never drifts. The strip beside the
  switch shows the plan (for example "100 to 160, 12 steps, 24 bars to the top"), and while it is running the tempo now, the bar and when the next
  step comes. It belongs to the page's own **Start**: the four-click count-in before a take and the click kept going through it stay at the plain
  Tempo. Stop and Start begin again at the Tempo. It starts off, is saved with the rig and the plugin state, and adds no latency.
  **Click between beats** (top right of the page) adds quieter clicks between the beats: eighths, triplets or sixteenths, exactly 1/n of a beat apart (the
  beat lights follow the beats only). **Silent bars** is for practising time: the click plays **Click for** 1 to 8 bars, then stays silent for **Then silent for**
  1 to 8 bars, and again. The bars and beats are still counted (so the speed trainer still climbs and the tempo is exact when the click returns); the lights go dark in
  a silent bar and the strip says how many bars until the click is back. Both start off, belong to the page's own Start like the trainer, are saved with the rig and the plugin state, and add no latency.
- **Compressor**, **Boost** and **Drive** sit before the amp by default. **Delay** and
  **EQ** sit after the cabinet by default. All of them start switched off.
  The **Compressor** page has a **Gain reduction** meter under its picture: a bar from 0 to 24 dB showing how far the compressor is pulling the level down right now (it rises at once and falls at 30 dB a second), a mark for the most in the last 1.2 seconds, and the number ("-6.3 dB"); it says "off" while the pedal is off. Set **Comp** so the bar moves a few dB on your loud notes and comes back to nothing between phrases; the sound is the same with or without looking.
- **Cab** has two IR slots (the drop-down lists the audio files in `AmpSim/IRs` in your
  home folder, `C:\Users\<you>\AmpSim\IRs`; made on first run, and new files appear
  within a couple of seconds). Slot 1 starts on the built-in cabinet; slot 2 starts empty.
  Click a list to **search** it (type words from the file name; Up, Down, Enter, Esc). The **...** menu beside each list
  has **Add to favourites** for the file it is on: starred files are listed first, under a Favourites heading, and are kept in `AmpSim/Presets/favourites.txt`.
  **Add...** copies IR files (one or several) into that folder and uses the first, so they keep
  working when the network drive or stick they came from is offline; an existing file of the same
  name is never overwritten (the copy gets a number). **Load...** uses a file where it is.
  **IR 2 blend** mixes them, **Align** moves IR 2 against IR 1 by up to 1 ms, **Low cut** and
  **High cut** trim the ends, **Level** is the output trim. **Position** and **Distance**
  only shape the tone the way moving a mic tends to; they do not simulate a mic.
  The settings are remembered between runs. The chooser offers what the build can
  decode: WAV, AIFF, FLAC, Ogg, Opus, MP3, WMA.
- **EQ** is ten bands from 31 Hz to 16 kHz, plus a level, with the curve drawn above.
- **Delay** has a **Time** knob or, in **Tempo** mode, a tempo and a note length (**Host**
  follows the DAW, **Tap** taps one in), and a **Ping-pong** switch (off keeps the repeats centred).
  **Duck** (0 to 10, starts at 0 which is the delay as it was) lowers the repeats you hear while you play and lets them swell back in the gaps: a peak follower on what goes in
  opens from -55 to -35 dBFS, the dip is Duck times 3 dB (30 dB at 10), it arrives in about 6 ms, and after a 150 ms hold the repeats come back over about half a second (**Return**, 0 to 10, starts at 5 which is that half second: 0 is about 0.11 s and 10 is 1.8 s, each step of 1 about 1.15 times the last; it does nothing while Duck is 0). The repeats keep
  running inside the loop, so the tail blooms when you stop instead of starting again. **Wobble** (0 to 10, starts at 5; it only works in the **Analog** type) is how far the echo time drifts, like worn tape: one slow sweep at 0.55 Hz,
  0 holds it steady, 5 is the 0.7 ms the Analog type has always had (bit for bit), and each step up is 1.32 times the last, 2.8 ms at 10 (about 17 cents of pitch wobble on the repeats). **Low cut** (0 to 10, starts at 0) thins the low end out of the repeats: it is the highpass inside the repeat loop, 60 Hz at 0 (as it always was) rising to 600 Hz at 10, and because every repeat passes through it again, each one is thinner than the last, so a low chord does not pile up. The dry sound and the first repeat's level at high pitches are not touched. It takes no MIDI control of its own.
- **Reverb** is the small room after the cabinet. **Room** is how much, **Decay**, **Size**
  and **Tone** shape it; at 5 each it is the room the amp was voiced with, and Room at 0
  takes it out of the signal path altogether. **Pre-delay** (0 to 10, 0 to 120 ms, starts at 0 which is the room as it was) holds the room back so the dry note speaks first; it
  sits under MORE CONTROLS on the page, and moving it glides (about 0.1 s) rather than clicks. **Low cut** (also under MORE CONTROLS; 0 to 10, starts at 0 which is the room as it was, bit for bit) is a highpass on what the room hears: 1 is 64 Hz and each step up is 1.27 times the last, 566 Hz at 10 (second order, 3 dB down at the named frequency). The dry guitar is untouched; only the reverb tail loses its low end, so a low E does not turn the room to mud. Turning it back to 0 glides the cutoff down and then takes the filter out of the path.

Settings, the chain order and the chosen IRs are saved with the plugin's state. Parameter
names belong to the block (`drive.drive`, `delay.time`, `room`), not to its place in the
chain, so moving a block never changes what an automation lane controls.

## Layout

| Path | What it is |
| --- | --- |
| `Source/dsp/AmpDSP.*` | The amp model and the built-in cabinet: plain C++17, no framework dependency |
| `Source/PluginProcessor.*` | JUCE layer: parameters, state, host audio in and out |
| `Source/PluginEditor.*`, `Source/UI/*` | JUCE layer: the window, the chain strip and the page of each block. `UI/Foundry.*` has the look (art, fonts, knob, buttons) |
| `design/foundry/` | The "Foundry" interface design: spec, reference page, layout data. The art is in `Source/UI/art` and the fonts in `Source/UI/fonts`, built into the app |
| `Source/Blocks.h` | The blocks, their parameters and the chain order rules (no JUCE) |
| `Source/dsp/fx/*` | The effects and the cabinet simulator, plain C++ (see `docs/effects.md`) |
| `tests/dsp_tests.cpp` | Checks for the model. Builds with any C++17 compiler |
| `tests/juce_layer_check/` | Checks for the JUCE layer. Needs the app's compiler and CMake |
| `tests/chain_tests.cpp`, `tests/fx_tests.cpp`, `tests/midi_tests.cpp` | Checks for the chain order rules, the effects and the MIDI map |
| `tools/trainer/` | Times the metronome's click, plain and with the speed trainer (`bench.cpp`) |
| `tools/modulation/` | Renders a dry guitar recording in stereo with the modulation block off and in four settings (two choruses, a flanger, a phaser) on one shared gain, for listening (`modulation_clips.cpp`, `make_clips.py`) |
| `tools/tremolo/` | Times the tremolo (`bench.cpp`) and renders a dry guitar recording with it off and on in three shapes, on one shared gain, for listening (`tremolo_clips.cpp`, `make_clips.py`) |
| `tools/gate/` | Renders a dry guitar recording with the gate off and on, level-matched, for listening (`gate_clips.cpp`, `make_clips.py`) |
| `tests/ui_snapshot/` | Draws every page to PNG with no window, to look at the interface |
| `tests/render_demo.cpp` | Renders a synthesised riff through the amp to WAV |
| `tools/voicing/` | The tools that voiced channel 2 against a reference recording, and keep its levels calibrated |
| `Source/sounds/` | The recorded drums, piano and electric piano the recorder's backing plays (FLAC, built into the program). Sources and licences in its `README.md`: SM Drums and the Akai Splendid Grand Piano are public domain, the Wurlitzer EP200 is by Greg Sullivan (CC BY 3.0) |
| `tools/recorder_sounds/` | Makes `Source/sounds` from the original recordings (`fetch_keys.py` and `fetch_drums.py`, `build_sounds.py`), and measures how loud the backing is (`tools/recorder_levels`) |
| `third_party/JUCE` | JUCE 9.0.7. Used if present, otherwise fetched by CMake |

## Building the app and plugin

JUCE needs Microsoft's C++ compiler. It does not support MinGW, and it says so
with a compile error. Install Visual Studio 2022 (or just its Build Tools) with
the "Desktop development with C++" workload, then:

```
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

The VST3 SDK ships inside the JUCE checkout, so configuring and building work
offline. JUCE puts the results in `build/AmpSim_artefacts/Release/`:
`Standalone/` holds the app (`shred-meOff.exe`) and `VST3/` holds the plugin. The plugin is not
copied to your VST3 folder for you; copy `shred-meOff.vst3` there yourself.

ASIO support is compiled into the standalone (`JUCE_ASIO` in `CMakeLists.txt`).
Building with it means the app depends on the terms of Steinberg's ASIO SDK,
which matters if you ever distribute it.

## Running the standalone

The standalone wrapper starts with the audio input muted as a guard against
feedback, so nothing from your guitar comes through until you turn that off:

1. Click **Settings...** on the yellow banner, or choose **Options → Audio/MIDI
   Settings...**.
2. Pick your input and output devices. If your interface has an ASIO driver,
   choose it: it will usually give lower latency than WASAPI.
3. Untick **Mute audio input**.

The standalone remembers its knob settings between runs. **Options → Reset to
default state** puts them back.

The amp takes one input. The guitar goes in the first active input channel and
comes out of every active output, so a guitar on input 1 plays on both sides.

## DSP tests

These need nothing beyond a C++17 compiler:

```
g++ -std=c++17 -O2 -I Source tests/dsp_tests.cpp Source/dsp/AmpDSP.cpp -o dsp_tests
./dsp_tests
```

They print their measurements and exit non-zero if anything fails. Besides
the filters, the oversampler and the cabinet, they check what the drive
channel is meant to do at full gain: that a hard-picked note comes out
saturated, with even and odd harmonics, without fizz above 4 kHz; that a soft
pick comes out cleaner; and that no input gets quieter as the gain goes up.

## JUCE layer check

`tests/juce_layer_check` builds the real processor into a small console
program, runs it the way a host would, and compares what comes out with
convolutions worked out independently: the built-in cabinet, IR files at the
plugin's rate and at another one, mono and stereo, files that can't be used,
and saved state. It needs the same compiler as the app:

```
cmake -S tests/juce_layer_check -B build-check -G "Visual Studio 17 2022" -A x64
cmake --build build-check --config Release
build-check/AmpSimJuceCheck_artefacts/Release/AmpSimJuceCheck.exe
```

It writes a few small WAV files into `AmpSimJuceCheck` in the temporary
directory, and exits non-zero if anything fails.

## Voicing tools

Channel 2 was voiced by measurement against the held note of a reference
recording, with the tools in `tools/voicing/`. The recording is not part of
the repository; `design.cpp` holds the numbers measured from it. To fit the
channel again, for example against another recording:

```
g++ -std=c++17 -O2 -I Source tools/voicing/design.cpp Source/dsp/AmpDSP.cpp -o design
design 300 1        # searches for 300 seconds and prints the best design
```

Put the printed values into `DriveChannel` in `Source/dsp/AmpDSP.h`, trim
`fullGain` so a hard-picked note peaks at 0.75 at full gain, then measure the
levels again and rework the make-up table from them:

```
g++ -std=c++17 -O2 -I Source tools/voicing/calib.cpp Source/dsp/AmpDSP.cpp -o calib
./calib > calib.txt
python -I tools/voicing/makeup.py calib.txt Source/dsp/AmpDSP.h
```

`makeup.py` prints the table to paste into `DriveChannel::makeup()`; run it
once more on a new calibration afterwards and it should reproduce itself.

To compare the amp with a recording, `render_probe` renders a test note and a
riff through channel 2 and the built-in cabinet, and three Python scripts
measure a WAV file: `peaks.py` the harmonics of a held note, `measure.py` its
spectral tilt, attacks and dynamics, `spectrum.py` its fine spectrum. They
need numpy, scipy and soundfile.

## Notes on the model

- The nonlinear stages run at 8x the host rate (4x above 96 kHz) through a
  257-tap polyphase filter, which delays the audio by 32 samples (64 at 4x).
  The plugin reports this to the host.
- Both channels always run, so switching is a 30 ms crossfade.
- One input feeds the amp; every output gets the result.
- A cabinet sits after the amp. Without one an amp model sounds thin and
  fizzy, so it is on by default. The built-in one is synthesised in code (a
  closed-back 4x12 sort of response: rolled off below about 100 Hz and above
  5 kHz, with a few early reflections).
- A loaded IR is brought to the plugin's sample rate, trimmed of silence,
  cut to 150 ms and scaled to unit energy, the same as the built-in cabinet,
  so every cabinet lands at about the amp's level once the fixed make-up gain
  is applied. A stereo IR keeps its two sides, one per output. A file that
  can't be read is refused with a message, and the current cabinet stays.
- Channel 2 is modelled on a boosted Super Lead: a low cut, a first clipper
  working off centre (that is where the even harmonics come from), a low
  shelf and a mid peak standing in for the tone stack, a second clipper
  driven hard and symmetrical, a presence peak, and a last stage that rounds
  the wave off. Its values were fitted to the held note of a reference
  recording: at full gain a hard-picked low F#3 comes out with its second to
  sixteenth harmonics within about 5 dB of its fundamental and falls away
  above 3 kHz, within a few dB of that recording up to 3.5 kHz.
- Channel 2 has an overdrive-style shaper in front of the first clipper (low end and treble trimmed, mids lifted around 850 Hz), more treble
  rolloff between the clipper stages, and a lift on the first few milliseconds of a pick, applied only above a floor so hum and hiss
  between notes are left alone. They come in with the gain knob. Chosen by ear (clip E) against two reference recordings.
- After the last clipper, a small tone stage (a low shelf and two bells, scaled by the gain knob) trims the upper mids and restores some weight below 250 Hz. It sits after the clippers so it changes the sound without changing how hard they saturate. It was set by comparing the long-term spectrum of a dry guitar recording through the amp with a reference demo, over several passages rather than one note.
- That saturation has a cost. At full gain the volume barely follows how hard
  you pick; the tone cleans up instead, and the volume follows the pick again
  below about 9 on the gain knob.
- The drive channel's make-up gain is a table measured on the channel itself,
  so that no input gets quieter as the gain goes up, whether it is a picked
  note or a loud steady one.
- The voicing was matched on one held note from a lossy video, with a
  synthesised test note standing in for the guitar. Individual harmonics, the
  attack and the player's delay are not modelled. Ears decide whether it is
  right.
