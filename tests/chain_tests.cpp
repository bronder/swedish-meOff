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
    check (unpack (pack (d)) == d, "pack/unpack round trip");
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

    const Order eqFirst = moved (d, Eq, Comp);
    check (eqFirst[0] == Eq && isValid (eqFirst), "EQ can be dragged to the front");
    const Order delayBeforeAmp = moved (d, Delay, Amp);
    check (indexOf (delayBeforeAmp, Delay) == indexOf (delayBeforeAmp, Amp) - 1, "an effect can sit just before the amp");
    check (moved (d, Amp, Comp) == d, "the amp does not move");
    check (moved (d, Cab, Comp) == d, "the cabinet does not move");
    const Order toEnd = moved (d, Comp, -1);
    check (toEnd[Count - 1] == Comp && isValid (toEnd), "a block can go to the end");
    check (moved (d, Comp, Comp) == d, "dropping a block on itself changes nothing");

    std::printf (failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
