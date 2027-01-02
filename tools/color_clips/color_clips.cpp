/*  color_clips.cpp -- listening clips for the amp's Color control (Tape, Tube, Exciter). Listen on headphones or two speakers.

        g++ -std=c++17 -O2 -I Source -I tools tools/color_clips/color_clips.cpp Source/dsp/AmpDSP.cpp -o color_clips
        color_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\ColorClips by default: the newest clean take through the amp and the built-in cabinet, first with Color off (clip 1, the
    reference: exactly what the rig sounded like before Color existed), then Tape, Tube and Exciter at 3, 5 and 10. It does this twice: the gain channel, then
    the clean channel. One shared gain for the set, loudest peak -3 dBFS; the level of each against clip 1 is printed (Color is level-matched, so they sit within a
    fraction of a dB of each other). The dry recording and the clips are never part of the repository. */
#include "clips_common.h"
#include "dsp/fx/Color.h"

#include <cstdlib>

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/ColorClips");

    const char* modeNames[3] = { "Tape", "Tube", "Exciter" };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;

    for (int channel = 1; channel >= (std::getenv ("COLOR_CLIPS_GAIN_ONLY") ? 1 : 0); --channel)
    {
        auto rig = seg;
        clips::throughRig (rig, channel == 1 ? 1.0f : 0.0f, channel == 1 ? 0.60f : 0.35f);
        const std::string where = channel == 1 ? "gain channel" : "clean channel";

        struct C { int mode; int amount; };
        const C list[] = { { -1, 0 }, { 0, 3 }, { 0, 5 }, { 0, 10 }, { 1, 3 }, { 1, 5 }, { 1, 10 }, { 2, 3 }, { 2, 5 }, { 2, 10 } };

        for (const auto& c : list)
        {
            std::vector<float> l = rig, r = rig;

            if (c.mode >= 0)
            {
                amp::fx::Color color;
                color.prepare (clips::rate, clips::block);
                color.setParams ({ c.mode, (float) c.amount * 0.1f });
                color.reset();

                for (size_t i = 0; i < l.size(); i += clips::block)
                {
                    float* ch[2] = { l.data() + i, r.data() + i };
                    color.process (ch, 2, (int) std::min<size_t> (clips::block, l.size() - i));
                }
            }

            names.push_back (where + ", " + (c.mode < 0 ? std::string ("Color off") : std::string (modeNames[c.mode]) + " " + std::to_string (c.amount)));
            renders.push_back ({ l, r });
        }
    }

    clips::writeSet (out, names, renders);
    return 0;
}
