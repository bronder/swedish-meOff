// Fits channel 2's design to a reference recording's held note, using the
// engine's own blocks. A random hill-climb minimises the harmonic-envelope
// error of a hard-picked F#3 at full drive, measured through the power stage
// and the built-in cabinet, with penalties that keep the result usable: a
// soft pick comes out cleaner than a hard one and never buzzes like fuzz,
// level never falls as the gain knob goes up, and the clean end stays clean.
//
// The reference is a table of numbers (below); the recording itself is not
// part of the repository. Its harmonics above 3.7 kHz are only a ceiling,
// since there they look like codec noise that follows the pitch.
//
//     g++ -std=c++17 -O2 -I Source tools/voicing/design.cpp Source/dsp/AmpDSP.cpp -o design
//     design <seconds to search> <seed> [refine]    search; refine starts from the last design fitted
//     design stages                                 what each block does to the test note
//     design cab                                    the built-in cabinet's response
#include "dsp/AmpDSP.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr double rate   = 48000.0;
constexpr int    factor = 4;
constexpr double high   = rate * factor;
constexpr double f0     = 185.0;

// The dry note: harmonic n of an ideal plucked string as a pickup sees it
// falls as 1/n, which is a hard bright pick; the string's own damping is in
// the note's decay. The clip was played that way.
constexpr double inputExponent = 1.0;

// How many dB of drive the gain knob takes off each clipper at its low end.
constexpr double span[3] = { 34.0, 30.0, 30.0 };

struct Design
{
    double hpHz;
    double d1, k1, b1;
    double shelfHz, shelfDb, bellHz, bellDb, bellQ;
    double d2, k2, b2;
    double presHz, presDb;
    double d3, k3, b3;
    double lpHz;
};

constexpr int count = 18;

const char* const names[count] =
{
    "input highpass Hz",
    "stage 1 drive", "stage 1 shape", "stage 1 bias",
    "low shelf Hz", "low shelf dB", "mid bell Hz", "mid bell dB", "mid bell Q",
    "stage 2 drive", "stage 2 shape", "stage 2 bias",
    "presence bell Hz", "presence bell dB",
    "stage 3 drive", "stage 3 shape", "stage 3 bias",
    "output lowpass Hz"
};

struct Bound { double lo, hi; };

const Bound bounds[count] =
{
    { 100.0,  250.0 },
    {   1.0,   40.0 }, { 0.5,  6.0 }, { -0.4,  0.4 },
    { 200.0,  500.0 }, { -16.0, -2.0 }, { 1000.0, 3200.0 }, {  0.0, 16.0 }, { 0.4, 1.5 },
    {   0.5,   20.0 }, { 0.5,  6.0 }, { -0.4,  0.4 },
    { 2000.0, 5000.0 }, {  0.0, 12.0 },
    {   0.5,   20.0 }, { 0.5,  6.0 }, { -0.3,  0.3 },
    { 2500.0, 15000.0 },
};

// Coupling capacitors, by the book: tight enough that a clipped wave cannot
// push the next stage off centre for long.
constexpr double couplingHz[3] = { 20.0, 40.0, 10.0 };

// The design as shipped, from which a refinement starts.
const Design refinedStart { 100.0,
                            2.88, 2.95, -0.37,
                            500.0, -5.77, 1200.0, 6.9, 0.93,
                            4.37, 3.92, 0.0,
                            2830.0, 12.0,
                            0.5, 2.85, 0.3,
                            15000.0 };

// A boosted Super Lead by the book: the booster slams the first stage into
// hard clipping, the tone stack cuts the lows and lifts the mids so what
// reaches the next stage is mostly harmonics, the second clipper and the
// presence peak do the crunch, the third one runs like a power stage.
const Design startDesign { 170.0,
                           30.0, 4.0, -0.06,
                           300.0, -12.0, 2200.0, 12.0, 0.8,
                           1.5, 2.0, -0.08,
                           3300.0, 4.0,
                           0.8, 3.0, -0.03,
                           4500.0 };

double* slot (Design& d, int i)
{
    double* v[count] = { &d.hpHz,
                         &d.d1, &d.k1, &d.b1,
                         &d.shelfHz, &d.shelfDb, &d.bellHz, &d.bellDb, &d.bellQ,
                         &d.d2, &d.k2, &d.b2,
                         &d.presHz, &d.presDb,
                         &d.d3, &d.k3, &d.b3,
                         &d.lpHz };
    return v[i];
}

