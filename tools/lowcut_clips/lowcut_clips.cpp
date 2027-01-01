/*  lowcut_clips.cpp -- listening clips for the Reverb's Low cut (round 34).

        g++ -std=c++17 -O2 -I Source -I tools tools/lowcut_clips/lowcut_clips.cpp Source/dsp/AmpDSP.cpp -o lowcut_clips
        lowcut_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\LowCutClips by default. The room is the app's own impulse (amp::makeRoomImpulse, both channels) convolved with the amp and cabinet
    output; the wet level is the app's Room knob (5 = 0.12) with the impulse energy-normalised like the app's convolver, which is close but not the same as the app's
    exact level, so the clips compare against each other, not against the app. Low cut is a ReverbLowCut in front of the convolution, as in the app. */
#include "clips_common.h"
#include "dsp/fx/LowCut.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 10.0)) return 1;
    clips::throughRig (seg);
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/LowCutClips");
    const auto rate = clips::rate;
    struct C { const char* name; float roomKnob, cutKnob; int type; };
    const C list[] = {
        { "off (no reverb)", 0.0f, 0.0f, 0 },
        { "hall as it was (Room 6, Low cut 0)", 6.0f, 0.0f, 2 },
        { "hall, Low cut 3 (about 100 Hz)", 6.0f, 3.0f, 2 },
        { "hall, Low cut 5 (about 170 Hz)", 6.0f, 5.0f, 2 },
        { "hall, Low cut 8 (about 350 Hz)", 6.0f, 8.0f, 2 },
        { "room as it was (Room 5, Low cut 0)", 5.0f, 0.0f, 0 },
        { "room, Low cut 5", 5.0f, 5.0f, 0 },
        { "plate, Low cut 0", 6.0f, 0.0f, 1 },
        { "plate, Low cut 5", 6.0f, 5.0f, 1 },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;
    for (const auto& c : list)
    {
        clips::Channels x { seg, seg };
        x[0].resize (seg.size() + (size_t) (4.0 * rate), 0.0f); x[1] = x[0];

        if (c.roomKnob > 0.0f)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                auto ir = amp::makeRoomImpulse (rate, (unsigned) (ch + 1), 0.5f, 0.5f, 0.5f, c.type);
                double e = 0.0; for (float v : ir) e += (double) v * v;
                const float norm = 0.125f / (float) std::sqrt (e + 1e-12);
                amp::fx::ReverbLowCut lc; lc.prepare (rate); lc.reset();
                std::vector<float> in = x[(size_t) ch];
                for (size_t i = 0; i < in.size(); i += 64) { lc.setKnob (c.cutKnob); if (lc.active()) lc.process (in.data() + i, (int) std::min<size_t> (64, in.size() - i)); }
                const auto wet = clips::convolve (in, ir);
                const float level = c.roomKnob * (0.12f / 5.0f) * norm * 8.0f;   // 8: the app's convolver is also scaled to its own sample rate and channel count
                for (size_t i = 0; i < x[(size_t) ch].size(); ++i) x[(size_t) ch][i] += wet[i] * level;
            }
        }
        names.push_back (c.name);
        renders.push_back (std::move (x));
    }
    clips::writeSet (out, names, renders);
    return 0;
}
