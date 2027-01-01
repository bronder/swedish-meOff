/*  pitch_check.cpp -- checks the Octave and the Harmonizer on synthetic plucked notes (saw-like, decaying), with the numbers printed.
        g++ -std=c++17 -O2 -I Source tests/pitch_check.cpp Source/dsp/AmpDSP.cpp -o pitch_check
    Exit code 1 if a check fails. The real-recording listening clips are made by tools/pedal_clips; this file needs no recording. */
#include <chrono>
#include "dsp/fx/Pitch.h"

#include <cstdio>
#include <vector>

using namespace amp::fx;

namespace
{
constexpr double sr = 48000.0;
int failures = 0;

void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);

    if (! ok)
        ++failures;
}

/** A plucked-string-like note: harmonics falling off as 1/k, a sharp attack and an exponential decay. freq may glide (freqEnd). */
std::vector<float> note (double f0, double seconds, double freqEnd = 0.0, double tau = 0.6, double startAt = 0.0, double total = 0.0)
{
    const int n = (int) ((total > 0.0 ? total : seconds) * sr), s0 = (int) (startAt * sr), len = (int) (seconds * sr);
    std::vector<float> v ((size_t) n, 0.0f);
    double phase = 0.0;

    for (int i = s0; i < s0 + len && i < n; ++i)
    {
        const double t = (double) (i - s0) / sr, f = freqEnd > 0.0 ? f0 * std::pow (freqEnd / f0, t / seconds) : f0;
        phase += amp::twoPi * f / sr;
        double y = 0.0;

        for (int k = 1; k <= 8 && f * k < 6000.0; ++k)
            y += std::sin (k * phase + 0.3 * k) / k;

        v[(size_t) i] = (float) (0.3 * y * std::exp (-t / tau) * std::min (1.0, t / 0.002));
    }

    return v;
}

template <class Fx>
std::vector<float> run (Fx& fx, std::vector<float> in)
{
    for (size_t i = 0; i < in.size(); i += 64)
    {
        float* c[1] = { in.data() + i };
        fx.process (c, 1, (int) std::min<size_t> (64, in.size() - i));
    }

    return in;
}

/** Frequency of the strongest partial between lo and hi Hz in x[from, to) by a windowed DFT scan, interpolated. */
double peakFreq (const std::vector<float>& x, int from, int to, double lo, double hi)
{
    const int n = to - from;
    double best = 0.0, bestF = 0.0;
    std::vector<double> mag;

    const double step = 0.25;
    for (double f = lo; f <= hi; f += step)
    {
        double re = 0.0, im = 0.0;
        for (int i = 0; i < n; i += 2)
        {
            const double w = 0.5 - 0.5 * std::cos (amp::twoPi * i / n), ph = amp::twoPi * f * (from + i) / sr;
            re += w * x[(size_t) (from + i)] * std::cos (ph);
            im += w * x[(size_t) (from + i)] * std::sin (ph);
        }

        const double m = re * re + im * im;
        mag.push_back (m);

        if (m > best) { best = m; bestF = f; }
    }

    return bestF;
}

double rms (const std::vector<float>& x, int from, int to)
{
    double e = 0.0;
    for (int i = from; i < to; ++i) e += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (e / std::max (1, to - from));
}

double cents (double f, double ref) { return 1200.0 * std::log2 (f / ref); }
double db (double v) { return 20.0 * std::log10 (v + 1e-12); }
}

