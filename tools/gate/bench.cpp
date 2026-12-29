/*
    bench.cpp -- what the gate costs next to the amp, per second of audio, on this machine. Not part of the plugin.

        g++ -std=c++17 -O2 -I Source tools/gate/bench.cpp Source/dsp/AmpDSP.cpp -o gate_bench
*/
#include "dsp/AmpDSP.h"
#include "dsp/fx/Gate.h"

#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const int seconds = 20, block = 64, total = (int) rate * seconds;
        std::vector<float> in ((size_t) total);
        std::mt19937 rng (1);
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);

        for (int i = 0; i < total; ++i)
            in[(size_t) i] = 0.3f * std::sin (0.05f * (float) i) * (i % 40000 < 20000 ? 1.0f : 0.0f) + 0.0003f * u (rng);

        const auto time = [&] (auto&& process)
        {
            auto x = in;
            const auto start = std::chrono::steady_clock::now();

            for (int i = 0; i < total; i += block)
            {
                float* ch[1] = { x.data() + i };
                process (ch, block);
            }

            return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / seconds;   // seconds of work per second of audio
        };

        amp::fx::Gate gate;
        gate.prepare (rate, block, 1);
        gate.setParams ({});
        amp::Amp amp;
        amp.prepare (rate, block);
        amp::Params params;
        params.channel = 1.0f;
        params.gain2 = 0.8f;

        const double g = time ([&] (float* const* ch, int n) { gate.process (ch, 1, n); });
        const double a = time ([&] (float* const* ch, int n) { amp.process (ch, 1, n, params); });
        std::printf ("%6.0f Hz: gate %.4f%% of one core, amp (channel 2) %.2f%%, gate is %.1f%% of the amp\n", rate, g * 100.0, a * 100.0, g / a * 100.0);
    }
}
