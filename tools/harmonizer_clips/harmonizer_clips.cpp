/*  harmonizer_clips.cpp -- listening clips for the Harmonizer's Chords control (round 18).

        g++ -std=c++17 -O2 -I Source -I tools tools/harmonizer_clips/harmonizer_clips.cpp Source/dsp/AmpDSP.cpp -o harmonizer_clips
        harmonizer_clips [outFolder]

    Writes to C:\Users\scott\AmpSim\HarmonizerClips by default: a strummed Am, F, C, G (made here from plucked notes, so it needs no recording), through the amp's
    drive channel and the built-in cabinet, with the Harmonizer (key A minor) in front of the amp, as in the default chain order. One shared gain for the set. */
#include "clips_common.h"
#include "dsp/fx/Pitch.h"

namespace
{
const double fs = clips::rate;

void pluck (std::vector<float>& out, double f, double start, double seconds, float level)
{
    double phase = 0.0;
    const size_t s0 = (size_t) (start * fs), len = (size_t) (seconds * fs);

    for (size_t i = 0; i < len && s0 + i < out.size(); ++i)
    {
        const double t = (double) i / fs;
        phase += 6.283185307179586 * f / fs;
        double y = 0.0;

        for (int k = 1; k <= 8 && f * k < 6000.0; ++k)
            y += std::sin (k * phase + 0.3 * k) / k * std::exp (-t * (0.6 + 0.5 * k));

        out[s0 + i] += level * (float) (y * std::exp (-t / 1.2) * std::min (1.0, t / 0.003));
    }
}
}

int main (int argc, char** argv)
{
    const clips::fs::path out = argc > 1 ? clips::fs::path (argv[1]) : clips::fs::path ("C:/Users/scott/AmpSim/HarmonizerClips");
    struct Chord { std::initializer_list<double> notes; };
    const Chord chords[] = { { { 110.0, 164.81, 220.0, 261.63, 329.63 } },      // Am
                             { { 87.31, 130.81, 174.61, 220.0, 261.63 } },      // F
                             { { 130.81, 164.81, 196.0, 261.63, 329.63 } },     // C
                             { { 98.0, 123.47, 146.83, 196.0, 246.94 } } };     // G
    std::vector<float> dry ((size_t) (10.5 * fs), 0.0f);

    for (int c = 0; c < 4; ++c)
    {
        int string = 0;

        for (double f : chords[c].notes)
            pluck (dry, f, 0.3 + c * 2.4 + 0.018 * string++, 2.3, 0.22f);
    }

    struct C { const char* name; bool on; float chords; float harmony; float interval; };
    const C list[] = {
        { "off (no harmony)", false, 0, 0, 0 },
        { "Harmonizer as it was, on chords (Chords 0: silent)", true, 0.0f, 0.5f, 3.0f / 7.0f },
        { "Chords 10, a third up (Harmony 5)", true, 1.0f, 0.5f, 3.0f / 7.0f },
        { "Chords 5, a third up (Harmony 5)", true, 0.5f, 0.5f, 3.0f / 7.0f },
        { "Chords 10, a fifth up", true, 1.0f, 0.5f, 5.0f / 7.0f },
        { "Chords 10, an octave up", true, 1.0f, 0.5f, 1.0f },
        { "Chords 10, a third down", true, 1.0f, 0.5f, 2.0f / 7.0f },
    };
    std::vector<std::string> names;
    std::vector<clips::Channels> renders;

    for (const auto& c : list)
    {
        std::vector<float> x = dry;

        if (c.on)
        {
            amp::fx::Harmonizer h;
            h.prepare (fs, clips::block, 1);
            amp::fx::HarmonizerParams p;
            p.key = 9.0f / 11.0f; p.scale = 1.0f / 5.0f; p.interval = c.interval; p.harmony = c.harmony; p.tone = 0.6f; p.chords = c.chords;
            h.setParams (p);
            h.reset();

            for (size_t i = 0; i < x.size(); i += clips::block)
            {
                float* ch[1] = { x.data() + i };
                h.process (ch, 1, (int) std::min<size_t> (clips::block, x.size() - i));
            }
        }

        clips::throughRig (x);
        names.push_back (c.name);
        renders.push_back ({ x });
    }

    clips::writeSet (out, names, renders);
    return 0;
}
