/*  reverb_clips.cpp -- listening clips for the Reverb's Pre-delay (round 12).

        g++ -std=c++17 -O2 -I Source -I tools tools/reverb_clips/reverb_clips.cpp Source/dsp/AmpDSP.cpp -o reverb_clips
        reverb_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\ReverbClips by default. The room is the app's own impulse (amp::makeRoomImpulse, both channels) convolved with the amp and cabinet
    output; the wet level is the app's Room knob (5 = 0.12) with the impulse energy-normalised like the app's convolver, which is close but not the same as the app's
    exact level, so the clips compare against each other, not against the app. Pre-delay is a PreDelay in front of the convolution, as in the app. */
#include "clips_common.h"
#include "dsp/fx/PreDelay.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 10.0)) return 1;
    clips::throughRig (seg);
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/ReverbClips");
    const auto rate = clips::rate;
    struct C { const char* name; float roomKnob, preKnob; int type; };
    const C list[] = {
        { "off (no reverb)", 0.0f, 0.0f, 0 },
        { "room as it was (Room 5, Pre-delay 0)", 5.0f, 0.0f, 0 },
        { "Pre-delay 2 (24 ms)", 5.0f, 2.0f, 0 },
        { "Pre-delay 4 (48 ms)", 5.0f, 4.0f, 0 },
        { "Pre-delay 7 (84 ms)", 5.0f, 7.0f, 0 },
        { "hall as it was (Room 6, Pre-delay 0)", 6.0f, 0.0f, 2 },
        { "hall with Pre-delay 5 (60 ms)", 6.0f, 5.0f, 2 },
        { "plate with Pre-delay 3 (36 ms)", 6.0f, 3.0f, 1 },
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
                amp::fx::PreDelay pd; pd.prepare (rate); pd.setMs (amp::fx::preDelayMs (c.preKnob)); pd.reset();
                std::vector<float> in = x[(size_t) ch];
                if (pd.active()) for (size_t i = 0; i < in.size(); i += 64) pd.process (in.data() + i, (int) std::min<size_t> (64, in.size() - i));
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
