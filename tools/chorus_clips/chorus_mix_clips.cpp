/*  chorus_mix_clips.cpp -- listening clips for the Chorus's Mix curve: the same take through the same amp and cabinet, then the Chorus at Mix 3, 5 and 8 on the
    knob, each as it was (Mix linear) and as it is now (on the curve), for Classic, Triple and Wide. One shared gain for the set, so the level of each is
    what it is; the level against the dry is printed.

        g++ -std=c++17 -O2 -I Source -I tools tools/chorus_clips/chorus_mix_clips.cpp Source/dsp/AmpDSP.cpp -o chorus_mix_clips
        chorus_mix_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\ChorusMixClips by default. */
#include "clips_common.h"
#include "dsp/fx/Modulation.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 6.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/ChorusMixClips");
    clips::throughRig (seg, 1.0f, 0.60f);

    std::vector<std::string> names = { "dry (no pedal)" };
    std::vector<clips::Channels> renders = { { seg, seg } };

    for (int type : { 0, 2, 4 })
        for (int knob : { 3, 5, 8 })
            for (int now = 0; now < 2; ++now)
            {
                std::vector<float> l = seg, r = seg;
                amp::fx::Modulation m; m.prepare (clips::rate, clips::block, 2);
                amp::fx::ModulationParams p; p.mode = 0; p.rate = 0.4f; p.depth = 0.5f; p.chorusType = type;
                p.mix = now ? amp::fx::chorusMixAmount ((float) knob * 0.1f) : (float) knob * 0.1f;
                m.setParams (p); m.reset();

                for (size_t i = 0; i < l.size(); i += clips::block)
                {
                    float* ch[2] = { l.data() + i, r.data() + i };
                    m.process (ch, 2, (int) std::min<size_t> (clips::block, l.size() - i));
                }

                names.push_back (std::string (amp::fx::chorusTypeNames[type]) + ", Mix " + std::to_string (knob) + (now ? ", NEW (on the curve)" : ", old (linear)"));
                renders.push_back ({ l, r });
            }

    clips::writeSet (out, names, renders);
    return 0;
}
