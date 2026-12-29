/*
    tremolo_clips.cpp -- renders a dry guitar recording through the drive channel, the built-in cabinet and the tremolo (or not),
    for listening to the tremolo. Raw 32-bit float mono in, raw out. Not part of the plugin.

        g++ -std=c++17 -O2 -I Source tools/tremolo/tremolo_clips.cpp Source/dsp/AmpDSP.cpp -o tremolo_clips
        tremolo_clips <in.raw> <out.raw> <sampleRate> <amp gain 0..10> <on 0|1> [rate depth shape knobs 0..10] [hz, 0 = from rate]

    tools/tremolo/make_clips.py wraps it: it cuts the recording, renders the set and writes WAVs on one shared gain.
*/
#include "dsp/AmpDSP.h"
#include "dsp/fx/Tremolo.h"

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
    amp::fx::TremoloParams tp;

    if (argc >= 9)
        tp = { (float) std::atof (argv[6]) / 10.0f, (float) std::atof (argv[7]) / 10.0f, (float) std::atof (argv[8]) / 10.0f, argc >= 10 ? (float) std::atof (argv[9]) : 0.0f };

    std::vector<float> x;
    {
        FILE* f = std::fopen (argv[1], "rb");
        if (f == nullptr) return 2;
        float v[4096];
        size_t n;
        while ((n = std::fread (v, sizeof (float), 4096, f)) > 0) x.insert (x.end(), v, v + n);
        std::fclose (f);
    }

    amp::fx::Tremolo trem;
    trem.prepare (rate, 512, 1);
    trem.setParams (tp);
    trem.reset();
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
        amp.process (ch, 1, n, params);

        for (int i = 0; i < n; ++i)
            x[start + (size_t) i] = cab.process (x[start + (size_t) i]) * amp::cabMakeupGain;

        if (on)
            trem.process (ch, 1, n);   // after the cabinet, as in the chain
    }

    FILE* f = std::fopen (argv[2], "wb");
    std::fwrite (x.data(), sizeof (float), x.size(), f);
    std::fclose (f);
    return 0;
}
