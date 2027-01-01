/* PreDelay -- a short delay in front of the reverb (round 12): the dry note speaks before the room answers. 0 is exactly no delay. */
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace amp::fx
{
/** Pre-delay knob (0..10) to milliseconds: linear, 0 to 120 ms. */
inline float preDelayMs (float knob) { return 12.0f * std::max (0.0f, std::min (10.0f, knob)); }

class PreDelay
{
public:
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        size = 1;
        while ((double) size < rate * 0.13 + 8.0) size <<= 1;
        mask = size - 1;
        ring.assign ((size_t) size, 0.0f);
        glide = 1.0f - std::exp (-1.0f / (0.1f * (float) rate));
        reset();
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        pos = 0;
        current = target;
    }

    void setMs (float ms)
    {
        target = (float) (rate * 0.001) * std::max (0.0f, std::min (120.0f, ms));
    }

    /** True while the delay is not simply a wire (so the caller can skip the copy). */
    bool active() const { return target > 0.0f || current > 0.0f; }

    /** In place. With a delay of 0 the output is the input, bit for bit. */
    void process (float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            current += glide * (target - current);

            if (std::fabs (target - current) < 0.01f) current = target;

            ring[(size_t) pos] = x[i];
            const float p = (float) pos - current;
            const float fl = std::floor (p);
            const float f = p - fl;
            const int a = (int) fl;
            const float y0 = ring[(size_t) (a & mask)], y1 = ring[(size_t) ((a + 1) & mask)];
            x[i] = f == 0.0f ? y0 : y0 + (y1 - y0) * f;
            pos = (pos + 1) & mask;
        }
    }

private:
    double rate = 44100.0;
    std::vector<float> ring;
    int size = 1, mask = 0, pos = 0;
    float target = 0.0f, current = 0.0f, glide = 0.0f;
};
}
