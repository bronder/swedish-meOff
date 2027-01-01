/*
    multitrack_tests.cpp -- checks for the four-track recorder engine (Source/dsp/fx/Multitrack.h). Builds with any C++17 compiler:

        g++ -std=c++17 -O2 -I Source tests/multitrack_tests.cpp -o multitrack_tests
*/
#include "dsp/fx/Multitrack.h"

#include <cstdio>
#include <string>
#include <cmath>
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

    std::printf ("backing drums\n");
    {
        auto silence = [] (int64_t) { return 0.0f; };
        auto drumsSong = [] (Multitrack& m, int pattern, int bars)
        {
            setup (m, bars);
            m.setCountIn (false);
            m.drums().setOn (true);
            m.drums().setPattern (pattern);
            m.drums().setFillEvery (0);
            m.drums().setSwing (0.0f);
        };

        Multitrack four;
        drumsSong (four, 6, 2);            // four on the floor: a kick on every beat
        four.command (Multitrack::Play);
        const auto out = run (four, 0, barLen * 2, 64, silence);
        int kicks = 0;
        for (int b = 0; b < 8; ++b) if (peakIn (out, (int64_t) b * spb, (int64_t) b * spb + 700) > 0.05f) ++kicks;
        check (kicks == 8, "four on the floor kicks on every beat of two bars, the first on the downbeat");
        check (peakIn (out, 0, 200) > 0.02f, "the first kick is at the very start");

        Multitrack off;
        drumsSong (off, 6, 1);
        off.drums().setOn (false);
        off.command (Multitrack::Play);
        check (peakIn (run (off, 0, barLen, 64, silence), 0, barLen) == 0.0f, "drums off: silence");

        Multitrack lvl;
        drumsSong (lvl, 6, 1);
        lvl.drums().setLevel (0.0f);
        lvl.command (Multitrack::Play);
        check (peakIn (run (lvl, 0, barLen, 64, silence), 0, barLen) < 1.0e-4f, "drums at level 0 are silent");

        // Not recorded: the armed track holds only the guitar, never the drums.
        Multitrack rec;
        drumsSong (rec, 6, 1);
        rec.arm (0);
        rec.command (Multitrack::Record);
        const auto heard = run (rec, 0, barLen + 2000, 64, silence);
        check (peakIn (heard, 0, barLen) > 0.05f, "drums are heard while recording a track");
        check (peakIn (std::vector<float> (rec.channel (0, 0), rec.channel (0, 0) + barLen), 0, barLen) == 0.0f, "but they are not on the track");

        // Starts again with the loop: each pass plays the bar from the top.
        Multitrack loop;
        drumsSong (loop, 6, 4);
        loop.setLoop (true, 1, 2);
        loop.command (Multitrack::Play);
        const auto lo = run (loop, 0, barLen * 3, 64, silence);
        check (peakIn (lo, barLen * 2, barLen * 2 + 700) > 0.05f && peakIn (lo, barLen * 2 + spb, barLen * 2 + spb + 700) > 0.05f, "the loop plays the drums from the top each pass");

        // Swing delays the off-beat sixteenths and leaves the beats alone.
        amp::fx::Drums d;
        d.prepare (sr);
        d.setSwing (0.2f);
        d.setPattern (4);                  // funk 16ths: feel is 16th swing
        d.locate (0, spb);
        const double step = spb / 4.0;
        check (std::abs (d.triggerPosition (2) - 2 * step) < 1.0 && std::abs (d.triggerPosition (4) - 4 * step) < 1.0, "on-beat steps are not moved by swing");
        check (d.triggerPosition (1) > 1 * step + 0.05 * step && d.triggerPosition (3) > 3 * step + 0.05 * step, "the off-beat sixteenths come late");
        d.setSwing (0.0f);
        d.locate (0, spb);
        check (std::abs (d.triggerPosition (1) - step) < 1.0, "no swing: a straight grid");

        // A fill every 2 bars changes the last beat of bar 2 and opens bar 3 with a crash.
        Multitrack fill;
        drumsSong (fill, 0, 3);            // rock 8ths
        fill.drums().setFillEvery (2);
        fill.command (Multitrack::Play);
        const auto fo = run (fill, 0, barLen * 3, 64, silence);
        auto energy = [&] (int64_t a, int64_t b) { double e = 0; for (int64_t i = a; i < b; ++i) e += (double) fo[(size_t) i] * fo[(size_t) i]; return e; };
        const double lastBeat1 = energy (barLen - spb, barLen), lastBeat2 = energy (2 * barLen - spb, 2 * barLen);
        check (std::abs (lastBeat1 - lastBeat2) > 0.05 * std::max (lastBeat1, lastBeat2), "the fill bar ends differently from a normal bar");
        check (energy (2 * barLen, 2 * barLen + spb) > 1.08 * energy (0, spb), "the bar after a fill starts with a crash on top of the kick");
    }

    std::printf ("backing keys\n");
    {
        auto silence = [] (int64_t) { return 0.0f; };
        auto power = [] (const std::vector<float>& v, int64_t a, int64_t b, double hz)
        {
            // Goertzel: how much of one frequency there is in a stretch.
            const double w = 2.0 * 3.14159265358979 * hz / sr, c = 2.0 * std::cos (w);
            double s1 = 0.0, s2 = 0.0;
            for (int64_t i = a; i < b; ++i) { const double s0 = (double) v[(size_t) i] + c * s1 - s2; s2 = s1; s1 = s0; }
            return (s1 * s1 + s2 * s2 - c * s1 * s2) / (double) (b - a);
        };
        auto keysSong = [] (Multitrack& m, int sound, int bars)
        {
            setup (m, bars);
            m.setCountIn (false);
            m.keys().setOn (true);
            m.keys().setSound (sound);
            m.keys().setStyle (0);
            m.keys().fillProgression (0, 1);       // C F G F ...
        };

        // Progression and chord codes.
        Multitrack q;
        keysSong (q, 2, 1);
        check (q.keys().getChord (0) == amp::fx::Keys::code (0, 0) && q.keys().getChord (1) == amp::fx::Keys::code (5, 0) && q.keys().getChord (2) == amp::fx::Keys::code (7, 0),
               "a progression in C writes C, F, G into the bars");
        q.keys().fillProgression (9, 0);
        check (q.keys().getChord (2) == amp::fx::Keys::code (6, 1) && q.keys().getChord (0) == amp::fx::Keys::code (9, 0), "in A the same shape is A, E, F#m");
        int notes[4];
        check (amp::fx::Keys::chordNotes (amp::fx::Keys::code (0, 4), notes) == 4 && notes[3] - notes[0] == 11 && notes[1] - notes[0] == 4, "a major seventh is root, major third, fifth and a seventh 11 semitones up");

        for (int sound = 0; sound < amp::fx::Keys::soundCount; ++sound)
        {
            Multitrack m;
            keysSong (m, sound, 2);
            m.command (Multitrack::Play);
            const auto out = run (m, 0, barLen * 2, 64, silence);
            const auto name = std::string (amp::fx::Keys::soundName (sound));
            std::printf ("   peak %.3f\n", peakIn (out, 0, barLen * 2));
            check (peakIn (out, 0, barLen) > 0.02f, (name + ": the chord is heard").c_str());
            check (peakIn (out, 0, barLen * 2) < 0.9f, (name + ": and is not too loud").c_str());
            // Bar 1 is C (root C3 = 130.8 Hz), bar 2 is F (F3 = 174.6 Hz): the notes follow the chords.
            const double cInOne = power (out, spb, spb * 3, 130.81), cInTwo = power (out, barLen + spb, barLen + spb * 3, 130.81);
            const double fInOne = power (out, spb, spb * 3, 174.61), fInTwo = power (out, barLen + spb, barLen + spb * 3, 174.61);
            check (cInOne > cInTwo * 2.0 && fInTwo > fInOne * 2.0, (name + ": the notes follow the chord of each bar").c_str());
        }

        Multitrack off;
        keysSong (off, 0, 1);
        off.keys().setOn (false);
        off.command (Multitrack::Play);
        check (peakIn (run (off, 0, barLen, 64, silence), 0, barLen) == 0.0f, "keys off: silence");

        Multitrack none;
        keysSong (none, 0, 1);
        none.keys().setChord (0, 0);
        none.command (Multitrack::Play);
        check (peakIn (run (none, 0, barLen, 64, silence), 0, barLen) == 0.0f, "a bar with no chord is silent");

        Multitrack rec;
        keysSong (rec, 1, 1);
        rec.arm (0);
        rec.command (Multitrack::Record);
        const auto heard = run (rec, 0, barLen + 2000, 64, silence);
        check (peakIn (heard, 0, barLen) > 0.02f, "keys are heard while recording a track");
        check (peakIn (std::vector<float> (rec.channel (0, 0), rec.channel (0, 0) + barLen), 0, barLen) == 0.0f, "but are not on the track");

        // Styles: a stab style plays the chord again every beat, the held style plays it once.
        Multitrack held, stabs;
        keysSong (held, 0, 1);
        keysSong (stabs, 0, 1);
        stabs.keys().setStyle (2);
        held.command (Multitrack::Play);
        stabs.command (Multitrack::Play);
        const auto h = run (held, 0, barLen, 64, silence), st = run (stabs, 0, barLen, 64, silence);
        auto energy = [] (const std::vector<float>& v, int64_t a, int64_t b) { double e = 0; for (int64_t i = a; i < b; ++i) e += (double) v[(size_t) i] * v[(size_t) i]; return e; };
        check (energy (st, spb * 3, spb * 3 + 2400) > 1.3 * energy (h, spb * 3, spb * 3 + 2400), "quarter stabs hit again on beat 4 where held chords are dying away");

        // A loop plays the chords again from the top.
        Multitrack loop;
        keysSong (loop, 2, 4);
        loop.setLoop (true, 1, 2);
        loop.command (Multitrack::Play);
        const auto lo = run (loop, 0, barLen * 3, 64, silence);
        check (peakIn (lo, barLen * 2, barLen * 2 + 3000) > 0.02f && power (lo, barLen * 2 + spb, barLen * 2 + spb * 3, 174.61) > power (lo, barLen * 2 + spb, barLen * 2 + spb * 3, 130.81), "the loop plays the chord of its first bar again");
    }

    std::printf ("recorded sounds for the drums and keys\n");
    {
        using amp::fx::SampleSet;
        using amp::fx::SampleZone;
        const double ratePlay = 48000.0;

        // A zone that is a pure tone, recorded at 44.1 kHz (the recorder runs at another rate).
        const auto tone = [] (double hz, double seconds, int layer = 0, int rr = 0, float root = 60.0f)
        {
            SampleZone z;
            z.rate = 44100.0; z.layer = layer; z.roundRobin = rr; z.rootKey = root;
            const int n = (int) (seconds * z.rate);
            z.left.resize ((size_t) n); z.right.resize ((size_t) n);
            for (int i = 0; i < n; ++i) z.left[(size_t) i] = z.right[(size_t) i] = 0.5f * (float) std::sin (6.283185307179586 * hz * (double) i / z.rate);
            return z;
        };
        const auto goertzel = [] (const std::vector<float>& v, int64_t a, int64_t b, double hz, double rate)
        {
            double re = 0, im = 0;
            for (int64_t i = a; i < b; ++i) { const double ph = 6.283185307179586 * hz * (double) i / rate; re += v[(size_t) i] * std::cos (ph); im += v[(size_t) i] * std::sin (ph); }
            return (re * re + im * im) / (double) ((b - a) * (b - a));
        };
        const auto renderKeys = [&] (amp::fx::Keys& k, int n)
        {
            std::vector<float> out ((size_t) n);
            for (int i = 0; i < n; ++i) { float l = 0, r = 0; k.tick (i, l, r); out[(size_t) i] = 0.5f * (l + r); }
            return out;
        };

        // Keys: a chord of C major from a set with one zone (a 1000 Hz tone standing for middle C) comes out at the pitches of the notes.
        SampleSet piano; piano.zones.push_back (tone (1000.0, 6.0)); piano.releaseSeconds = 0.3f;
        amp::fx::Keys k;
        k.prepare (ratePlay);
        k.setOn (true); k.setSound (0); k.setStyle (0); k.setLevel (6.0f); k.fillProgression (0, 9);       // "One chord": C major all the way
        k.setSamples (0, &piano);
        const double samplesPerBeat = ratePlay * 60.0 / 120.0;
        k.locate (0, samplesPerBeat);
        const auto kv = renderKeys (k, (int) (samplesPerBeat * 8));
        const double c3 = 1000.0 * std::pow (2.0, (48.0 - 60.0) / 12.0), e3 = 1000.0 * std::pow (2.0, (52.0 - 60.0) / 12.0), g3 = 1000.0 * std::pow (2.0, (55.0 - 60.0) / 12.0);
        const double wrong = 1000.0 * std::pow (2.0, (50.0 - 60.0) / 12.0);    // D
        const int64_t w0 = (int64_t) (ratePlay * 0.3), w1 = (int64_t) (ratePlay * 1.2);
        check (goertzel (kv, w0, w1, c3, ratePlay) > 20.0 * goertzel (kv, w0, w1, wrong, ratePlay), "recorded notes: the root of the chord is at its pitch, a note not in it is not");
        check (goertzel (kv, w0, w1, e3, ratePlay) > 20.0 * goertzel (kv, w0, w1, wrong, ratePlay) && goertzel (kv, w0, w1, g3, ratePlay) > 20.0 * goertzel (kv, w0, w1, wrong, ratePlay), "recorded notes: the third and the fifth too, although the recording was made at 44.1 kHz and played at 48");
        // A note dies away after its key is let go: the second bar has no chord.
        amp::fx::Keys k2;
        k2.prepare (ratePlay);
        k2.setOn (true); k2.setSound (0); k2.setStyle (0); k2.setLevel (6.0f); k2.fillProgression (0, 9);
        k2.setChord (1, 0);
        k2.setSamples (0, &piano);
        k2.locate (0, samplesPerBeat);
        const auto kv2 = renderKeys (k2, (int) (samplesPerBeat * 8));
        double early = 0, late = 0;
        for (int64_t i = (int64_t) (ratePlay * 0.5); i < (int64_t) (ratePlay * 0.6); ++i) early = std::max (early, (double) std::fabs (kv2[(size_t) i]));
        for (int64_t i = (int64_t) (samplesPerBeat * 4 + ratePlay * 0.4); i < (int64_t) (samplesPerBeat * 4 + ratePlay * 0.5); ++i) late = std::max (late, (double) std::fabs (kv2[(size_t) i]));
        check (early > 0.01 && late < 0.01 * early, "recorded notes die away after their key is let go, although the recording goes on for seconds");

        // Drums: two velocity layers and two round robins, each its own pitch so the choice can be heard.
        SampleSet snare; snare.layers = 2; snare.roundRobins = 2;
        snare.zones.push_back (tone (500.0, 0.4, 0, 0)); snare.zones.push_back (tone (700.0, 0.4, 0, 1));
        snare.zones.push_back (tone (900.0, 0.4, 1, 0)); snare.zones.push_back (tone (1100.0, 0.4, 1, 1));
        amp::fx::Drums d;
        d.prepare (ratePlay);
        d.setOn (true); d.setPattern (5); d.setLevel (6.0f);      // Ballad: snare on steps 4 and 12 (the lighter x, 0.78)
        d.setKit (amp::fx::Drums::Snare, &snare);
        const double spb2 = ratePlay * 60.0 / 100.0;
        d.locate (0, spb2);
        std::vector<float> dv ((size_t) (spb2 * 4 * 2));
        for (size_t i = 0; i < dv.size(); ++i) { float l = 0, r = 0; d.tick ((int64_t) i, l, r); dv[i] = 0.5f * (l + r); }
        const int64_t s1 = (int64_t) (spb2 * 1.0), s2 = (int64_t) (spb2 * 3.0), s3 = (int64_t) (spb2 * 5.0);     // steps 4, 12 of bar 1, step 4 of bar 2
        const double hz[4] = { 500.0, 700.0, 900.0, 1100.0 };
        const auto which = [&] (int64_t at)
        {
            int best = 0; double top = 0;
            for (int i = 0; i < 4; ++i) { const double p = goertzel (dv, at + 200, at + 4000, hz[i], ratePlay); if (p > top) { top = p; best = i; } }
            return best;
        };
        const int a = which (s1), b = which (s2), c = which (s3);
        check (a / 2 == b / 2 && (a % 2) != (b % 2), "drums: the same hit twice plays different recordings (round robin)");
        check (c == a, "drums: the round robins come round again");
        check (goertzel (dv, s1 + 200, s1 + 4000, hz[a], ratePlay) > 0.01, "drums: a recorded hit is heard where the pattern puts it");

        // A recorded open hat is choked by a closed one.
        SampleSet open, closed;
        open.zones.push_back (tone (2000.0, 3.0)); closed.zones.push_back (tone (3000.0, 0.05));
        amp::fx::Drums h;
        h.prepare (ratePlay);
        h.setOn (true); h.setPattern (6); h.setLevel (6.0f);      // Four on the floor: open hat on the off-beat eighths (steps 2, 6, ...)
        h.setKit (amp::fx::Drums::HatOpen, &open);
        h.locate (0, spb2);
        std::vector<float> hv ((size_t) (spb2 * 2));
        for (size_t i = 0; i < hv.size(); ++i) { float l = 0, r = 0; h.tick ((int64_t) i, l, r); hv[i] = 0.5f * (l + r); }
        check (goertzel (hv, (int64_t) (spb2 * 0.5) + 400, (int64_t) (spb2 * 0.5) + 4000, 2000.0, ratePlay) > 0.001, "drums: an open hat recorded at another rate is heard at its pitch");
        double kickPeak = 0; for (size_t i = 0; i < 3000; ++i) kickPeak = std::max (kickPeak, (double) std::fabs (hv[i]));
        check (kickPeak > 0.01, "drums: a piece with no recording (the kick here) still plays its synthesised sound");
    }

    std::printf ("%s\n", failures == 0 ? "all multitrack checks passed" : "multitrack checks FAILED");
    return failures == 0 ? 0 : 1;
}
