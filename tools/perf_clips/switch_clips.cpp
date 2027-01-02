/*  switch_clips.cpp -- listening clips for the "preamps nobody can hear are not run" saving (perf round 1). Listen on headphones.

        g++ -std=c++17 -O2 -I Source -I tools tools/perf_clips/switch_clips.cpp Source/dsp/AmpDSP.cpp -o switch_clips
        switch_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\PerfClips by default. Your newest clean take goes through the amp and the built-in cabinet while the amp is switched every
    1.5 seconds, and each is rendered twice: "before" (every preamp running all the time, as it was) and "after" (a preamp nobody can hear rests, and is warmed up
    with the last few milliseconds when it comes back). One shared gain, so the two of a pair are exactly as loud; in the steady parts they are identical to the bit.
      1/2  the channel knob clean -> gain -> clean ...           (a 30 ms crossfade, as always)
      3/4  a profile stands in for channel 1 and is switched on and off  (a hard switch, as always; the profile here is a tanh stand-in, not a real capture)
    The dry recording and the clips are never part of the repository. */
#include "clips_common.h"

namespace
{
struct Stand : amp::ExternalStage
{
    void process (const float* in, float* out, int n) override { for (int i = 0; i < n; ++i) out[i] = 0.5f * std::tanh (6.0f * in[i]); }
    int latencySamples() const override { return 0; }
};

std::vector<float> render (const std::vector<float>& dry, bool after, int scenario)
{
    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (clips::rate));
    amp::Amp a;
    a.prepare (clips::rate, clips::block);
    a.keepAllRunning = ! after;
    Stand stand;
    auto x = dry;

    for (size_t i = 0; i < x.size(); i += clips::block)
    {
        const double t = (double) i / clips::rate;
        const bool second = ((int) (t / 1.5) & 1) != 0;
        amp::Params p;
        p.gain1 = 0.35f; p.gain2 = 0.60f; p.volume1 = p.volume2 = 0.75f;
        p.channel = scenario == 0 && second ? 1.0f : 0.0f;
        p.nam1 = scenario == 1 && second;
        float* ch[1] = { x.data() + i };
        const int m = (int) std::min ((size_t) clips::block, x.size() - i);
        a.process (ch, 1, m, p, &stand, nullptr);
        for (int j = 0; j < m; ++j) ch[0][j] = cab.process (ch[0][j]) * amp::cabMakeupGain;
    }

    return x;
}
}

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 9.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/PerfClips");
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;

    for (int scenario = 0; scenario < 2; ++scenario)
        for (int after = 0; after < 2; ++after)
        {
            const auto r = render (seg, after != 0, scenario);
            names.push_back (std::string (scenario == 0 ? "channel switch" : "profile switch") + (after ? " after" : " before"));
            renders.push_back ({ r });
        }

    clips::writeSet (out, names, renders);
    return 0;
}
