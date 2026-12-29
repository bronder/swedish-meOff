/*
    gate_clips.cpp -- renders a dry guitar recording through the noise gate (or not), the drive channel and the built-in cabinet,
    for listening to the gate. Raw 32-bit float mono in, raw out. Not part of the plugin.

        g++ -std=c++17 -O2 -I Source tools/gate/gate_clips.cpp Source/dsp/AmpDSP.cpp -o gate_clips
        gate_clips <in.raw> <out.raw> <sampleRate> <gateOn 0|1> <amp gain 0..10> [threshold release depth, knobs 0..10]

    tools/gate/make_clips.py wraps it: it cuts the recording, level-matches the pairs and writes WAVs.
*/
#include "dsp/AmpDSP.h"
#include "dsp/fx/Gate.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 6)
        return 1;

    const double rate = std::atof (argv[3]);
    const bool gateOn = std::atoi (argv[4]) != 0;
    const float gain = (float) std::atof (argv[5]) / 10.0f;
    amp::fx::GateParams gp;

    if (argc >= 9)
        gp = { (float) std::atof (argv[6]) / 10.0f, (float) std::atof (argv[7]) / 10.0f, (float) std::atof (argv[8]) / 10.0f };

    std::vector<float> x;
    {
        FILE* f = std::fopen (argv[1], "rb");
        if (f == nullptr) return 2;
        float v[4096];
        size_t n;
        while ((n = std::fread (v, sizeof (float), 4096, f)) > 0) x.insert (x.end(), v, v + n);
        std::fclose (f);
    }

    amp::fx::Gate gate;
    gate.prepare (rate, 512, 1);
    gate.setParams (gp);
    gate.reset();
    amp::Amp amp;
    amp.prepare (rate, 512);
    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (rate));
    amp::Params params;
    params.channel = 1.0f;
    params.gain2 = gain;
    params.volume2 = 0.75f;

    for (size_t start = 0; start < x.size(); start += 512)
    {
        const int n = (int) std::min<size_t> (512, x.size() - start);
        float* ch[1] = { x.data() + start };

        if (gateOn)
            gate.process (ch, 1, n);

        amp.process (ch, 1, n, params);

        for (int i = 0; i < n; ++i)
            x[start + (size_t) i] = cab.process (x[start + (size_t) i]) * amp::cabMakeupGain;
    }

    FILE* f = std::fopen (argv[2], "wb");
    std::fwrite (x.data(), sizeof (float), x.size(), f);
    std::fclose (f);
    return 0;
}
