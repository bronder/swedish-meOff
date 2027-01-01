/*
    playalong_check.cpp -- the play-along player (round 29): speed 1 is the track itself, slow-down keeps the pitch and the level, the loop holds, the
    result does not depend on the block size.

        g++ -std=c++17 -O2 -I Source tests/playalong_check.cpp -o playalong_check
*/
#include "dsp/fx/PlayAlong.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

const double pi = 3.14159265358979323846;

/** A made-up piece: a low note with a few harmonics, a melody above it, and a little noise, a different one on each side. */
std::shared_ptr<PlayTrack> music (double fs, double seconds, int seed = 1)
{
    auto t = std::make_shared<PlayTrack>();
    const size_t n = (size_t) (fs * seconds);
    t->left.resize (n); t->right.resize (n);
    std::mt19937 rng ((unsigned) seed); std::uniform_real_distribution<double> U (-1, 1);
    const double melody[] = { 440.0, 523.25, 659.25, 587.33, 493.88, 392.0 };

    for (size_t i = 0; i < n; ++i)
    {
        const double time = (double) i / fs;
        const double f = melody[(size_t) (time / 0.4) % 6];
        const double env = 0.5 + 0.5 * std::exp (-6.0 * std::fmod (time, 0.4));
        const double low = 0.2 * std::sin (2 * pi * 110.0 * time) + 0.1 * std::sin (2 * pi * 220.0 * time) + 0.05 * std::sin (2 * pi * 330.0 * time);
        const double mel = 0.25 * env * (std::sin (2 * pi * f * time) + 0.3 * std::sin (4 * pi * f * time));
        t->left[i] = (float) (low + mel + 0.01 * U (rng));
        t->right[i] = (float) (0.8 * low + 1.1 * mel + 0.01 * U (rng));
    }

    return t;
}

std::vector<float> sine (double fs, double seconds, double hz, float amp)
{
    std::vector<float> v ((size_t) (fs * seconds));
    for (size_t i = 0; i < v.size(); ++i) v[i] = amp * (float) std::sin (2 * pi * hz * (double) i / fs);
    return v;
}

struct Render { std::vector<float> l, r; };

Render render (std::shared_ptr<PlayTrack> track, double fs, double seconds, int block, float speed, bool loop = false, double a = 0.0, double b = 0.0, double startAt = 0.0)
{
    PlayAlong p; p.prepare (fs); p.setTrack (track); p.setSpeed (speed); p.setLoop (loop, a, b); p.setPlaying (true);
    Render out; const size_t n = (size_t) (seconds * fs);
    out.l.assign (n, 0.0f); out.r.assign (n, 0.0f);
    std::vector<float> l ((size_t) block), r ((size_t) block);
    bool first = true;

    for (size_t i = 0; i < n; i += (size_t) block)
    {
        const int m = (int) std::min<size_t> ((size_t) block, n - i);
        std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f);

        if (first && startAt > 0.0) p.seek (startAt);
        first = false;
        p.process (l.data(), r.data(), m);
        std::copy (l.begin(), l.begin() + m, out.l.begin() + (long) i);
        std::copy (r.begin(), r.begin() + m, out.r.begin() + (long) i);
    }

    return out;
}

double rms (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size()); double e = 0.0;
    for (size_t i = a; i < b; ++i) e += (double) v[i] * v[i];
    return std::sqrt (e / (double) std::max<size_t> (1, b - a));
}

/** The frequency of a steady tone, from the spacing of its upward zero crossings. */
double frequency (const std::vector<float>& v, size_t a, size_t b, double fs)
{
    b = std::min (b, v.size()); int crossings = 0; double first = 0.0, last = 0.0;

    for (size_t i = a + 1; i < b; ++i)
        if (v[i - 1] < 0.0f && v[i] >= 0.0f)
        {
            const double at = (double) (i - 1) + (double) (-v[i - 1]) / (double) (v[i] - v[i - 1]);
            if (crossings == 0) first = at;
            last = at; ++crossings;
        }

    return crossings > 1 ? (crossings - 1) * fs / (last - first) : 0.0;
}

