/*
    bench.cpp -- what the wah costs next to the amp, per second of audio, on this machine (stereo, 64-sample blocks; the amp on channel 2, one channel).
    Not part of the plugin.

        g++ -std=c++17 -O2 -I Source tools/wah/bench.cpp Source/dsp/AmpDSP.cpp -o wah_bench
*/
#include "dsp/AmpDSP.h"
#include "dsp/fx/Wah.h"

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
            in[(size_t) i] = 0.3f * std::sin (0.05f * (float) i) * (i % 40000 < 20000 ? 1.0f : 0.0f) + 0.01f * u (rng);

        const auto time = [&] (int channels, auto&& process)
        {
            auto x = in, y = in;
            const auto start = std::chrono::steady_clock::now();

            for (int i = 0; i < total; i += block)
            {
                float* ch[2] = { x.data() + i, y.data() + i };
                process (ch, channels, block);
            }

            return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / seconds;   // seconds of work per second of audio
        };

        amp::fx::Wah wah;
        wah.prepare (rate, block, 2);
        amp::fx::WahParams p;
        p.autoSweep = 0.0f;
        wah.setParams (p);
        amp::fx::Wah autoWah;
        autoWah.prepare (rate, block, 2);
        p.autoSweep = 1.0f;
        p.pedal = 0.0f;
        autoWah.setParams (p);
        amp::Amp amp;
        amp.prepare (rate, block);
        amp::Params params;
        params.channel = 1.0f;
        params.gain2 = 0.8f;

        const double m = time (2, [&] (float* const* ch, int n, int b) { wah.process (ch, n, b); });
        const double a = time (2, [&] (float* const* ch, int n, int b) { autoWah.process (ch, n, b); });
        const double r = time (1, [&] (float* const* ch, int n, int b) { amp.process (ch, n, b, params); });
        std::printf ("%6.0f Hz: wah (manual) %.4f%% of one core, wah (Auto 10) %.4f%%, amp (channel 2) %.2f%%, the wah is %.2f%% of the amp\n", rate, m * 100.0, a * 100.0, r * 100.0, a / r * 100.0);
    }
}
