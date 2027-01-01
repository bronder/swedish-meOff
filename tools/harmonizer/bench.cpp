// CPU of the Harmonizer with and without Chords, at 44.1, 48 and 96 kHz, stereo, 64-sample blocks, on a strummed chord.
//   g++ -std=c++17 -O2 -I Source tools/harmonizer/bench.cpp Source/dsp/AmpDSP.cpp -o harmonizer_bench
#include "dsp/fx/Pitch.h"
#include "dsp/AmpDSP.h"
#include <chrono>
#include <cstdio>
#include <vector>
int main()
{
    const int block = 64, seconds = 20;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (float chords : { 0.0f, 1.0f })
        {
            const int blocks = (int) (rate * seconds / block);
            amp::fx::Harmonizer h; h.prepare (rate, block, 2);
            amp::fx::HarmonizerParams p; p.chords = chords; h.setParams (p);
            std::vector<float> l (block), r (block);
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const double t = (double) (b * block + i) / rate;
                    l[(size_t) i] = r[(size_t) i] = 0.15f * (float) (std::sin (6.2831853 * 110.0 * t) + std::sin (6.2831853 * 164.8 * t) + std::sin (6.2831853 * 220.0 * t) + std::sin (6.2831853 * 261.6 * t));
                }
                float* ch[2] = { l.data(), r.data() }; h.process (ch, 2, block);
            }
            const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / seconds;
            std::printf ("%6.0f Hz: Harmonizer, Chords %s, on a chord: %.3f%% of one core\n", rate, chords > 0.0f ? "10" : "0 ", s * 100.0);
        }
}