double get (const Design& d, int i) { return *slot (const_cast<Design&> (d), i); }

// The reference: the opening F#3 of the clip, 0.2 s in, harmonics 1-32 relative to the fundamental (dB).
const double reference[32] = { 0, 1, -1, -9, -10, -4, -11, -11, 0, -13, -11, -5, -3, 1, -13, -17,
                               -9, -5, -18, -23, -19, -20, -23, -29, -26, -31, -20, -18, -28, -29, -32, -35 };

struct Chain
{
    amp::detail::SVF hp, shelf, bell, pres;
    amp::detail::CouplingCap coupling;
    amp::detail::GainStage stage[3];
    amp::detail::Oversampler os;
    float level = 1.0f;
    std::vector<float> taps[6];   // what leaves each block, for `design stages`
    bool record = false;

    void prepare (const Design& d, double a)
    {
        using amp::detail::SVF;

        const double drive[3]           = { d.d1, d.d2, d.d3 };
        const float  shape[3]           = { (float) d.k1, (float) d.k2, (float) d.k3 };
        const float  bias[3]            = { (float) d.b1, (float) d.b2, (float) d.b3 };
        const float  rolloffHz[3]       = { 30000.0f, 30000.0f, (float) d.lpHz };

        hp.setup (SVF::Highpass, high, (float) (80.0 * std::pow (d.hpHz / 80.0, a)));

        for (int s = 0; s < 3; ++s)
        {
            stage[(size_t) s].prepare ({ shape[s], bias[s], (float) couplingHz[s], rolloffHz[s], 1.0f }, high);
            stage[(size_t) s].setDrive ((float) (drive[s] * amp::decibelsToGain ((float) (span[s] * (a - 1.0)))));
        }

        shelf.setup (SVF::LowShelf, high, (float) d.shelfHz, 0.7071f, (float) (d.shelfDb * a));
        bell.setup  (SVF::Bell,     high, (float) d.bellHz,  (float) d.bellQ, (float) (d.bellDb * a));
        pres.setup  (SVF::Bell,     high, (float) d.presHz,  0.9f, (float) (d.presDb * a));
        coupling.setup (high, 10.0f);
        os.prepare (factor);
    }

    inline float process (float x)
    {
        x = hp.process (x);
        if (record) taps[0].push_back (x);
        x = stage[0].process (x);
        if (record) taps[1].push_back (x);
        x = bell.process (shelf.process (x));
        if (record) taps[2].push_back (x);
        x = stage[1].process (x);
        if (record) taps[3].push_back (x);
        x = pres.process (x);
        if (record) taps[4].push_back (x);
        x = coupling.process (stage[2].process (x)) * level;
        if (record) taps[5].push_back (x);
        return x;
    }

    // One host sample in, one out: every one of the oversampled phases must go
    // through the chain, so this must not return early from the loop.
    float run (float x)
    {
        float up[4], down = 0.0f, result = 0.0f;
        os.upsample (0, x, up);

        for (int k = 0; k < factor; ++k)
            if (os.push (0, k, process (up[k]), down))
                result = down;

        return result;
    }
};

// The dry note, with a little vibrato from 0.25 s in.
std::vector<float> pluck (double peakLevel, double seconds)
{
    std::mt19937 rng (11);
    std::normal_distribution<double> noise (0.0, 1.0);
    const int harmonicsInNote = 48;
    std::vector<double> amplitude ((size_t) harmonicsInNote, 0.0), phase ((size_t) harmonicsInNote, 0.0);

    for (int n = 0; n < harmonicsInNote; ++n)
        amplitude[(size_t) n] = std::pow (n + 1.0, -inputExponent);

    std::vector<float> out ((size_t) (int) (seconds * rate), 0.0f);
    double time = 0.0;
    const double step = 1.0 / rate;

    for (auto& s : out)
    {
        const double depth = 12.0 * std::min (1.0, std::max (0.0, (time - 0.25) / 0.2));
        const double cents = depth * std::sin (2.0 * amp::pi * 5.5 * time);
        const double pitch = f0 * std::pow (2.0, cents / 1200.0);
        double value = 0.0;

        for (int n = 0; n < harmonicsInNote; ++n)
        {
            value += amplitude[(size_t) n] * std::exp (-time * (n + 1) / 2.5) * std::sin (phase[(size_t) n]);
            phase[(size_t) n] += 2.0 * amp::pi * (n + 1) * pitch * step;
        }

        s = (float) (value + 0.02 * noise (rng) * std::exp (-time / 0.0015));
        time += step;
    }

    float peak = 0.0f;

    for (auto s : out)
        peak = std::max (peak, std::abs (s));

    for (auto& s : out)
        s *= (float) (peakLevel / peak);

    return out;
}