int main()
{
    {   // the table of intervals
        using namespace pitch;
        // A minor (key 9): A is 69. A third up from A is C (3 semitones), from B (71) is D (3), from C (72) is E (4), from G (67) is B-flat? no: G is the 7th degree, a third up is B (4).
        check (harmonyInterval (69, 9, 1, 2) == 3 && harmonyInterval (71, 9, 1, 2) == 3 && harmonyInterval (72, 9, 1, 2) == 4 && harmonyInterval (67, 9, 1, 2) == 4,
               "A minor, a third up: A->C 3, B->D 3, C->E 4, G->B 4 semitones");
        check (harmonyInterval (69, 9, 0, 2) == 4 && harmonyInterval (71, 9, 0, 2) == 3,
               "A major, a third up: A->C# 4, B->D 3");
        check (harmonyInterval (69, 9, 1, 4) == 7 && harmonyInterval (71, 9, 1, 4) == 6, "A minor, a fifth up: A->E 7, B->F 6 (the scale's own fifth)");
        check (harmonyInterval (69, 9, 1, -2) == -4 && harmonyInterval (72, 9, 1, -2) == -3, "A minor, a third down: A->F 4 down, C->A 3 down");
        check (harmonyInterval (69, 9, 1, 7) == 12, "an octave is 12");
        check (harmonyInterval (70, 9, 1, 2) == 3, "a note between scale notes (B-flat in A minor) takes the scale note just below (A: a third up is 3 semitones)");
        check (harmonyInterval (57, 9, 1, 2) == 3 && harmonyInterval (45, 9, 1, 2) == 3, "the same in other octaves");
    }

    const double freqs[] = { 82.41, 110.0, 164.81, 220.0, 329.63, 440.0, 659.26, 880.0 };   // E2 A2 E3 A3 E4 A4 E5 A5

    std::printf ("\nHarmonizer: A minor, third up. Harmony pitch error and onset lag, on a plucked note\n");
    for (double f : freqs)
    {
        const double secs = 1.2;
        auto in = note (f, secs, 0.0, 0.8, 0.10, secs + 0.1);
        Harmonizer h;  h.prepare (sr, 64, 1);  h.setParams ({ 9.0f / 11.0f, 0.2f, 3.0f / 7.0f, 1.0f, 1.0f });
        auto out = run (h, in);
        std::vector<float> harm (out.size());
        for (size_t i = 0; i < out.size(); ++i) harm[i] = out[i] - in[i];

        // which interval is right? the nearest note of A minor to f
        const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
        const int m = (int) std::lround (midi);
        const int iv = pitch::harmonyInterval (m, 9, 1, 2);
        const double want = f * std::pow (2.0, iv / 12.0);

        const int a = (int) (0.45 * sr), b = (int) (0.95 * sr);
        const double got = peakFreq (harm, a, b, want * 0.9, want * 1.1);

        // onset: first 2 ms window where the harmony rises above 25% of its later level
        const double later = rms (harm, a, b);
        int onset = -1;
        for (int i = (int) (0.10 * sr); i + 96 < (int) out.size(); i += 16)
            if (rms (harm, i, i + 96) > 0.25 * later) { onset = i; break; }

        const double lagMs = onset < 0 ? -1.0 : (onset - 0.10 * sr) / sr * 1000.0;
        std::printf ("  %6.1f Hz  want %7.2f  got %7.2f  (%+5.1f cents)  harmony level %5.1f dB vs dry %5.1f dB  onset lag %5.1f ms\n",
                     f, want, got, cents (got, want), db (later), db (rms (in, a, b)), lagMs);
        check (std::abs (cents (got, want)) < 12.0, "  harmony within 12 cents of the equal-tempered interval");
        check (lagMs > 0.0 && lagMs < 45.0, "  harmony onset within 45 ms");
    }

    std::printf ("\nHarmonizer: a bend (A3 up a whole tone in 0.4 s) and a chord\n");
    {
        auto in = note (220.0, 1.2, 0.0, 5.0, 0.05, 1.4);   // a long one, then bend: build by hand
        // steady 0.4 s, a glide up a tone over 0.4 s, steady
        std::vector<float> v ((size_t) (1.4 * sr));
        double phase = 0.0;
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double t = (double) i / sr, f = t < 0.4 ? 220.0 : t < 0.8 ? 220.0 * std::pow (2.0, (t - 0.4) / 0.4 * 2.0 / 12.0) : 220.0 * std::pow (2.0, 2.0 / 12.0);
            phase += amp::twoPi * f / sr;
            double y = 0.0; for (int k = 1; k <= 8; ++k) y += std::sin (k * phase) / k;
            v[i] = (float) (0.3 * y * std::min (1.0, t / 0.002));
        }
        Harmonizer h;  h.prepare (sr, 64, 1);  h.setParams ({ 9.0f / 11.0f, 0.2f, 3.0f / 7.0f, 1.0f, 1.0f });
        auto out = run (h, v);
        std::vector<float> harm (out.size());
        for (size_t i = 0; i < out.size(); ++i) harm[i] = out[i] - v[i];
        const double g1 = peakFreq (harm, (int) (0.25 * sr), (int) (0.38 * sr), 200.0, 330.0);
        const double g2 = peakFreq (harm, (int) (1.0 * sr), (int) (1.35 * sr), 200.0, 330.0);
        const double w1 = 220.0 * std::pow (2.0, 3.0 / 12.0);
        const double w2 = 246.94 * std::pow (2.0, 3.0 / 12.0);   // B: a third up in A minor is D (3 semitones)
        std::printf ("  before the bend %7.2f (want %7.2f, %+5.1f cents)  after the bend %7.2f (want %7.2f, %+5.1f cents)\n", g1, w1, cents (g1, w1), g2, w2, cents (g2, w2));
        check (std::abs (cents (g1, w1)) < 12.0 && std::abs (cents (g2, w2)) < 15.0, "  the harmony is in tune before and after a whole-tone bend");

        // a chord: A2 + E3 + A3 + C4 together
        auto c1 = note (110.0, 1.0, 0.0, 0.8, 0.05, 1.1), c2 = note (164.81, 1.0, 0.0, 0.8, 0.05, 1.1), c3 = note (220.0, 1.0, 0.0, 0.8, 0.05, 1.1), c4 = note (261.63, 1.0, 0.0, 0.8, 0.05, 1.1);
        std::vector<float> chord (c1.size());
        for (size_t i = 0; i < chord.size(); ++i) chord[i] = 0.5f * (c1[i] + c2[i] + c3[i] + c4[i]);
        Harmonizer hc;  hc.prepare (sr, 64, 1);  hc.setParams ({ 9.0f / 11.0f, 0.2f, 3.0f / 7.0f, 1.0f, 1.0f });
        auto outc = run (hc, chord);
        std::vector<float> hch (outc.size());
        for (size_t i = 0; i < outc.size(); ++i) hch[i] = outc[i] - chord[i];
        const double chordHarm = rms (hch, (int) (0.3 * sr), (int) (0.9 * sr)), chordDry = rms (chord, (int) (0.3 * sr), (int) (0.9 * sr));
        std::printf ("  chord: harmony %5.1f dB against the chord at %5.1f dB (a single note gives about the same level for both)\n", db (chordHarm), db (chordDry));
        check (chordHarm < 0.3 * chordDry, "  on a chord the harmony is mostly silent (no single note to follow)");
    }

    std::printf ("\nHarmonizer: Chords (the whole chord moved by the key's own interval: A minor, a third up = 3 semitones)\n");
    {
        const auto make = [&] (std::initializer_list<double> fs, double secs)
        {
            std::vector<float> chord ((size_t) ((secs + 0.1) * sr), 0.0f);

            for (double f : fs)
            {
                const auto n = note (f, secs, 0.0, 0.8, 0.05, secs + 0.1);
                for (size_t i = 0; i < chord.size(); ++i) chord[i] += 0.5f * n[i];
            }

            return chord;
        };
        const auto chord = make ({ 110.0, 164.81, 220.0, 261.63 }, 1.0);
        const auto harmOf = [&] (const std::vector<float>& in, float chords)
        {
            Harmonizer h;  h.prepare (sr, 64, 1);  h.setParams ({ 9.0f / 11.0f, 0.2f, 3.0f / 7.0f, 1.0f, 1.0f, chords });
            auto out = run (h, in);
            for (size_t i = 0; i < out.size(); ++i) out[i] -= in[i];
            return out;
        };
        const auto off = harmOf (chord, 0.0f), on = harmOf (chord, 1.0f);
        const int a = (int) (0.3 * sr), b = (int) (0.9 * sr);
        const double dry = rms (chord, a, b), hOff = rms (off, a, b), hOn = rms (on, a, b);
        std::printf ("  chord at %5.1f dB: harmony %5.1f dB with Chords 0, %5.1f dB with Chords 10\n", db (dry), db (hOff), db (hOn));
        check (hOff < 0.3 * dry, "  Chords 0: the chord gets no harmony (as before)");
        check (hOn > 0.5 * dry && hOn < 2.0 * dry, "  Chords 10: the chord gets a harmony about as loud as itself");
        double worstCents = 0.0;

        for (double f : { 110.0, 164.81, 220.0, 261.63 })
        {
            const double want = f * std::pow (2.0, 3.0 / 12.0);
            const double got = peakFreq (on, a, b, want * 0.97, want * 1.03);
            std::printf ("    %7.2f Hz in: harmony peak %7.2f Hz (want %7.2f, %+5.1f cents)\n", f, got, want, cents (got, want));
            worstCents = std::max (worstCents, std::abs (cents (got, want)));
        }

        check (worstCents < 25.0, "  every note of the chord is moved up three semitones (within 25 cents)");

        // A single note never gets the chord voice: the output is the same with Chords at 10 as at 0 (it locks in well under the 60 ms the chord voice waits).
        const auto single = note (220.0, 1.0, 0.0, 0.8, 0.10, 1.1);
        const auto s0 = harmOf (single, 0.0f), s1 = harmOf (single, 1.0f);
        double worst = 0.0;
        for (size_t i = 0; i < s0.size(); ++i) worst = std::max (worst, (double) std::abs (s0[i] - s1[i]));
        size_t worstAt = 0;
        for (size_t i = 0; i < s0.size(); ++i) if (std::abs (s0[i] - s1[i]) >= worst * 0.999) worstAt = i;
        std::printf ("  a single note: largest difference between Chords 0 and 10 is %.2e (at %.3f s; the note runs 0.10 to 1.10 s)\n", worst, (double) worstAt / sr);
        check (worst < 1.0e-5, "  a single note is the same with Chords at 10 as at 0");

        // A chord and then a note: the chord voice hands over without a click.
        auto both = make ({ 110.0, 164.81, 220.0, 261.63 }, 0.6);
        const auto tail = note (329.63, 0.6, 0.0, 0.8, 0.0, 0.7);
        both.resize (both.size() + tail.size(), 0.0f);
        for (size_t i = 0; i < tail.size(); ++i) both[both.size() - tail.size() + i] += tail[i];
        const auto mix = harmOf (both, 1.0f);
        double step = 0.0, peak = 0.0;
        for (size_t i = 1; i < mix.size(); ++i) { step = std::max (step, (double) std::abs (mix[i] - mix[i - 1])); peak = std::max (peak, (double) std::abs (mix[i])); }
        std::printf ("  chord then a note: largest sample step %.3f, peak %.3f\n", step, peak);
        check (step < 0.5 * peak + 0.02 && std::isfinite (peak), "  the hand-over from chord voice to note voice has no click");

        // Hiss and silence do not start it.
        std::vector<float> hiss ((size_t) sr, 0.0f);
        unsigned seed = 1;
        for (auto& v : hiss) { seed = seed * 1664525u + 1013904223u; v = 0.0002f * ((float) (seed >> 8) / 8388608.0f - 1.0f); }   // about -76 dBFS
        const auto hh = harmOf (hiss, 1.0f);
        check (rms (hh, (int) (0.2 * sr), (int) sr) < 1.0e-5, "  hiss at -76 dBFS does not bring the chord voice in");
        const auto sil = harmOf (std::vector<float> ((size_t) sr, 0.0f), 1.0f);
        check (rms (sil, 0, (int) sr) == 0.0, "  silence in, silence out");
    }

    std::printf ("\nSpectralShifter (the Harmonizer's chord voice) at three sample rates\n");
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        amp::fx::pitch::SpectralShifter sh;
        sh.prepare (rate);
        const int n = (int) (3.0 * rate);

        const auto runShift = [&] (float semitones, double f0)
        {
            sh.reset();
            std::vector<float> y ((size_t) n);

            for (int i = 0; i < n; ++i)
                y[(size_t) i] = sh.process (0.4f * (float) std::sin (amp::twoPi * f0 * i / rate), std::pow (2.0f, semitones / 12.0f));

            return y;
        };
        const auto freqOf = [&] (const std::vector<float>& y, double lo, double hi)
        {
            const int from = (int) (1.5 * rate), to = n;
            double best = 0.0, bestF = lo;

            for (double f = lo; f <= hi; f += 0.1)
            {
                double re = 0.0, im = 0.0;

                for (int i = from; i < to; i += 2)
                {
                    const double w = 0.5 - 0.5 * std::cos (amp::twoPi * (i - from) / (to - from)), ph = amp::twoPi * f * i / rate;
                    re += w * y[(size_t) i] * std::cos (ph);
                    im += w * y[(size_t) i] * std::sin (ph);
                }

                if (re * re + im * im > best) { best = re * re + im * im; bestF = f; }
            }

            return bestF;
        };
        const auto y0 = runShift (0.0f, 220.0);
        const double g0 = rms (y0, (int) (1.5 * rate), n) / (0.4 / std::sqrt (2.0));
        std::printf ("  %.0f Hz: latency %d samples (%.1f ms); unity shift: level %.3f of the input; ", rate, sh.getLatencySamples(), 1000.0 * sh.getLatencySamples() / rate, g0);
        check (std::abs (20.0 * std::log10 (g0)) < 0.3, "a shift of nothing comes out at the level it went in (within 0.3 dB)");
        double worst = 0.0;

        for (float st : { 3.0f, 7.0f, 12.0f, -12.0f })
        {
            const double want = 220.0 * std::pow (2.0, st / 12.0);
            worst = std::max (worst, std::abs (cents (freqOf (runShift (st, 220.0), want * 0.95, want * 1.05), want)));
        }

        std::printf ("  a 220 Hz sine shifted by +3, +7, +12 and -12 semitones lands within %.1f cents\n", worst);
        check (worst < 8.0, "the shifted sine is at the right pitch (within 8 cents)");
        const auto silent = runShift (3.0f, 0.0);
        check (rms (silent, 0, n) == 0.0, "silence in, silence out");
    }

    std::printf("\nHarmonizer: silence and the dry path\n");
    {
        std::vector<float> silent ((size_t) sr, 0.0f);
        Harmonizer h;  h.prepare (sr, 64, 1);  h.setParams ({});
        auto out = run (h, silent);
        check (rms (out, 0, (int) sr) == 0.0, "  silence in, silence out");
        auto in = note (220.0, 0.5, 0.0, 0.6, 0.3, 0.8);   // 0.3 s of silence first, so the smoothed knobs have settled
        Harmonizer h0;  h0.prepare (sr, 64, 1);  h0.setParams ({ 9.0f / 11.0f, 0.2f, 3.0f / 7.0f, 0.0f, 0.6f });
        auto o0 = run (h0, in);
        double worst = 0.0;
        for (size_t i = 0; i < in.size(); ++i) worst = std::max (worst, (double) std::abs (o0[i] - in[i]));
        check (worst < 1e-6, "  with Harmony at 0 the output is the input, bit for bit");
    }

    std::printf ("\nOctave: A2 (110 Hz) and E3 (164.8 Hz) and A3\n");
    for (double f : { 110.0, 164.81, 220.0 })
    {
        auto in = note (f, 1.2, 0.0, 0.8);
        const int a = (int) (0.3 * sr), b = (int) (1.0 * sr);

        Octave d;  d.prepare (sr, 64, 1);  d.setParams ({ 1.0f, 0.0f, 0.0f, 1.0f });
        auto down = run (d, in);
        const double fd = peakFreq (down, a, b, f * 0.35, f * 0.75);
        Octave u;  u.prepare (sr, 64, 1);  u.setParams ({ 0.0f, 1.0f, 0.0f, 1.0f });
        auto up = run (u, in);
        const double fu = peakFreq (up, a, b, f * 1.5, f * 2.5);
        std::printf ("  %6.1f Hz: down voice %6.2f Hz (want %6.2f, %+5.1f cents) level %5.1f dB;  up voice %7.2f Hz (want %7.2f, %+5.1f cents) level %5.1f dB  (dry %5.1f dB)\n",
                     f, fd, f / 2.0, cents (fd, f / 2.0), db (rms (down, a, b)), fu, f * 2.0, cents (fu, f * 2.0), db (rms (up, a, b)), db (rms (in, a, b)));
        check (std::abs (cents (fd, f / 2.0)) < 30.0, "  the down voice is an octave below");
        check (std::abs (cents (fu, f * 2.0)) < 30.0, "  the up voice is an octave above");
    }

    {
        std::vector<float> silent ((size_t) sr, 0.0f);
        Octave o;  o.prepare (sr, 64, 1);  o.setParams ({});
        auto out = run (o, silent);
        check (rms (out, 0, (int) sr) == 0.0, "Octave: silence in, silence out");
        auto in = note (220.0, 0.5, 0.0, 0.6, 0.3, 0.8);
        Octave o0;  o0.prepare (sr, 64, 1);  o0.setParams ({ 0.0f, 0.0f, 0.7f, 0.6f });
        auto r = run (o0, in);
        double worst = 0.0;
        const size_t lat = (size_t) o0.getLatencySamples();
        for (size_t i = lat; i < in.size(); ++i) worst = std::max (worst, (double) std::abs (r[i] - in[i - lat]));
        check (worst < 1e-6, "Octave: with both octaves at 0 and Dry at 7 the output is the input, bit for bit (late by its reported latency, 2 ms)");
        check (lat == 96, "Octave: the reported latency is the 2 ms the dry signal is held back");
    }

    std::printf ("\nOctave: chord, bend, level from note to note, and the cost\n");
    {
        // a chord (A2 + E3 + A3 + C4 + E4): the down voice must have energy at each note's octave and very little elsewhere
        const double fs[5] = { 110.0, 164.81, 220.0, 261.63, 329.63 };
        std::vector<float> chord;
        for (double f : fs) { auto n1 = note (f, 1.2, 0.0, 0.8); if (chord.empty()) chord.assign (n1.size(), 0.0f); for (size_t i = 0; i < n1.size(); ++i) chord[i] += 0.2f * n1[i]; }
        Octave d;  d.prepare (sr, 64, 1);  d.setParams ({ 1.0f, 0.0f, 0.0f, 1.0f });
        auto down = run (d, chord);
        const int a = (int) (0.3 * sr), b = (int) (1.0 * sr);
        int found = 0;
        for (double f : fs)
        {
            const double g = peakFreq (down, a, b, f * 0.5 * 0.97, f * 0.5 * 1.03);
            if (std::abs (cents (g, f * 0.5)) < 25.0) ++found;
        }
        std::printf ("  the chord's five notes found an octave lower: %d of 5\n", found);
        check (found == 5, "  a chord comes out as the chord an octave lower (no single-note tracking)");

        // a whole-tone bend (220 to 246.9 Hz): the down voice must follow, and end on half
        std::vector<float> v ((size_t) (1.4 * sr));
        double phase = 0.0;
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double t = (double) i / sr, f = t < 0.4 ? 220.0 : t < 0.8 ? 220.0 * std::pow (2.0, (t - 0.4) / 0.4 * 2.0 / 12.0) : 220.0 * std::pow (2.0, 2.0 / 12.0);
            phase += amp::twoPi * f / sr;
            double y = 0.0; for (int k = 1; k <= 8; ++k) y += std::sin (k * phase) / k;
            v[i] = (float) (0.3 * y * std::min (1.0, t / 0.002));
        }
        Octave ob;  ob.prepare (sr, 64, 1);  ob.setParams ({ 1.0f, 0.0f, 0.0f, 1.0f });
        auto ov = run (ob, v);
        const double b1 = peakFreq (ov, (int) (0.2 * sr), (int) (0.38 * sr), 90.0, 160.0), b2 = peakFreq (ov, (int) (1.0 * sr), (int) (1.35 * sr), 90.0, 160.0);
        const double want2 = 0.5 * 220.0 * std::pow (2.0, 2.0 / 12.0);
        std::printf ("  bend: %.2f Hz before (want 110), %.2f Hz after (want %.2f)\n", b1, b2, want2);
        check (std::abs (cents (b1, 110.0)) < 20.0 && std::abs (cents (b2, want2)) < 20.0, "  the down voice follows a whole-tone bend");

        // the level by note: a semitone at a time from E2 to E5, down and up
        double mnD = 99, mxD = -99, mnU = 99, mxU = -99;
        for (int m = 0; m <= 36; m += 1)
        {
            const double f = 82.41 * std::pow (2.0, m / 12.0);
            auto in = note (f, 1.0, 0.0, 0.8);
            Octave od;  od.prepare (sr, 64, 1);  od.setParams ({ 1.0f, 0.0f, 0.0f, 1.0f });
            Octave ou;  ou.prepare (sr, 64, 1);  ou.setParams ({ 0.0f, 1.0f, 0.0f, 1.0f });
            const int a2 = (int) (0.25 * sr), b2i = (int) (0.8 * sr);
            const double ld = db (rms (run (od, in), a2, b2i)) - db (rms (in, a2, b2i)), lu = db (rms (run (ou, in), a2, b2i)) - db (rms (in, a2, b2i));
            mnD = std::min (mnD, ld); mxD = std::max (mxD, ld); mnU = std::min (mnU, lu); mxU = std::max (mxU, lu);
        }
        std::printf ("  level against the note over 3 octaves (knob at 10): down %.1f to %.1f dB (spread %.1f), up %.1f to %.1f dB (spread %.1f); the earlier Octave sat at +5.7 and +4.9\n", mnD, mxD, mxD - mnD, mnU, mxU, mxU - mnU);
        check (mxD - mnD < 4.0 && mxU - mnU < 4.0, "  the level does not depend on which note is played (within 4 dB over three octaves)");
        check (mxD > 3.0 && mxD < 9.0 && mxU > 3.0 && mxU < 9.0, "  and it sits where the earlier Octave did (about +5 dB against the note at full)");

        // the cost: both voices on, 64-sample blocks, one second of audio, timed (a single core, so a fraction of what the whole pedal board uses)
        Octave oc;  oc.prepare (sr, 64, 1);  oc.setParams ({ 1.0f, 1.0f, 0.7f, 0.6f });
        std::vector<float> buf (64);
        const auto t0 = std::chrono::steady_clock::now();
        size_t pos = 0;
        for (int blk = 0; blk < (int) (sr / 64) * 4; ++blk)
        {
            for (int i = 0; i < 64; ++i) buf[(size_t) i] = v[(pos++) % v.size()];
            float* c[1] = { buf.data() };
            oc.process (c, 1, 64);
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("  cost: %.2f ms per second of audio, both voices on (%.1f%% of one core; a 64-sample block takes %.3f ms of the %.2f ms available)\n", secs / 4.0 * 1000.0, secs / 4.0 * 100.0, secs / 4.0 / (sr / 64.0) * 1000.0, 64.0 / sr * 1000.0);
        check (secs / 4.0 < 0.06, "  both voices cost under 6% of one core");
    }

    std::printf ("\n%s\n", failures == 0 ? "all checks passed" : "CHECKS FAILED");
    return failures == 0 ? 0 : 1;
}
