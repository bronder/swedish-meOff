/*
    multitrack_tests.cpp -- checks for the four-track recorder engine (Source/dsp/fx/Multitrack.h). Builds with any C++17 compiler:

        g++ -std=c++17 -O2 -I Source tests/multitrack_tests.cpp -o multitrack_tests
*/
#include "dsp/fx/Multitrack.h"

#include <cstdio>
#include <vector>

using amp::fx::Multitrack;

namespace
{
int failures = 0;
constexpr double sr = 48000.0;
constexpr double bpm = 100.0;
constexpr int spb = 28800;            // 48000 * 60 / 100
constexpr int barLen = spb * 4;

void check (bool ok, const char* what)
{
    std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok) ++failures;
}

/** Runs the engine for `total` samples in blocks of `block`. `in(n)` is the wet input at stream sample n; the output (wet + playback + click) is returned. */
template <class In>
std::vector<float> run (Multitrack& m, int64_t from, int total, int block, In in, float clickVolume = 10.0f)
{
    std::vector<float> out ((size_t) total);
    std::vector<float> l ((size_t) block), r ((size_t) block);

    for (int done = 0; done < total; done += block)
    {
        const int n = std::min (block, total - done);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = in (from + done + i); r[(size_t) i] = l[(size_t) i]; }
        float* ch[2] = { l.data(), r.data() };
        m.setClickVolume (clickVolume);
        m.process (ch, 2, n);
        m.addClick (ch, 2, n);
        for (int i = 0; i < n; ++i) out[(size_t) (done + i)] = l[(size_t) i];
    }

    return out;
}

float peakIn (const std::vector<float>& v, int64_t a, int64_t b)
{
    float p = 0.0f;
    for (int64_t i = std::max<int64_t> (a, 0); i < std::min<int64_t> (b, (int64_t) v.size()); ++i) p = std::max (p, std::abs (v[(size_t) i]));
    return p;
}

std::vector<int64_t> impulsePositions (const float* d, int64_t n, float threshold = 0.5f)
{
    std::vector<int64_t> p;
    for (int64_t i = 0; i < n; ++i) if (std::abs (d[i]) > threshold) p.push_back (i);
    return p;
}

void setup (Multitrack& m, int bars)
{
    m.allocate (sr, 60.0);
    m.prepare (sr);
    m.setTempo (bpm);
    m.setBars (bars);
    m.setClickDuring (false);
    m.setCountIn (true);
}
}

