/*  sweep_clips.cpp -- listening clips for the tempo mode of the Chorus, Flanger and Phaser (round 27): one sweep a bar or two at 100 BPM, against the Rate knob's free-running speed.

        g++ -std=c++17 -O2 -I Source -I tools tools/sweep_clips/sweep_clips.cpp Source/dsp/AmpDSP.cpp -o sweep_clips
        sweep_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\SweepClips by default: the newest clean take through the amp (drive channel) and the built-in cabinet, then the modulation pedal on two
    identical sides (as the board has them), stereo wavs; one shared gain for the set, loudest peak -3 dBFS, the level of each against "1 dry" printed. */
#include "clips_common.h"
#include "dsp/fx/Modulation.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/SweepClips");
    clips::throughRig (seg, 1.0f, 0.60f);

    struct C { const char* name; int mode; float hz; float depth, mix, rate; };   // hz above 0 is tempo mode: 100 BPM, so 2 bars = 0.208 Hz, 1 bar = 0.417 Hz, 1/2 = 0.833 Hz
    const C list[] = {
        { "dry (no pedal)", -1, 0, 0, 0, 0 },
        { "Chorus, Rate 4 (free)", 0, 0.0f, 0.5f, 0.6f, 0.4f },
        { "Chorus, one sweep a bar at 100 BPM", 0, 100.0f / 60.0f / 4.0f, 0.5f, 0.6f, 0.4f },
        { "Flanger, Rate 3 (free)", 1, 0.0f, 0.6f, 0.6f, 0.3f },
        { "Flanger, one sweep 2 bars at 100 BPM", 1, 100.0f / 60.0f / 8.0f, 0.6f, 0.6f, 0.3f },
        { "Phaser, Rate 4 (free)", 2, 0.0f, 0.5f, 0.6f, 0.4f },
        { "Phaser, one sweep a bar at 100 BPM", 2, 100.0f / 60.0f / 4.0f, 0.5f, 0.6f, 0.4f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;

    for (const auto& c : list)
    {
        std::vector<float> l = seg, r = seg;

        if (c.mode >= 0)
        {
            amp::fx::Modulation m; m.prepare (clips::rate, clips::block, 2);
            amp::fx::ModulationParams p; p.mode = c.mode; p.rate = c.rate; p.depth = c.depth; p.mix = c.mix; p.hz = c.hz;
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
