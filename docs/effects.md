# Effect blocks: who owns what

- `Source/dsp/fx/Fx.h` is the contract (read its comment). `Gate.h`, `Tremolo.h`, `Modulation.h`, `Compressor.h`, `Boost.h`, `Drive.h`, `Delay.h`
  and `Eq10.h` hold each effect's parameter struct and class. They are stubs that pass audio through.
- The DSP thread replaces the **bodies** (add a `.cpp` next to the header if wanted, and tell the UI thread so the
  CMake source list gets it). Please keep parameter names, ranges and the class interface as written; if a range
  has to change, say so and the UI thread updates the knobs.
- Tests for the effects go in `tests/fx_tests.cpp` (not `tests/dsp_tests.cpp`), built like the DSP tests.
- The UI/integration thread owns `PluginProcessor.*`, `PluginEditor.*`, `CMakeLists.txt`, the chain, saved state, the
  cabinet section and the Room reverb (which becomes the Reverb block, unchanged).
- Knobs show 0..10; the processor passes value/10 into these structs.

## Cabinet simulator and reverb

- `CabSim.h` is the cabinet section's contract (two IR slots, blend, level, time alignment, mic position and distance,
  low and high cut). The DSP thread writes the processing. The UI thread owns IR file loading and the cab page, and
  keeps using the existing single-IR convolution until CabSim lands, then switches over and checks that the neutral
  settings sound the same as before.
- The Reverb block is the existing Room convolution, unchanged. Decay, size and tone come last from the DSP thread;
  the reverb page leaves room for them.
- Build order for the DSP thread: Compressor, Boost, Drive, Eq10, Delay, CabSim, Reverb controls.

## Space (Cab page)

A real stereo room after the cabinet (and after Color). One knob, 0 to 10; at 0 the block is not in the sound at all (bit for bit), so every older rig sounds as it did. The guitar goes through a stereo room impulse response and the left and right sides of the room are added to the untouched sound (5 adds about -10 dB against the rig, 10 about -1 dB; the curve is the knob to the power of 1.5). It adds no latency. Code: `Source/dsp/fx/Space.h`; checks: `tests/space_check.cpp` and the Space section of `tests/juce_layer_check`; listening clips: `tools/space_clips`.

Which room is used, in this order:

1. `room.wav` in the `AmpSim\Space` folder of your user folder (a WAV, 16, 24 or 32 bit, one or two channels, up to 3 seconds): a room of your own.
2. The response that ToneGrid installs on the same computer (`C:\Program Files\ToneGrid\Resources\PLAY\FXRack\true-space\Assets\true-space.wav`). It is read where it is installed at start-up and never copied, shipped or written anywhere by this program. **It is not part of this repository or of any release.** ToneGrid's own source repository does not contain the file and the installed copy carries no note of where it came from, so it is not assumed to be free to redistribute.
3. A room that is made inside the program (`makeBuiltInRoom`: early reflections and a 0.6 second noise tail that darkens as it rings, different on the two sides). It is our own code and data, so it ships with the program under the same licence as the rest, and it is what everybody without ToneGrid or a file of their own hears.
