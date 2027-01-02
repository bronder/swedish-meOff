/*
    BarCounter.h -- Play along's bar counter: where a song is in bars and beats, from a tempo you give it and the
    moment of the first beat (the "Beat 1 here" button marks the play position). Plain C++, no JUCE.

    Song time is the position in the file, so slowing the song down does not change which bar it is in. Before the
    first beat the counter says so (a count-in); after it, bar 1 beat 1 is the first beat and a bar is beatsPerBar beats.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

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

/** What the bar counter remembers per track file: one line each, "path TAB bpm TAB first beat TAB beats in a bar". The newest are kept (200 tracks). */
class BarCounterStore
{
public:
    static constexpr size_t maxTracks = 200;

    void put (const std::string& path, const BarCounter& counter)
    {
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].first == path)
            {
                items.erase (items.begin() + (long) i);
                break;
            }

        items.emplace_back (path, counter);

        if (items.size() > maxTracks)
            items.erase (items.begin());
    }

    const BarCounter* find (const std::string& path) const
    {
        for (const auto& item : items)
            if (item.first == path)
                return &item.second;

        return nullptr;
    }

    size_t size() const { return items.size(); }

    std::string toText() const
    {
        std::string out;
        char buffer[96];

        for (const auto& item : items)
        {
            std::snprintf (buffer, sizeof buffer, "\t%.4f\t%.4f\t%d\n", item.second.bpm, item.second.firstBeat, item.second.beatsPerBar);
            out += item.first + buffer;
        }

        return out;
    }

    /** Reads the text back; a line that is not in the form, or has a number that makes no sense, is skipped. */
    void fromText (const std::string& text)
    {
        items.clear();
        size_t pos = 0;

        while (pos < text.size())
        {
            size_t end = text.find ('\n', pos);
            if (end == std::string::npos) end = text.size();
            const std::string line = text.substr (pos, end - pos);
            pos = end + 1;

            const size_t a = line.rfind ('\t');
            if (a == std::string::npos || a == 0) continue;
            const size_t b = line.rfind ('\t', a - 1);
            if (b == std::string::npos || b == 0) continue;
            const size_t c = line.rfind ('\t', b - 1);
            if (c == std::string::npos || c == 0) continue;

            char* stop = nullptr;
            const double bpm = std::strtod (line.c_str() + c + 1, &stop);
            const double first = std::strtod (line.c_str() + b + 1, &stop);
            const long beats = std::strtol (line.c_str() + a + 1, &stop, 10);

            if (! (bpm >= BarCounter::minBpm && bpm <= BarCounter::maxBpm) || ! (first >= 0.0 && first < 1.0e6) || beats < 2 || beats > 7)
                continue;

            BarCounter counter;
            counter.bpm = bpm;
            counter.firstBeat = first;
            counter.beatsPerBar = (int) beats;
            put (line.substr (0, c), counter);
        }
    }

private:
    std::vector<std::pair<std::string, BarCounter>> items;
};
}
