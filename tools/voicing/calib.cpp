// Scratch: levels of the drive channel on its own, so its full-gain trim and
// clean make-up can be set from measurements.
//
//     g++ -std=c++17 -O2 -I Source tools/voicing/calib.cpp Source/dsp/AmpDSP.cpp -o calib
#include "dsp/AmpDSP.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr double rate   = 48000.0;
constexpr int    factor = 4;
constexpr double high   = rate * factor;

// The plucked F#3 as a pickup sees it: harmonics falling as 1/n, decaying,
// with a little vibrato from 0.25 s in. Same note as design.cpp.
std::vector<float> pluck (double peakLevel, double seconds = 0.75)
{
    std::mt19937 rng (11);
    std::normal_distribution<double> noise (0.0, 1.0);
    const int harmonics = 48;
    std::vector<double> amplitude ((size_t) harmonics, 0.0), phase ((size_t) harmonics, 0.0);

    for (int n = 0; n < harmonics; ++n)
        amplitude[(size_t) n] = 1.0 / (n + 1);

    std::vector<float> out ((size_t) (int) (seconds * rate), 0.0f);
    double time = 0.0;
    const double step = 1.0 / rate;

    for (auto& s : out)
    {
        const double depth = 12.0 * std::min (1.0, std::max (0.0, (time - 0.25) / 0.2));
        const double cents = depth * std::sin (2.0 * amp::pi * 5.5 * time);
        const double pitch = 185.0 * std::pow (2.0, cents / 1200.0);
        double value = 0.0;

        for (int n = 0; n < harmonics; ++n)
        {
            value += amplitude[(size_t) n] * std::exp (-time * (n + 1) / 2.5) * std::sin (phase[(size_t) n]);
            phase[(size_t) n] += 2.0 * amp::pi * (n + 1) * pitch * step;
        }

        s = (float) (value + 0.02 * noise (rng) * std::exp (-time / 0.0015));
        time += step;
    }

    float peak = 0.0f;

    for (auto s : out)
        peak = std::max (peak, std::abs (s));

    for (auto& s : out)
        s *= (float) (peakLevel / peak);

    return out;
}

// A loud, steady low note: the channel squashes this earlier than a picked
// note, so its level curve across the knob is the other one make-up must respect.
std::vector<float> loudSine()
{
    const int total = (int) (1.0 * rate);
    std::vector<float> out ((size_t) total);

    for (int i = 0; i < total; ++i)
        out[(size_t) i] = 0.3f * (float) std::sin (2.0 * amp::pi * 220.5 * i / rate);

    return out;
}

struct Levels
{
    float peak = 0.0f;
    double rms = 0.0;
};

Levels measure (float gain, const std::vector<float>& input)
{
    amp::detail::DriveChannel channel;
    channel.prepare (high);
    channel.setGain (gain);

    amp::detail::Oversampler os;
    os.prepare (factor);

    double sum = 0.0;
    float peak = 0.0f;
    int count = 0;
    float up[4], down = 0.0f;

    for (int i = 0; i < (int) (0.1 * rate); ++i)
    {
        os.upsample (0, 0.0f, up);

        for (int k = 0; k < factor; ++k)
            os.push (0, k, channel.process (up[k]), down);
    }

    for (auto s : input)
    {
        os.upsample (0, s, up);

        for (int k = 0; k < factor; ++k)
            if (os.push (0, k, channel.process (up[k]), down))
            {
                sum += (double) down * down;
                peak = std::max (peak, std::abs (down));
                ++count;
            }
    }

    return { peak, std::sqrt (sum / std::max (1, count)) };
}

double db (double x)
{
    return 20.0 * std::log10 (x + 1e-12);
}
} // namespace

int main()
{
    const auto sine = loudSine();
    std::printf ("# index gain hardPeak hardRmsDb softRmsDb sinePeak sineRmsDb  (rms over the whole run, 0.1 s of silence included)\n");

    for (int i = 0; i <= 20; ++i)
    {
        const float gain = i / 20.0f;
        const auto hard = measure (gain, pluck (0.25));
        const auto soft = measure (gain, pluck (0.06));
        const auto loud = measure (gain, sine);

        std::printf ("%d %.2f %9.5f %9.3f %9.3f %9.5f %9.3f\n",
                     i, gain, hard.peak, db (hard.rms), db (soft.rms), loud.peak, db (loud.rms));
    }

    return 0;
}