// The same spectrum, held steady: enough for level and distortion measures in a few periods.
std::vector<float> steady (double peakLevel, double seconds)
{
    const int harmonicsInNote = 48;
    std::vector<float> out ((size_t) (int) (seconds * rate), 0.0f);
    double time = 0.0;
    const double step = 1.0 / rate;

    for (auto& s : out)
    {
        double value = 0.0;

        for (int n = 0; n < harmonicsInNote; ++n)
            value += std::pow (n + 1.0, -inputExponent) * std::sin (2.0 * amp::pi * (n + 1) * f0 * time + 0.7 * n);

        s = (float) value;
        time += step;
    }

    float peak = 0.0f;

    for (auto s : out)
        peak = std::max (peak, std::abs (s));

    for (auto& s : out)
        s *= (float) (peakLevel / peak);

    return out;
}

struct Notes
{
    std::vector<float> hard, soft, steadyHard, steadySoft, briefHard, briefSoft;
};

Notes makeNotes()
{
    return { pluck (0.25, 0.50), pluck (0.06, 0.50), steady (0.25, 0.20), steady (0.06, 0.20),
             steady (0.25, 0.10), steady (0.06, 0.10) };
}

// Channel 2 on its own, at unit output level.
std::vector<float> channel (const Design& d, double a, const std::vector<float>& note)
{
    Chain chain;
    chain.prepare (d, a);

    std::vector<float> out;
    out.reserve (note.size());

    for (int i = 0; i < (int) (0.03 * rate); ++i)
        chain.run (0.0f);

    for (auto s : note)
        out.push_back (chain.run (s));

    return out;
}

float peakOf (const std::vector<float>& v)
{
    float peak = 0.0f;

    for (auto s : v)
        peak = std::max (peak, std::abs (s));

    return peak;
}

double rmsOf (const std::vector<float>& v)
{
    double sum = 0.0;

    for (auto s : v)
        sum += (double) s * s;

    return std::sqrt (sum / std::max ((size_t) 1, v.size()));
}

// Power stage (tone controls flat) and the built-in cabinet, as the plugin runs them.
std::vector<float> throughCab (const std::vector<float>& ch, float level)
{
    static amp::detail::OutputStage power;
    static amp::detail::FirFilter cab;
    static bool ready = false;

    if (! ready)
    {
        power.prepare (rate);
        power.setTone (0.5f, 0.5f, 0.5f, 0.5f);
        cab.prepare (amp::makeDefaultCabImpulse (rate));
        ready = true;
    }

    std::vector<float> out;
    out.reserve (ch.size());

    for (auto s : ch)
        out.push_back (cab.process (power.process (s * level)) * amp::cabMakeupGain);

    return out;
}

