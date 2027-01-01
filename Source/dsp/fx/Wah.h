/* Wah.h -- a wah pedal: a resonant band-pass filter whose centre frequency is swept by the player's foot (the Pedal knob, or MIDI control change 11 from an
   expression pedal), or by how hard the strings are picked (Auto). Plain C++17, follows the rules in Fx.h.

   How it is built (a voicing, measured and chosen by ear; not a circuit copy):
   - The filter is a two-pole state-variable filter in the trapezoidal (zero-delay) form, so its centre can be moved every few samples with no zipper and stays stable
     at any setting. The band-pass output is scaled by 1/Q so its peak is 0 dB at the centre; a little of the low-pass output (lowMix) is added so the bass does not
     vanish entirely at the heel, as on the real pedal, where the lows always leak through.
   - Pedal 0 is heel down (centre 350 Hz) and 1 is toe down (2.2 kHz); the centre moves exponentially (equal musical steps), the way a pedal's treadle feels.
   - Peak sets the Q from 2 (broad, "quack") at 0 to 12 (narrow, vocal) at 1. 0.5 is about 4.9.
   - Auto: a peak follower on the input (about 2 ms attack, 150 ms release) opens the filter from where Pedal rests toward the toe as the strings are hit harder. The
     follower's level maps from -40 dBFS (nothing) to -10 dBFS (a hard pick on a pre-amp level signal) onto 0 to 1 of the way up. Auto is how far it is allowed to go:
     0 is a plain manual wah (the follower has no effect at all), 1 is the full distance. Pedal at 1 (toe) leaves nothing to sweep.
   - Level is -12 dB to +12 dB, with 0.5 set by a match table so a guitar-like signal comes out about as loud as it went in, within about 1 dB, wherever the pedal is (measured by
     tests/wah_check.cpp; the match is a function of the pedal position only).
   - Both channels share one follower and one sweep, so a stereo signal keeps its image. No latency, no allocation, no oversampling (a linear filter). Bypass is
     handled by the processor and is bit-exact; silence in is silence out.
   - Pedal, Peak, Auto and Level are smoothed over 20 ms (the pedal also when it moves by MIDI), so sweeping never clicks. */
#pragma once
#include "FxUtil.h"

#include <complex>

