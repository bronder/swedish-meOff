/*
    Fx.h -- the contract every effect block follows. Plain C++17, no framework.

    The JUCE layer (Source/PluginProcessor.*) owns the chain: it decides which
    blocks run, in what order, fades them in and out, and converts knobs to the
    values below. An effect only has to make sound.

    Rules for every effect (Compressor, Boost, Drive, Delay, Eq10):

    * Parameters are NORMALISED 0..1 floats in a plain struct (the UI shows them
      as 0..10 knobs, as the amp's Params do). Each effect documents what 0, 0.5
      and 1 mean. The processor calls setParams() once per block; smooth inside
      the effect so a moving knob doesn't zipper.
    * process() works in place on `numChannels` (1 or 2) channel pointers, for at
      most `maxBlock` samples. No allocation, no locks, no I/O. Pre-amp effects
      get 1 channel; post-amp effects get 2 (dual mono from the cabinet).
    * prepare() is called off the audio thread; allocate there. reset() clears
      all memory (delay lines, envelopes) and is called when the block is
      switched on, so it never replays an old tail.
    * The processor never calls process() on a switched-off block, and does the
      on/off crossfade itself. A default-constructed Params must be a sensible
      "just turned on" voicing, not silence.
    * getLatencySamples() is the fixed delay the effect adds (0 for most). It is
      summed into the latency reported to the host.
    * Stay at the host sample rate unless there is a reason; oversample inside
      the effect if needed and report the latency.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace amp::fx
{
inline constexpr int maxChannels = 2;
}
