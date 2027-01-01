/*
    InputLevel.h -- what the "Set level" button decides: from the loudest the raw guitar got while the
    player played, the Input level that brings that peak to where the rig was voiced.

    A real dry take (the ones the factory presets were matched on) peaks near -7 dBFS, so the target is -8 dBFS:
    loud enough that the amp, the gate thresholds and the compressor see what they were set against, with a
    little room so a harder hit later does not clip the input. Plain C++, no JUCE.
*/
#pragma once

#include <algorithm>
#include <cmath>

namespace amp::fx
{
struct InputLevel
{
    static constexpr float targetPeakDb = -8.0f;   // where the loudest peak should land after the Input level
    static constexpr float silenceDb    = -60.0f;  // a raw peak under this is a cable that is not plugged in, not a guitar
    static constexpr float minLevelDb   = -18.0f;  // the Input level knob's own range
    static constexpr float maxLevelDb   = 18.0f;

    enum class Outcome { Set, Limited, NoSignal };

    struct Result
    {
        Outcome outcome = Outcome::NoSignal;
        float peakDb = -120.0f;    // the loudest raw sample, in dBFS
        float levelDb = 0.0f;      // the Input level to set, to 0.1 dB; meaningful unless NoSignal
    };

    /** rawPeak is the loudest absolute sample, before the Input level (0..1 and up). */
    static Result decide (float rawPeak) noexcept
    {
        Result r;
        r.peakDb = rawPeak > 1.0e-6f ? 20.0f * std::log10 (rawPeak) : -120.0f;

        if (r.peakDb < silenceDb)
            return r;   // NoSignal: the caller leaves the knob alone

        const float wanted = targetPeakDb - r.peakDb;
        const float clamped = std::clamp (wanted, minLevelDb, maxLevelDb);
        r.levelDb = std::round (clamped * 10.0f) / 10.0f;
        r.outcome = std::abs (wanted - clamped) > 0.05f ? Outcome::Limited : Outcome::Set;
        return r;
    }
};
}
