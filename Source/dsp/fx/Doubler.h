/* Doubler -- a small delay between the left and the right of the output.

   The left side plays as it is. The right side plays the same output later, by exactly the time (3 to 40 ms), so
   one guitar is heard as two a hair apart. It works on the finished stereo output (after the reverb and the delay) and
   keeps its stereo sound: the right channel is delayed, never replaced by a copy of the left. Nothing else is done to the
   sound: no filter, no drift, no change of level, so both sides are equal in level and tone.

   The time is a whole number of samples (at 48 kHz the nearest 0.02 ms), read without interpolation, so the right side is
   the very same samples. A change of the time glides over a few tenths of a second (the right side bends in pitch for an
   instant, like a tape machine) so that turning the knob never clicks. Switching on or off is a 20 ms crossfade.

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
    float timeMs = 20.0f;   // 3..40
};

class Doubler
{
public:
    static constexpr float minMs = 3.0f, maxMs = 40.0f;

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        rate = sampleRate;
        size = (int) std::ceil (rate * 0.045) + 8;   // 45 ms: a little more than the longest time
        line.assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        write = 0;
        delayNow = targetSamples();
        mix = params.on ? 1.0 : 0.0;
    }

    void setParams (const DoublerParams& p)
    {
        params.on = p.on;
        params.timeMs = std::min (maxMs, std::max (minMs, p.timeMs));
    }

    /** The delay the right side has now, in samples (for tests). */
    double currentDelaySamples() const { return delayNow; }

    /** Delays the right channel; the left is left alone. */
    void process (float* const* channels, int numChannels, int numSamples)
    {
        if (numChannels < 2 || line.empty())
            return;

        const double mixStep = 1.0 / (rate * 0.020);
        const double slew = 0.1;   // samples of delay change per sample played: a glide of about 0.4 s across the whole range
        const double goal = params.on ? 1.0 : 0.0;
        const double target = targetSamples();

        for (int i = 0; i < numSamples; ++i)
        {
            if (delayNow < target)       delayNow = std::min (target, delayNow + slew);
            else if (delayNow > target)  delayNow = std::max (target, delayNow - slew);

            mix += std::max (-mixStep, std::min (mixStep, goal - mix));

            const float in = channels[1][i];
            line[(size_t) write] = in;

            float delayed;
            const int whole = (int) std::floor (delayNow);
            const double frac = delayNow - (double) whole;
            const int i0 = (write - whole + size) % size;

            if (frac == 0.0)
            {
                delayed = line[(size_t) i0];   // settled: the very same samples, later
            }
            else
            {
                const int i1 = (i0 - 1 + size) % size;
                delayed = (float) ((double) line[(size_t) i0] * (1.0 - frac) + (double) line[(size_t) i1] * frac);
            }

            write = (write + 1) % size;
            channels[1][i] = mix >= 1.0 ? delayed : (mix <= 0.0 ? in : (float) ((double) in * (1.0 - mix) + (double) delayed * mix));
        }
    }

private:
    double targetSamples() const { return (double) std::lround ((double) params.timeMs * 0.001 * rate); }

    DoublerParams params;
    std::vector<float> line;
    double rate = 48000.0, delayNow = 960.0, mix = 0.0;
    int size = 0, write = 0;
};
}
