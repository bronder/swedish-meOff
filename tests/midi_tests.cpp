// Checks for the MIDI map in Source/MidiControl.h. Plain C++17:
//   g++ -std=c++17 -I Source tests/midi_tests.cpp -o midi_tests && ./midi_tests
#include "MidiControl.h"

#include <cmath>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("   %s  %s\n", ok ? "ok  " : "FAIL", what); failures += ! ok; }

int main()
{
    using namespace midictl;

    // Control change 20 to 30 on a press switches the block that number minus 20; a release does nothing.
    for (int cc = 20; cc <= 30; ++cc)
    {
        const auto a = parse (0xB0, cc, 127, 0);
        check (a.kind == Kind::ToggleBlock && a.index == cc - 20, "CC 20..30 at 127 toggles block cc-20");
        check (parse (0xB0, cc, 0, 0).kind == Kind::None && parse (0xB0, cc, 63, 0).kind == Kind::None, "a value under 64 does nothing");
        check (parse (0xB0, cc, 64, 0).kind == Kind::ToggleBlock, "64 is a press");
    }

    check (parse (0xB0, 19, 127, 0).kind == Kind::None && parse (0xB0, 50, 127, 0).kind == Kind::None && parse (0xB0, 51, 127, 0).kind == Kind::None, "CC 19, 50 and 51 are not controls");
    check (parse (0xB0, 46, 127, 0).kind == Kind::ToggleSwitch && parse (0xB0, 46, 127, 0).index == 0 && parse (0xB0, 47, 127, 0).index == 1 && parse (0xB0, 48, 127, 0).index == 2
               && parse (0xB0, 48, 127, 0).kind == Kind::ToggleSwitch, "CC 46, 47 and 48 switch the amp channel, the Doubler and the Limiter");
    check (parse (0xB0, 46, 0, 0).kind == Kind::None && parse (0xB0, 47, 63, 0).kind == Kind::None && parse (0xB0, 48, 0, 0).kind == Kind::None, "letting go of them does nothing");
    check (parse (0xB1, 46, 127, 2).kind == Kind::ToggleSwitch && parse (0xB0, 46, 127, 2).kind == Kind::None, "and they follow the chosen MIDI channel");
    check (parse (0xB0, 49, 127, 0).kind == Kind::ToggleSwitch && parse (0xB0, 49, 127, 0).index == 3 && parse (0xB0, 49, 0, 0).kind == Kind::None, "CC 49 flips the A/B rig slot on a press only");
    check (isTarget (46) && isTarget (47) && isTarget (48) && isTarget (49) && ! isTarget (50) && ! isTarget (23), "the four can be taught by MIDI learn");
    check (parse (0xB0, 44, 127, 0).kind == Kind::StepPreset && parse (0xB0, 44, 127, 0).index == 1 && parse (0xB0, 45, 127, 0).kind == Kind::StepPreset && parse (0xB0, 45, 127, 0).index == -1,
           "CC 44 steps to the next preset and CC 45 to the previous one");
    check (parse (0xB0, 44, 0, 0).kind == Kind::None && parse (0xB0, 45, 63, 0).kind == Kind::None, "letting go of the preset switches does nothing");
    check (parse (0xB1, 44, 127, 2).kind == Kind::StepPreset && parse (0xB0, 44, 127, 2).kind == Kind::None, "and they follow the chosen MIDI channel");
    check (parse (0xB0, 32, 127, 0).kind == Kind::ToggleBlock && parse (0xB0, 32, 127, 0).index == 11 && parse (0xB0, 33, 127, 0).index == 12 && parse (0xB0, 33, 0, 0).kind == Kind::None, "CC 32 and 33 switch the chorus and the flanger");
    check (parse (0xB0, 34, 127, 0).index == 13 && parse (0xB0, 35, 127, 0).index == 14 && parse (0xB0, 36, 127, 0).index == 15 && parse (0xB0, 37, 127, 0).index == 16 && parse (0xB0, 37, 0, 0).kind == Kind::None,
           "CC 34 to 37 switch Jade, Lemon, Gilt and Gnaw");
    check (parse (0xB0, 38, 127, 0).index == 17 && parse (0xB0, 39, 127, 0).index == 18 && parse (0xB0, 40, 127, 0).index == 19 && parse (0xB0, 40, 0, 0).kind == Kind::None,
           "CC 38 to 40 switch Fuzz, Octave and Harmonizer");
    check (parse (0xB0, 41, 127, 0).index == 20 && parse (0xB0, 41, 0, 0).kind == Kind::None, "CC 41 switches the Contour (seven-band EQ) pedal");
    check (parse (0xB0, 42, 127, 0).index == 21 && parse (0xB0, 42, 127, 0).kind == Kind::ToggleBlock && parse (0xB0, 42, 0, 0).kind == Kind::None, "CC 42 switches the Wah");
    check (parse (0xB0, 43, 127, 0).index == 22 && parse (0xB0, 43, 127, 0).kind == Kind::ToggleBlock && parse (0xB0, 43, 0, 0).kind == Kind::None, "CC 43 switches the Sustainer");
    check (parse (0xB0, 11, 0, 0).kind == Kind::Expression && parse (0xB0, 11, 0, 0).value == 0.0f && parse (0xB0, 11, 127, 0).value == 1.0f
           && std::abs (parse (0xB0, 11, 64, 0).value - 64.0f / 127.0f) < 1e-6f, "CC 11 is the expression pedal: every value counts, 0 to 127 gives 0 to 1");
    check (parse (0xB0, 11, 64, 2).kind == Kind::None && parse (0xB1, 11, 64, 2).kind == Kind::Expression, "CC 11 obeys the MIDI channel like the other controls");
    check (parse (0xB0, 31, 127, 0).kind == Kind::Tap && parse (0xB0, 31, 0, 0).kind == Kind::None, "CC 31 taps on a press only");
    check (parse (0xC0, 4, 0, 0).kind == Kind::Preset && parse (0xC0, 4, 0, 0).index == 4, "program change n asks for preset n");
    check (parse (0x90, 60, 100, 0).kind == Kind::None && parse (0x80, 60, 0, 0).kind == Kind::None && parse (0xE0, 0, 64, 0).kind == Kind::None, "notes and pitch bend do nothing");
    check (parse (0xF8, 0, 0, 0).kind == Kind::None && parse (0x20, 22, 127, 0).kind == Kind::None, "clock and data bytes do nothing");

    // Channels: 0 hears all; otherwise only that one (the status byte's low nibble is the channel minus one).
    check (parse (0xB4, 22, 127, 5).kind == Kind::ToggleBlock && parse (0xB4, 22, 127, 4).kind == Kind::None && parse (0xB4, 22, 127, 0).kind == Kind::ToggleBlock, "channel filter");
    check (parse (0xBF, 22, 127, 16).kind == Kind::ToggleBlock && parse (0xB0, 22, 127, 1).kind == Kind::ToggleBlock, "channels 1 and 16 map to 0xB0 and 0xBF");

    // Tap tempo.
    {
        TapTempo t;
        check (t.tap (10.0) == 0.0, "the first tap gives no tempo");
        check (std::abs (t.tap (10.5) - 120.0) < 1.0e-9, "two taps half a second apart are 120 BPM");
        t.tap (11.0); t.tap (11.5); t.tap (12.0);
        check (std::abs (t.tap (12.5) - 120.0) < 1.0e-9, "five taps: the average of the last five intervals");
        check (std::abs (t.tap (12.9) - 60.0 / ((12.9 - 11.0) / 4.0)) < 1.0e-9, "a late tap shifts the average of the last five");
        check (t.tap (20.0) == 0.0, "after two seconds of quiet it starts again");
        TapTempo fast;
        fast.tap (0.0);
        check (fast.tap (0.05) == 240.0, "very fast taps are limited to 240 BPM");
        TapTempo slow;
        slow.tap (0.0);
        check (slow.tap (1.9) == 40.0, "a 1.9 s spacing (31.6 BPM) is limited to 40 BPM");
    }

    std::printf (failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
