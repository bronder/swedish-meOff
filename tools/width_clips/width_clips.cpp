/*  width_clips.cpp -- listening clips for the Width knob of the Chorus, Flanger and Phaser (round 23). Listen on headphones or two speakers.

        g++ -std=c++17 -O2 -I Source -I tools tools/width_clips/width_clips.cpp Source/dsp/AmpDSP.cpp -o width_clips
        width_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\WidthClips by default: the newest clean take through the amp (drive channel) and the built-in cabinet, then the modulation pedal on two
    identical sides (as the board has them), stereo wavs; one shared gain for the set, loudest peak -3 dBFS, the level of each against "1 dry" printed. */
#include "clips_common.h"
#include "dsp/fx/Modulation.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/WidthClips");
    clips::throughRig (seg, 1.0f, 0.60f);

    struct C { const char* name; int mode; float width; float depth, mix, rate; };
    const C list[] = {
        { "dry (no pedal)", -1, 0, 0, 0, 0 },
        { "Chorus, Width 0 (mono)", 0, 0.0f, 0.5f, 0.6f, 0.4f },
        { "Chorus, Width 5 (as it always was)", 0, 0.5f, 0.5f, 0.6f, 0.4f },
        { "Chorus, Width 10 (opposite sweeps)", 0, 1.0f, 0.5f, 0.6f, 0.4f },
        { "Flanger, Width 0", 1, 0.0f, 0.6f, 0.6f, 0.3f },
        { "Flanger, Width 10", 1, 1.0f, 0.6f, 0.6f, 0.3f },
        { "Phaser, Width 0", 2, 0.0f, 0.5f, 0.6f, 0.4f },
        { "Phaser, Width 10", 2, 1.0f, 0.5f, 0.6f, 0.4f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;

    for (const auto& c : list)
    {
        std::vector<float> l = seg, r = seg;

        if (c.mode >= 0)
        {
            amp::fx::Modulation m; m.prepare (clips::rate, clips::block, 2);
            amp::fx::ModulationParams p; p.mode = c.mode; p.rate = c.rate; p.depth = c.depth; p.mix = c.mix; p.width = c.width;
            if (c.mode != 0) p.feedback = 0.5f;
            m.setParams (p); m.reset();

            for (size_t i = 0; i < l.size(); i += clips::block)
            {
                float* ch[2] = { l.data() + i, r.data() + i };
                m.process (ch, 2, (int) std::min<size_t> (clips::block, l.size() - i));
            }
        }

        names.push_back (c.name);
        renders.push_back ({ l, r });
    }

    clips::writeSet (out, names, renders);
    return 0;
}
