// CPU of the Sustain pedal at 44.1, 48 and 96 kHz, stereo, 64-sample blocks.   g++ -std=c++17 -O2 -I Source tools/sustain/bench.cpp Source/dsp/AmpDSP.cpp -o sustain_bench
#include "dsp/fx/Sustain.h"
#include "dsp/AmpDSP.h"
#include <chrono>
#include <cstdio>
#include <vector>
int main()
{
    const int block = 64, seconds = 30;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const int blocks = (int) (rate * seconds / block);
        amp::fx::Sustain d; d.prepare (rate, block, 2);
        amp::fx::SustainParams p; p.sustain = 0.8f; d.setParams (p);
        std::vector<float> l (block), r (block);
        auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * (float) std::sin (0.05 * (b * block + i)) * (float) std::exp (-0.0000004 * (b * block % 200000));
            float* ch[2] = { l.data(), r.data() }; d.process (ch, 2, block);
        }
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        amp::Amp a; a.prepare (rate, block); amp::Params ap; ap.channel = 1.0f; ap.gain2 = 0.6f;
        t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i) l[(size_t) i] = 0.2f * (float) std::sin (0.05 * (b * block + i));
            float* ch[1] = { l.data() }; a.process (ch, 1, block, ap);
        }
        const double sa = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("%.0f Hz: sustain %.2f%% of one core; the amp's channel 2 alone %.1f%%\n", rate, 100.0 * s / seconds, 100.0 * sa / seconds);
    }
}
