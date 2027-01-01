// Writes short WAV clips of the recorder's synthesised drums and keys, for comparing with other sounds.
//   g++ -std=c++17 -O2 -I Source tools/recorder_levels/synth_clips.cpp -o synth_clips && synth_clips <folder>
#include "dsp/fx/Drums.h"
#include "dsp/fx/Keys.h"
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
using namespace amp::fx;
static void writeWav (const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int rate)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    const uint32_t n = (uint32_t) l.size(), bytes = n * 4;
    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f); u32 (16); u16 (1); u16 (2); u32 ((uint32_t) rate); u32 ((uint32_t) rate * 4); u16 (4); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        const int16_t a = (int16_t) std::lround (std::fmax (-1.0f, std::fmin (1.0f, l[i])) * 32767.0f), b = (int16_t) std::lround (std::fmax (-1.0f, std::fmin (1.0f, r[i])) * 32767.0f);
        std::fwrite (&a, 2, 1, f); std::fwrite (&b, 2, 1, f);
    }
    std::fclose (f);
}
int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    const int sr = 44100;
    {
        const double spb = sr * 60.0 / 100.0;
        const int n = (int) (spb * 4 * 6);
        Drums d; d.prepare (sr); d.setOn (true); d.setPattern (0); d.setLevel (6.0f); d.setFillEvery (4); d.locate (0, spb);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i) d.tick (i, l[i], r[i]);
        writeWav (dir + "/drums_current_synth.wav", l, r, sr);
    }
    for (int s = 0; s < Keys::soundCount; ++s)
    {
        const double spb = sr * 60.0 / 90.0;
        const int n = (int) (spb * 4 * 8 + sr * 2.5);
        Keys k; k.prepare (sr); k.setOn (true); k.setSound (s); k.setLevel (6.0f); k.fillProgression (0, 0);
        std::vector<float> l (n), r (n);
        for (int half = 0; half < 2; ++half)
        {
            k.setStyle (half == 0 ? 0 : 2);
            const int from = (int) (spb * 16 * half), to = (int) (spb * 16 * (half + 1));
            k.locate (from, spb);
            for (int i = from; i < to; ++i) k.tick (i, l[i], r[i]);
            if (half == 0) { k.setStyle (2); }
        }
        writeWav (dir + "/keys_current_synth_" + Keys::soundName (s) + ".wav", l, r, sr);
    }
}
