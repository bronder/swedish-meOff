/*
    modulation_lowcut_check.cpp -- Low cut on the Flanger and the Phaser (round 39; the Chorus had it in round 37). The same highpass on the effect only.

        g++ -std=c++17 -O2 -I Source tests/modulation_lowcut_check.cpp Source/dsp/AmpDSP.cpp -o modulation_lowcut_check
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

std::vector<float> run (ModulationParams p, double rate, int block, double hz)
{
    Modulation m; m.prepare (rate, block, 2); m.setParams (p);
    const int n = (int) rate;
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
/** RMS (dB) of the output minus the same run at mix 0 (the dry). At mix 10 the output is half dry, half effect, so with the effect gone this is the dry half alone:
    a 0.2 sine is -17.0 dB, half of it -23.0 dB. Louder than that is what the effect adds or cancels. */
double effectDb (ModulationParams p, double rate, double hz)
{
    ModulationParams d = p; d.mix = 0.0f;
    const auto a = run (p, rate, 64, hz), b = run (d, rate, 64, hz);
    double e = 0.0; size_t n = 0;
    for (size_t i = (size_t) (0.5 * rate); i < a.size(); ++i) { const double x = a[i] - b[i]; e += x * x; ++n; }
    return 10.0 * std::log10 (e / (double) n + 1e-20);
}
}

int main()
{
    for (int mode : { (int) ModMode::Flanger, (int) ModMode::Phaser })
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            std::printf ("%s at %.0f\n", mode == (int) ModMode::Flanger ? "flanger" : "phaser", rate);
            ModulationParams p; p.mode = mode; p.mix = 1.0f;
            ModulationParams z = p; z.lowCut = 0.0f;
            check (hash (run (p, rate, 64, 200.0)) == hash (run (z, rate, 64, 200.0)), "Low cut 0 is the default");
            check (hash (run (p, rate, 64, 200.0)) == hash (run (p, rate, 333, 200.0)), "block size makes no difference at 0");

            ModulationParams hi = p; hi.lowCut = 1.0f;
            const double e0 = effectDb (p, rate, 82.0), e1 = effectDb (hi, rate, 82.0);
            const double h0 = effectDb (p, rate, 3000.0), h1 = effectDb (hi, rate, 3000.0);
            std::printf ("  the effect's level at 82 Hz: %.1f -> %.1f dB; at 3 kHz: %.1f -> %.1f dB\n", e0, e1, h0, h1);
            check (e1 < -22.9 && e1 > -23.1 && e0 > e1 + 1.5, "Low cut 10 takes the effect out of an 82 Hz note (only the dry half is left, -23.0 dB)");
            check (std::fabs (h0 - h1) < 1.5, "and leaves 3 kHz's effect within 1.5 dB");
        }
    std::printf ("\n%d passed, %d failed\n", passes, failures);
    return failures ? 1 : 0;
}