namespace amp::fx
{
struct WahParams
{
    float pedal = 0.5f;   // 0..1: heel down (0) to toe down (1); for Auto, where the pedal rests
    float peak  = 0.5f;   // 0..1: Q from 2 to 12
    float autoSweep = 0.0f;   // 0..1: how far the pick strength opens the filter beyond Pedal; 0 = manual only
    float level = 0.5f;   // 0..1: -12 dB .. +12 dB, 0.5 = 0 dB
};

inline constexpr float wahHeelHz = 350.0f, wahToeHz = 2200.0f;

/** Centre frequency for a pedal position in 0..1. */
inline float wahCentreHz (float position) { return wahHeelHz * std::pow (wahToeHz / wahHeelHz, clamp01 (position)); }

/** Q for the Peak knob in 0..1. */
inline float wahQ (float peak) { return 2.0f * std::pow (6.0f, clamp01 (peak)); }

/** How far up the sweep a follower level (linear amplitude) reaches: 0 at -40 dBFS and below, 1 at -10 dBFS and above. */
inline float wahEnvelopeToSweep (float amplitude)
{
    const float db = 20.0f * std::log10 (std::max (amplitude, 1.0e-6f));
    return clamp01 ((db + 40.0f) / 30.0f);
}

inline constexpr float wahLowMix = 0.30f;

/** The filter's gain in dB at `hz` (before the match and Level), worked out from the same coefficients the filter runs with, so the page draws what the pedal does.
    `position` is the filter's pedal position 0..1, `peak` the Peak knob 0..1. */
inline double wahResponseDb (float position, float peak, double hz, double sampleRate = 48000.0)
{
    const double pi_ = 3.14159265358979323846;
    const double g = std::tan (pi_ * std::min ((double) wahCentreHz (position), sampleRate * 0.45) / sampleRate);
    const double w = std::tan (pi_ * std::min (hz, sampleRate * 0.499) / sampleRate) / g;   // the frequency on the filter's own scale (1 = the centre)
    const double k = 1.0 / (double) wahQ (peak);
    const std::complex<double> den (1.0 - w * w, k * w);
    const std::complex<double> num (wahLowMix, k * w);
    return 20.0 * std::log10 (std::abs (num / den) + 1.0e-12);
}

class Wah
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        pedalPos.setup (rate);  peakAmount.setup (rate);  autoAmount.setup (rate);  levelGain.setup (rate);
        attackCoeff  = 1.0f - std::exp (-1.0f / (float) (rate * 0.002));
        releaseCoeff = 1.0f - std::exp (-1.0f / (float) (rate * 0.150));
        setParams (params);
        reset();
    }

    void reset()
    {
        pedalPos.snap (pedalPos.getTarget());  peakAmount.snap (peakAmount.getTarget());
        autoAmount.snap (autoAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan)
            c = {};

        envelope = 0.0f;
        counter = 0;
        position = effectivePosition (pedalPos.peek(), autoAmount.peek(), 0.0f);
        refresh (position, peakAmount.peek());
    }

    void setParams (const WahParams& p)
    {
        params = p;
        pedalPos.setTarget (clamp01 (p.pedal));
        peakAmount.setTarget (clamp01 (p.peak));
        autoAmount.setTarget (clamp01 (p.autoSweep));
        levelGain.setTarget (pedalLevelGain (p.level));
    }

    /** Where the centre is, as a pedal position 0..1, now (for the page). */
    float currentPosition() const { return position; }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const float p = pedalPos.next(), q = peakAmount.next(), a = autoAmount.next(), lv = levelGain.next();

            float loud = 0.0f;

            for (int c = 0; c < n; ++c)
                loud = std::max (loud, std::abs (ch[c][i]));

            envelope += (loud > envelope ? attackCoeff : releaseCoeff) * (loud - envelope);
            position = effectivePosition (p, a, a > 0.0f ? wahEnvelopeToSweep (envelope) : 0.0f);

            if ((counter++ & 3) == 0)
                refresh (position, q);

            const float scale = lv * matchGain (position);

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                const float x = ch[c][i];
                const float v3 = x - s.ic2;
                const float v1 = a1 * s.ic1 + a2 * v3;
                const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
                s.ic1 = 2.0f * v1 - s.ic1;
                s.ic2 = 2.0f * v2 - s.ic2;
                ch[c][i] = (k * v1 * bandPeak + wahLowMix * v2) * scale;
            }
        }
    }

    int getLatencySamples() const { return 0; }

    /** Make-up gain (linear) that keeps the loudness even as the pedal rocks, for a position 0..1. */
    static float matchGain (float pos)
    {
        const float x = clamp01 (pos) * 10.0f;
        const int i = std::min (9, (int) x);
        const float f = x - (float) i;
        return dbToGain (matchDb[i] * (1.0f - f) + matchDb[i + 1] * f);
    }

    static float pedalLevelGain (float lv) { return std::min (1.0f, clamp01 (lv) / 0.03f) * dbToGain ((clamp01 (lv) - 0.5f) * 24.0f); }

    /** The pedal position the filter actually sits at: Pedal, plus Auto times the follower's reach of the way up to the toe. */
    static float effectivePosition (float pedal, float autoAmt, float sweep) { return clamp01 (pedal + autoAmt * sweep * (1.0f - pedal)); }

private:
    void refresh (float pos, float peak)
    {
        const float g = std::tan (pi * std::min (wahCentreHz (pos), (float) rate * 0.45f) / (float) rate);
        k = 1.0f / wahQ (peak);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    // Gain in dB that brings a guitar-like signal (pink noise, 80 Hz to 6 kHz) back to the loudness it had going in, for a pedal position of 0, 0.1, ... 1 at Peak 0.5 (tests/wah_check.cpp prints these).
    static constexpr float matchDb[11] = { 6.5f, 6.4f, 6.1f, 6.1f, 6.0f, 5.8f, 5.7f, 5.9f, 5.9f, 5.9f, 5.9f };
    static constexpr float bandPeak = 1.0f;

    struct Chan { float ic1 = 0.0f, ic2 = 0.0f; };

    WahParams params;
    double rate = 44100.0;
    int channels = 1;
    unsigned counter = 0;
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 0.2f, position = 0.5f;
    float envelope = 0.0f, attackCoeff = 0.01f, releaseCoeff = 0.001f;
    Smoothed pedalPos, peakAmount, autoAmount, levelGain;
    std::array<Chan, maxChannels> chan;
};
}
