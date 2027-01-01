/*
    lowcut_check.cpp -- the Reverb's Low cut (round 34): a highpass in front of the room.
      g++ -std=c++17 -O2 -I Source tests/lowcut_check.cpp Source/dsp/AmpDSP.cpp -o lowcut_check
*/
#include "dsp/fx/LowCut.h"
#include <chrono>
#include <cstdio>
#include <vector>

using namespace amp::fx;

static int failures = 0, passes = 0;
static void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

/** Gain in dB at `hz` after the filter has settled, with the knob set once. */
static double gainDb (double rate, float knob, double hz, int block)
{
    ReverbLowCut f; f.prepare (rate); f.reset();
    const int n = (int) (rate * 1.0);
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) x[(size_t) i] = (float) std::sin (6.283185307 * hz * i / rate);
    const auto dry = x;
    for (int i = 0; i < n; i += block)
    {
        f.setKnob (knob);
        if (f.active()) f.process (x.data() + i, std::min (block, n - i));
    }
    double ein = 0.0, eout = 0.0;
    for (int i = n / 2; i < n; ++i) { ein += (double) dry[(size_t) i] * dry[(size_t) i]; eout += (double) x[(size_t) i] * x[(size_t) i]; }
    return 10.0 * std::log10 (std::max (eout / ein, 1e-20));
}

int main()
{
    check (reverbLowCutHz (0.0f) == 0.0f, "knob 0 is off");
    check (std::abs (reverbLowCutHz (1.0f) - 63.8f) < 0.3f && std::abs (reverbLowCutHz (10.0f) - 565.7f) < 1.0f, "knob 1 is 64 Hz, knob 10 is 566 Hz");

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  rate %.0f\n", rate);
        {   // knob 0: nothing touches the samples
            ReverbLowCut f; f.prepare (rate); f.reset();
            std::vector<float> x (4096), y;
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) std::sin (0.05 * (double) i) * 0.7f;
            y = x;
            f.setKnob (0.0f);
            check (! f.active(), "at 0 the filter is not in the path");
            check (x == y, "and the samples are untouched, bit for bit");
        }
        const double g40 = gainDb (rate, 5.0f, 40.0, 64), g168 = gainDb (rate, 5.0f, 168.0, 64), g1k = gainDb (rate, 5.0f, 1000.0, 64), g4k = gainDb (rate, 5.0f, 4000.0, 64);
        std::printf ("    knob 5 (%.0f Hz): 40 Hz %.1f dB, 168 Hz %.1f dB, 1 kHz %.2f dB, 4 kHz %.2f dB\n", reverbLowCutHz (5.0f), g40, g168, g1k, g4k);
        check (g168 > -3.6 && g168 < -2.4, "knob 5: 3 dB down at its own frequency (168 Hz)");
        check (g40 < -20.0, "and 40 Hz is more than 20 dB down");
        check (g1k > -0.6 && g4k > -0.05, "and 1 kHz and 4 kHz pass (under 0.6 dB and 0.05 dB down)");
        check (gainDb (rate, 1.0f, 1000.0, 64) > -0.05, "knob 1 leaves 1 kHz alone");
        check (std::abs (gainDb (rate, 10.0f, 565.7, 64) - -3.0) < 0.6, "knob 10: 3 dB down at 566 Hz");
        check (std::abs (gainDb (rate, 5.0f, 168.0, 1) - g168) < 1e-6 && std::abs (gainDb (rate, 5.0f, 168.0, 997) - g168) < 1e-6, "blocks of 1, 64 and 997 settle to the same gain");

        // turning it down: the cutoff glides to 20 Hz, then the filter steps out of the path, without a jump
        {
            ReverbLowCut f; f.prepare (rate); f.reset();
            const int block = 64;
            std::vector<float> x (block);
            double worstStep = 0.0; float last = 0.0f; long blocks = 0;
            for (int b = 0; b < 4000; ++b, ++blocks)
            {
                f.setKnob (b < 1000 ? 8.0f : 0.0f);
                for (int i = 0; i < block; ++i) x[(size_t) i] = 0.5f * (float) std::sin (6.283185307 * 440.0 * (b * block + i) / rate);
                std::vector<float> dry = x;
                if (f.active()) f.process (x.data(), block);
                for (int i = 0; i < block; ++i) { worstStep = std::max (worstStep, (double) std::fabs (x[(size_t) i] - last)); last = x[(size_t) i]; }
                if (b == 3999) check (! f.active() && x == dry, "after the knob goes back to 0 the filter is out of the path and the samples are exact");
            }
            check (worstStep < 0.15, "turning it from 8 to 0 makes no step bigger than the tone's own");
            std::printf ("    largest sample step turning 8 to 0: %.3f\n", worstStep);
        }
        {   // loud and odd input stays finite
            ReverbLowCut f; f.prepare (rate); f.reset();
            std::vector<float> x (4096, 30.0f);
            f.setKnob (10.0f); f.process (x.data(), (int) x.size());
            bool ok = true; for (float v : x) ok = ok && std::isfinite (v);
            check (ok, "a +30 dB step stays finite");
        }
    }

    {   // what it costs: 20 s of stereo at 48 kHz in blocks of 64
        ReverbLowCut f[2]; for (auto& x : f) { x.prepare (48000.0); x.reset(); }
        std::vector<float> buf (64, 0.3f);
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < 48000 * 20 / 64; ++b) for (auto& x : f) { x.setKnob (5.0f); x.process (buf.data(), 64); buf[0] = 0.3f; }
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("  CPU: %.3f%% of one core (stereo, 48 kHz, blocks of 64)\n", seconds / 20.0 * 100.0);
        check (seconds / 20.0 < 0.01, "the Low cut costs under 1% of a core");
    }

    std::printf ("%d checks passed, %d failed\n", passes, failures);
    return failures == 0 ? 0 : 1;
}
