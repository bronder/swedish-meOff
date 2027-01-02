// Loads a profile through the DLL proxy and prints a checksum and the time, to compare the AVX2 engine with the one for any PC (SHRED_NAM_FORCE_BASELINE=1).
#include "dsp/NamModel.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>
int main (int argc, char** argv)
{
    shrednam::Info info;
    auto m = shrednam::Model::load (argv[1], 48000.0, 64, info);
    if (! m) { std::printf ("load failed: %s\n", info.error.c_str()); return 1; }
    std::vector<float> in (64), out (64);
    double sum = 0.0; unsigned long long ticks = 0;
    for (int b = 0; b < 3000; ++b)
    {
        for (int i = 0; i < 64; ++i) in[(size_t) i] = 0.3f * std::sin (0.05f * (float) (b * 64 + i)) + 0.1f * std::sin (0.31f * (float) (b * 64 + i));
        auto t0 = std::chrono::steady_clock::now();
        m->process (in.data(), out.data(), 64);
        ticks += (unsigned long long) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now() - t0).count();
        for (float v : out) sum += (double) v * v;
    }
    std::printf ("%s  rate %.0f  gain %.4f  energy %.6f  mean %.1f us/block\n", info.name.c_str(), info.modelRate, (double) m->levelMatchGain(), sum, ticks / 3000.0 / 1000.0);
}
