/*
    gateset_check.cpp -- the rule behind the Gate page's "Set threshold" (Source/dsp/fx/GateSet.h): the loudest noise in, a threshold out.
      g++ -std=c++17 -O2 -I Source tests/gateset_check.cpp -o gateset_check
*/
#include "dsp/fx/GateSet.h"

#include <cmath>
#include <cstdio>

using amp::fx::GateSet;

static int failures = 0;
static void check (bool ok, const char* what, double a = 0.0, double b = 0.0)
{
    std::printf ("  %s  %s (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b);
    failures += ok ? 0 : 1;
}

int main()
{
    const auto lin = [] (float db) { return std::pow (10.0f, db / 20.0f); };

    for (float peakDb : { -90.0f, -75.0f, -66.3f, -59.0f, -50.0f, -45.0f })
    {
        const auto r = GateSet::decide (lin (peakDb));
        check (r.outcome == GateSet::Outcome::Set, "noise is set", peakDb, r.thresholdDb);
        check (std::abs (r.peakDb - peakDb) < 0.01f, "the peak is read back", r.peakDb, peakDb);
        check (r.thresholdDb >= peakDb + GateSet::marginDb - 0.001f && r.thresholdDb < peakDb + GateSet::marginDb + 1.0f, "6 dB over the noise, rounded up to a whole dB", r.thresholdDb, peakDb + 6.0f);
        check (std::abs (r.thresholdDb - std::round (r.thresholdDb)) < 1e-4f, "a whole dB: one step of the knob", r.thresholdDb);
        check (std::abs (GateSet::knobFor (r.thresholdDb) * 10.0f - std::round (GateSet::knobFor (r.thresholdDb) * 10.0f)) < 1e-3f, "and on the knob's 0.1 step", GateSet::knobFor (r.thresholdDb));
    }

    check (std::abs (GateSet::knobFor (-59.0f) - 4.1f) < 1e-4f, "-59 dB is knob 4.1, the default", GateSet::knobFor (-59.0f));
    check (std::abs (GateSet::knobFor (-100.0f)) < 1e-4f && std::abs (GateSet::knobFor (0.0f) - 10.0f) < 1e-4f, "-100 dB is knob 0, 0 dB is knob 10");

    const auto loud = GateSet::decide (lin (-20.0f));
    check (loud.outcome == GateSet::Outcome::TooLoud, "-20 dB is playing, not noise", loud.peakDb);
    const auto edge = GateSet::decide (lin (-41.0f));
    check (edge.outcome == GateSet::Outcome::Set && edge.thresholdDb == -35.0f, "-41 dB is still noise: threshold -35", edge.thresholdDb);
    const auto silent = GateSet::decide (0.0f);
    check (silent.outcome == GateSet::Outcome::Silent, "digital silence is Silent", silent.peakDb);
    check (GateSet::decide (1.0e-7f).outcome == GateSet::Outcome::Silent, "a peak under -100 dB is Silent");
    const auto floorCase = GateSet::decide (lin (-99.0f));
    check (floorCase.outcome == GateSet::Outcome::Set && floorCase.thresholdDb <= -92.0f, "the quietest noise still sets a threshold", floorCase.thresholdDb);

    std::printf (failures == 0 ? "all passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
