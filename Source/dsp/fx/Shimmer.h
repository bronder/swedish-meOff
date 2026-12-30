/* Shimmer.h -- the reverb's shimmer: an octave up, fed back into the reverb's input. Plain C++17. */
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace amp::fx
{
/** An octave-up shifter for the reverb tail: two overlapping taps read the delay line at double speed, cross-faded so the
    jump from one tap to the other is hidden; then a high-pass (no low rumble to build up), a low-pass (no harsh top end,
    and the loop dies away upwards) and a soft clip (no runaway). One channel. */
class OctaveUp
{
public:
    void prepare (double rate)
    {
        window = std::max (256, (int) (rate * 0.05));
        int length = 1;

        while (length < window * 2 + 8)
            length <<= 1;

        buffer.assign ((size_t) length, 0.0f);
        mask = length - 1;
        hpCoeff = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * 240.0 / rate));
        lpCoeff = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * 4800.0 / rate));
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        write = 0;
        phase[0] = 0.0f;
        phase[1] = 0.5f;
        hp = lp1 = lp2 = 0.0f;
    }

    float process (float x)
    {
        buffer[(size_t) (write & mask)] = x;
        float out = 0.0f;

        for (float& p : phase)
        {
            const float delay = p * (float) window + 1.0f;
            const float at = (float) write - delay;
            const int i0 = (int) std::floor (at);
            const float f = at - (float) i0;
            const float s = buffer[(size_t) (i0 & mask)] * (1.0f - f) + buffer[(size_t) ((i0 + 1) & mask)] * f;
            const float w = std::sin (3.14159265f * p);
            out += s * w * w;
            p -= 1.0f / (float) window;

            if (p < 0.0f)
                p += 1.0f;
        }

        ++write;
        hp += hpCoeff * (out - hp);
        const float high = out - hp;
        lp1 += lpCoeff * (high - lp1);
        lp2 += lpCoeff * (lp1 - lp2);
        return std::tanh (lp2 * 1.4f) / 1.4f;
    }

private:
    std::vector<float> buffer;
    int window = 2400, mask = 0, write = 0;
    float phase[2] { 0.0f, 0.5f };
    float hpCoeff = 0.0f, lpCoeff = 0.0f, hp = 0.0f, lp1 = 0.0f, lp2 = 0.0f;
};
}
