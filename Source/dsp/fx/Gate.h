/* Gate -- a noise gate for guitar. Pre-amp by default, where it keeps hiss and single-coil hum from being turned up by the gain.

   How it listens: a peak follower (instant attack, 8 ms fall) on the loudest channel. The gate opens when that
   level passes the threshold and shuts again only when it has fallen 6 dB below it and stayed there for the hold
   time (the Hold knob: 40 ms as it always was; 10 ms to 160 ms), so a note dying away near the threshold does not flutter. When it shuts it fades at a steady rate
   in dB (release = the time it takes to fall 60 dB), so a decaying note is faded, not chopped. It opens in about
   half a millisecond (time constant 0.15 ms), so the pick's attack is kept. No look-ahead, so no latency.

   Depth is how far down it goes when shut: 12 dB at 0, silence (80 dB) at 1. */
#pragma once
#include <atomic>
#include "FxUtil.h"

namespace amp::fx
{
struct GateParams
{
    float threshold = 0.35f;   // 0..1: where it opens, -75 dBFS at 0 to -30 dBFS at 1 (0.5 = -52.5 dB)
    float release   = 0.40f;   // 0..1: 30 ms * 40^release for the fall of 60 dB (0.4 = about 130 ms, 1 = 1.2 s)
    float depth     = 0.70f;   // 0..1: how far down when shut, 12 dB at 0 to 80 dB at 1
    float hold      = 0.50f;   // 0..1: how long it stays open once the level is below the close line, 10 ms at 0, 40 ms at 0.5 (as it always was), 160 ms at 1
};

class Gate
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        range.setup (rate);
        openCoeff = (float) (1.0 - std::exp (-1.0 / (rate * 0.00015)));
        fallCoeff = (float) std::exp (-1.0 / (rate * 0.008));
        holdSamples = (int) (rate * 0.04);
        setParams (params);
        reset();
    }

    /** Starts open, so switching the gate on in the middle of a note does not mute it. */
    void reset()
    {
        env = 0.0f;
        gain = 1.0f;
        open = true;
        hold = holdSamples;
        range.snap (range.getTarget());
        meterLevelDb.store (-120.0f, std::memory_order_relaxed);
        meterGainDb.store (0.0f, std::memory_order_relaxed);
    }

    void setParams (const GateParams& p)
    {
        params = p;
        openDb = -75.0f + 45.0f * clamp01 (p.threshold);
        closeDb = openDb - 6.0f;
        const double releaseSeconds = 0.03 * std::pow (40.0, (double) clamp01 (p.release));
        fallPerSample = (float) std::pow (10.0, -60.0 / 20.0 / (rate * releaseSeconds));
        range.setTarget (12.0f + 68.0f * clamp01 (p.depth));
        holdSamples = (int) (rate * 0.04 * std::pow (4.0, ((double) clamp01 (p.hold) - 0.5) * 2.0));   // exactly 0.04 s at 0.5
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        float peakIn = 0.0f, lowestGain = 1.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            float level = 0.0f;

            for (int c = 0; c < n; ++c)
                level = std::max (level, std::abs (ch[c][i]));

            peakIn = std::max (peakIn, level);
            env = std::max (level, env * fallCoeff);

            if (env < 1.0e-9f)
                env = 0.0f;

            const float envDb = env > 1.0e-6f ? 20.0f * std::log10 (env) : -120.0f;

            if (! open)
            {
                if (envDb > openDb)
                {
                    open = true;
                    hold = holdSamples;
                }
            }
            else if (envDb > closeDb)
                hold = holdSamples;
            else if (hold > 0)
                --hold;
            else
                open = false;

            const float floorGain = dbToGain (-range.next());

            if (open)
                gain += (1.0f - gain) * openCoeff;
            else
                gain *= fallPerSample;

            gain = std::min (1.0f, std::max (floorGain, gain));
            lowestGain = std::min (lowestGain, gain);

            for (int c = 0; c < n; ++c)
                ch[c][i] *= gain;
        }

        meterLevelDb.store (peakIn > 1.0e-6f ? 20.0f * std::log10 (peakIn) : -120.0f, std::memory_order_relaxed);
        meterGainDb.store (lowestGain > 1.0e-6f ? 20.0f * std::log10 (lowestGain) : -120.0f, std::memory_order_relaxed);
    }

    int getLatencySamples() const { return 0; }

    /** What the page draws: the loudest input sample of the last block, and the lowest gain it was given, both in dB.
        Written by the audio thread, read by the interface. */
    float getInputDb() const { return meterLevelDb.load (std::memory_order_relaxed); }
    float getGainDb() const  { return meterGainDb.load (std::memory_order_relaxed); }
    float getOpenDb() const  { return openDb; }
    bool isOpen() const      { return open; }

private:
    double rate = 44100.0;
    int channels = 1, holdSamples = 1764, hold = 0;
    GateParams params;
    Smoothed range;
    float openDb = -59.25f, closeDb = -65.25f, openCoeff = 0.1f, fallCoeff = 0.99f, fallPerSample = 0.999f;
    float env = 0.0f, gain = 1.0f;
    bool open = true;
    std::atomic<float> meterLevelDb { -120.0f }, meterGainDb { 0.0f };
};
}
