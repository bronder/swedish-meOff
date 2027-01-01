/*  pedal_match.cpp -- measures the level-match tables of the four drive pedals and checks their basic behaviour.
        g++ -std=c++17 -O2 -I Source tests/pedal_match.cpp -o pedal_match
    Prints, for each pedal, the dB of make-up gain that makes a 0.1 peak 1 kHz sine come out at the same loudness as at the knob's bottom position... */
#include "dsp/fx/Pedals.h"
#include <cstdio>
#include <vector>
using namespace amp::fx;
constexpr double sr = 48000.0;

template <class P, class Q> double loud (P& p, Q q, float amp = 0.1f, double f = 1000.0)
{
    p.prepare (sr, 512, 1);
    p.setParams (q);
    for (int i = 0; i < 20; ++i) { std::vector<float> w (512, 0.0f); float* c = w.data(); p.process (&c, 1, 512); }
    const int n = 48000;
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = amp * (float) std::sin (amp::twoPi * f * i / sr);
    for (size_t i = 0; i < v.size(); i += 100) { float* c = v.data() + i; p.process (&c, 1, (int) std::min<size_t> (100, v.size() - i)); }
    double e = 0; for (int i = n / 2; i < n; ++i) e += (double) v[(size_t) i] * v[(size_t) i];
    return 10.0 * std::log10 (e / (n / 2) + 1e-20);
}
int main()
{
    const double target = 10.0 * std::log10 (0.1 * 0.1 / 2.0);   // a clean 0.1 peak sine: unity
    Jade a; Lemon b; Gilt c; Gnaw d; Fuzz e;
    std::printf ("// target %.2f dB (unity)\n", target);
    auto row = [&] (const char* name, auto& p, auto make)
    {
        std::printf ("%s { ", name);
        for (int i = 0; i <= 10; ++i) std::printf ("%.1ff%s", target - loud (p, make ((float) i / 10.0f)), i < 10 ? ", " : " };\n");
    };
    row ("Jade ", a, [] (float k) { JadeParams q; q.drive = k; q.level = 0.5f; return q; });
    row ("Lemon", b, [] (float k) { LemonParams q; q.gain = k; q.level = 0.5f; return q; });
    row ("Gilt ", c, [] (float k) { GiltParams q; q.gain = k; q.level = 0.5f; return q; });
    row ("Fuzz ", e, [] (float k) { FuzzParams q; q.fuzz = k; q.level = 0.5f; return q; });
    row ("Gnaw ", d, [] (float k) { GnawParams q; q.distortion = k; q.volume = 0.5f; return q; });
}
