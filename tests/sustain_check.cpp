/*
    sustain_check.cpp -- the Sustain pedal (round 14).

        g++ -std=c++17 -O2 -I Source tests/sustain_check.cpp -o sustain_check
*/
#include "dsp/fx/Sustain.h"
#include <cstdio>
#include <random>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

std::vector<float> run (const std::vector<float>& in, const SustainParams& p, double rate, int block)
{
    Sustain d; d.prepare (rate, block, 1); d.setParams (p); d.reset();
    auto x = in;
    for (size_t i = 0; i < x.size(); i += (size_t) block) { float* c = x.data() + i; d.process (&c, 1, (int) std::min<size_t> ((size_t) block, x.size() - i)); }
    return x;
}

double rmsDb (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size()); double e = 0.0;
    for (size_t i = a; i < b; ++i) e += (double) v[i] * v[i];
    return 10.0 * std::log10 (e / (double) std::max<size_t> (1, b - a) + 1e-20);
}

/** The played phrase used to match the levels (peak 0.35): plucked strings with a pick click. */
std::vector<float> phrase (double fs)
{
    const double notes[] = { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 110.0, 164.81 };
    std::vector<float> out; std::mt19937 rng (7); std::uniform_real_distribution<double> U (-1, 1);
    for (double f : notes)
    {
        const int n = (int) (fs * 0.9); const size_t st = out.size(); out.resize (st + (size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs; double v = 0;
            for (int h = 1; h <= 14; ++h) v += std::sin (6.2831853 * f * h * t) / h * std::exp (-t * (0.7 + 0.25 * h));
            v *= std::min (1.0, t / 0.002); v += 1.2 * U (rng) * std::exp (-t / 0.0025);
            out[st + (size_t) i] = (float) (0.35 * v / 1.92);
        }
    }
    return out;
}

std::vector<float> decayingSine (double fs, double hz, double startDb, double dbPerSecond, double seconds)
{
    std::vector<float> x ((size_t) (fs * seconds));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs;
        x[i] = (float) (std::pow (10.0, (startDb - dbPerSecond * t) / 20.0) * std::sin (6.2831853 * hz * t));
    }
    return x;
}
}

