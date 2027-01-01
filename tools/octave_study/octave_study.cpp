/*  octave_study.cpp -- where does the Octave pedal warble, and how do other methods compare? Offline, on a real dry guitar recording.

        g++ -std=c++17 -O2 -I Source -I tools/octave_study tools/octave_study/octave_study.cpp Source/dsp/AmpDSP.cpp -o octave_study
        octave_study where <dry.wav>       the pedal as it is: where its down voice goes wrong, by kind of moment and by string
        octave_study compare <dry.wav>     every candidate method, same numbers
        octave_study clips <dry.wav> <outFolder> [start length]   short level-matched clips
*/
#include "Candidates.h"
#include "Measure.h"
#include "WavIO.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>

using namespace meas;

namespace
{
constexpr double kRate = 48000.0;

std::vector<float> run (Candidate& c, const std::vector<float>& x)
{
    c.prepare (kRate);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = c.tick (x[i]);
    return y;
}

/** How late the output is, from the best match of the two level envelopes (whole milliseconds, 0..100). */
long findLag (const std::vector<float>& in, const std::vector<float>& out)
{
    const int step = 48;   // 1 ms
    const size_t n = in.size() / step;
    std::vector<double> a (n, 0.0), b (n, 0.0);

    for (size_t i = 0; i < n; ++i)
        for (int j = 0; j < step; ++j) { a[i] += std::abs (in[i * step + (size_t) j]); b[i] += std::abs (out[i * step + (size_t) j]); }

    for (auto* v : { &a, &b })   // 6 ms smoothing, then the slope (onsets line up better than levels)
    {
        std::vector<double> s (n, 0.0);
        for (size_t i = 6; i < n; ++i) { double m = 0; for (int j = 0; j < 6; ++j) m += (*v)[i - (size_t) j]; s[i] = m; }
        for (size_t i = 1; i < n; ++i) (*v)[i] = std::max (0.0, s[i] - s[i - 1]);
    }

    long best = 0; double bestV = -1.0;

    for (long lag = 0; lag <= 100; ++lag)
    {
        double v = 0; for (size_t i = 0; i + (size_t) lag < n; ++i) v += a[i] * b[i + (size_t) lag];
        if (v > bestV) { bestV = v; best = lag; }
    }

    return best;
}

struct Counts { int n = 0, good = 0, octave = 0, other = 0, dropout = 0; };

struct Score
{
    Counts steady, onset, legato, decay, reg[4];
    double warbleCents = 0, flutterDb = 0, chordWanted = 0, chordLossDb = 0, lockMedian = 0, lockP90 = 0, lagMs = 0;
    int lockFailed = 0, onsets = 0, chordFrames = 0;
    double chordVoiced = 0;
};

Score score (const std::vector<float>& in, const std::vector<float>& out, double ratio, bool verbose, double floorDb = -50.0)
{
    Score S;
    const long lag = findLag (in, out) * 48;
    S.lagMs = (double) lag / 48.0;
    const auto fr = frames (in, out, kRate, 0.010, lag, 25.0);
    std::vector<float> dlev (fr.size(), 0.0f);

    for (size_t i = 0; i < fr.size(); ++i)
        dlev[i] = rmsDb (out, (long) (fr[i].t * kRate) + lag - 720, (long) (fr[i].t * kRate) + lag + 720) - fr[i].levelDb;

    enum Kind { Good, Octave, Other, Drop };
    const auto judge = [&] (const Frame& f)
    {
        const bool voiced = f.out.clarity > 0.6f && f.out.hz > 0.0f;
        if (! voiced) return Drop;
        const double e = 1200.0 * std::log2 ((double) f.out.hz / ((double) f.in.hz * ratio));
        if (std::abs (e) <= 35.0) return Good;
        return std::abs (std::abs (e) - 1200.0) < 60.0 ? Octave : Other;
    };
    const auto tally = [] (Counts& c, int k) { ++c.n; (k == Good ? c.good : k == Octave ? c.octave : k == Other ? c.other : c.dropout)++; };

    double peak = -120.0, lastOnset = -10.0;
    std::vector<int> kinds (fr.size(), -1);
    std::vector<double> locks;
    bool waiting = false; int run3 = 0; double onsetT = 0;
    double chordDiffSum = 0; int chordDiffN = 0, steadyDiffN = 0; double steadyDiff = 0;

    for (size_t i = 4; i + 6 < fr.size(); ++i)
    {
        const auto& f = fr[i];

        if (f.levelDb < floorDb) { peak = -120.0; waiting = false; continue; }

        if (f.levelDb - fr[i - 4].levelDb > 8.0f) { lastOnset = f.t; peak = f.levelDb; waiting = true; run3 = 0; onsetT = f.t; ++S.onsets; }
        peak = std::max (peak, (double) f.levelDb);
        const bool single = f.in.clarity > 0.8f && f.in.hz > 0.0f;

        if (! single)
        {
            ++S.chordFrames;
            chordDiffSum += dlev[i]; ++chordDiffN;
            if ((i % 5) == 0) S.chordWanted += wantedShare (in, out, (long) (f.t * kRate) + lag, kRate, ratio);
            S.chordVoiced += f.out.clarity > 0.6f ? 1 : 0;
            continue;
        }

        bool stable = true;
        for (size_t j = i - 4; stable && j <= i + 6; ++j)
            stable = fr[j].in.clarity > 0.8f && fr[j].in.hz > 0.0f && std::abs (1200.0 * std::log2 ((double) fr[j].in.hz / (double) f.in.hz)) < 40.0;

        const int k = judge (f);
        kinds[i] = k;
        if (getenv ("SHOW") && stable && f.t - lastOnset >= 0.150 && f.in.hz > 440.0f && k == Drop) std::printf ("nooutput %6.2f in %6.1f Hz %5.1f dB  out %6.1f Hz (%.2f) outlevel %.1f\n", f.t, f.in.hz, f.levelDb, f.out.hz, f.out.clarity, f.levelDb + dlev[i]);

        if (f.t - lastOnset < 0.150)
        {
            tally (S.onset, k);
            run3 = (k == Good) ? run3 + 1 : 0;
            if (waiting && run3 >= 3) { locks.push_back ((f.t - onsetT) * 1000.0 - 20.0); waiting = false; }
        }
        else if (f.levelDb < peak - 25.0) tally (S.decay, k);
        else if (stable)
        {
            tally (S.steady, k);
            const int r = f.in.hz < 110 ? 0 : f.in.hz < 220 ? 1 : f.in.hz < 440 ? 2 : 3;
            tally (S.reg[r], k);
            if (k == Good) { steadyDiff += dlev[i]; ++steadyDiffN; }
        }
        else tally (S.legato, k);
    }

    for (size_t i = 0; i < fr.size(); ++i) if (waiting) {}   // (an onset with no lock by the end of the file counts below)
    S.lockFailed = S.onsets - (int) locks.size();
    std::sort (locks.begin(), locks.end());
    if (! locks.empty()) { S.lockMedian = locks[locks.size() / 2]; S.lockP90 = locks[locks.size() * 9 / 10]; }

    // warble proper: the frame-to-frame wobble of the pitch error among steady frames that are right (cents rms of the first difference / sqrt 2)
    double jit = 0; int nj = 0;

    for (size_t i = 5; i + 6 < fr.size(); ++i)
        if (kinds[i] == Good && kinds[i - 1] == Good)
        {
            const double e1 = 1200.0 * std::log2 ((double) fr[i].out.hz / ((double) fr[i].in.hz * ratio)), e0 = 1200.0 * std::log2 ((double) fr[i - 1].out.hz / ((double) fr[i - 1].in.hz * ratio));
            jit += (e1 - e0) * (e1 - e0); ++nj;
        }

    S.warbleCents = std::sqrt (jit / std::max (1, nj) / 2.0);

    double fl = 0; int nf = 0;

    for (size_t i = 8; i + 8 < fr.size(); ++i)
    {
        if (fr[i].levelDb < floorDb || fr[i].in.clarity < 0.8f) continue;
        double mean = 0; for (int j = -7; j <= 7; ++j) mean += dlev[(size_t) ((long) i + j)] / 15.0;
        fl += (dlev[i] - mean) * (dlev[i] - mean); ++nf;
    }

    S.flutterDb = std::sqrt (fl / std::max (1, nf));
    const int chordSamples = std::max (1, S.chordFrames / 5);
    S.chordWanted /= chordSamples;
    S.chordVoiced /= std::max (1, S.chordFrames);
    S.chordLossDb = (chordDiffN ? chordDiffSum / chordDiffN : 0.0) - (steadyDiffN ? steadyDiff / steadyDiffN : 0.0);

    if (verbose)
    {
        const auto row = [] (const char* name, const Counts& c)
        {
            if (c.n == 0) return;
            std::printf ("  %-26s %5d frames:  right %5.1f%%   octave-wrong %5.1f%%   other wrong %5.1f%%   no output %5.1f%%\n", name, c.n, 100.0 * c.good / c.n, 100.0 * c.octave / c.n, 100.0 * c.other / c.n, 100.0 * c.dropout / c.n);
        };
        std::printf ("  (output is %.0f ms behind the input)\n", S.lagMs);
        row ("steady notes", S.steady);
        static const char* regName[] = { "   of those, below 110 Hz", "   110 to 220 Hz", "   220 to 440 Hz", "   above 440 Hz" };
        for (int r = 0; r < 4; ++r) row (regName[r], S.reg[r]);
        row ("first 150 ms of a note", S.onset);
        row ("legato note changes", S.legato);
        row ("decay tails (-25 dB)", S.decay);
        std::printf ("  time to lock after a pick: median %.0f ms, 90%% within %.0f ms, %d of %d notes never locked in 150 ms\n", S.lockMedian, S.lockP90, S.lockFailed, S.onsets);
        std::printf ("  warble (pitch wobble on steady notes that are right): %.1f cents rms frame to frame\n", S.warbleCents);
        std::printf ("  level flutter on steady notes: %.2f dB rms\n", S.flutterDb);
        std::printf ("  chords and unclear moments (%d frames): %.0f%% of the output's energy is where an octave shift would put it; level %.1f dB against single notes\n", S.chordFrames, 100.0 * S.chordWanted, S.chordLossDb);
    }

    return S;
}
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::puts ("usage: octave_study where|compare <dry.wav>"); return 1; }

    std::vector<float> dry; double sr = 48000.0;

    if (! wavio::readWav (argv[2], dry, sr) || std::abs (sr - kRate) > 1) { std::puts ("cannot read the wav (16-bit, 48 kHz)"); return 1; }

    const std::string mode = argv[1];
    std::printf ("recording: %.1f s\n", (double) dry.size() / kRate);

    if (mode == "compare")
    {
        struct Item { const char* name; std::unique_ptr<Candidate> down; };
        Item items[] = { { "A. the app's Octave (now the filter bank)", makeCurrent (true) }, { "B. analog, tracker-locked", makeLocked (true) },
                         { "C. spliced time-domain shifter", makeSplice (false) }, { "D. filter bank, phase halved", makeBank (true) }, { "D2 bw1.5 synced", makeCoherent (true, 1.5) }, { "D2 bw1.5 unsynced", std::unique_ptr<Candidate> (new BankCoherent (0.5, 6.0, 1.5, false)) } };
        items[2].down = makeSplice (true);
        for (auto& it : items)
        {
            std::printf ("\n%s\n", it.name);
            score (dry, run (*it.down, dry), 0.5, true);
        }
    }

    if (mode == "clips" && argc >= 4)
    {
        const std::string out = argv[3];

        // a synthetic guitar-ish note: harmonics with their own decay, optional bend (semitones over time)
        const auto pluck = [] (double f0, double secs, double bendSemis, double bendStart, double bendLen)
        {
            std::vector<float> y ((size_t) (secs * kRate), 0.0f);
            double ph[12] = {};

            for (size_t i = 0; i < y.size(); ++i)
            {
                const double t = (double) i / kRate;
                const double b = bendSemis * std::min (1.0, std::max (0.0, (t - bendStart) / bendLen));
                const double f = f0 * std::pow (2.0, b / 12.0);
                double v = 0;

                for (int h = 1; h <= 10; ++h)
                {
                    ph[h] += 2.0 * 3.14159265358979 * f * h / kRate;
                    v += std::sin (ph[h]) / h * std::exp (-t * (0.8 + 0.6 * h));
                }

                y[i] = (float) (0.4 * v * (t < 0.003 ? t / 0.003 : 1.0));
            }

            return y;
        };

        struct Scene { const char* name; std::vector<float> x; };
        const auto cut = [&] (double a, double b) { return std::vector<float> (dry.begin() + (long) (a * kRate), dry.begin() + (long) (b * kRate)); };
        std::vector<Scene> scenes;
        scenes.push_back ({ "1_single_notes", cut (24.0, 30.0) });
        scenes.push_back ({ "2_fast_run", cut (12.0, 15.0) });
        scenes.push_back ({ "3_held_low_note", cut (0.0, 3.5) });
        scenes.push_back ({ "4_chords", cut (8.5, 12.5) });
        { auto b = pluck (196.0, 3.0, 2.0, 0.6, 0.5); auto t = pluck (196.0, 0.0, 0, 0, 1); (void) t; scenes.push_back ({ "5_bend_up_a_tone", b }); }
        { auto lo = pluck (82.4, 3.0, 0.0, 9, 1); scenes.push_back ({ "6_low_E_decay", lo }); }

        struct Voice { const char* tag; std::function<std::unique_ptr<Candidate>()> make; };
        const std::vector<Voice> downs = { { "A_current", [] { return makeCurrent (true); } }, { "B_locked_analog", [] { return makeLocked (true); } }, { "D_filter_bank", [] { return makeBank (true); } } };
        const std::vector<Voice> ups = { { "A_current", [] { return makeCurrent (false); } }, { "D_filter_bank", [] { return makeBank (false); } } };

        const auto rmsActive = [] (const std::vector<float>& v)
        {
            double e = 0; size_t n = 0;
            for (float s : v) if (std::abs (s) > 1e-4f) { e += (double) s * s; ++n; }
            return std::sqrt (e / std::max<size_t> (1, n));
        };

        for (auto& sc : scenes)
        {
            std::vector<std::vector<float>> outs; std::vector<std::string> names;
            for (int dir = 0; dir < 2; ++dir)
            {
                if (dir == 1 && sc.name[0] != '1' && sc.name[0] != '4') continue;

                const auto& list = dir == 0 ? downs : ups;
                double target = 0;
                std::vector<std::vector<float>> ys;

                for (auto& v : list) { auto c = v.make(); ys.push_back (run (*c, sc.x)); }
                for (auto& y : ys) target += rmsActive (y) / (double) ys.size();

                for (size_t k = 0; k < ys.size(); ++k)
                {
                    const double g = target / std::max (1e-9, rmsActive (ys[k]));
                    float pk = 0; for (float s : ys[k]) pk = std::max (pk, std::abs (s) * (float) g);
                    const double gg = pk > 0.95f ? g * 0.95 / pk : g;
                    for (auto& s : ys[k]) s *= (float) gg;
                    std::string nm = std::string (sc.name) + (dir == 0 ? "_DOWN_" : "_UP_") + list[k].tag;
                    wavio::writeWav (out + "/" + nm + ".wav", ys[k]);
                    std::printf ("%s   (rms %.1f dB, peak %.2f)\n", nm.c_str(), 20 * std::log10 (rmsActive (ys[k]) + 1e-9), pk * gg / g);
                }
            }

            std::vector<float> d = sc.x; float pk = 0; for (float s : d) pk = std::max (pk, std::abs (s));
            wavio::writeWav (out + "/" + sc.name + "_0_the_dry_guitar.wav", d);
        }
    }

    if (mode == "bloom")
    {
        const auto pluck = [] (double f0, double secs)
        {
            std::vector<float> y ((size_t) (0.1 * kRate) + (size_t) (secs * kRate), 0.0f);
            double ph[12] = {};

            for (size_t i = (size_t) (0.1 * kRate); i < y.size(); ++i)
            {
                const double t = (double) (i - (size_t) (0.1 * kRate)) / kRate;
                double v = 0;

                for (int h = 1; h <= 10; ++h) { ph[h] += 2.0 * 3.14159265358979 * f0 * h / kRate; v += std::sin (ph[h]) / h * std::exp (-t * (0.5 + 0.3 * h)); }

                y[i] = (float) (0.4 * v * (t < 0.002 ? t / 0.002 : 1.0));
            }

            return y;
        };

        struct Cfg { const char* name; std::function<std::unique_ptr<Candidate>()> mk; };
        std::vector<Cfg> cfgs = { { "A current", [] { return makeCurrent (true); } }, { "D bw0.75", [] { return std::unique_ptr<Candidate> (new BankShifter (0.5, 6.0, 0.75)); } },
                                  { "D bw1.5", [] { return std::unique_ptr<Candidate> (new BankShifter (0.5, 6.0, 1.5)); } }, { "D bw2.5", [] { return std::unique_ptr<Candidate> (new BankShifter (0.5, 6.0, 2.5)); } } };

        for (double f0 : { 82.4, 196.0, 440.0 })
        {
            std::printf ("\nnote %.0f Hz:\n", f0);
            const auto x = pluck (f0, 1.0);
            const long on = (long) (0.1 * kRate);

            for (auto& c : cfgs)
            {
                auto cand = c.mk();
                const auto y = run (*cand, x);
                const long w = (long) (0.005 * kRate);
                std::vector<double> e;
                for (long i = on; i + w < (long) y.size() && i < on + (long) (0.6 * kRate); i += w / 2) e.push_back (rmsDb (y, i, i + w));
                const double pk = *std::max_element (e.begin(), e.end());
                size_t t6 = 0, t20 = 0;
                while (t6 < e.size() && e[t6] < pk - 6.0) ++t6;
                while (t20 < e.size() && e[t20] < pk - 20.0) ++t20;
                std::printf ("  %-10s reaches -20 dB of its peak after %4.0f ms, -6 dB after %4.0f ms, peak at %.0f ms\n", c.name, (double) t20 * 2.5, (double) t6 * 2.5,
                             (double) (std::max_element (e.begin(), e.end()) - e.begin()) * 2.5);
            }
        }
    }

    if (mode == "levels")
    {
        // one decaying saw-like note per semitone from 82 to 660 Hz: level of the octave voice against the note's own level, by note
        const auto note = [] (double f0)
        {
            std::vector<float> y ((size_t) (1.2 * kRate), 0.0f); double ph[20] = {};
            for (size_t i = 0; i < y.size(); ++i) { const double t = (double) i / kRate; double v = 0; for (int h = 1; h <= 14; ++h) { ph[h] += 2 * 3.14159265358979 * f0 * h / kRate; v += std::sin (ph[h]) / h; } y[i] = (float) (0.3 * v * std::min (1.0, t / 0.002) * std::exp (-t * 0.8)); }
            return y;
        };
        struct Cfg { const char* name; std::function<std::unique_ptr<Candidate>(bool)> mk; };
        std::vector<Cfg> cfgs = { { "D  bw .75", [] (bool d) { return makeBank (d); } }, { "D2 bw 1.5", [] (bool d) { return makeCoherent (d, 1.5); } }, { "D2 bw 2.0", [] (bool d) { return makeCoherent (d, 2.0); } }, { "D2 bw 2.5", [] (bool d) { return makeCoherent (d, 2.5); } }, { "D2 bw 1.5 sp8", [] (bool d) { return makeCoherent (d, 1.5, 8.0); } }, { "D2 bw 2.0 sp5", [] (bool d) { return makeCoherent (d, 2.0, 5.0); } } };

        for (int dir = 0; dir < 2; ++dir)
            for (auto& c : cfgs)
            {
                double mn = 99, mx = -99, sum = 0; int n = 0;

                for (int m = 0; m < 36; ++m)
                {
                    const double f0 = 82.41 * std::pow (2.0, m / 12.0);
                    const auto x = note (f0); auto cand = c.mk (dir == 0); const auto y = run (*cand, x);
                    const double lv = rmsDb (y, (long) (0.25 * kRate), (long) (0.9 * kRate)) - rmsDb (x, (long) (0.25 * kRate), (long) (0.9 * kRate));
                    mn = std::min (mn, lv); mx = std::max (mx, lv); sum += lv; ++n;
                }

                std::printf ("%s %s: level against the note %+.1f dB on average, lowest %+.1f, highest %+.1f (spread %.1f dB)\n", dir == 0 ? "down" : "up  ", c.name, sum / n, mn, mx, mx - mn);
            }
    }

    if (mode == "where")
    {
        auto c = makeCurrent (true);
        std::puts ("\nTHE OCTAVE PEDAL AS IT IS (down voice alone)");
        score (dry, run (*c, dry), 0.5, true);
    }

    return 0;
}
