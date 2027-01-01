/*
    delay_lowcut_check.cpp -- the Delay's Low cut knob (round 35): the highpass inside the repeat loop, 60 Hz as it always was up to 600 Hz.

        g++ -std=c++17 -O2 -I Source tests/delay_lowcut_check.cpp -o delay_lowcut_check
*/
#include "dsp/fx/Delay.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

std::vector<float> run (DelayParams p, double rate, int block, double hz, double seconds = 3.0)
{
    Delay d;
    d.prepare (rate, block, 2);
    d.setParams (p);
    const int n = (int) (seconds * rate);
    std::vector<float> l ((size_t) n), r ((size_t) n);
    for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = i < (int) (0.2 * rate) ? 0.2f * (float) std::sin (6.2831853 * hz * i / rate) : 0.0f;
    for (int i = 0; i < n; i += block)
    {
        float* ch[2] = { l.data() + i, r.data() + i };
        d.process (ch, 2, std::min (block, n - i));
    }
    return l;
}

std::uint64_t hash (const std::vector<float>& v)
{
    std::uint64_t h = 1469598103934665603ull;
    for (float f : v) { std::uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; }
    return h;
}

/** Level of the repeats after the note (from 0.5 s), in dB. */
double tailDb (const std::vector<float>& v, double rate)
{
    double e = 0.0; int n = 0;
    for (size_t i = (size_t) (0.5 * rate); i < v.size(); ++i) { e += (double) v[i] * v[i]; ++n; }
    return 10.0 * std::log10 (e / n + 1e-20);
}
}

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("rate %.0f\n", rate);
        DelayParams p; p.pingPong = false; p.analog = false; p.time = 0.4f; p.feedback = 0.6f; p.mix = 0.5f; p.tone = 1.0f;
        DelayParams q = p; q.lowCut = 0.0f;
        check (hash (run (p, rate, 64, 100.0)) == hash (run (q, rate, 64, 100.0)), "Low cut 0 is the default, the same output");
        // the struct default is 0 and the output of 0 matches across block sizes exactly
        check (hash (run (p, rate, 64, 100.0)) == hash (run (p, rate, 333, 100.0)), "block size makes no difference at 0");

        DelayParams hi = p; hi.lowCut = 1.0f;
        const double lo0 = tailDb (run (p, rate, 64, 100.0), rate), lo1 = tailDb (run (hi, rate, 64, 100.0), rate);
        const double k0 = tailDb (run (p, rate, 64, 3000.0), rate), k1 = tailDb (run (hi, rate, 64, 3000.0), rate);
        std::printf ("  100 Hz tail %.2f -> %.2f dB, 3 kHz tail %.2f -> %.2f dB\n", lo0, lo1, k0, k1);
        check (lo0 - lo1 > 10.0, "Low cut 10 takes more than 10 dB out of a 100 Hz tail");
        check (std::fabs (k0 - k1) < 0.6, "and under 0.6 dB out of a 3 kHz tail");

        DelayParams mid = p; mid.lowCut = 0.5f;
        const double lm = tailDb (run (mid, rate, 64, 100.0), rate);
        check (lm < lo0 - 2.0 && lm > lo1, "Low cut 5 is between");

        // the first repeat is not dulled more than once: the dry note is untouched
        auto dry = run (hi, rate, 64, 100.0);
        auto ref = run (p, rate, 64, 100.0);
        bool same = true;
        for (size_t i = 0; i < (size_t) (0.2 * rate); ++i) if (std::fabs (dry[i] - ref[i]) > 1e-6f) same = false;
        check (same, "the dry note (before the first repeat) is not touched");

        // turning the knob in the middle of the repeats: no jump
        {
            Delay d; d.prepare (rate, 64, 2); d.setParams (p);
            const int n = (int) (3.0 * rate);
            std::vector<float> l ((size_t) n), r ((size_t) n);
            for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = i < (int) (0.2 * rate) ? 0.2f * (float) std::sin (6.2831853 * 100.0 * i / rate) : 0.0f;
            float worst = 0.0f; float prev = 0.0f;
            for (int i = 0; i < n; i += 64)
            {
                if (i >= (int) (1.0 * rate)) { DelayParams t = p; t.lowCut = 1.0f; d.setParams (t); }
                float* ch[2] = { l.data() + i, r.data() + i };
                d.process (ch, 2, std::min (64, n - i));
                for (int j = i; j < std::min (n, i + 64); ++j) { worst = std::max (worst, std::fabs (l[(size_t) j] - prev)); prev = l[(size_t) j]; }
            }
            std::printf ("  largest step %.4f\n", worst);
            check (worst < 0.05f && std::isfinite (prev), "turning it up mid-repeat makes no jump");
        }
    }
    std::printf ("\n%d passed, %d failed\n", passes, failures);
    return failures ? 1 : 0;
}
