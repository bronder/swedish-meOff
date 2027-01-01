/*
    bench.cpp -- what the tremolo costs next to the amp, per second of audio, on this machine. Not part of the plugin.

        g++ -std=c++17 -O2 -I Source tools/tremolo/bench.cpp Source/dsp/AmpDSP.cpp -o tremolo_bench
*/
#include "dsp/AmpDSP.h"
#include "dsp/fx/Tremolo.h"

#include <chrono>
#include <cstdio>
#include <vector>

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const int seconds = 20, block = 64, total = (int) rate * seconds;
        std::vector<float> in ((size_t) total);

        for (int i = 0; i < total; ++i)
            in[(size_t) i] = 0.3f * std::sin (0.05f * (float) i);

        const auto time = [&] (auto&& process)
        {
            auto x = in;
            const auto start = std::chrono::steady_clock::now();

            for (int i = 0; i < total; i += block)
            {
                float* ch[2] = { x.data() + i, x.data() + i };
                process (ch, block);
            }

            return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / seconds;   // seconds of work per second of audio
        };

        const char* names[3] = { "sine", "triangle", "square" };
        double worst = 0.0;

        for (int s = 0; s < 3; ++s)
        {
            amp::fx::Tremolo trem;
            trem.prepare (rate, block, 2);
            trem.setParams ({ 0.6f, 0.7f, 0.5f * (float) s, 0.0f });
            trem.reset();
            const double t = time ([&] (float* const* ch, int n) { trem.process (ch, 2, n); });
            std::printf ("%6.0f Hz: tremolo (%s, stereo) %.4f%% of one core\n", rate, names[s], t * 100.0);
            worst = std::max (worst, t);
        }

        {   // Pan at full: the right side's own wave (separate buffers, as in the plugin)
            amp::fx::Tremolo trem;
            trem.prepare (rate, block, 2);
            trem.setParams ({ 0.6f, 0.7f, 1.0f, 0.0f, 1.0f });
            trem.reset();
            auto left = in, right = in;
            const auto start = std::chrono::steady_clock::now();

            for (int i = 0; i < total; i += block)
            {
                float* ch[2] = { left.data() + i, right.data() + i };
                trem.process (ch, 2, block);
            }

            const double t = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / seconds;
            std::printf ("%6.0f Hz: tremolo (square, Pan 10, stereo) %.4f%% of one core\n", rate, t * 100.0);
            worst = std::max (worst, t);
        }

        amp::Amp amp;
        amp.prepare (rate, block);
        amp::Params params;
        params.channel = 1.0f;
        params.gain2 = 0.8f;
        const double a = time ([&] (float* const* ch, int n) { amp.process (ch, 1, n, params); });
        std::printf ("%6.0f Hz: amp (channel 2) %.2f%% of one core, the dearest tremolo is %.1f%% of the amp\n", rate, a * 100.0, worst / a * 100.0);
    }
}
