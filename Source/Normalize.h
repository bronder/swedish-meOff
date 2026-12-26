/*
    Normalize.h -- makes a quiet take come out at a good listening volume. One fixed gain for the whole take, so the
    playing, its dynamics and its tone stay as they were, and never so much that it clips.

    The gain brings the take's loudness (an RMS measured over the stretches where something is playing, so pauses
    don't count) up to a target, but no further than puts its loudest peak just under full scale. It only ever
    turns a take up, and a take that is silent or nearly so is left alone rather than boosted into hiss.
*/
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

namespace shred
{
struct NormalizeResult
{
    bool measured = false;      // the file could be read and had something in it
    double gainDb = 0.0;        // 0 when it was left alone
    double peakDb = -200.0;     // the take's loudest sample before, in dB full scale
    double loudnessDb = -200.0; // the playing stretches' RMS before, in dB full scale
    juce::String note;          // why it was left alone, if it was
};

inline constexpr double targetLoudnessDb = -16.0;   // the playing stretches' RMS the take is brought up to
inline constexpr double peakCeilingDb = -1.0;       // and the peak is never taken above this
inline constexpr double maxGainDb = 30.0;
inline constexpr double quietestPeakDb = -66.0;     // a take whose peak is below this counts as silent

/** Measures a WAV take and works out the gain (no change to the file). */
NormalizeResult measureTake (const juce::File& wav);

/** Rewrites the WAV (same format) with the gain applied, replacing it only when the new file is complete. Returns an error text, or empty. */
juce::String applyGainToWav (const juce::File& wav, double gainDb);
}
