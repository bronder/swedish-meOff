/*  tremolo_clips.cpp -- listening clips for the Tremolo's Pan control (round 15).

        g++ -std=c++17 -O2 -I Source -I tools tools/tremolo_clips/tremolo_clips.cpp Source/dsp/AmpDSP.cpp -o tremolo_clips
        tremolo_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\TremoloClips by default: the same take, amp drive channel and built-in cabinet, the tremolo after the cabinet, in stereo (listen on headphones). */
#include "clips_common.h"
#include "dsp/fx/Tremolo.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    clips::throughRig (seg);
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/TremoloClips");
    struct C { const char* name; bool on; float rate, depth, shape, pan; };
    const C list[] = {
        { "off", false, 0, 0, 0, 0 },
        { "tremolo as it was (Rate 6, Depth 5, Pan 0)", true, 0.6f, 0.5f, 0.0f, 0.0f },
        { "Pan 3 (a slight shimmer between the sides)", true, 0.6f, 0.5f, 0.0f, 0.3f },
        { "Pan 6", true, 0.6f, 0.5f, 0.0f, 0.6f },
        { "Pan 10, Depth 5 (the sides take turns, never silent)", true, 0.6f, 0.5f, 0.0f, 1.0f },
        { "Pan 10, Depth 10, Rate 4 (a full swing from side to side)", true, 0.4f, 1.0f, 0.0f, 1.0f },
        { "Pan 10, Depth 10, Rate 7, triangle", true, 0.7f, 1.0f, 0.5f, 1.0f },
        { "Pan 10, Depth 8, Rate 5, soft square (a ping-pong chop)", true, 0.5f, 0.8f, 1.0f, 1.0f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;
    for (const auto& c : list)
    {
        clips::Channels x { seg, seg };
        if (c.on)
        {
            amp::fx::Tremolo t;
            t.prepare (clips::rate, clips::block, 2);
            amp::fx::TremoloParams p; p.rate = c.rate; p.depth = c.depth; p.shape = c.shape; p.pan = c.pan;
            t.setParams (p); t.reset();
            for (size_t i = 0; i < x[0].size(); i += clips::block)
            {
                float* ch[2] = { x[0].data() + i, x[1].data() + i };
                t.process (ch, 2, (int) std::min<size_t> (clips::block, x[0].size() - i));
            }
        }
        names.push_back (c.name);
        renders.push_back (std::move (x));
    }
    clips::writeSet (out, names, renders);
    return 0;
}
