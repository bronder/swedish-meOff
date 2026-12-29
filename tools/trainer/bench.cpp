/*  Speed trainer cost: the metronome's own cost per block, plain and with the trainer on (the trainer adds one comparison and
    a division per beat). Builds with any C++17 compiler; to compare with the metronome before the trainer, point -I at a folder holding
    the old Metronome.h under dsp/fx/ and build with -DPLAIN_ONLY:

        g++ -std=c++17 -O2 -I Source tools/trainer/bench.cpp -o bench
        ./bench
*/
#include "dsp/fx/Metronome.h"
#include <chrono>
#include <cstdio>
#include <vector>

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const int block = 64;
        const int blocks = (int) (rate * 60.0 / block);   // a minute of audio
        std::vector<float> l ((size_t) block), r ((size_t) block);
        float* ch[2] = { l.data(), r.data() };

        for (int mode = 0; mode < 3; ++mode)
        {
#ifdef PLAIN_ONLY
            if (mode == 2) continue;
#endif
            amp::fx::Metronome m;
            m.prepare (rate, block, 2);
            amp::fx::MetronomeParams p;
            p.running = mode != 0;
            p.bpm = 140.0f;
#ifndef PLAIN_ONLY
            p.trainer = mode == 2;
            p.stepBpm = 5.0f; p.everyBars = 1; p.topBpm = 200.0f;
#endif
            m.setParams (p);
            double sink = 0.0;
            const auto t0 = std::chrono::steady_clock::now();

            for (int b = 0; b < blocks; ++b)
            {
                std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f);
                m.process (ch, 2, block);
                sink += l[3];
            }

            const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            std::printf ("%6.0f Hz, %s: %.4f%% of one core (%g)\n", rate, mode == 0 ? "stopped        " : mode == 1 ? "plain, running " : "trainer running", seconds / 60.0 * 100.0, sink * 0.0);
        }
    }
}