int main()
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  rate %.0f\n", fs);
        const auto ph = phrase (fs);
        const double inRms = rmsDb (ph, 0, ph.size());

        // Sustain 0 is no effect: a steady note comes out within 0.3 dB and a phrase within 0.5 dB.
        {
            SustainParams p; p.sustain = 0.0f;
            const auto sine = decayingSine (fs, 220.0, -14.0, 0.0, 2.0);
            const auto y = run (sine, p, fs, 64);
            const double d = rmsDb (y, (size_t) fs, (size_t) (2 * fs)) - rmsDb (sine, (size_t) fs, (size_t) (2 * fs));
            const double dp = rmsDb (run (ph, p, fs, 64), 0, ph.size()) - inRms;
            std::printf ("    Sustain 0: steady note %+.2f dB, phrase %+.2f dB\n", d, dp);
            check (std::abs (d) < 0.3 && std::abs (dp) < 0.5, "Sustain 0 leaves a note and a phrase within 0.3 and 0.5 dB");
        }

        // Level 5 matches the phrase across Sustain and Tone.
        {
            double worst = 0.0;
            for (float s : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
                for (float t : { 0.0f, 0.5f, 1.0f })
                    for (float b : { 0.0f, 0.5f, 1.0f })
                    {
                        SustainParams p; p.sustain = s; p.tone = t; p.bloom = b;
                        worst = std::max (worst, std::abs (rmsDb (run (ph, p, fs, 64), 0, ph.size()) - inRms));
                    }
            std::printf ("    phrase loudness against off, worst over Sustain, Tone and Bloom: %.2f dB\n", worst);
            check (worst < 1.3, "Level 5 keeps the phrase within 1.3 dB of off at every Sustain, Tone and Bloom");
        }

        // Sustain: a note dying at 16 dB a second is held (its output falls much more slowly).
        {
            const auto note = decayingSine (fs, 220.0, -12.0, 16.0, 3.0);
            SustainParams off; off.sustain = 0.0f;
            SustainParams on; on.sustain = 1.0f; on.bloom = 0.5f;
            const auto a = run (note, off, fs, 64), b = run (note, on, fs, 64);
            const auto fall = [&] (const std::vector<float>& v) { return rmsDb (v, (size_t) (0.5 * fs), (size_t) (0.6 * fs)) - rmsDb (v, (size_t) (2.4 * fs), (size_t) (2.5 * fs)); };
            std::printf ("    a note dying at 16 dB/s, 0.5 s to 2.4 s: off falls %.1f dB, Sustain 10 falls %.1f dB\n", fall (a), fall (b));
            check (fall (a) > 29.0 && fall (a) < 32.0, "untouched, the test note falls 30 dB in 1.9 s");
            check (fall (b) < 0.45 * fall (a), "with Sustain 10 it falls less than 45% as far");
            SustainParams quick = on; quick.bloom = 0.0f; SustainParams slow = on; slow.bloom = 1.0f;
            const double fq = fall (run (note, quick, fs, 64)), fs2 = fall (run (note, slow, fs, 64));
            std::printf("    Bloom 0 falls %.1f dB, Bloom 10 falls %.1f dB\n", fq, fs2);
            check (fq < fs2, "a longer Bloom lets the gain lag, so the note falls more before it is held");
        }

        // The pick gets through: a soft note then a hard one; the first 10 ms of the hard one are louder than what it settles to.
        {
            std::vector<float> x ((size_t) (fs * 2.0), 0.0f);
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / fs;
                const double lvl = t < 1.0 ? std::pow (10.0, -32.0 / 20.0) : std::pow (10.0, -8.0 / 20.0);
                x[i] = (float) (lvl * std::sin (6.2831853 * 220.0 * t));
            }
            SustainParams p; p.sustain = 0.5f;
            const auto y = run (x, p, fs, 64);
            const double first = rmsDb (y, (size_t) (fs * 1.0), (size_t) (fs * 1.010)), later = rmsDb (y, (size_t) (fs * 1.2), (size_t) (fs * 1.21));
            std::printf ("    a hard note after a soft one: first 10 ms %.1f dB, settled %.1f dB\n", first, later);
            check (first > later + 1.5, "the first 10 ms of a hard note are at least 1.5 dB louder than where the pedal settles it");
        }

        // Hiss: white noise at -80 dBFS does not come out louder than -68 dBFS at any Sustain; silence stays silence.
        {
            std::mt19937 rng (3); std::normal_distribution<float> N (0.0f, 1.0f);
            std::vector<float> noise ((size_t) (fs * 3.0));
            for (auto& v : noise) v = N (rng) * 1.0e-4f;   // -80 dBFS RMS
            double worst = -200.0;
            for (float s : { 0.5f, 1.0f })
            {
                SustainParams p; p.sustain = s;
                worst = std::max (worst, rmsDb (run (noise, p, fs, 64), (size_t) fs, noise.size()));
            }
            std::printf ("    -80 dBFS hiss in: worst out %.1f dBFS\n", worst);
            check (worst < -68.0, "hiss at -80 dBFS stays under -68 dBFS (the floor turns the gain down)");
            std::vector<float> zeros ((size_t) fs, 0.0f);
            SustainParams p; p.sustain = 1.0f;
            const auto y = run (zeros, p, fs, 64);
            bool allZero = true; for (float v : y) allZero = allZero && v == 0.0f;
            check (allZero, "silence in is silence out");
        }

        // Curve: the function the page draws is the function the pedal runs: a steady sine at -40 dBFS settles at the curve's gain.
        {
            SustainParams p; p.sustain = 0.6f; p.level = 0.5f;
            const auto sine = decayingSine (fs, 220.0, -40.0, 0.0, 4.0);
            const auto y = run (sine, p, fs, 64);
            const double measured = rmsDb (y, (size_t) (3 * fs), (size_t) (4 * fs)) - rmsDb (sine, (size_t) (3 * fs), (size_t) (4 * fs));
            const double predicted = sustainGainDb (-40.0f, 0.6f) + Sustain::matchDb (0.6f);
            std::printf ("    a steady -40 dBFS note: %.2f dB gain (the curve says %.2f)\n", measured, predicted);
            check (std::abs (measured - predicted) < 0.8, "the gain on a steady note matches the curve the page draws, within 0.8 dB");
        }

        // Blocks of 1, 64 and 997 give identical output.
        {
            SustainParams p; p.sustain = 0.8f; p.tone = 0.3f; p.bloom = 0.7f; p.level = 0.6f;
            const auto a = run (ph, p, fs, 1), b = run (ph, p, fs, 64), c = run (ph, p, fs, 997);
            check (a == b && b == c, "blocks of 1, 64 and 997 samples give identical output");
        }
    }

    // Finite at +32 dBFS with wild settings, and stereo channels are treated alike (linked detector).
    {
        bool fin = true;
        for (float s : { 0.0f, 1.0f }) for (float t : { 0.0f, 1.0f }) for (float b : { 0.0f, 1.0f }) for (float l : { 0.0f, 1.0f })
        {
            SustainParams p; p.sustain = s; p.tone = t; p.bloom = b; p.level = l;
            std::vector<float> x (48000);
            for (size_t i = 0; i < x.size(); ++i) x[i] = 40.0f * (float) std::sin (0.05 * (double) i) * (i % 9000 < 4500 ? 1.0f : 0.0f);
            for (float v : run (x, p, 48000.0, 64)) fin = fin && std::isfinite (v);
        }
        check (fin, "+32 dBFS in at the extremes of every knob stays finite");

        // Stereo: one detector on the louder side, so the left channel of a stereo run (with a quieter right) is exactly what the left alone gets.
        SustainParams p; p.sustain = 0.9f;
        const auto mono = run (phrase (48000.0), p, 48000.0, 64);
        Sustain d; d.prepare (48000.0, 64, 2); d.setParams (p); d.reset();
        std::vector<float> l = phrase (48000.0), r = l;
        for (auto& v : r) v *= 0.5f;
        for (size_t i = 0; i < l.size(); i += 64) { float* ch[2] = { l.data() + i, r.data() + i }; d.process (ch, 2, (int) std::min<size_t> (64, l.size() - i)); }
        check (l == mono, "in stereo the louder side gets exactly the gain it would alone (one linked detector)");
    }

    // Swell: each picked note fades in; a pitch change with no new onset and hiss are left alone; the delay is the look-ahead, whatever Swell is.
    {
        const double fs = 48000.0;
        const auto ph = phrase (fs);
        SustainParams off; off.sustain = 0.0f;
        SustainParams sw = off; sw.swell = 0.5f;      // 0.2 s
        const auto a = run (ph, off, fs, 64), b = run (ph, sw, fs, 64);
        const size_t look = (size_t) std::lround (0.003 * fs);
        std::printf ("  swell: note onsets, the first 8 ms and the 300 to 400 ms window against Swell 0 (dB):");
        double worstEarly = -999.0, worstLate = 0.0;

        for (int note = 0; note < 8; ++note)
        {
            const size_t on = (size_t) (note * 0.9 * fs) + look;
            const double early = rmsDb (b, on, on + (size_t) (0.008 * fs)) - rmsDb (a, on, on + (size_t) (0.008 * fs));
            const double late = rmsDb (b, on + (size_t) (0.3 * fs), on + (size_t) (0.4 * fs)) - rmsDb (a, on + (size_t) (0.3 * fs), on + (size_t) (0.4 * fs));
            std::printf (" %.1f/%.1f", early, late);
            worstEarly = std::max (worstEarly, early);
            worstLate = std::max (worstLate, std::abs (late));
        }

        std::printf ("\n");
        check (worstEarly < -16.0, "with Swell 5 the first 8 ms of every note are at least 16 dB down on the same note with Swell 0");
        check (worstLate < 1.6, "300 to 400 ms into the note (1.5 times the swell time) it is within 1.6 dB of Swell 0's");

        // A held tone that changes pitch without a new onset: nothing to swell.
        std::vector<float> legato ((size_t) (2.0 * fs));
        for (size_t i = 0; i < legato.size(); ++i)
            legato[i] = 0.2f * (float) std::sin (6.2831853 * (i < legato.size() / 2 ? 220.0 : 277.2) * (double) i / fs);
        const auto la = run (legato, off, fs, 64), lb = run (legato, sw, fs, 64);
        const size_t mid = legato.size() / 2;
        const double change = rmsDb (lb, mid + 200, mid + 2400) - rmsDb (la, mid + 200, mid + 2400);
        std::printf ("  swell: a held tone changing pitch: %.2f dB against Swell 0 in the 45 ms after the change\n", change);
        check (std::abs (change) < 0.5, "a pitch change with no new onset is not swelled");

        // A held low note and a held note with a 5 Hz wobble of about 3 dB (vibrato through a pickup) do not restart the swell after the first second.
        for (int kind = 0; kind < 2; ++kind)
        {
            std::vector<float> held ((size_t) (4.0 * fs));
            for (size_t i = 0; i < held.size(); ++i)
            {
                const double t = (double) i / fs;
                held[i] = (float) (0.25 * (kind == 0 ? 1.0 : 1.0 + 0.2 * std::sin (6.2831853 * 5.0 * t)) * std::sin (6.2831853 * (kind == 0 ? 82.41 : 196.0) * t));
            }
            const auto ea = run (held, off, fs, 64), eb = run (held, sw, fs, 64);
            const double d = rmsDb (eb, (size_t) (1.0 * fs), (size_t) (4.0 * fs)) - rmsDb (ea, (size_t) (1.0 * fs), (size_t) (4.0 * fs));
            std::printf ("  swell: %s held for 4 s: %.2f dB against Swell 0 from 1 s on\n", kind == 0 ? "a low E" : "a note with 5 Hz wobble", d);
            check (std::abs (d) < 0.2, kind == 0 ? "a held low note is not re-triggered" : "a wobbling held note is not re-triggered");
        }

        // Hiss at -80 dBFS is below the detector's floor.
        std::vector<float> hiss ((size_t) fs); std::mt19937 rng (3); std::uniform_real_distribution<float> U (-1.0f, 1.0f);
        for (auto& v : hiss) v = 0.0001f * U (rng);
        const auto ha = run (hiss, off, fs, 64), hb = run (hiss, sw, fs, 64);
        check (std::abs (rmsDb (hb, 20000, 40000) - rmsDb (ha, 20000, 40000)) < 0.1, "hiss is not swelled");

        // Latency follows the sample rate, and blocks of any size give the same result.
        Sustain l1, l2, l3; l1.prepare (44100.0, 64, 1); l2.prepare (48000.0, 64, 1); l3.prepare (96000.0, 64, 1);
        check (l1.getLatencySamples() == 132 && l2.getLatencySamples() == 144 && l3.getLatencySamples() == 288, "the look-ahead is 3 ms: 132, 144 and 288 samples at 44.1, 48 and 96 kHz");
        const auto c1 = run (ph, sw, fs, 1), c2 = run (ph, sw, fs, 997);
        check (c1 == b && c2 == b, "with Swell, blocks of 1, 64 and 997 samples give identical output");
    }

    std::printf (failures == 0 ? "\nAll %d checks passed.\n" : "\n%d check(s) FAILED.\n", failures == 0 ? passes : failures);
    return failures == 0 ? 0 : 1;
}
