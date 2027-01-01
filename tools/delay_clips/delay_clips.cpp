/*  delay_clips.cpp -- listening clips for the Delay's Duck control (round 11).

        g++ -std=c++17 -O2 -I Source -I tools tools/delay_clips/delay_clips.cpp Source/dsp/AmpDSP.cpp -o delay_clips
        delay_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\DelayClips by default: the same take, amp drive channel and built-in cabinet, the delay after the cabinet. */
#include "clips_common.h"
#include "dsp/fx/Delay.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    clips::throughRig (seg);
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/DelayClips");
    struct C { const char* name; float duck, feedback, mix; double timeMs; float ret; };
    const C list[] = {
        { "off (no delay)", 0.0f, 0.0f, 0.0f, 400.0, 0.5f },
        { "delay as it was (Duck 0, Repeats 5, Mix 4)", 0.0f, 0.5f, 0.4f, 420.0, 0.5f },
        { "Duck 3 (repeats dip a little while you play)", 0.3f, 0.5f, 0.4f, 420.0, 0.5f },
        { "Duck 5 (half way)", 0.5f, 0.5f, 0.4f, 420.0, 0.5f },
        { "Duck 8 (repeats almost gone while playing)", 0.8f, 0.5f, 0.4f, 420.0, 0.5f },
        { "Duck 6, long wash (Repeats 7, Mix 6)", 0.6f, 0.7f, 0.6f, 420.0, 0.5f },
        { "no ducking, long wash (Repeats 7, Mix 6)", 0.0f, 0.7f, 0.6f, 420.0, 0.5f },
        { "Duck 6, Return 0 (repeats back almost at once)", 0.6f, 0.5f, 0.4f, 420.0, 0.0f },
        { "Duck 6, Return 5 (as before)", 0.6f, 0.5f, 0.4f, 420.0, 0.5f },
        { "Duck 6, Return 10 (a slow swell, 1.8 s)", 0.6f, 0.5f, 0.4f, 420.0, 1.0f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;
    for (const auto& c : list)
    {
        amp::fx::Delay d;
        d.prepare (clips::rate, clips::block, 2);
        amp::fx::DelayParams p; p.pingPong = false; p.timeMs = (float) c.timeMs; p.feedback = c.feedback; p.mix = c.mix; p.tone = 0.6f; p.duck = c.duck; p.duckReturn = c.ret;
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