void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();

    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;

        for (; j & bit; bit >>= 1)
            j ^= bit;

        j ^= bit;

        if (i < j)
            std::swap (a[i], a[j]);
    }

    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wlen (std::cos (-2.0 * amp::pi / (double) len), std::sin (-2.0 * amp::pi / (double) len));

        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);

            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * w;
                a[i + k]           = u + v;
                a[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

std::vector<double> harmonicsIn (const std::vector<float>& out, double from, double seconds, size_t n);

// Harmonics 1-32 of the note, in dB relative to the fundamental, taken 0.2-0.5 s in.
std::vector<double> harmonics (const std::vector<float>& out)
{
    return harmonicsIn (out, 0.20, 0.30, 32768);
}

std::vector<double> harmonicsIn (const std::vector<float>& out, double from, double seconds, size_t n)
{
    const int begin = (int) (from * rate), length = (int) (seconds * rate);
    std::vector<std::complex<double>> spectrum (n, { 0.0, 0.0 });

    for (int i = 0; i < length; ++i)
        spectrum[(size_t) i] = { (double) out[(size_t) (begin + i)] * (0.5 - 0.5 * std::cos (2.0 * amp::pi * i / length)), 0.0 };

    fft (spectrum);

    std::vector<double> power (33, 0.0);
    const double bin = rate / (double) n;

    for (int h = 1; h <= 32; ++h)
    {
        const int centre = (int) std::lround (h * f0 / bin);
        const int spread = std::max(2, (int) std::lround (std::max (h * f0 * 0.012, bin * 2.0) / bin));

        for (int i = std::max (0, centre - spread); i <= centre + spread; ++i)
            power[(size_t) h] = std::max (power[(size_t) h], std::norm (spectrum[(size_t) i]));
    }

    std::vector<double> result (32, 0.0);

    for (int h = 1; h <= 32; ++h)
        result[(size_t) (h - 1)] = 10.0 * std::log10 (power[(size_t) h] / power[1] + 1e-15);

    return result;
}

// Harmonics above this are only a ceiling: in the clip they look like codec
// noise that follows the pitch (a flat shelf, then a cliff), not the amp.
constexpr int trusted = 20;

// Amplitude of one component by DFT over a window.
double amplitudeOf (const std::vector<float>& v, double frequency, double from, double seconds)
{
    const int begin = (int) (from * rate), length = (int) (seconds * rate);
    double re = 0.0, im = 0.0;

    for (int i = begin; i < std::min ((int) v.size(), begin + length); ++i)
    {
        const double phase = 2.0 * amp::pi * frequency * (double) (i - begin) / rate;
        re += v[(size_t) i] * std::cos (phase);
        im -= v[(size_t) i] * std::sin (phase);
    }

    return 2.0 * std::hypot (re, im) / length;
}

// Smoothed, so the fit follows the envelope rather than the fine detail.
std::vector<double> smoothed (const std::vector<double>& t)
{
    std::vector<double> power (t.size()), out (t.size(), 0.0);

    for (size_t i = 0; i < t.size(); ++i)
        power[i] = std::pow (10.0, t[i] / 10.0);

    for (size_t i = 0; i < t.size(); ++i)
    {
        double sum = 0.0;
        int n = 0;

        for (int k = -2; k <= 2; ++k)
            if ((int) i + k >= 0 && i + (size_t) k < t.size())
            {
                sum += power[i + (size_t) k];
                ++n;
            }

        out[i] = 10.0 * std::log10 (sum / n + 1e-15);
    }

    return out;
}

double error (const std::vector<double>& t)
{
    const std::vector<double> ref (reference, reference + 32);
    const auto a = smoothed (t);
    const auto b = smoothed (ref);
    double sum = 0.0, weight = 0.0;

    for (int h = 0; h < 32; ++h)
    {
        const double w = std::pow (10.0, b[(size_t) h] / 20.0);   // louder target harmonics count for more
        double difference = a[(size_t) h] - b[(size_t) h];

        if (h >= trusted)
            difference = std::max (0.0, difference) * 0.55;        // fizz above 3.7 kHz is the only fault

        sum   += w * difference * difference;
        weight += w;
    }

    // The low harmonics are also compared one by one, so the even/odd balance among them counts.
    for (int h = 0; h < 12; ++h)
        sum += 0.3 * std::pow (10.0, b[(size_t) h] / 20.0) * (t[(size_t) h] - ref[(size_t) h]) * (t[(size_t) h] - ref[(size_t) h]);

    return sum / weight;
}

double meanHarmonics (const std::vector<double>& t, int first, int last)
{
    double sum = 0.0;

    for (int h = first; h <= last; ++h)
        sum += std::pow (10.0, t[(size_t) (h - 1)] / 10.0);

    return 10.0 * std::log10 (sum / (last - first + 1) + 1e-15);
}

double db (double x)
{
    return 20.0 * std::log10 (x + 1e-12);
}

struct Report
{
    double total = 1e12, error = 1e12, penalty = 0.0;
    double compression = 0.0, cleanup = 0.0, thd = 0.0, monotonic = 0.0, fuzz = 0.0;
    std::vector<double> hard, soft;
    float level = 0.0f;
};

Report evaluate (const Design& d, const Notes& notes, bool detail)
{
    Report r;

    for (int i = 0; i < count; ++i)
    {
        const double v = get (d, i);

        if (! std::isfinite (v) || v < bounds[i].lo || v > bounds[i].hi)
            return r;
    }

    // Volume wide open: the channel's loudest moment reaches 0.75, where the power stage starts to round peaks.
    const auto hardChannel = channel (d, 1.0, notes.hard);
    const float peak = peakOf (hardChannel);

    if (! (peak > 1e-6f) || ! std::isfinite (peak))
        return r;

    r.level = 0.75f / peak;
    r.hard  = harmonics (throughCab (hardChannel, r.level));
    r.error = error (r.hard);

    // Touch: a soft pick must come out quieter and cleaner than a hard one. The
    // steady tones stand in for the picks here; the cabinet would tilt both alike.
    const auto softSteady = channel (d, 1.0, notes.steadySoft);
    r.soft = harmonicsIn (softSteady, 0.0, 0.20, 16384);
    const auto hardSteady = channel (d, 1.0, notes.steadyHard);
    const auto hardSteadyTable = harmonicsIn (hardSteady, 0.0, 0.20, 16384);
    r.cleanup = meanHarmonics (r.soft, 4, 18)
              - meanHarmonics (hardSteadyTable, 4, 18);
    // Level touch on the picked notes: a steady tone hides it, since a hard
    // clipper's output level depends on the wave's duty cycle, not its size.
    r.compression = db (rmsOf (hardChannel)) - db (rmsOf (channel (d, 1.0, notes.soft)));

    // Fuzz: a soft pick whose low harmonics come out stronger than a hard pick's
    // is a fixed waveform whatever the string does.
    r.fuzz = meanHarmonics (r.soft, 2, 5) - meanHarmonics (hardSteadyTable, 2, 5);

    // Level across the knob, with make-up holding the hard pick on a straight
    // line from 15 dB down at 0 to the top at 1: the soft pick must not dip.
    const double gains[4] = { 0.0, 0.33, 0.66, 1.0 };
    double softAt[4], previous = 0.0;

    for (int i = 0; i < 4; ++i)
    {
        const auto h = channel (d, gains[i], notes.briefHard);
        const auto s = channel (d, gains[i], notes.briefSoft);
        const int first = (int) (0.03 * rate);
        const double rawHard = rmsOf (std::vector<float> (h.begin() + first, h.end()));
        const double rawSoft = rmsOf (std::vector<float> (s.begin() + first, s.end()));
        softAt[i] = rawSoft * std::pow (10.0, 15.0 * (gains[i] - 1.0) / 20.0) / rawHard;

        if (i > 0)
            r.monotonic = std::max (r.monotonic, previous - db (softAt[i]) - 0.3);

        previous = db (softAt[i]);
    }

    // The clean end: a hard pick at 0 must stay under 1% distortion. The dry
    // note has harmonics of its own, so what counts is how far each one moves
    // from where the string put it.
    const auto clean = harmonicsIn (channel (d, 0.0, notes.steadyHard), 0.0, 0.20, 16384);
    double distortion = 0.0;

    for (int h = 2; h <= 8; ++h)
        distortion += std::pow (std::pow (10.0, clean[(size_t) (h - 1)] / 20.0) - std::pow (h, -inputExponent), 2.0);

    r.thd = std::sqrt (distortion);

    if (! (std::isfinite (r.error) && std::isfinite (r.compression) && std::isfinite (r.cleanup)))
        return r;

    double penalty = 0.0;
    penalty += std::pow (std::max (0.0, 3.0 - r.compression), 2.0);   // no headroom left to pick softly
    penalty += std::pow (std::max (0.0, r.compression - 12.0), 2.0);  // no compression at all
    penalty += 2.0 * std::pow (std::max (0.0, r.cleanup + 6.0), 2.0); // soft pick as saturated as hard
    penalty += 2.0 * std::pow (std::max (0.0, r.fuzz + 3.0), 2.0);    // soft pick buzzes like fuzz
    penalty += 2.0 * std::pow (std::max (0.0, r.monotonic), 2.0);
    penalty += 2.0 * std::pow (std::max (0.0, r.thd - 0.02) * 100.0, 2.0); // the clean end stays nearly clean

    const double k[3] = { d.k1, d.k2, d.k3 }, b[3] = { d.b1, d.b2, d.b3 }, drive[3] = { d.d1, d.d2, d.d3 };

    for (int s = 0; s < 3; ++s)
    {
        penalty += 4.0 * std::pow (std::max (0.0, std::abs (k[s] * b[s]) - 1.0), 2.0);
        penalty += 0.1 * std::pow (std::max (0.0, k[s] * drive[s] - 25.0), 2.0);
    }

    r.penalty = penalty;
    r.total   = r.error + penalty;

    if (detail)
        std::printf ("   error %.2f  penalty %.2f (compression %.1f dB, cleanup %.1f dB, fuzz %.1f dB, monotonic %.2f, thd %.3f%%, level %.4f)\n",
                     r.error, penalty, r.compression, r.cleanup, r.fuzz, r.monotonic, r.thd * 100.0, r.level);

    return r;
}

void print (const char* what, const Design& d, const Report& r)
{
    std::printf ("%s  error %.2f  penalty %.2f\n", what, r.error, r.penalty);

    for (int i = 0; i < count; ++i)
        std::printf ("   %-20s %8.3f\n", names[i], get (d, i));

    std::printf ("   hard pick:");
    for (double v : r.hard) std::printf (" %+.0f", v);

    std::printf ("\n   smoothed :");
    for (double v : smoothed (r.hard)) std::printf (" %+.0f", v);

    std::printf ("\n   reference:");
    for (double v : reference) std::printf (" %+.0f", v);

    std::printf ("\n   smoothed :");
    for (double v : smoothed (std::vector<double> (reference, reference + 32))) std::printf (" %+.0f", v);

    std::printf ("\n   soft pick:");
    for (double v : r.soft) std::printf (" %+.0f", v);

    std::printf ("\n\n");
    std::fflush (stdout);
}

void levels (const Design& d, const Notes& notes, float level)
{
    const auto tiny = steady (0.001, 0.20);
    const int first = (int) (0.03 * rate);
    const auto core = [&] (const std::vector<float>& v) { return std::vector<float> (v.begin() + first, v.end()); };
    const double topDb = db (rmsOf (core (channel (d, 1.0, notes.steadyHard))));
    std::printf ("levels with trim %.4f (output level, before the power stage)\n", level);
    std::printf ("  gain | hard peak  hard rms dB | soft rms dB | tiny rms dB | make-up dB\n");

    for (int i = 0; i <= 20; ++i)
    {
        const double a = i / 20.0;
        const auto h = core (channel (d, a, notes.steadyHard));
        const auto s = core (channel (d, a, notes.steadySoft));
        const auto t = core (channel (d, a, tiny));
        const double hardDb = db (rmsOf (h));

        std::printf ("  %.2f  | %9.5f  %10.1f | %11.1f | %11.1f | %+.1f\n",
                     a, peakOf (h) * level, hardDb + db (level), db (rmsOf (s)) + db (level),
                     db (rmsOf (t)) + db (level), topDb + 15.0 * (a - 1.0) - hardDb);
    }
}
} // namespace

