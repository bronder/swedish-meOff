/*
    modulation_clips.cpp -- renders a dry guitar recording through the drive channel, the built-in cabinet and the modulation block (or not),
    in stereo (the block makes the width), for listening. Raw 32-bit float mono in, raw interleaved stereo out. Not part of the plugin.

        g++ -std=c++17 -O2 -I Source tools/modulation/modulation_clips.cpp Source/dsp/AmpDSP.cpp -o modulation_clips
        modulation_clips <in.raw> <out.raw> <sampleRate> <amp gain 0..10> <on 0|1> [mode 0..2 rate depth mix knobs 0..10]

    tools/modulation/make_clips.py wraps it: it cuts the recording, renders the set and writes WAVs on one shared gain.
*/
#include "dsp/AmpDSP.h"
#include "dsp/fx/Modulation.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 6)
        return 1;

    const double rate = std::atof (argv[3]);
    const float gain = (float) std::atof (argv[4]) / 10.0f;
    const bool on = std::atoi (argv[5]) != 0;
    amp::fx::ModulationParams mp;

    if (argc >= 10)
        mp = { (float) std::atof (argv[7]) / 10.0f, (float) std::atof (argv[8]) / 10.0f, (float) std::atof (argv[9]) / 10.0f, std::atoi (argv[6]) };

    std::vector<float> x;
    {
        FILE* f = std::fopen (argv[1], "rb");
        if (f == nullptr) return 2;
        float v[4096];
        size_t n;
        while ((n = std::fread (v, sizeof (float), 4096, f)) > 0) x.insert (x.end(), v, v + n);
        std::fclose (f);
    }

    amp::fx::Modulation mod;
    mod.prepare (rate, 512, 2);
    mod.setParams (mp);
    mod.reset();
    amp::Amp amp;
    amp.prepare (rate, 512);
    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (rate));
    amp::Params params;
    params.channel = 1.0f;
    params.gain2 = gain;
    params.volume2 = 0.75f;
    std::vector<float> out (x.size() * 2);
    std::vector<float> left (512), right (512);

    for (size_t start = 0; start < x.size(); start += 512)
    {
        const int n = (int) std::min<size_t> (512, x.size() - start);
        float* ch[1] = { x.data() + start };
        amp.process (ch, 1, n, params);

        for (int i = 0; i < n; ++i)
            left[(size_t) i] = right[(size_t) i] = cab.process (x[start + (size_t) i]) * amp::cabMakeupGain;

        float* both[2] = { left.data(), right.data() };

        if (on)
            mod.process (both, 2, n);   // after the cabinet, as in the chain

        for (int i = 0; i < n; ++i)
        {
            out[2 * (start + (size_t) i)] = left[(size_t) i];
            out[2 * (start + (size_t) i) + 1] = right[(size_t) i];
        }
    }

    FILE* f = std::fopen (argv[2], "wb");
    std::fwrite (out.data(), sizeof (float), out.size(), f);
    std::fclose (f);
    return 0;
}
