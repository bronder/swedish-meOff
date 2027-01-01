/*
    InputCalibration.h -- feeding a Neural Amp Modeler profile the level it was captured at.

    A profile made with a known setup says, in its metadata, input_level_dbu: the level (dBu) of a full-scale digital sine at the amp's
    input when it was captured. An audio interface's instrument input has a matching figure (its "maximum input level"): the dBu that
    comes out as 0 dBFS with its gain at minimum. The guitar reaches the profile at the right level when the gain in front of it is the
    difference: reference - capture, in dB. The idea (and the convention for the two numbers) follows ToneGrid's level calibration
    (AGPL-3.0, https://github.com/gbenselum/tonegrid-source); this code is written for this app.

    The rig's Input level knob is a digital gain in front of everything, the "Set level" button moves it, and it is not part of what the
    profile was captured with, so it is taken back out here: the profile gets the level calibration asks for whatever the knob says.
    Plain C++, no JUCE.
*/
#pragma once

#include <algorithm>
#include <cmath>

namespace amp::fx
{
struct InputCalibration
{
    static constexpr float defaultReferenceDbu = 12.5f;   // Universal Audio Volt 476, instrument input, from the Volt 476 hardware manual
    static constexpr float minReferenceDbu = -20.0f;
    static constexpr float maxReferenceDbu = 40.0f;
    static constexpr float limitDb = 24.0f;               // never more than this either way: a wrong number must not blow up the speakers

    /** True when the file's level is a number that can be used. */
    static bool usableLevel (float levelDbu) noexcept { return std::isfinite (levelDbu) && levelDbu >= -60.0f && levelDbu <= 60.0f; }

    /** The gain (dB) for the profile's input: reference - capture level - the Input level knob. 0 when the profile has no usable level. */
    static float gainDb (float referenceDbu, float captureLevelDbu, float inputKnobDb) noexcept
    {
        if (! usableLevel (captureLevelDbu) || ! std::isfinite (referenceDbu) || ! std::isfinite (inputKnobDb))
            return 0.0f;

        return std::clamp (referenceDbu - captureLevelDbu - inputKnobDb, -limitDb, limitDb);
    }
};
}
