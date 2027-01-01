/*
    inputcalibration_check.cpp -- the rule behind NAM input calibration (Source/dsp/fx/InputCalibration.h).
      g++ -std=c++17 -O2 -I Source tests/inputcalibration_check.cpp -o inputcalibration_check
*/
#include "dsp/fx/InputCalibration.h"

#include <cmath>
#include <cstdio>
#include <limits>

using amp::fx::InputCalibration;

static int failures = 0;
static void check (bool ok, const char* what, double a = 0.0, double b = 0.0)
{
    std::printf ("  %s  %s (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b);
    failures += ok ? 0 : 1;
}

int main()
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    check (std::abs (InputCalibration::gainDb (12.5f, 12.5f, 0.0f)) < 1e-6f, "captured at the interface's own level: no change");
    check (std::abs (InputCalibration::gainDb (12.5f, 6.5f, 0.0f) - 6.0f) < 1e-5f, "captured 6 dB lower: 6 dB more in", InputCalibration::gainDb (12.5f, 6.5f, 0.0f));
    check (std::abs (InputCalibration::gainDb (12.5f, 18.5f, 0.0f) + 6.0f) < 1e-5f, "captured 6 dB higher: 6 dB less in");
    check (std::abs (InputCalibration::gainDb (12.5f, 6.5f, 4.0f) - 2.0f) < 1e-5f, "the Input level knob (+4) is taken back out: 6 - 4 = 2", InputCalibration::gainDb (12.5f, 6.5f, 4.0f));
    check (InputCalibration::gainDb (12.5f, nan, 0.0f) == 0.0f, "no level in the file: left alone");
    check (InputCalibration::gainDb (12.5f, 75.0f, 0.0f) == 0.0f, "a level outside -60..60 dBu is not used");
    check (InputCalibration::gainDb (nan, 10.0f, 0.0f) == 0.0f, "no reference: left alone");
    check (InputCalibration::gainDb (40.0f, -20.0f, 0.0f) == InputCalibration::limitDb, "a 60 dB difference stops at +24");
    check (InputCalibration::gainDb (-20.0f, 40.0f, 0.0f) == -InputCalibration::limitDb, "and at -24");
    std::printf ("%s\n", failures == 0 ? "All checks passed." : "FAILED");
    return failures == 0 ? 0 : 1;
}
