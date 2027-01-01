/*  sustain_clips.cpp -- listening clips for the Sustain pedal (round 14).

        g++ -std=c++17 -O2 -I Source -I tools tools/sustain_clips/sustain_clips.cpp Source/dsp/AmpDSP.cpp -o sustain_clips
        sustain_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\SustainClips by default: the newest clean take through the Sustain pedal, then the amp (drive channel gain 6 unless a clip says clean)
    and the built-in cabinet; one shared gain for the set, loudest peak -3 dBFS, the level of each against "1 off" printed. */
#include "clips_common.h"
#include "dsp/fx/Sustain.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/SustainClips");
    struct C { const char* name; bool on; float sustain, tone, bloom; float channel, gain; };
    const C list[] = {
        { "off (drive channel, gain 6)", false, 0, 0, 0, 1.0f, 0.60f },
        { "Sustain 3 (Tone 5, Bloom 5)", true, 0.3f, 0.5f, 0.5f, 1.0f, 0.60f },
        { "Sustain 5", true, 0.5f, 0.5f, 0.5f, 1.0f, 0.60f },
        { "Sustain 7", true, 0.7f, 0.5f, 0.5f, 1.0f, 0.60f },
        { "Sustain 10 (held hard)", true, 1.0f, 0.5f, 0.5f, 1.0f, 0.60f },
        { "Sustain 7, Bloom 0 (plain compressor)", true, 0.7f, 0.5f, 0.0f, 1.0f, 0.60f },
        { "Sustain 7, Bloom 10 (slow swell)", true, 0.7f, 0.5f, 1.0f, 1.0f, 0.60f },
        { "Sustain 7, Tone 2 (darker)", true, 0.7f, 0.2f, 0.5f, 1.0f, 0.60f },
        { "clean amp without it (channel 1, gain 3)", false, 0, 0, 0, 0.0f, 0.30f },
        { "clean amp with Sustain 7 (channel 1, gain 3)", true, 0.7f, 0.5f, 0.5f, 0.0f, 0.30f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;
    for (const auto& c : list)
    {
        std::vector<float> x = seg;
        if (c.on)
        {
            amp::fx::Sustain s; s.prepare (clips::rate, clips::block, 1);
            amp::fx::SustainParams p; p.sustain = c.sustain; p.tone = c.tone; p.bloom = c.bloom; s.setParams (p); s.reset();
            for (size_t i = 0; i < x.size(); i += clips::block) { float* ch[1] = { x.data() + i }; s.process (ch, 1, (int) std::min<size_t> (clips::block, x.size() - i)); }
        }
        clips::throughRig (x, c.channel, c.gain);
        names.push_back (c.name);
        renders.push_back ({ x });
    }
    clips::writeSet (out, names, renders);
    return 0;
}
