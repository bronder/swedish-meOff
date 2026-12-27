/* Doubler -- one guitar made to sound like two.

   A second copy of the sound, a few milliseconds late, goes to the right; the left stays as it was. The ear takes the two as
   two guitars played together. It sits at the very end of the chain, before the output level.

   Left  = in
   Right = 0.40 * in + 1.00 * (in, delayed by the time, drifting by about +-1 ms)

   Why those numbers: the left side is never touched, so the guitar is exactly as loud as before when this is switched on.
   The right side has the same loudness (the two parts add as unrelated sounds). The delayed copy is a little quieter than
   the straight one in a mono sum, and its delay drifts slowly (0.5 Hz), so a mono listener hears a gentle moving shimmer
   and never a fixed hollow "comb" with deep notches.

   The delay time is smoothed over 60 ms, so turning the control never clicks (the pitch of the copy bends for an instant,
   which sounds like a tape machine, not a click). Switching on and off is a 20 ms crossfade.

   Rules: process() on the audio thread, no allocation, no locks. Needs two channels; with one it does nothing. */
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace amp::fx
{
struct DoublerParams
{
    bool  on = false;
    float timeMs = 20.0f;   // 5..40
};

class Doubler
{
public:
    static constexpr float minMs = 5.0f, maxMs = 40.0f;

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        rate = sampleRate;
        size = (int) std::ceil (rate * 0.060) + 8;   // 60 ms: the longest time plus the drift
        line.assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        write = 0;
        phase = 0.0;
        timeNow = (double) params.timeMs;
        mix = params.on ? 1.0 : 0.0;
    }

    void setParams (const DoublerParams& p)
    {
        params.on = p.on;
        params.timeMs = std::min (maxMs, std::max (minMs, p.timeMs));
    }

    /** Adds the doubling to the right channel (the left is left alone). */
    void process (float* const* channels, int numChannels, int numSamples)
    {
        if (numChannels < 2 || line.empty())
            return;

        const double timeCoeff = 1.0 - std::exp (-1.0 / (rate * 0.060 / 3.0));   // a time constant of 20 ms: settled in about 60 ms
        const double mixStep = 1.0 / (rate * 0.020);
        const double lfoStep = 2.0 * 3.14159265358979323846 * 0.5 / rate;
        const double target = (double) params.timeMs;
        const double goal = params.on ? 1.0 : 0.0;

        if (! params.on && mix <= 0.0)
        {
            // Off and faded out: keep the delay filled so switching on is instant, and leave the sound alone.
            for (int i = 0; i < numSamples; ++i)
            {
                line[(size_t) write] = channels[1][i];
                write = (write + 1) % size;
            }

            return;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            timeNow += (target - timeNow) * timeCoeff;
            mix += std::max (-mixStep, std::min (mixStep, goal - mix));

            const double drift = 1.0 * std::sin (phase);   // +-1 ms
            phase += lfoStep;

            if (phase > 6.283185307179586)
                phase -= 6.283185307179586;

            const double delaySamples = std::max (1.0, (timeNow + drift) * 0.001 * rate);
            double readPos = (double) write - delaySamples;

            if (readPos < 0.0)
                readPos += (double) size;

            const int i0 = (int) readPos;
            const int i1 = (i0 + 1) % size;
            const double frac = readPos - (double) i0;
            const float in = channels[1][i];
            const float delayed = (float) ((double) line[(size_t) i0] * (1.0 - frac) + (double) line[(size_t) i1] * frac);

            line[(size_t) write] = in;
            write = (write + 1) % size;

            const float doubled = 0.40f * in + 1.00f * delayed;
            channels[1][i] = (float) ((double) in * (1.0 - mix) + (double) doubled * mix);
        }
    }

private:
    DoublerParams params;
    std::vector<float> line;
    double rate = 48000.0, phase = 0.0, timeNow = 20.0, mix = 0.0;
    int size = 0, write = 0;
};
}
