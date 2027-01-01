/*
    chorus_lowcut_check.cpp -- the Chorus's Low cut knob (round 37): a highpass on the effect only.

        g++ -std=c++17 -O2 -I Source tests/chorus_lowcut_check.cpp Source/dsp/AmpDSP.cpp -o chorus_lowcut_check
*/
#include "dsp/fx/Modulation.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

std::vector<float> run (ModulationParams p, double rate, int block, double hz, double seconds = 1.0)
{
    Modulation m; m.prepare (rate, block, 2); m.setParams (p);
    const int n = (int) (seconds * rate);
    std::vector<float> l ((size_t) n), r ((size_t) n);
    for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * (float) std::sin (6.2831853 * hz * i / rate);
    for (int i = 0; i < n; i += block) { float* ch[2] = { l.data() + i, r.data() + i }; m.process (ch, 2, std::min (block, n - i)); }
    return l;
}
std::uint64_t hash (const std::vector<float>& v)
{
    std::uint64_t h = 1469598103934665603ull;
    for (float f : v) { std::uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; }
    return h;
}
double rmsDb (const std::vector<float>& v, size_t from)
{
    double e = 0; for (size_t i = from; i < v.size(); ++i) e += (double) v[i] * v[i];
    return 10.0 * std::log10 (e / (double) (v.size() - from) + 1e-20);
}
}

int main()
{
    // the three modes at the default Low cut, against hashes taken with Modulation.h as it was before the knob (round 36)
    {
        const struct { int mode; double rate; std::uint64_t hash; } pins[] = {
            { 0, 44100, 1901294644813473688ull }, { 0, 48000, 8855599170741426815ull }, { 1, 44100, 1694828420104365699ull },
            { 1, 48000, 1610229070773208315ull }, { 2, 44100, 5405794607566901069ull }, { 2, 48000, 4974281604674697736ull } };
        for (const auto& pin : pins)
        {
            Modulation m; m.prepare (pin.rate, 64, 2); ModulationParams p; p.mode = pin.mode; p.mix = 0.8f; m.setParams (p);
            const int n = (int) pin.rate;
            std::vector<float> l ((size_t) n), r ((size_t) n);
            for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * (float) std::sin (6.2831853 * 220.0 * i / pin.rate) + 0.05f * (float) std::sin (6.2831853 * 1700.0 * i / pin.rate);
            for (int i = 0; i < n; i += 64) { float* c[2] = { l.data() + i, r.data() + i }; m.process (c, 2, std::min (64, n - i)); }
            check (hash (l) == pin.hash, "at the default the output is bit for bit what it was before the knob (each mode)");
        }
    }
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("rate %.0f\n", rate);
        ModulationParams p; p.mode = (int) ModMode::Chorus; p.mix = 1.0f;
        ModulationParams z = p; z.lowCut = 0.0f;
        check (hash (run (p, rate, 64, 200.0)) == hash (run (z, rate, 64, 200.0)), "Low cut 0 is the default");
        check (hash (run (p, rate, 64, 200.0)) == hash (run (p, rate, 333, 200.0)), "block size makes no difference at 0");

        // mix 1 is half dry, half effect: with the effect cut away at 82 Hz what is left is the dry half (-6 dB) 
        ModulationParams hi = p; hi.lowCut = 1.0f;
        const size_t from = (size_t) (0.4 * rate);
        const double lo0 = rmsDb (run (p, rate, 64, 82.0), from), lo1 = rmsDb (run (hi, rate, 64, 82.0), from);
        const double k0 = rmsDb (run (p, rate, 64, 3000.0), from), k1 = rmsDb (run (hi, rate, 64, 3000.0), from);
        std::printf ("  82 Hz: %.2f -> %.2f dB, 3 kHz: %.2f -> %.2f dB\n", lo0, lo1, k0, k1);
        check (lo0 - lo1 > 1.5 && lo0 - lo1 < 7.0, "Low cut 10 takes the effect half out of a low E (it keeps the dry half)");
        check (std::fabs (k0 - k1) < 0.3, "and leaves 3 kHz within 0.3 dB (the highpass's phase moves the sum with the dry a little)");

        // the dry sound is never touched: at mix 0 nothing changes at any knob
        ModulationParams dry = hi; dry.mix = 0.0f;
        ModulationParams dry0 = dry; dry0.lowCut = 0.0f;
        {
            const auto a = run (dry, rate, 64, 82.0), b = run (dry0, rate, 64, 82.0);   // (the mix glides to 0 and is gone by half a second)
            bool same = true;
            for (size_t i = (size_t) (0.5 * rate); i < a.size(); ++i) if (std::fabs (a[i] - b[i]) > 1e-6f) same = false;
            check (same, "at mix 0 the knob changes nothing (the dry is never filtered)");
        }

        // turning it from 10 to 0 in the middle of a note: no jump
        {
            Modulation m; m.prepare (rate, 64, 2); m.setParams (hi);
            const int n = (int) (1.0 * rate);
            std::vector<float> l ((size_t) n), r ((size_t) n);
            for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * (float) std::sin (6.2831853 * 200.0 * i / rate);
            float worst = 0.0f, prevDiff = 0.0f;
            const auto ref = run (z, rate, 64, 200.0);
            (void) ref;
            float prev = 0.0f;
            for (int i = 0; i < n; i += 64)
            {
                if (i >= n / 2) m.setParams (z);
                float* ch[2] = { l.data() + i, r.data() + i };
                m.process (ch, 2, std::min (64, n - i));
                for (int j = i; j < std::min (n, i + 64); ++j) { worst = std::max (worst, std::fabs (l[(size_t) j] - prev)); prev = l[(size_t) j]; }
            }
            (void) prevDiff;
            std::printf ("  largest step %.4f (a 200 Hz tone at 0.2 steps %.4f on its own)\n", worst, 0.2f * 6.2831853f * 200.0f / (float) rate);
            check (worst < 0.2f * 6.2831853f * 200.0f / (float) rate * 2.0f + 0.01f, "turning it off mid-note makes no jump");
        }
    }
    std::printf ("\n%d passed, %d failed\n", passes, failures);
    return failures ? 1 : 0;
}
