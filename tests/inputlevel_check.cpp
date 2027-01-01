/*
    inputlevel_check.cpp -- the rule behind "Set level" (Source/dsp/fx/InputLevel.h): a raw peak in, an Input level out.
      g++ -std=c++17 -O2 -I Source tests/inputlevel_check.cpp -o inputlevel_check
*/
#include "dsp/fx/InputLevel.h"

#include <cmath>
#include <cstdio>

using amp::fx::InputLevel;

static int failures = 0;
static void check (bool ok, const char* what, double a = 0.0, double b = 0.0)
{
    std::printf ("  %s  %s (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b);
    failures += ok ? 0 : 1;
}

int main()
{
    const auto lin = [] (float db) { return std::pow (10.0f, db / 20.0f); };

    for (float peakDb : { -26.0f, -20.0f, -12.0f, -8.0f, -3.0f, -0.5f })
    {
        const auto r = InputLevel::decide (lin (peakDb));
        check (r.outcome == InputLevel::Outcome::Set, "in range", peakDb, r.levelDb);
        check (std::abs (r.peakDb - peakDb) < 0.01f, "the peak is read back", r.peakDb, peakDb);
        check (std::abs (r.levelDb - (InputLevel::targetPeakDb - peakDb)) < 0.051f, "level lands the peak on the target", r.levelDb, InputLevel::targetPeakDb - peakDb);
        check (std::abs (r.levelDb * 10.0f - std::round (r.levelDb * 10.0f)) < 1e-3f, "level is on the knob's 0.1 dB step", r.levelDb);
    }

    check (InputLevel::decide (lin (-8.0f)).levelDb == 0.0f, "a peak already at the target leaves the knob at 0 dB", InputLevel::decide (lin (-8.0f)).levelDb);
    check (InputLevel::decide (0.0f).outcome == InputLevel::Outcome::NoSignal, "silence is no signal");
    check (InputLevel::decide (lin (-61.0f)).outcome == InputLevel::Outcome::NoSignal, "-61 dB is a cable, not a guitar");
    check (InputLevel::decide (lin (-59.0f)).outcome == InputLevel::Outcome::Limited, "-59 dB is heard but needs more than the knob has", InputLevel::decide (lin (-59.0f)).levelDb);
    check (InputLevel::decide (lin (-59.0f)).levelDb == 18.0f, "and stops at +18 dB");
    check (InputLevel::decide (lin (-25.9f)).outcome == InputLevel::Outcome::Set, "-25.9 dB needs 17.9 dB: in range");
    check (InputLevel::decide (lin (-26.5f)).outcome == InputLevel::Outcome::Limited, "-26.5 dB needs 18.5 dB: limited");
    check (InputLevel::decide (lin (6.0f)).levelDb == -14.0f && InputLevel::decide (lin (6.0f)).outcome == InputLevel::Outcome::Set, "a peak over full scale (+6) is brought down 14 dB");
    check (InputLevel::decide (lin (20.0f)).levelDb == -18.0f && InputLevel::decide (lin (20.0f)).outcome == InputLevel::Outcome::Limited, "+20 dB stops at -18 dB");

    std::printf (failures == 0 ? "all passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
