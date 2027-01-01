// CPU of the Delay (with and without Duck) at 48 kHz, stereo, 64-sample blocks.   g++ -std=c++17 -O2 -I Source tools/delay/bench.cpp -o delay_bench
#include "dsp/fx/Delay.h"
#include <chrono>
#include <cstdio>
#include <vector>
int main()
{
    const double rate = 48000.0; const int block = 64, seconds = 30, blocks = (int) (rate * seconds / block);
    for (float duck : { 0.0f, 0.6f })
    {
        amp::fx::Delay d; d.prepare (rate, block, 2);
        amp::fx::DelayParams p; p.pingPong = false; p.timeMs = 420.0f; p.feedback = 0.5f; p.mix = 0.4f; p.duck = duck; d.setParams (p);
        std::vector<float> l (block), r (block);
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * (float) std::sin (0.05 * (b * block + i));
            float* ch[2] = { l.data(), r.data() }; d.process (ch, 2, block);
        }
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("Duck %.1f: %.2f%% of one core (%d s of audio in %.3f s)\n", duck, 100.0 * s / seconds, seconds, s);
    }
}