// What each block of the start design does to the hard pick: `design stages`.
void stages (const Notes& notes)
{
    Chain chain;
    chain.prepare (startDesign, 1.0);
    chain.record = true;
    std::vector<float> out;

    for (int i = 0; i < (int) (0.03 * rate); ++i)
        chain.run (0.0f);

    chain.taps[0].clear(); chain.taps[1].clear(); chain.taps[2].clear(); chain.taps[3].clear(); chain.taps[4].clear(); chain.taps[5].clear();

    for (auto s : notes.hard)
        out.push_back (chain.run (s));

    const char* const namesOfTaps[6] = { "after low cut", "after clipper 1", "after tone stack", "after clipper 2",
                                         "after presence", "after clipper 3" };

    // The taps run at the high rate; bring each back to the host rate through the oversampler's own filter.
    for (int t = 0; t < 6; ++t)
    {
        amp::detail::Oversampler back;
        back.prepare (factor);
        std::vector<float> host;
        float down = 0.0f;

        for (size_t i = 0; i < chain.taps[(size_t) t].size(); ++i)
            if (back.push (0, (int) (i % (size_t) factor), chain.taps[(size_t) t][i], down))
                host.push_back (down);

        const auto table = harmonicsIn (host, 0.23, 0.30, 32768);
        std::printf ("%-17s peak %.3f  rms %.3f  h1 %.4f |", namesOfTaps[t], peakOf (host), rmsOf (host),
                     amplitudeOf (host, f0, 0.23, 0.30));
        for (double v : table) std::printf (" %+.0f", v);
        std::printf ("\n");
    }

    std::printf ("dry note         peak %.3f  rms %.3f  h1 %.4f |", peakOf (notes.hard), rmsOf (notes.hard),
                 amplitudeOf (notes.hard, f0, 0.23, 0.30));
    const auto dry = harmonicsIn (notes.hard, 0.20, 0.30, 32768);
    for (double v : dry) std::printf (" %+.0f", v);
    std::printf ("\n");
}

