/*  wobble_clips.cpp -- listening clips for the Delay's Wobble knob (round 33).

        g++ -std=c++17 -O2 -I Source -I tools tools/wobble_clips/wobble_clips.cpp Source/dsp/AmpDSP.cpp -o wobble_clips
        wobble_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\WobbleClips by default: the same take, amp drive channel and built-in cabinet, the Analog delay after the cabinet. */
#include "clips_common.h"
#include "dsp/fx/Delay.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    clips::throughRig (seg);
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/WobbleClips");
    struct C { const char* name; bool delay; float wobble, feedback; };
    const C list[] = {
        { "off (no delay)", false, 0.5f, 0.0f },
        { "Analog delay, Wobble 0 (steady)", true, 0.0f, 0.5f },
        { "Analog delay, Wobble 3", true, 0.3f, 0.5f },
        { "Analog delay, Wobble 5 (as it was)", true, 0.5f, 0.5f },
        { "Analog delay, Wobble 7", true, 0.7f, 0.5f },
        { "Analog delay, Wobble 10 (worn tape)", true, 1.0f, 0.5f },
        { "Analog delay, Wobble 10, long wash (Repeats 7)", true, 1.0f, 0.7f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;
    for (const auto& c : list)
    {
        amp::fx::Delay d;
        d.prepare (clips::rate, clips::block, 2);
        amp::fx::DelayParams p; p.pingPong = false; p.analog = true; p.timeMs = 380.0f; p.feedback = c.feedback; p.mix = c.delay ? 0.45f : 0.0f; p.tone = 0.6f; p.wobble = c.wobble;
        d.setParams (p);
        clips::Channels x { seg, seg };
        x[0].resize (seg.size() + (size_t) (3.0 * clips::rate), 0.0f); x[1] = x[0];
        for (size_t i = 0; i < x[0].size(); i += clips::block)
        {
            float* ch[2] = { x[0].data() + i, x[1].data() + i };
            d.process (ch, 2, (int) std::min<size_t> (clips::block, x[0].size() - i));
        }
        names.push_back (c.name);
        renders.push_back (std::move (x));
    }
    clips::writeSet (out, names, renders);
    return 0;
}
