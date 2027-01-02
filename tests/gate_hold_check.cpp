/*
    gate_hold_check.cpp -- the Noise Gate's Hold knob (round 36): how long it stays open once the level is under the close line.

        g++ -std=c++17 -O2 -I Source tests/gate_hold_check.cpp -o gate_hold_check
*/
#include "dsp/fx/Gate.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

std::uint64_t hash (const std::vector<float>& v)
{
    std::uint64_t h = 1469598103934665603ull;
    for (float f : v) { std::uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; }
    return h;
}

/** A note (0.3 s of 1 kHz at -20 dB), then silence, then a quiet tone; the output. */
std::vector<float> run (GateParams p, double rate, int block)
{
    Gate g; g.prepare (rate, block, 1); g.setParams (p);
    const int n = (int) (1.2 * rate);
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate;
        x[(size_t) i] = t < 0.3 ? 0.1f * (float) std::sin (6.2831853 * 1000.0 * i / rate) : (t > 0.7 ? 0.0004f * (float) std::sin (6.2831853 * 300.0 * i / rate) : 0.0f);
    }
    for (int i = 0; i < n; i += block) { float* c[1] = { x.data() + i }; g.process (c, 1, std::min (block, n - i)); }
    return x;
}

/** Samples from the end of the note (0.3 s) until the gate reports shut, in ms. */
double closeMs (float hold, double rate)
{
    Gate g; g.prepare (rate, 1, 1);
    GateParams p; p.hold = hold; p.threshold = 0.41f; g.setParams (p);
    const int n = (int) (1.5 * rate);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate;
        float v = t < 0.3 ? 0.1f * (float) std::sin (6.2831853 * 1000.0 * i / rate) : 0.0f;
        float* c[1] = { &v };
        g.process (c, 1, 1);
        if (t > 0.3 && ! g.isOpen()) return (t - 0.3) * 1000.0;
    }
    return -1.0;
}
}

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("rate %.0f\n", rate);
        GateParams def;
        GateParams five = def; five.hold = 0.5f;
        check (hash (run (def, rate, 64)) == hash (run (five, rate, 64)), "Hold 5 is the default");
        // the hash of this run made with the gate as it was before the Hold knob existed (40 ms fixed)
        const std::uint64_t old = rate == 44100.0 ? 11664915199000449881ull : rate == 48000.0 ? 2569083086043644410ull : 12259813081357199660ull;
        check (hash (run (def, rate, 64)) == old, "at the default the output is bit for bit what the gate made before the knob");
        check (hash (run (def, rate, 64)) == hash (run (def, rate, 333)), "block size makes no difference");

        const double c0 = closeMs (0.0f, rate), c5 = closeMs (0.5f, rate), c10 = closeMs (1.0f, rate);
        std::printf ("  shuts after the note: Hold 0 %.1f ms, 5 %.1f ms, 10 %.1f ms\n", c0, c5, c10);
        check (c0 > 0 && c5 > 0 && c10 > 0, "it does shut");
        check (std::fabs ((c5 - c0) - 30.0) < 3.0, "Hold 5 shuts 30 ms after Hold 0 (10 ms against 40 ms)");
        check (std::fabs ((c10 - c5) - 120.0) < 3.0, "Hold 10 shuts 120 ms after Hold 5 (160 ms against 40 ms)");
    }
    std::printf ("\n%d passed, %d failed\n", passes, failures);
    return failures ? 1 : 0;
}
