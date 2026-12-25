# Effect blocks: who owns what

- `Source/dsp/fx/Fx.h` is the contract (read its comment). `Compressor.h`, `Boost.h`, `Drive.h`, `Delay.h`
  and `Eq10.h` hold each effect's parameter struct and class. They are stubs that pass audio through.
- The DSP thread replaces the **bodies** (add a `.cpp` next to the header if wanted, and tell the UI thread so the
  CMake source list gets it). Please keep parameter names, ranges and the class interface as written; if a range
  has to change, say so and the UI thread updates the knobs.
- Tests for the effects go in `tests/fx_tests.cpp` (not `tests/dsp_tests.cpp`), built like the DSP tests.
- The UI/integration thread owns `PluginProcessor.*`, `PluginEditor.*`, `CMakeLists.txt`, the chain, saved state, the
  cabinet section and the Room reverb (which becomes the Reverb block, unchanged).
- Knobs show 0..10; the processor passes value/10 into these structs.
