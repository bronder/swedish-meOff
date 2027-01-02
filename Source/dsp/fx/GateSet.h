/*
    GateSet.h -- what the Gate page's "Set threshold" button decides: from the loudest the input got in two seconds of
    quiet (strings muted, volume up), where the noise gate should open.

    The hiss and hum of a guitar and a high-gain amp are steady, so their loudest peak in two seconds is close to what
    they will ever reach. The threshold goes 6 dB above it (rounded up to a whole dB, which is one step of the knob),
    so the noise stays under the line and a note that is only a little louder than it opens the gate. Plain C++, no JUCE.
*/
#pragma once

#include <algorithm>
#include <cmath>

namespace amp::fx
{
struct GateSet
{
    static constexpr float marginDb    = 6.0f;     // how far above the loudest noise the gate opens
    static constexpr float silenceDb   = -100.0f;  // a peak under this is a muted or unplugged input, not hiss
    static constexpr float playingDb   = -40.0f;   // a peak over this is a string ringing or a note, not noise
    static constexpr float minKnobDb   = -100.0f;  // the Threshold knob's own range (10 dB per knob unit, 0 to 10)
    static constexpr float maxKnobDb   = 0.0f;

    enum class Outcome { Set, Silent, TooLoud };

    struct Result
    {
        Outcome outcome = Outcome::Silent;
        float peakDb = -120.0f;   // the loudest sample heard, in dBFS
        float thresholdDb = 0.0f; // where the gate should open, whole dB; meaningful only when Set
    };

    /** peak is the loudest absolute sample that reached the gate during the listening (0..1 and up). */
    static Result decide (float peak) noexcept
    {
        Result r;
        r.peakDb = peak > 1.0e-6f ? 20.0f * std::log10 (peak) : -120.0f;

        if (r.peakDb < silenceDb)
            return r;   // Silent: the caller leaves the knob alone

        if (r.peakDb > playingDb)
        {
            r.outcome = Outcome::TooLoud;
            return r;
        }

        r.thresholdDb = std::clamp (std::ceil (r.peakDb + marginDb), minKnobDb, maxKnobDb);
        r.outcome = Outcome::Set;
        return r;
    }

    /** The Threshold knob's value (0 to 10) for a threshold in dB; the knob is -100 dB at 0 and 0 dB at 10, so one knob step is 1 dB. */
    static float knobFor (float thresholdDb) noexcept { return (thresholdDb - minKnobDb) * 0.1f; }
};
}
