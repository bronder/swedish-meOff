/*
    predelay_check.cpp -- the reverb's Pre-delay (round 12).

        g++ -std=c++17 -O2 -I Source tests/predelay_check.cpp -o predelay_check
*/
#include "dsp/fx/PreDelay.h"
#include <cstdio>
#include <vector>

using namespace amp::fx;
namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

std::vector<float> run (double rate, float ms, int block, int n, bool noise)
{
    PreDelay d; d.prepare (rate); d.setMs (ms); d.reset();
    std::vector<float> x ((size_t) n, 0.0f);
    unsigned seed = 1;
    for (int i = 0; i < n; ++i) { seed = seed * 1664525u + 1013904223u; x[(size_t) i] = noise ? ((float) (int) (seed >> 9) / 4194304.0f) - 1.0f : (i == 100 ? 1.0f : 0.0f); }
    for (int i = 0; i < n; i += block) if (d.active()) d.process (x.data() + i, std::min (block, n - i));
    return x;
}
}

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  rate %.0f\n", rate);
        for (float knob : { 2.5f, 5.0f, 10.0f })
        {
            const float ms = preDelayMs (knob);
            const auto y = run (rate, ms, 64, (int) rate, false);
            const int expect = 100 + (int) std::lround (ms * 0.001 * rate);
            int at = -1; for (int i = 0; i < (int) y.size(); ++i) if (y[(size_t) i] > 0.5f) { at = i; break; }
            std::printf ("    knob %.1f = %.0f ms: impulse at %d (expected %d)\n", knob, ms, at, expect);
            check (at == expect, "the impulse arrives exactly the set time later");
        }
        const auto zero = run (rate, 0.0f, 64, 5000, true);
        PreDelay z; z.prepare (rate); z.setMs (0.0f); z.reset();
        check (! z.active(), "at 0 the delay says it is not active");
        (void) zero;
        const auto a = run (rate, 77.0f, 1, 20000, true), b = run (rate, 77.0f, 64, 20000, true), c = run (rate, 77.0f, 997, 20000, true);
        check (a == b && b == c, "blocks of 1, 64 and 997 give the same output");
    }
    // 0 is a wire, bit for bit (the processor skips it, but the class itself must also pass it).
    {
        PreDelay d; d.prepare (48000.0); d.setMs (0.0f); d.reset();
        std::vector<float> x (1000), y;
        for (int i = 0; i < 1000; ++i) x[(size_t) i] = std::sin (0.01f * (float) i) * 3.0f;
        y = x; d.process (y.data(), 1000);
        check (x == y, "a delay of 0 passes the signal through bit for bit");
    }
    // Sweeping the time glides and stays finite; back at 0 it lands on exact pass-through again.
    {
        PreDelay d; d.prepare (48000.0); d.setMs (120.0f); d.reset();
        std::vector<float> x (48000, 0.3f); bool fin = true;
        d.process (x.data(), 24000);
        d.setMs (0.0f);
        d.process (x.data() + 24000, 24000);
        for (float v : x) fin = fin && std::isfinite (v);
        check (fin, "stays finite through a sweep from 120 ms to 0");
        std::vector<float> rest (96000, 0.3f); d.process (rest.data(), 96000);   // about 2 s at 0: the glide has finished
        std::vector<float> t (100, 0.7f); d.process (t.data(), 100);
        check (! d.active() && t[99] == 0.7f, "and comes to rest as a wire");
    }
    std::printf (failures == 0 ? "\nAll %d checks passed.\n" : "\n%d check(s) FAILED.\n", failures == 0 ? passes : failures);
    return failures == 0 ? 0 : 1;
}
