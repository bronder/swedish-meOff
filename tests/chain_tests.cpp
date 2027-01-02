// Checks for the chain order rules in Source/Blocks.h. Plain C++17:
//   g++ -std=c++17 -I Source tests/chain_tests.cpp -o chain_tests && ./chain_tests
#include "Blocks.h"

#include <cstdio>

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("   %s  %s\n", ok ? "ok  " : "FAIL", what); failures += ! ok; }

int main()
{
    using namespace blocks;
    const Order d = defaultOrder();

    check (isValid (d), "default order is valid");
    check (fromString (toString (d)) == d, "save/load round trip");
    check (fromString (toString (d)) == d, "string round trip");
    check (fromString ("") == d, "empty text gives the default");
    check (fromString ("garbage,more") == d, "unreadable text gives the default");
    check (fromString ("cab,amp") == d, "cab before amp is refused");

    // A shorter saved order (from a build with fewer blocks) gains the missing ones near their default places.
    const Order old = fromString ("amp,cab,reverb");
    check (isValid (old), "partial order is repaired to a valid one");
    check (indexOf (old, Amp) < indexOf (old, Cab) && indexOf (old, Cab) < indexOf (old, Reverb), "repair keeps the saved sequence");
    check (indexOf (old, Comp) < indexOf (old, Amp), "a missing pre-amp block lands before the amp");
    check (indexOf (old, Delay) > indexOf (old, Cab), "a missing post-amp block lands after the cabinet");

    // The gate: first in the default chain, absent from a saved order made before it existed, placed at the front on load.
    check (d[0] == Gate && indexOf (d, Gate) < indexOf (d, Comp), "the gate is first in the default order");
    const Order before = fromString ("comp,boost,drive,amp,cab,eq,delay,reverb");
    check (before[0] == Gate && indexOf (before, Comp) == 1, "an order saved before the gate gains it at the front, the rest unchanged");
    check (info (Gate).onId != nullptr && ! info (Gate).defaultOn, "the gate starts off");
    check (fromString (toString (moved (d, Gate, Delay))) == moved (d, Gate, Delay), "a moved gate survives saving and loading (36 bits)");
    check (indexOf (moved (d, Gate, Amp), Gate) == indexOf (moved (d, Gate, Amp), Amp) - 1, "the gate can sit right before the amp");
    check (moved (d, Gate, -1)[Count - 1] == Gate, "the gate can go to the very end");

    // The tremolo: after the EQ and before the delay by default; an order saved before it gains it in that place, the rest unchanged.
    check (indexOf (d, Trem) == indexOf (d, Eq) + 1 && indexOf (d, Trem) == indexOf (d, Delay) - 4 && indexOf (d, Trem) > indexOf (d, Cab), "the tremolo is after the EQ and before the modulation and the delay by default");
    const Order beforeTrem = fromString ("gate,comp,boost,drive,amp,cab,eq,delay,reverb");
    check (beforeTrem == d, "an order saved before the tremolo and the modulation gains them between the EQ and the delay, the rest unchanged");
    const Order movedEq = fromString ("gate,comp,boost,drive,amp,cab,delay,reverb,eq");
    check (indexOf (movedEq, Trem) == indexOf (movedEq, Eq) + 1 && isValid (movedEq), "if the EQ was dragged away, the missing tremolo lands just after it (its default neighbour)");
    check (info (Trem).onId != nullptr && ! info (Trem).defaultOn && info (Trem).movable, "the tremolo starts off and can be dragged");
    check (fromString (toString (moved (d, Trem, Comp))) == moved (d, Trem, Comp) && isValid (moved (d, Trem, Comp)), "a moved tremolo survives saving and loading (40 bits)");
    check (indexOf (moved (d, Trem, Amp), Trem) == indexOf (moved (d, Trem, Amp), Amp) - 1, "the tremolo can sit right before the amp");
    check (moved (d, Trem, -1)[Count - 1] == Trem, "the tremolo can go to the very end");
    check (info (Trem).numKnobs == 4 && std::string (info (Trem).knobs[0].id) == "trem.rate" && std::string (info (Trem).knobs[3].id) == "trem.pan" && std::string (info (Trem).onId) == "trem.on", "its parameter ids are trem.on, trem.rate, trem.depth, trem.shape, trem.pan");

    // The modulation block (chorus, flanger, phaser): after the tremolo and before the delay by default.
    check (indexOf (d, Chorus) == indexOf (d, Trem) + 1 && indexOf (d, Flanger) == indexOf (d, Chorus) + 1 && indexOf (d, Mod) == indexOf (d, Flanger) + 1 && indexOf (d, Mod) == indexOf (d, Delay) - 1,
           "the chorus, flanger and phaser follow the tremolo and come before the delay by default");
    const Order beforeMod = fromString ("gate,comp,boost,drive,amp,cab,eq,trem,delay,reverb");
    check (beforeMod == d, "an order saved before the modulation block gains it between the tremolo and the delay, the rest unchanged");
    check (info (Mod).onId != nullptr && ! info (Mod).defaultOn && info (Mod).movable, "the modulation block starts off and can be dragged");
    check (fromString (toString (moved (d, Mod, Comp))) == moved (d, Mod, Comp) && isValid (moved (d, Mod, Comp)), "a moved modulation block survives saving and loading (44 bits)");
    check (indexOf (moved (d, Mod, Amp), Mod) == indexOf (moved (d, Mod, Amp), Amp) - 1, "the modulation block can sit right before the amp");
    check (moved (d, Mod, -1)[Count - 1] == Mod, "the modulation block can go to the very end");
    check (info (Mod).numKnobs == 6 && std::string (info (Mod).knobs[0].id) == "mod.rate" && std::string (info (Mod).knobs[2].id) == "mod.mix" && std::string (info (Mod).knobs[3].id) == "mod.feedback" &&
           std::string (info (Mod).knobs[4].id) == "mod.width" && std::string (info (Mod).knobs[5].id) == "mod.lowcut" && std::string (info (Mod).onId) == "mod.on",
           "the phaser keeps its ids (mod.on, mod.rate, mod.depth, mod.mix) and gains mod.feedback, mod.width and mod.lowcut");
    check (info (Chorus).numKnobs == 6 && std::string (info (Chorus).knobs[3].id) == "chorus.width" && std::string (info (Chorus).knobs[4].id) == "chorus.lowcut" && std::string (info (Chorus).knobs[5].id) == "chorus.tone" &&
           std::string (info (Chorus).onId) == "chorus.on" && info (Flanger).numKnobs == 7 && std::string (info (Flanger).knobs[5].id) == "flanger.width" && std::string (info (Flanger).knobs[6].id) == "flanger.lowcut" &&
           std::string (info (Flanger).knobs[3].id) == "flanger.manual" && std::string (info (Flanger).knobs[4].id) == "flanger.feedback",
           "the chorus has rate, depth, mix, width, low cut and tone; the flanger adds manual, feedback, width and low cut");
    check (Count == 23 && Wah == 21 && Sustain == 22 && Mod == 10 && Chorus == 11 && Flanger == 12 && Jade == 13 && Gnaw == 16 && Fuzz == 17 && Octave == 18 && Harmonizer == 19 && Contour == 20 && Wah == 21, "the modulation block takes the next id after the tremolo, so no earlier block's id changed");

    const Order eqFirst = moved (d, Eq, Comp);
    check (indexOf (eqFirst, Eq) == indexOf (eqFirst, Comp) - 1 && isValid (eqFirst), "EQ can be dragged in front of the compressor");
    const Order delayBeforeAmp = moved (d, Delay, Amp);
    check (indexOf (delayBeforeAmp, Delay) == indexOf (delayBeforeAmp, Amp) - 1, "an effect can sit just before the amp");
    check (moved (d, Amp, Comp) == d, "the amp does not move");
    check (moved (d, Cab, Comp) == d, "the cabinet does not move");
    const Order toEnd = moved (d, Comp, -1);
    check (toEnd[Count - 1] == Comp && isValid (toEnd), "a block can go to the end");
    check (moved (d, Comp, Comp) == d, "dropping a block on itself changes nothing");

    check (tidied (d) == d, "tidying the default order changes nothing");
    const Order mess = moved (moved (moved (d, Delay, Comp), Drive, -1), Eq, Gate);
    const Order clean = tidied (mess);
    check (isValid (clean), "a tidied order is valid");
    check (indexOf (clean, Drive) < indexOf (clean, Amp) && indexOf (clean, Delay) > indexOf (clean, Cab) && indexOf (clean, Eq) > indexOf (clean, Cab),
           "tidy up: before-amp kinds go in front of the amp, the rest after the cabinet");
    check (indexOf (clean, Gate) < indexOf (clean, Comp) && indexOf (clean, Comp) < indexOf (clean, Boost), "tidy up keeps the order within each side");
    check (tidied (clean) == clean, "tidying twice is the same as once");
    check (isBeforeKind (Gate) && isBeforeKind (Drive) && ! isBeforeKind (Reverb) && ! isBeforeKind (Eq), "which kinds belong before the amp");

    std::printf (failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
