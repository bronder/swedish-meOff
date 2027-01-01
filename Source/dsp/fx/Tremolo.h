/* Tremolo -- the level of the guitar rising and falling, like the tremolo circuit in an amp. Sits after the cabinet by default
   (and can be dragged anywhere), so the delay's repeats are tremolo'd too.

   One low-frequency oscillator (an LFO) moves the gain between full level and "1 - depth". The top of the wave is always
   exactly full level, so the pedal never makes the guitar louder; depth only takes level away (depth 1 goes to silence
   at the bottom of every cycle). By default both channels share the one LFO, so it stays centred (a tremolo, not an auto-pan).
   Pan moves the right channel's wave later in the cycle: 0 is the plain tremolo, 1 puts the right channel half a cycle behind
   the left, so the sound swings from one side to the other (an auto-pan; at full depth each side goes silent while the other is full).
   Pan does nothing to a one-channel signal, and at 0 the result is bit-for-bit what it was before the knob existed.

   Shape morphs the wave: 0 is a sine, 0.5 a triangle, 1 a soft square (the corners are rounded, so even the square
   steps over a few milliseconds and does not click). Rate is 0.4 Hz at 0 to 14 Hz at 1, or, when `hz` is set above zero,
   exactly that many cycles a second (the tempo mode of the plugin computes it from a tempo and a note length).

   Switching on (reset) starts at the top of the wave and moves down, so a note played as the pedal goes on starts at full level.
   Rate, depth and shape are smoothed (20 ms), so turning a knob never zippers or clicks. No latency, no allocation. */
#pragma once
#include <atomic>
#include "FxUtil.h"

namespace amp::fx
{
struct TremoloParams
{
    float rate  = 0.60f;   // 0..1: 0.4 Hz * 35^rate (0.6 = 3.3 Hz, 1 = 14 Hz)
    float depth = 0.50f;   // 0..1: how far the level falls, 0 = not at all, 1 = to silence
    float shape = 0.00f;   // 0..1: sine (0), triangle (0.5), soft square (1)
    float hz    = 0.0f;    // above 0: cycles a second, in place of rate (tempo mode)
    float pan   = 0.0f;    // 0..1: how far behind the left channel's wave the right one runs (0 = together, 1 = half a cycle: auto-pan)
};

inline constexpr int tremoloDivisionCount = 6;
inline constexpr const char* tremoloDivisionNames[tremoloDivisionCount] = { "1/2", "1/4", "Dotted 1/8", "1/8", "1/8 triplet", "1/16" };
/** The length of one cycle, in beats (quarter notes). */
inline constexpr double tremoloDivisionBeats[tremoloDivisionCount] = { 2.0, 1.0, 0.75, 0.5, 1.0 / 3.0, 0.25 };

/** Cycles a second for a tempo and a note length: one cycle is one note. */
inline double tremoloSyncHz (double bpm, int division)
{
    const double beats = tremoloDivisionBeats[std::max (0, std::min (tremoloDivisionCount - 1, division))];
    return std::max (0.0, bpm) / 60.0 / beats;
}

inline float tremoloRateHz (float rate01) { return 0.4f * std::pow (35.0f, clamp01 (rate01)); }

/** The wave: 1 at the top (phase 0.5) and 0 at the bottom (phase 0), for a phase in 0..1 and a shape in 0..1. Used by the
    effect and by the page that draws it. */
inline float tremoloWave (float phase, float shape)
{
    const float s = clamp01 (shape);
    const float tri = phase < 0.5f ? 2.0f * phase : 2.0f - 2.0f * phase;
    const float c = std::cos (6.2831853f * phase);

    if (s <= 0.5f)
    {
        const float sine = 0.5f - 0.5f * c;
        return sine + (tri - sine) * (2.0f * s);
    }

    const float square = 0.5f + 0.5f * std::tanh (-8.0f * c);   // rounded corners
    return tri + (square - tri) * (2.0f * s - 1.0f);
}

class Tremolo
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        depthSm.setup (rate);
        shapeSm.setup (rate);
        panSm.setup (rate);
        incSm.setup (rate);
        setParams (params);
        reset();
    }

    /** Starts at the top of the wave (full level), so switching it on mid-note does not duck the note. */
    void reset()
    {
        phase = 0.5f;
        depthSm.snap (depthSm.getTarget());
        shapeSm.snap (shapeSm.getTarget());
        panSm.snap (panSm.getTarget());
        incSm.snap (incSm.getTarget());
        meterPhase.store (phase, std::memory_order_relaxed);
        meterGain.store (1.0f, std::memory_order_relaxed);
    }

    void setParams (const TremoloParams& p)
    {
        params = p;
        const float hz = p.hz > 0.0f ? std::min (p.hz, 40.0f) : tremoloRateHz (p.rate);
        incSm.setTarget ((float) (hz / rate));
        depthSm.setTarget (clamp01 (p.depth));
        shapeSm.setTarget (clamp01 (p.shape));
        panSm.setTarget (clamp01 (p.pan));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        float lowest = 1.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            phase += incSm.next();

            if (phase >= 1.0f)
                phase -= std::floor (phase);

            const float depth = depthSm.next();
            const float shape = shapeSm.next();
            const float pan = panSm.next();
            const float gain = 1.0f - depth * (1.0f - tremoloWave (phase, shape));
            lowest = std::min (lowest, gain);

            if (n > 1 && pan > 0.0f)
            {
                float rp = phase - 0.5f * pan;
                if (rp < 0.0f) rp += 1.0f;
                const float gainR = 1.0f - depth * (1.0f - tremoloWave (rp, shape));
                ch[0][i] *= gain;
                for (int c = 1; c < n; ++c)
                    ch[c][i] *= gainR;
            }
            else
                for (int c = 0; c < n; ++c)
                    ch[c][i] *= gain;
        }

        meterPhase.store (phase, std::memory_order_relaxed);
        meterGain.store (lowest, std::memory_order_relaxed);
    }

    int getLatencySamples() const { return 0; }

    /** What the page draws: where in the cycle it is (0..1) and the lowest gain of the last block. Written by the audio thread. */
    float getPhase() const { return meterPhase.load (std::memory_order_relaxed); }
    float getGain() const  { return meterGain.load (std::memory_order_relaxed); }

private:
    double rate = 44100.0;
    int channels = 1;
    TremoloParams params;
    Smoothed depthSm, shapeSm, panSm, incSm;
    float phase = 0.5f;
    std::atomic<float> meterPhase { 0.5f }, meterGain { 1.0f };
};
}
