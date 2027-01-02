/*  chorus_clips.cpp -- listening clips for the Chorus pedal's types and Tone: the same take through the same amp and cabinet, then the Chorus pedal set the same
    (Rate 4, Depth 5, Mix 6) in each type, each clip matched to the same loudness as Classic so you hear the sound, not the level.

        g++ -std=c++17 -O2 -I Source -I tools tools/chorus_clips/chorus_clips.cpp Source/dsp/AmpDSP.cpp -o chorus_clips
        chorus_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\ChorusClips by default (stereo wavs, one shared gain for the set, loudest peak -3 dBFS). */
#include "clips_common.h"
#include "dsp/fx/Modulation.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 10.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/ChorusClips");
    clips::throughRig (seg, 1.0f, 0.60f);

    struct C { const char* name; int type; float tone; };
    const C list[] = {
        { "dry (no pedal)", -1, 10.0f },
        { "Classic (the chorus as it was)", 0, 10.0f },
        { "Classic, Tone 5 (highs of the effect softened)", 0, 5.0f },
        { "Single", 1, 10.0f },
        { "Triple", 2, 10.0f },
        { "Warm", 3, 10.0f },
        { "Wide", 4, 10.0f },
        { "Wide, Tone 6", 4, 6.0f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;
    double classicDb = 0.0;

    for (const auto& c : list)
    {
        std::vector<float> l = seg, r = seg;

        if (c.type >= 0)
        {
            amp::fx::Modulation m; m.prepare (clips::rate, clips::block, 2);
            amp::fx::ModulationParams p; p.mode = 0; p.rate = 0.4f; p.depth = 0.5f; p.mix = 0.6f; p.chorusType = c.type; p.tone = c.tone;
            m.setParams (p); m.reset();

            for (size_t i = 0; i < l.size(); i += clips::block)
            {
                float* ch[2] = { l.data() + i, r.data() + i };
                m.process (ch, 2, (int) std::min<size_t> (clips::block, l.size() - i));
            }

            // match each to Classic's loudness (both sides together, after the first 0.3 s)
            const size_t from = (size_t) (0.3 * clips::rate);
            const double db = 0.5 * (clips::rmsDb (l, from) + clips::rmsDb (r, from));
            if (c.type == 0 && c.tone >= 10.0f) classicDb = db;
            else if (classicDb != 0.0)
            {
                const float g = (float) std::pow (10.0, (classicDb - db) / 20.0);
                for (auto& v : l) v *= g;
                for (auto& v : r) v *= g;
            }
        }

        names.push_back (c.name);
        renders.push_back ({ l, r });
    }

    clips::writeSet (out, names, renders);
    return 0;
}
