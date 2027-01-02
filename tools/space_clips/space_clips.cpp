/*  space_clips.cpp -- listening clips for the Cab page's Space control (a real stereo room after the cabinet). Listen on headphones or two speakers.

        g++ -std=c++17 -O2 -I Source -I tools tools/space_clips/space_clips.cpp Source/dsp/AmpDSP.cpp -o space_clips
        space_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    Writes to C:\Users\scott\AmpSim\SpaceClips by default: the newest clean take through the amp and the built-in cabinet, first with Space off (clip 1, the
    reference: exactly what the rig sounded like before Space existed), then Space at 2, 3, 5, 7 and 10 with the room ToneGrid installed (if it is there),
    and at 5 and 10 with the room that is built into the program. It does this twice: the clean channel, then the gain channel.
    Every clip is LEVEL-MATCHED to clip 1 (the room adds sound, so each clip is turned down until its loudness, both sides together, equals clip 1's; the
    amount it was turned down is printed), so the difference you hear is the room and not the volume. One shared gain for the set, loudest peak -3 dBFS.
    The dry recording and the clips are never part of the repository. */
#include "clips_common.h"
#include "dsp/fx/Space.h"

int main (int argc, char** argv)
{
    std::vector<float> seg;
    if (! clips::loadDry (argc, argv, seg, 0.0, 12.0)) return 1;
    const clips::fs::path out = argc > 2 ? clips::fs::path (argv[2]) : clips::fs::path ("C:/Users/scott/AmpSim/SpaceClips");

    const auto toneGrid = amp::fx::findSpaceRoom (clips::rate, {}, amp::fx::toneGridRoomPath());
    const auto builtIn = amp::fx::makeBuiltInRoom (clips::rate);
    const bool haveToneGrid = toneGrid->source == amp::fx::SpaceRoom::toneGrid;
    std::printf ("rooms: %s, and the built-in room\n", haveToneGrid ? "ToneGrid's installed room" : "(ToneGrid's is not installed here)");

    std::vector<std::string> names;
    std::vector<clips::Channels> renders;

    for (int channel = 0; channel <= 1; ++channel)
    {
        auto rig = seg;
        clips::throughRig (rig, channel == 1 ? 1.0f : 0.0f, channel == 1 ? 0.60f : 0.35f);
        const std::string where = channel == 1 ? "gain channel" : "clean channel";

        struct C { int amount; bool builtInRoom; };
        std::vector<C> list = { { 0, false } };
        for (int a : { 2, 3, 5, 7, 10 }) if (haveToneGrid) list.push_back ({ a, false });
        for (int a : { 5, 10 }) list.push_back ({ a, true });

        double referenceEnergy = 0.0;

        for (const auto& c : list)
        {
            clips::Channels r { rig, rig };

            if (c.amount > 0)
            {
                amp::fx::Space space;
                space.prepare (clips::rate, clips::block, c.builtInRoom ? builtIn : toneGrid);
                space.setAmount ((float) c.amount * 0.1f);

                for (size_t i = 0; i < rig.size(); i += clips::block)
                {
                    float* ch[2] = { r[0].data() + i, r[1].data() + i };
                    space.process (ch, 2, (int) std::min<size_t> (clips::block, rig.size() - i));
                }
            }

            // Level-match to the reference (both sides together, after the first 0.3 s).
            double energy = 0.0;
            for (const auto& side : r) for (size_t i = (size_t) (0.3 * clips::rate); i < side.size(); ++i) energy += (double) side[i] * side[i];
            if (c.amount == 0) referenceEnergy = energy;
            const float match = (float) std::sqrt (referenceEnergy / std::max (energy, 1.0e-20));
            for (auto& side : r) for (float& v : side) v *= match;

            std::printf ("   %s, Space %d, %s: turned down %.1f dB to match clip 1\n", where.c_str(), c.amount, c.builtInRoom ? "built-in room" : "ToneGrid's room", -20.0 * std::log10 (match));
            names.push_back (where + ", " + (c.amount == 0 ? std::string ("Space off") : "Space " + std::to_string (c.amount) + (c.builtInRoom ? " built-in room" : " room")));
            renders.push_back (r);
        }
    }

    clips::writeSet (out, names, renders);
    return 0;
}