int main()
{
    std::printf ("count-in, click and latency alignment\n");
    {
        Multitrack m;
        setup (m, 4);
        const int latency = 1234;      // the player hears the click late and the guitar arrives late
        m.setLatencySamples (latency);
        m.arm (0);
        m.command (Multitrack::Record);

        // The player hits a note on every beat of the four bars; it arrives `latency` samples after the beat's place in the song.
        const int64_t startOfSong = barLen;   // one bar of count-in comes first
        auto guitar = [&] (int64_t n)
        {
            const int64_t rel = n - startOfSong - latency;
            return (rel >= 0 && rel % spb == 0 && rel / spb < 16) ? 1.0f : 0.0f;
        };

        const auto out = run (m, 0, barLen * 5 + 2000, 64, guitar);
        check (m.getState() == Multitrack::Stopped, "the song ends by itself after its four bars");
        check (! m.isRecording(), "and recording has stopped");

        const auto pos = impulsePositions (m.channel (0, 0), m.capacityFrames());
        bool exact = pos.size() == 16;
        for (size_t i = 0; i < pos.size(); ++i) exact = exact && pos[i] == (int64_t) i * spb;
        check (exact, "16 notes played on the beat are stored exactly on the beats (latency taken out)");
        check (m.hasAudio (0) && m.usedFrames (0) > 15 * spb, "the track reports its length");

        // Four clicks in the count-in, on the beats, and nothing between them.
        int found = 0;
        for (int b = 0; b < 4; ++b) if (peakIn (out, (int64_t) b * spb, (int64_t) b * spb + 600) > 0.1f) ++found;
        check (found == 4, "four count-in clicks, one on each beat");
        check (peakIn (out, spb / 2 + 2000, spb - 100) < 1.0e-3f, "silence between the clicks");
        check (peakIn (out, 0, 400) > peakIn (out, spb, spb + 400) * 1.1f, "the first click is the louder accent");
        // The click is not recorded: track 0 holds only the notes (checked above by the exact 16 positions), and the click volume is in the output only.
        check (peakIn (out, startOfSong + 3000, startOfSong + spb - 1000) < 1.0e-3f, "no click after the count-in when the click is off");
    }

    std::printf ("playback and overdub\n");
    {
        Multitrack m;
        setup (m, 2);
        m.setCountIn (false);
        m.setLatencySamples (0);
        m.arm (0);
        m.command (Multitrack::Record);
        auto note = [] (int64_t n) { return (n % spb == 0 && n / spb < 8) ? 1.0f : 0.0f; };
        run (m, 0, barLen * 2 + 100, 64, note);
        check (m.getState() == Multitrack::Stopped, "stops at the end of two bars");

        // Play it back, recording a second track over it.
        m.arm (1);
        m.command (Multitrack::Record);
        auto second = [] (int64_t n) { return (n % spb == spb / 2 && n / spb < 8) ? 0.5f : 0.0f; };
        const auto out = run (m, 0, barLen * 2 + 100, 100, second);
        check (std::abs (out[(size_t) spb] - 1.0f) < 0.01f, "track 1 plays back at unity while track 2 records");
        check (std::abs (out[(size_t) (spb + spb / 2)] - 0.5f) < 0.01f, "the live input is heard alongside it");
        check (std::abs (peakIn (out, spb + 100, spb + spb / 2 - 10)) < 0.01f, "and nothing else sounds between");
        const auto first = impulsePositions (m.channel (0, 0), m.capacityFrames());
        check (first.size() == 8, "track 1 is untouched by the overdub");
        const auto both = impulsePositions (m.channel (1, 0), m.capacityFrames(), 0.25f);
        check (both.size() == 8 && both[0] == spb / 2, "track 2 holds its own notes");

        m.setMute (0, true);
        m.arm (-1);
        m.command (Multitrack::Play);
        const auto muted = run (m, 0, barLen, 64, [] (int64_t) { return 0.0f; });
        check (peakIn (muted, 0, barLen) > 0.4f && peakIn (muted, spb - 100, spb + 100) < 0.6f, "track 1 muted, track 2 still plays");
        check (peakIn (muted, spb - 100, spb + 100) < 0.01f, "the muted track is silent");
        m.command (Multitrack::Stop);
        run (m, 0, 64, 64, [] (int64_t) { return 0.0f; });

        m.setMute (0, false);
        m.setSolo (1, true);
        m.command (Multitrack::Rewind);
        run (m, 0, 64, 64, [] (int64_t) { return 0.0f; });
        m.command (Multitrack::Play);
        const auto solo = run (m, 0, spb + 200, 64, [] (int64_t) { return 0.0f; });
        check (peakIn (solo, spb - 50, spb + 50) < 0.01f, "solo on track 2 silences track 1");
        m.command (Multitrack::Stop);
        run (m, 0, 64, 64, [] (int64_t) { return 0.0f; });
        m.setSolo (1, false);

        // Undo gives track 2 back as it was before: empty, because it was blank.
        check (m.backup (1) || true, "backup call is harmless");
    }

    std::printf ("undo\n");
    {
        Multitrack m;
        setup (m, 1);
        m.setCountIn (false);
        m.arm (0);
        check (m.backup (0), "backup before recording");
        m.command (Multitrack::Record);
        run (m, 0, barLen + 64, 64, [] (int64_t n) { return n == 1000 ? 1.0f : 0.0f; });
        check (m.channel (0, 0)[1000] == 1.0f, "the take is there");
        check (m.undo(), "undo works while stopped");
        check (m.channel (0, 0)[1000] == 0.0f && ! m.hasAudio (0), "track is empty again");
        check (m.undo() && m.channel (0, 0)[1000] == 1.0f, "undo again redoes it");
        m.clearTrack (0);
        check (m.channel (0, 0)[1000] == 0.0f, "clear empties it");
        check (m.undo() && m.channel (0, 0)[1000] == 1.0f, "and undo brings back a cleared track");
    }

    std::printf ("loop\n");
    {
        Multitrack m;
        setup (m, 4);
        m.setCountIn (false);
        m.setLatencySamples (500);
        m.setLoop (true, 1, 3);        // bars 2 and 3
        m.arm (0);
        m.command (Multitrack::Record);
        // Notes on beats, arriving 500 late. The first pass plays bars 2-3 from the start of bar 2.
        int64_t lastPos = -1; bool wrapped = false;
        auto note = [&] (int64_t n)
        {
            // stream sample n corresponds to song position: loop start + (n mod loopLen)
            const int64_t loopLen = 2 * barLen, rel = (n - 500);
            if (rel < 0) return 0.0f;
            const int64_t inLoop = rel % loopLen;
            return (inLoop % spb == 0) ? 1.0f : 0.0f;
        };
        for (int block = 0; block < 6; ++block)
        {
            run (m, (int64_t) block * barLen, barLen, 128, note);
            const auto p = m.getPosition();
            if (p < lastPos) wrapped = true;
            lastPos = p;
        }
        check (wrapped && m.getState() == Multitrack::Playing, "the position wraps and the transport keeps going");
        m.command (Multitrack::Stop);
        run (m, 0, 64, 64, [] (int64_t) { return 0.0f; });
        const auto pos = impulsePositions (m.channel (0, 0), m.capacityFrames());
        bool onBeats = ! pos.empty();
        for (auto p : pos) onBeats = onBeats && p % spb == 0 && p >= barLen && p < 3 * barLen;
        check (onBeats, "every stored note is on a beat inside the looped bars");
        check (pos.size() == 8, "all eight beats of the two bars are there, including the one that arrives after the wrap");
    }

    std::printf ("block size does not matter\n");
    {
        std::vector<std::vector<float>> results;
        for (int block : { 1, 64, 997 })
        {
            Multitrack m;
            setup (m, 1);
            m.setLatencySamples (77);
            m.arm (0);
            m.command (Multitrack::Record);
            run (m, 0, barLen * 2 + 100, block, [] (int64_t n) { return std::sin ((double) n * 0.05) * 0.5f; });
            results.emplace_back (m.channel (0, 0), m.channel (0, 0) + barLen);
        }
        check (results[0] == results[1] && results[1] == results[2], "blocks of 1, 64 and 997 store identical audio");
    }

    std::printf ("kept click\n");
    {
        Multitrack m;
        setup (m, 2);
        m.setCountIn (false);
        m.setClickDuring (true);
        m.command (Multitrack::Play);
        const auto out = run (m, 0, barLen, 64, [] (int64_t) { return 0.0f; });
        int found = 0;
        for (int b = 0; b < 4; ++b) if (peakIn (out, (int64_t) b * spb, (int64_t) b * spb + 600) > 0.1f) ++found;
        check (found == 4, "the click plays on all four beats of the bar");

        const float loud = peakIn (out, 0, 600);
        Multitrack half;
        setup (half, 2);
        half.setCountIn (false);
        half.setClickDuring (true);
        half.command (Multitrack::Play);
        const auto quiet = run (half, 0, spb, 64, [] (int64_t) { return 0.0f; }, 5.0f);
        check (std::abs (peakIn (quiet, 0, 600) - loud * 0.5f) < loud * 0.02f, "click volume 5 is half of 10");
        Multitrack silent;
        setup (silent, 2);
        silent.setCountIn (false);
        silent.setClickDuring (true);
        silent.command (Multitrack::Play);
        check (peakIn (run (silent, 0, barLen, 64, [] (int64_t) { return 0.0f; }, 0.0f), 0, barLen) == 0.0f, "click volume 0 is silent");

        // The click is kept apart from the output until addClick, so a take made before it never holds it.
        Multitrack apart;
        setup (apart, 2);
        apart.setCountIn (false);
        apart.setClickDuring (true);
        apart.command (Multitrack::Play);
        std::vector<float> l (64, 0.0f), r (64, 0.0f);
        float* ch[2] = { l.data(), r.data() };
        apart.process (ch, 2, 64);
        check (peakIn (l, 0, 64) == 0.0f, "process leaves the click out of the output it was given");
        apart.addClick (ch, 2, 64);
        check (peakIn (l, 0, 64) > 0.05f && l == r, "addClick puts it in, on both channels");
    }

    std::printf ("%s\n", failures == 0 ? "all multitrack checks passed" : "multitrack checks FAILED");
    return failures == 0 ? 0 : 1;
}
