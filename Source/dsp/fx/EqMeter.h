/* EqMeter -- a level meter for each of the ten EQ bands.

   The processor feeds it the signal that reaches the EQ (a copy, not in place: it never changes the audio) and the
   EQ page reads ten levels about 30 times a second.

   Rules: push() is called on the audio thread (no allocation, no locks). take() is called on the message thread and
   must be safe to call while push() runs (use atomics). Bands are the Eq10 centres (eqCentreHz); a band's level is
   the peak amplitude (linear, 0..1+) of the signal in a band about an octave wide around that centre since the last
   take(). The UI turns that into dB and does its own smoothing and fall-off, so report honest peaks.

   How: ten band-pass filters (Q 1.41, unity gain at the centre, so a sine of amplitude A at a band's centre reads A
   there, 0.43 A one octave away and 0.19 A two octaves away). Two channels are averaged. The running peak of each
   band is kept per block and merged into an atomic, so take() never misses a peak between two reads. */
#pragma once
#include "Eq10.h"
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>

namespace amp::fx
{
class EqMeter
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock; (void) numChannels;
        const double pi = 3.14159265358979323846;

        for (int b = 0; b < eqBands; ++b)
        {
            const double f0 = (double) eqCentreHz[b];
            usable[(size_t) b] = f0 < sampleRate * 0.42;
            const double w0 = 2.0 * pi * std::min (f0, sampleRate * 0.42) / sampleRate;
            const double alpha = std::sin (w0) / (2.0 * 1.4142135623730951);
            const double a0 = 1.0 + alpha;
            auto& f = bands[(size_t) b];
            f.b0 = alpha / a0;
            f.b2 = -alpha / a0;
            f.a1 = -2.0 * std::cos (w0) / a0;
            f.a2 = (1.0 - alpha) / a0;
        }
        reset();
    }

    void reset()
    {
        for (auto& f : bands) f.z1 = f.z2 = 0.0;
        for (auto& p : peak) p.store (0.0f);
    }

    /** Audio thread. `channels` are read only. */
    void push (const float* const* channels, int numChannels, int numSamples)
    {
        if (numChannels < 1 || numSamples < 1)
            return;

        const float* left  = channels[0];
        const float* right = numChannels > 1 ? channels[1] : nullptr;
        double blockPeak[eqBands] = {};

        for (int i = 0; i < numSamples; ++i)
        {
            const double x = right != nullptr ? 0.5 * ((double) left[i] + (double) right[i]) : (double) left[i];

            for (size_t b = 0; b < (size_t) eqBands; ++b)
            {
                auto& f = bands[b];
                const double y = f.b0 * x + f.z1;
                f.z1 = f.z2 - f.a1 * y;
                f.z2 = f.b2 * x - f.a2 * y;
                blockPeak[b] = std::max (blockPeak[b], std::abs (y));
            }
        }

        for (size_t b = 0; b < (size_t) eqBands; ++b)
        {
            if (! usable[b]) continue;
            const float v = (float) blockPeak[b];
            float seen = peak[b].load (std::memory_order_relaxed);
            while (v > seen && ! peak[b].compare_exchange_weak (seen, v, std::memory_order_relaxed)) {}
        }
    }

    /** Message thread. Writes the ten peaks since the last call and starts them again from zero. */
    void take (float (&out)[eqBands])
    {
        for (int b = 0; b < eqBands; ++b)
            out[b] = peak[(size_t) b].exchange (0.0f);
    }

private:
    struct Biquad { double b0 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; };
    std::array<Biquad, eqBands> bands {};
    std::array<bool, eqBands> usable {};
    std::atomic<float> peak[eqBands] {};
};
}
