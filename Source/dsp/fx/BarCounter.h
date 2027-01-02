/*
    BarCounter.h -- Play along's bar counter: where a song is in bars and beats, from a tempo you give it and the
    moment of the first beat (the "Beat 1 here" button marks the play position). Plain C++, no JUCE.

    Song time is the position in the file, so slowing the song down does not change which bar it is in. Before the
    first beat the counter says so (a count-in); after it, bar 1 beat 1 is the first beat and a bar is beatsPerBar beats.
*/
#pragma once

#include <algorithm>
#include <cmath>

namespace amp::fx
{
struct BarCounter
{
    static constexpr double minBpm = 40.0, maxBpm = 240.0;

    double bpm = 120.0;          // the song's tempo
    double firstBeat = 0.0;      // seconds into the file where bar 1 beat 1 falls
    int beatsPerBar = 4;         // 2 to 7

    struct Place { bool beforeStart = false; int bar = 1; int beat = 1; double secondsToStart = 0.0; };

    void setBpm (double v) noexcept { bpm = std::clamp (v, minBpm, maxBpm); }
    void setBeatsPerBar (int n) noexcept { beatsPerBar = std::clamp (n, 2, 7); }
    double secondsPerBeat() const noexcept { return 60.0 / bpm; }

    Place locate (double position) const noexcept
    {
        Place p;
        const double beats = (position - firstBeat) / secondsPerBeat();

        if (beats < -1.0e-9)
        {
            p.beforeStart = true;
            p.secondsToStart = firstBeat - position;
            return p;
        }

        const long long whole = (long long) std::floor (beats + 1.0e-9);
        p.bar = (int) (whole / beatsPerBar) + 1;
        p.beat = (int) (whole % beatsPerBar) + 1;
        return p;
    }

    /** The file position, in seconds, where bar `bar` beat 1 falls. */
    double startOfBar (int bar) const noexcept { return firstBeat + (double) (std::max (1, bar) - 1) * (double) beatsPerBar * secondsPerBeat(); }
};
}
