/*  swell_clips.cpp -- listening clips for the Sustain pedal's Swell control (round 21).

        g++ -std=c++17 -O2 -I Source -I tools tools/swell_clips/swell_clips.cpp Source/dsp/AmpDSP.cpp -o swell_clips
        swell_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\SwellClips by default: the newest clean take through the Sustain pedal (Sustain 7, Bloom 7: the singing setting) with Swell at different times, then the amp (drive channel gain 6 unless a clip says clean)
    and the built-in cabinet; one shared gain for the set, loudest peak -3 dBFS, the level of each against "1 off" printed. */
#include "clips_common.h"
#include "dsp/fx/Sustain.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/SwellClips");
    struct C { const char* name; bool on; float swell; };
    const C list[] = {
        { "off (drive channel, gain 6)", false, 0 },
        { "Sustain 7, Bloom 7, Swell off", true, 0.0f },
        { "Swell 2 (0.07 s)", true, 0.2f },
        { "Swell 4 (0.15 s)", true, 0.4f },
        { "Swell 6 (0.27 s)", true, 0.6f },
        { "Swell 8 (0.5 s)", true, 0.8f },
        { "Swell 10 (0.8 s)", true, 1.0f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;
    for (const auto& c : list)
    {
        std::vector<float> x = seg;
        if (c.on)
        {
            amp::fx::Sustain s; s.prepare (clips::rate, clips::block, 1);
            amp::fx::SustainParams p; p.sustain = 0.7f; p.tone = 0.5f; p.bloom = 0.7f; p.swell = c.swell; s.setParams (p); s.reset();
            for (size_t i = 0; i < x.size(); i += clips::block) { float* ch[1] = { x.data() + i }; s.process (ch, 1, (int) std::min<size_t> (clips::block, x.size() - i)); }
        }
        clips::throughRig (x, 1.0f, 0.60f);
        names.push_back (c.name);
        renders.push_back ({ x });
    }
    clips::writeSet (out, names, renders);
    return 0;
}
