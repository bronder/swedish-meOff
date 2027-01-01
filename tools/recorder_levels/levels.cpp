// Measures how loud the recorder's drums and keys are (RMS and peak, dBFS) at a few level settings.
//   g++ -std=c++17 -O2 -I Source tools/recorder_levels/levels.cpp -o recorder_levels
#include "dsp/fx/Drums.h"
#include "dsp/fx/Keys.h"
#include <cstdio>
#include <cmath>
#include <vector>
using namespace amp::fx;
static void report (const char* name, const std::vector<float>& x)
{
    double s = 0; float pk = 0;
    for (float v : x) { s += (double) v * v; pk = std::max (pk, std::fabs (v)); }
    std::printf ("  %-28s rms %6.1f dBFS   peak %6.1f dBFS\n", name, 10 * std::log10 (s / x.size() + 1e-20), 20 * std::log10 (pk + 1e-20));
}
int main()
{
    const double sr = 48000, spb = sr * 60 / 100;
    const int n = (int) (spb * 4 * 8);
    for (float lv : { 6.0f, 2.5f })
    {
        std::printf ("level %.1f\n", lv);
        for (int p = 0; p < 3; ++p)
        {
            Drums d; d.prepare (sr); d.setOn (true); d.setPattern (p); d.setLevel (lv); d.locate (0, spb);
            std::vector<float> o (n);
            for (int i = 0; i < n; ++i) { float l = 0, r = 0; d.tick (i, l, r); o[i] = 0.5f * (l + r); }
            char b[64]; std::snprintf (b, 64, "drums pattern %d", p); report (b, o);
        }
        for (int s = 0; s < 4; ++s)
        {
            Keys k; k.prepare (sr); k.setOn (true); k.setSound (s); k.setLevel (lv); k.fillProgression (0, 0); k.locate (0, spb);
            std::vector<float> o (n);
            for (int i = 0; i < n; ++i) { float l = 0, r = 0; k.tick (i, l, r); o[i] = 0.5f * (l + r); }
            char b[64]; std::snprintf (b, 64, "keys sound %d", s); report (b, o);
        }
    }
}