double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-12)); }
}

int main()
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\nPlay-along at %g Hz\n", fs);
        auto track = music (fs, 8.0);

        // Speed 1 is the track itself.
        {
            const auto out = render (track, fs, 6.0, 64, 1.0f);
            double worst = 0.0; size_t fromZero = (size_t) (fs * 0.25);   // past the first frame's fade-in
            for (size_t i = fromZero; i < out.l.size(); ++i)
                worst = std::max (worst, std::max (std::abs ((double) out.l[i] - track->left[i]), std::abs ((double) out.r[i] - track->right[i])));
            std::printf ("  speed 1: the largest difference from the track is %.2e\n", worst);
            check (worst < 1.0e-5, "speed 1 is the track itself (within 1e-5 after the first frame)");
        }

        // Slow-down on a steady tone: the pitch stays, the level stays, the length is 1/speed.
        for (float speed : { 0.5f, 0.75f, 0.9f })
        {
            auto tone = std::make_shared<PlayTrack>();
            tone->left = sine (fs, 10.0, 440.0, 0.4f);
            tone->right = sine (fs, 10.0, 440.0, 0.4f);
            const auto out = render (tone, fs, 7.0, 64, speed);
            const double f = frequency (out.l, (size_t) (fs * 1.0), (size_t) (fs * 6.0), fs);
            const double level = db (rms (out.l, (size_t) (fs * 1.0), (size_t) (fs * 6.0)) / (0.4 / std::sqrt (2.0)));
            std::printf ("  speed %.2f on a 440 Hz tone: %.2f Hz, level %+.2f dB\n", speed, f, level);
            check (std::abs (f - 440.0) < 0.6, "slowed tone keeps its pitch (within 0.6 Hz of 440)");
            check (std::abs (level) < 0.3, "and its level (within 0.3 dB)");
        }

        // The piece at half speed: it takes twice as long (the melody's note changes are 0.4 s apart in the track, so 0.8 s apart in the output), the level holds.
        {
            const auto out = render (track, fs, 7.0, 64, 0.5f);
            const double inLevel = db (rms (track->left, (size_t) (fs * 0.5), (size_t) (fs * 3.5)));
            const double outLevel = db (rms (out.l, (size_t) (fs * 1.0), (size_t) (fs * 7.0)));
            std::printf ("  the piece at speed 0.5: level %+.2f dB against the track's %+.2f dB\n", outLevel, inLevel);
            check (std::abs (outLevel - inLevel) < 1.0, "the piece keeps its level at half speed (within 1 dB)");

            // where is the position after 4 s of output at speed 0.5: about 2 s into the track
            PlayAlong p; p.prepare (fs); p.setTrack (track); p.setSpeed (0.5f); p.setPlaying (true);
            std::vector<float> l (64), r (64);
            for (int b = 0; b < (int) (fs * 4.0 / 64.0); ++b) p.process (l.data(), r.data(), 64);
            std::printf ("  after 4 s of playing at speed 0.5 the position is %.3f s\n", p.getPosition());
            check (std::abs (p.getPosition() - 2.0) < 0.15, "the position follows the speed (2 s after 4 s at half speed)");
        }

        // Results do not depend on the block size.
        {
            const auto a = render (track, fs, 3.0, 1, 0.7f), b = render (track, fs, 3.0, 64, 0.7f), c = render (track, fs, 3.0, 997, 0.7f);
            check (a.l == b.l && a.r == b.r && a.l == c.l && a.r == c.r, "block sizes 1, 64 and 997 give the same output");
        }

        // Loop: 1 s to 2.5 s of the piece, 8 s of playing: the position stays in the loop, sound never stops, and the join is not a click.
        {
            auto t = std::make_shared<PlayTrack>();
            t->left = sine (fs, 10.0, 440.0, 0.4f); t->right = t->left;
            for (float speed : { 1.0f, 0.6f })
            {
                PlayAlong p; p.prepare (fs); p.setTrack (t); p.setSpeed (speed); p.setLoop (true, 1.0, 2.5); p.setPlaying (true); p.seek (0.8);
                std::vector<float> l (64), r (64), all;
                double lo = 1e9, hi = -1e9;

                for (int b = 0; b < (int) (fs * 8.0 / 64.0); ++b)
                {
                    std::fill (l.begin(), l.end(), 0.0f);
                    p.process (l.data(), r.data(), 64);
                    all.insert (all.end(), l.begin(), l.end());

                    if (b > (int) (fs * 3.0 / 64.0)) { lo = std::min (lo, p.getPosition()); hi = std::max (hi, p.getPosition()); }
                }

                double worstStep = 0.0, steadyStep = 0.0;
                for (size_t i = (size_t) (fs * 1.0); i + 1 < all.size(); ++i)
                    worstStep = std::max (worstStep, (double) std::abs (all[i + 1] - all[i]));
                steadyStep = 0.4 * 2 * pi * 440.0 / fs;
                const double level = rms (all, (size_t) (fs * 1.0), all.size());
                std::printf ("  loop 1.0 to 2.5 s at speed %.1f: position between %.2f and %.2f s, largest step %.4f (a sine's own %.4f), level %.3f\n", speed, lo, hi, worstStep, steadyStep, level);
                check (lo >= 0.85 && hi <= 2.75, "the position stays in the loop");
                check (worstStep < 1.5 * steadyStep, "the join of the loop makes no click on a steady tone");
                check (level > 0.27 && level < 0.30, "and the level holds (0.283 = 0.4 over root 2)");
            }
        }

        // A track that is not looping ends: it stops by itself and reads as stopped.
        {
            auto t = music (fs, 2.0);
            PlayAlong p; p.prepare (fs); p.setTrack (t); p.setPlaying (true);
            std::vector<float> l (256), r (256);
            for (int b = 0; b < (int) (fs * 4.0 / 256.0); ++b) p.process (l.data(), r.data(), 256);
            check (! p.isPlaying(), "a track that reaches its end stops");
            std::fill (l.begin(), l.end(), 0.0f);
            p.process (l.data(), r.data(), 256);
            check (rms (l, 0, 256) == 0.0, "and then adds nothing");
        }

        // Paused adds nothing; seeking puts the position where asked; a mono output gets the mix; everything stays finite.
        {
            PlayAlong p; p.prepare (fs); p.setTrack (music (fs, 5.0)); p.setSpeed (0.8f);
            std::vector<float> l (128, 0.0f), r (128, 0.0f);
            p.process (l.data(), r.data(), 128);
            check (rms (l, 0, 128) == 0.0 && p.hasTrack() && std::abs (p.getLength() - 5.0) < 1e-6, "paused adds nothing, and the length is known");
            p.seek (3.0); p.process (l.data(), r.data(), 128);
            check (std::abs (p.getPosition() - 3.0) < 0.01, "a seek moves the position");
            p.setPlaying (true);
            bool finite = true;
            for (int b = 0; b < 400; ++b) { std::fill (l.begin(), l.end(), 0.0f); p.process (l.data(), nullptr, 128); for (float v : l) finite = finite && std::isfinite (v); }
            check (finite, "a mono output stays finite");
            p.setSpeed (1.0f); p.setLevel (0.0f);
            std::fill (l.begin(), l.end(), 0.0f); p.process (l.data(), r.data(), 128);
            check (rms (l, 0, 128) == 0.0, "Level 0 is silent");
        }

        // What it costs: 20 s of a stereo track at half speed.
        {
            auto t = music (fs, 25.0);
            PlayAlong p; p.prepare (fs); p.setTrack (t); p.setSpeed (0.5f); p.setPlaying (true);
            std::vector<float> l (64), r (64);
            const int blocks = (int) (fs * 20.0 / 64.0);
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b) { std::fill (l.begin(), l.end(), 0.0f); p.process (l.data(), r.data(), 64); }
            const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            std::printf ("  CPU at speed 0.5: %.2f%% of one core (%.3f s for 20 s)\n", seconds / 20.0 * 100.0, seconds);
            check (seconds / 20.0 < 0.05, "slow-down costs under 5% of a core");
        }
    }

    {   // skipping (the page's arrows and +5 s / -5 s buttons)
        std::printf ("skip\n");
        const double fs = 48000.0;
        const auto t = [] (double pos, double d, bool loop, double a, double b) { return PlayAlong::skipTarget (pos, d, 12.0, loop, a, b); };
        check (std::abs (t (4.0, 5.0, false, 0, 12) - 9.0) < 1e-9, "+5 s from 4 s is 9 s");
        check (std::abs (t (4.0, -5.0, false, 0, 12) - 0.0) < 1e-9, "-5 s from 4 s stops at 0");
        check (std::abs (t (10.0, 5.0, false, 0, 12) - 11.95) < 1e-9, "+5 s from 10 s stops just before the end");
        check (std::abs (t (5.5, 5.0, true, 2, 6) - 2.0) < 1e-9, "in a loop 2 to 6, +5 s from 5.5 s goes round to 2");
        check (std::abs (t (3.0, -5.0, true, 2, 6) - 2.0) < 1e-9, "in that loop -5 s from 3 s stays on 2");
        check (std::abs (t (3.0, 1.0, true, 2, 6) - 4.0) < 1e-9, "in that loop +1 s from 3 s is 4");
        check (std::abs (t (10.0, 1.0, true, 2, 2.01) - 11.0) < 1e-9, "a loop shorter than 0.05 s is ignored");
        check (std::abs (t (3.0, 5.0, false, 2, 6) - 8.0) < 1e-9, "with the loop off the loop is ignored");
        PlayAlong p; p.prepare (fs); p.setTrack (music (fs, 12.0));
        std::vector<float> l (64), r (64); p.process (l.data(), r.data(), 64);
        p.seek (4.0); p.process (l.data(), r.data(), 64);
        p.skip (5.0); p.process (l.data(), r.data(), 64);
        check (std::abs (p.getPosition() - 9.0) < 0.01, "skip() moves the player's own position");
    }

    std::printf ("Marking the loop with [ and ]\n");
    {
        const auto m = [] (double pos, double a, double b, bool start) { return PlayAlong::markLoop (pos, 12.0, a, b, start); };
        auto r = m (3.0, 0.0, 12.0, true);
        check (r.first == 3.0 && r.second == 12.0, "[ at 3 s with no loop: the loop is 3 s to the end");
        r = m (8.0, 3.0, 12.0, false);
        check (r.first == 3.0 && r.second == 8.0, "] at 8 s after that: 3 s to 8 s");
        r = m (5.0, 3.0, 8.0, true);
        check (r.first == 5.0 && r.second == 8.0, "[ at 5 s inside it: 5 s to 8 s");
        r = m (9.0, 3.0, 8.0, true);
        check (r.first == 9.0 && r.second == 12.0, "[ after the old end: the end goes to the track's end");
        r = m (1.0, 3.0, 8.0, false);
        check (r.first == 0.0 && r.second == 1.0, "] before the old start: the start goes to the track's start");
        r = m (3.2, 3.0, 8.0, false);
        check (r.first == 0.0 && r.second == 3.2, "] less than half a second after the start does not keep it");
        r = m (20.0, 0.0, 12.0, true);
        check (r.first == 12.0 && r.second == 12.0, "a position past the end is held to the track's length");
        const double fs = 48000.0;
        PlayAlong p; p.prepare (fs); p.setTrack (music (fs, 12.0));
        std::vector<float> l (64), r2 (64); p.process (l.data(), r2.data(), 64);
        const auto loop = PlayAlong::markLoop (4.0, p.getLength(), p.getLoopStart(), p.getLoopEnd(), true);
        p.setLoop (true, loop.first, loop.second);
        check (p.isLooping() && std::abs (p.getLoopStart() - 4.0) < 1e-9 && std::abs (p.getLoopEnd() - 12.0) < 0.01, "applied to the player it loops 4 s to the end");
    }

    std::printf ("\n%d checks passed, %d failed\n", passes, failures);
    return failures == 0 ? 0 : 1;
}
