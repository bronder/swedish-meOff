/* Limiter -- a safety limiter for the finished output (round 38). Off it is not in the path and the sound is bit for bit what it was.

   On, it keeps every sample at or under the ceiling (-1 dBFS) and does nothing at all to anything quieter. It has no look-ahead (so no latency, and a
   recording made with it lines up with one made without): when a peak would go over, the gain drops at once to bring exactly that sample to the ceiling,
   and it comes back over about 120 ms (a time constant, so a single peak is not followed by a dip you can hear for long). Both channels get the same gain
   so the stereo picture does not shift. It is a seat belt for a hot Output level or a loud chord into a DAW, not a mastering limiter: a peak far over the
   ceiling is turned down in one sample, which is a click of distortion, so the fix for a loud rig is still the Output knob.

   Switching it off lets the gain recover over the same 120 ms (no step), after which it is out of the path again. */
#pragma once
#include <algorithm>
#include <cmath>

namespace amp::fx
{
class OutputLimiter
{
public:
    static constexpr float ceiling = 0.89125094f;   // -1 dBFS

    void prepare (double sampleRate)
    {
        release = 1.0f - std::exp (-1.0f / (0.12f * (float) sampleRate));
        reset();
    }

    void reset() { gain = 1.0f; }

    /** True while the limiter could change the sound (on, or still recovering). */
    bool busy (bool on) const { return on || gain < 1.0f; }

    /** In place. Call only while busy(). Returns the lowest gain used in this block (1 = nothing limited), for a meter. */
    float process (float* const* ch, int numChannels, int numSamples, bool on)
    {
        float lowest = 1.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            float peak = 0.0f;

            for (int c = 0; c < numChannels; ++c)
                peak = std::max (peak, std::fabs (ch[c][i]));

            if (gain < 1.0f)
            {
                gain += release * (1.0f - gain);

                if (gain > 0.999f)   // (0.009 dB: below this a float step of the release is smaller than the float spacing near 1, so it would stall)
                    gain = 1.0f;
            }

            if (on && peak * gain > ceiling)
                gain = ceiling / peak;

            lowest = std::min (lowest, gain);

            if (gain < 1.0f)
                for (int c = 0; c < numChannels; ++c)
                    ch[c][i] *= gain;
        }

        return lowest;
    }

private:
    float gain = 1.0f, release = 0.0002f;
};
}