// The built-in cabinet's own response, for reference: `design cab`.
void cabResponse()
{
    const auto impulse = amp::makeDefaultCabImpulse (rate);
    std::printf ("built-in cabinet: %d taps (%.1f ms), energy %.4f\n", (int) impulse.size(), 1000.0 * impulse.size() / rate,
                 std::accumulate (impulse.begin(), impulse.end(), 0.0, [] (double a, float x) { return a + (double) x * x; }));

    for (double f : { 100.0, 185.0, 400.0, 1000.0, 2000.0, 3000.0, 3700.0, 4000.0, 5000.0, 5500.0, 6000.0, 7000.0, 8000.0, 10000.0 })
    {
        double real = 0.0, imaginary = 0.0;

        for (size_t i = 0; i < impulse.size(); ++i)
        {
            real      += impulse[i] * std::cos (-2.0 * amp::pi * f * (double) i / rate);
            imaginary += impulse[i] * std::sin (-2.0 * amp::pi * f * (double) i / rate);
        }

        std::printf ("   %6.0f Hz  %+6.1f dB\n", f, db (std::hypot (real, imaginary) * amp::cabMakeupGain));
    }
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);

    if (argc > 1 && std::string (argv[1]) == "cab")
    {
        cabResponse();
        return 0;
    }

    if (argc > 1 && std::string (argv[1]) == "stages")
    {
        stages (makeNotes());
        return 0;
    }
    const double seconds = argc > 1 ? std::stod (argv[1]) : 60.0;
    std::mt19937 rng (argc > 2 ? (unsigned) std::stoul (argv[2]) : 1u);
    const auto notes = makeNotes();

    const bool refine = argc > 3 && std::string (argv[3]) == "refine";
    Design best = refine ? refinedStart : startDesign;
    std::normal_distribution<double> scatter (0.0, 1.0);

    if (rng() % 2u)
        for (int i = 0; i < count; ++i)
            *slot (best, i) = std::clamp (get (best, i) + scatter (rng) * (refine ? 0.06 : 0.1) * (bounds[i].hi - bounds[i].lo), bounds[i].lo, bounds[i].hi);

    auto bestReport = evaluate (best, notes, true);
    print ("start", best, bestReport);

    const auto begin = std::chrono::steady_clock::now();
    int evaluations = 0, improvements = 0;
    std::normal_distribution<double> gaussian (0.0, 1.0);
    double scale = 0.2;

    while (std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count() < seconds)
    {
        Design trial = best;
        const int i = (int) (rng() % (unsigned) count);
        const double lo = bounds[i].lo, hi = bounds[i].hi;
        double value = get (trial, i) + gaussian (rng) * scale * (hi - lo);
        value = std::isnan (value) ? lo : std::clamp (value, lo, hi);
        *slot (trial, i) = value;

        const auto r = evaluate (trial, notes, false);
        ++evaluations;

        if (r.total < bestReport.total)
        {
            best = trial;
            bestReport = r;
            ++improvements;

            if (improvements % 50 == 0)
                std::printf ("%d evaluations, %d improvements, error %.3f, penalty %.3f, step %.3f\n",
                             evaluations, improvements, r.error, r.penalty, scale);
        }

        if (evaluations % 500 == 0)
            scale = std::max (0.01, scale * 0.85);
    }

    bestReport = evaluate (best, notes, true);
    print ("best", best, bestReport);
    std::printf ("%d evaluations, %d improvements\n", evaluations, improvements);
    levels (best, notes, bestReport.level);
    return 0;
}
