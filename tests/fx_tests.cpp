/*
    fx_tests.cpp -- checks for the effect modules. Builds with any C++17 compiler:

        g++ -std=c++17 -O2 -I Source tests/fx_tests.cpp -o fx_tests
*/
#include "dsp/fx/Gate.h"
#include "dsp/fx/Tremolo.h"
#include "dsp/fx/Modulation.h"
#include "dsp/fx/Compressor.h"
#include "dsp/fx/Boost.h"
#include "dsp/fx/Drive.h"
#include "dsp/fx/Pedals.h"
#include "dsp/fx/Eq10.h"
#include "dsp/fx/Delay.h"
#include "dsp/fx/CabSim.h"
#include "dsp/fx/EqMeter.h"
#include "dsp/fx/Tuner.h"
#include "dsp/fx/Metronome.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <tuple>
#include <vector>

namespace
{
int failures = 0;
constexpr double sr = 48000.0;

void check (bool ok, const char* what)
{
    if (! ok) { std::printf ("      FAIL: %s\n", what); ++failures; }
}

std::vector<float> sine (double f, float a, int n, double rate = sr)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = a * (float) std::sin (amp::twoPi * f * i / rate);
    return v;
}

double rmsDb (const std::vector<float>& v, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < to; ++i) e += (double) v[i] * v[i];
    return 10.0 * std::log10 (std::max (e / (double) (to - from), 1.0e-20));
}

/** Runs a mono signal through an effect in blocks of 100 samples (a size that does not divide the block). */
template <class E> std::vector<float> runFx (E& e, std::vector<float> v)
{
    for (size_t i = 0; i < v.size(); i += 100)
    {
        float* p = v.data() + i;
        e.process (&p, 1, (int) std::min<size_t> (100, v.size() - i));
    }
    return v;
}

template <class F> std::vector<float> run (const std::vector<float>& in, F&& f)
{
    std::vector<float> out (in.size());
    for (size_t i = 0; i < in.size(); ++i) out[i] = f (in[i]);
    return out;
}

bool finite (const std::vector<float>& v)
{
    for (auto s : v) if (! std::isfinite (s)) return false;
    return true;
}

/** Energy at one DFT bin of a coherent block, in dB re the sine of amplitude 1. */
double bin (const std::vector<float>& v, size_t from, int n, int k)
{
    double re = 0.0, im = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = amp::twoPi * k * i / n;
        re += v[from + (size_t) i] * std::cos (w);
        im -= v[from + (size_t) i] * std::sin (w);
    }
    return std::sqrt (re * re + im * im) * 2.0 / n;
}


using namespace amp::fx;

//==============================================================================
void testCompressor()
{
    std::printf ("Compressor\n");
    Compressor c;
    CompressorParams p;
    p.blend = 0.0f;
    c.prepare (sr, 512, 1);
    c.setParams (p);
    c.reset();

    std::mt19937 rng (3);
    std::normal_distribution<float> noise (0.0f, 0.3f);
    std::vector<float> in (20000);
    for (auto& s : in) s = noise (rng);
    check (runFx (c, in) == in, "blend 0 at level 0.5 passes the input through bit for bit");

    // Default sustain 0.5: threshold -27 dB, ratio 7, auto make-up = reduction at -12 dBFS.
    p = {};
    c.reset(); c.setParams (p);
    for (float peakDb : { -12.0f, -6.0f, -30.0f })
    {
        c.prepare (sr, 512, 1); c.setParams (p);
        const float a = std::pow (10.0f, peakDb / 20.0f);
        const auto s = sine (1000.0, a, 48000);
        const auto o = runFx (c, s);
        std::printf ("  default settings, %.0f dBFS peak sine: %+.2f dB net\n", peakDb, rmsDb (o, 30000, 48000) - rmsDb (s, 30000, 48000));
        if (peakDb == -12.0f) check (std::abs (rmsDb (o, 30000, 48000) - rmsDb (s, 30000, 48000)) < 1.0, "default is about unity at a firm strum");
        if (peakDb == -6.0f)  check (rmsDb (o, 30000, 48000) - rmsDb (s, 30000, 48000) < -4.0, "loud notes come down");
        if (peakDb == -30.0f) check (rmsDb (o, 30000, 48000) - rmsDb (s, 30000, 48000) > 3.0, "quiet notes come up (sustain)");
    }

    // More sustain: compresses more, i.e. the level range of -30 .. -6 narrows.
    auto range = [&] (float sustain)
    {
        CompressorParams q; q.sustain = sustain;
        double lo = 0, hi = 0;
        for (float peakDb : { -30.0f, -6.0f })
        {
            c.prepare (sr, 512, 1); c.setParams (q);
            const auto s = sine (1000.0, std::pow (10.0f, peakDb / 20.0f), 48000);
            const double o = rmsDb (runFx (c, s), 30000, 48000);
            (peakDb < -20.0f ? lo : hi) = o;
        }
        return hi - lo;
    };
    std::printf ("  dynamic range of -30..-6 dB input (24 dB): sustain 0 -> %.1f, 0.5 -> %.1f, 1 -> %.1f dB\n", range (0.0f), range (0.5f), range (1.0f));
    check (range (1.0f) < range (0.5f) - 2.0 && range (0.5f) < range (0.0f) - 2.0, "sustain narrows the dynamic range");

    // Attack: slow lets the pick through.
    auto early = [&] (float attack)
    {
        CompressorParams q; q.attack = attack;
        c.prepare (sr, 512, 1); c.setParams (q);
        const auto o = runFx (c, sine (1000.0, 0.7f, 24000));
        return rmsDb (o, 0, 96) - rmsDb (o, 20000, 20960);
    };
    std::printf ("  first 2 ms re settled level: attack 0 %.1f dB, attack 1 %.1f dB\n", early (0.0f), early (1.0f));
    check (early (1.0f) > early (0.0f) + 3.0 && early (1.0f) > 6.0, "slow attack lets the pick transient through");

    // Blend is between dry and compressed.
    auto lvl = [&] (float blend)
    {
        CompressorParams q; q.blend = blend; q.level = 0.5f;
        c.prepare (sr, 512, 1); c.setParams (q);
        return rmsDb (runFx (c, sine (1000.0, 0.5f, 48000)), 30000, 48000);
    };
    check (lvl (0.5f) < lvl (0.0f) && lvl (0.5f) > lvl (1.0f), "blend 0.5 sits between dry and compressed");

    // Level knob: +-12 dB, silent at 0.
    {
        CompressorParams q; q.blend = 0.0f; q.level = 1.0f;
        c.prepare (sr, 512, 1); c.setParams (q);
        const auto s = sine (1000.0, 0.1f, 48000);
        std::printf ("  level 1: %+.2f dB\n", rmsDb (runFx (c, s), 30000, 48000) - rmsDb (s, 30000, 48000));
        check (std::abs (rmsDb (runFx (c, s), 30000, 48000) - rmsDb (s, 30000, 48000) - 12.0) < 0.3, "level 1 is +12 dB");
        q.level = 0.0f; c.prepare (sr, 512, 1); c.setParams (q);
        check (rmsDb (runFx (c, s), 30000, 48000) < -100.0, "level 0 is silent");
    }

    // No clicks when the knobs move; stays finite at extremes, in stereo too.
    {
        CompressorParams q; c.prepare (sr, 512, 1); c.setParams (q);
        std::vector<float> v (24000);
        for (size_t i = 0; i < v.size(); i += 100)
        {
            q.sustain = (i / 100) % 2 ? 1.0f : 0.0f; q.blend = (i / 100) % 3 ? 1.0f : 0.0f; c.setParams (q);
            for (size_t j = i; j < i + 100; ++j) v[j] = 0.5f * (float) std::sin (amp::twoPi * 220.0 * (double) j / sr);
            float* ptr = v.data() + i; c.process (&ptr, 1, 100);
        }
        double worst = 0.0;
        for (size_t i = 1; i < v.size(); ++i) worst = std::max (worst, (double) std::abs (v[i] - v[i - 1]));
        check (finite (v) && worst < 0.5, "knob moves are click free");

        Compressor st; q = {}; q.sustain = 1.0f; q.level = 1.0f; q.attack = 0.0f;
        st.prepare (sr, 512, 2); st.setParams (q);
        std::vector<float> l (4000, 1.0f), r (4000, -1.0f);
        for (size_t i = 0; i < l.size(); i += 2) { l[i] = -1.0f; r[i] = 1.0f; }
        float* chans[2] = { l.data(), r.data() };
        st.process (chans, 2, 4000);
        check (finite (l) && finite (r), "finite at extreme settings in stereo");
    }
}

void testBoost()
{
    std::printf ("Boost\n");
    Boost b;
    BoostParams p;
    p.gain = 0.0f;
    b.prepare (sr, 512, 1);
    b.setParams (p);
    b.reset();

    std::mt19937 rng (5);
    std::normal_distribution<float> noise (0.0f, 0.3f);
    std::vector<float> in (10000);
    for (auto& s : in) s = noise (rng);
    check (runFx (b, in) == in, "gain 0, bass/treble/level 0.5 passes the input through bit for bit");

    auto gainAt = [&] (double f, float level, float tone)
    {
        BoostParams q; q.gain = level; q.treble = tone; q.bass = 1.0f - tone;   // opposite shelves: the old tilt
        b.prepare (sr, 512, 1); b.setParams (q);
        const auto s = sine (f, 0.1f, 24000);
        return rmsDb (runFx (b, s), 12000, 24000) - rmsDb (s, 12000, 24000);
    };

    std::printf ("  default level 0.25 at 1 kHz: %.2f dB (expect 5)\n", gainAt (1000, 0.25f, 0.5f));
    check (std::abs (gainAt (1000, 0.25f, 0.5f) - 5.0) < 0.05, "level maps linearly in dB (0.25 = +5 dB)");
    check (std::abs (gainAt (1000, 1.0f, 0.5f) - 20.0) < 0.05, "level 1 is +20 dB");
    std::printf ("  tone 0: 100 Hz %.1f, 6 kHz %.1f dB   tone 1: 100 Hz %.1f, 6 kHz %.1f dB\n",
                 gainAt (100, 0, 0), gainAt (6000, 0, 0), gainAt (100, 0, 1), gainAt (6000, 0, 1));
    check (gainAt (6000, 0, 1) > 4.0 && gainAt (100, 0, 1) < -4.0, "tone 1 brightens");
    check (gainAt (6000, 0, 0) < -4.0 && gainAt (100, 0, 0) > 4.0, "tone 0 darkens");
    std::printf ("  tone 1 at 950 Hz: %.2f dB\n", gainAt (950, 0, 1));
    check (std::abs (gainAt (950, 0, 1)) < 1.5, "tilt pivots around the middle");

    b.prepare (sr, 512, 1); BoostParams q; q.gain = 1.0f; b.setParams (q);
    std::vector<float> v (12000);
    for (size_t i = 0; i < v.size(); i += 100)
    {
        q.gain = (i / 100) % 2 ? 1.0f : 0.0f; q.treble = (i / 100) % 3 * 0.5f; q.bass = (i / 100) % 5 * 0.25f; q.level = (i / 100) % 4 * 0.3f; b.setParams (q);
        for (size_t j = i; j < i + 100; ++j) v[j] = 0.1f * (float) std::sin (0.05 * (double) j);
        float* ptr = v.data() + i; b.process (&ptr, 1, 100);
    }
    check (finite (v), "finite while knobs move");

    // Bass and treble act on their own ends; level is the output.
    auto knob = [&] (double f, BoostParams q)
    {
        b.prepare (sr, 512, 1); b.setParams (q);
        const auto s = sine (f, 0.1f, 24000);
        return rmsDb (runFx (b, s), 12000, 24000) - rmsDb (s, 12000, 24000);
    };
    BoostParams bassUp; bassUp.gain = 0.0f; bassUp.bass = 1.0f;
    BoostParams trebleUp; trebleUp.gain = 0.0f; trebleUp.treble = 1.0f;
    BoostParams levelUp; levelUp.gain = 0.0f; levelUp.level = 1.0f;
    BoostParams levelDown; levelDown.gain = 0.0f; levelDown.level = 0.0f;
    check (knob (100, bassUp) > 4.0 && std::abs (knob (6000, bassUp)) < 0.5, "bass lifts the lows and leaves the highs");
    check (knob (6000, trebleUp) > 4.0 && std::abs (knob (100, trebleUp)) < 0.5, "treble lifts the highs and leaves the lows");
    check (std::abs (knob (1000, levelUp) - 12.0) < 0.1, "level 1 is +12 dB");
    check (knob (1000, levelDown) < -60.0, "level 0 is silent");
}


/** The four extra drive pedals: level match, level knob, silence, extremes, latency, sample rates. */
template <class P, class Q> double pedalLoud (P& p, Q q, double rate = sr, float a = 0.1f)
{
    p.prepare (rate, 512, 1);
    p.setParams (q);
    auto v = sine (1000.0, a, (int) rate, rate);
    v = runFx (p, v);
    return rmsDb (v, v.size() / 2, v.size());
}

void testNewDrives()
{
    std::printf ("Jade, Lemon, Gilt, Gnaw\n");
    const double clean = 20.0 * std::log10 (0.1 / std::sqrt (2.0));

    {   // matched: a 0.1 sine at level 5 is about as loud at every setting of the main knob
        double lo[4] = { 99, 99, 99, 99 }, hi[4] = { -99, -99, -99, -99 };

        for (int i = 0; i <= 10; ++i)
        {
            const float k = (float) i / 10.0f;
            Jade j; Lemon l; Gilt g; Gnaw n;
            const double m[4] = { pedalLoud (j, JadeParams { k, 0.5f, 0.5f }), pedalLoud (l, LemonParams { k, 0.5f }), pedalLoud (g, GiltParams { k, 0.5f, 0.5f }), pedalLoud (n, GnawParams { k, 0.3f, 0.5f }) };

            for (int c = 0; c < 4; ++c) { lo[c] = std::min (lo[c], m[c]); hi[c] = std::max (hi[c], m[c]); }
        }

        const char* names[4] = { "Jade", "Lemon", "Gilt", "Gnaw" };
        for (int c = 0; c < 4; ++c)
        {
            std::printf ("   %-6s loudness across the main knob %.1f to %.1f dB (clean input %.1f dB)\n", names[c], lo[c], hi[c], clean);
            check (hi[c] - lo[c] < 1.6 && std::abs (0.5 * (hi[c] + lo[c]) - clean) < 1.5, (std::string (names[c]) + ": level 5 holds the loudness within 1.6 dB across the knob, near unity").c_str());
        }
    }

    {   // the level knob: -12 dB at 0, +12 at 1, silent at the very bottom
        Jade j; const double mid = pedalLoud (j, JadeParams { 0.5f, 0.5f, 0.5f });
        Jade j2; const double hi = pedalLoud (j2, JadeParams { 0.5f, 0.5f, 1.0f });
        Jade j3; const double lo = pedalLoud (j3, JadeParams { 0.5f, 0.5f, 0.1f });
        Gnaw g1; const double gm = pedalLoud (g1, GnawParams { 0.5f, 0.3f, 0.5f });
        Gnaw g2; const double gh = pedalLoud (g2, GnawParams { 0.5f, 0.3f, 1.0f });
        Lemon l1; const double lm = pedalLoud (l1, LemonParams { 0.5f, 0.5f });
        Lemon l2; const double lh = pedalLoud (l2, LemonParams { 0.5f, 1.0f });
        check (std::abs ((hi - mid) - 12.0) < 0.3 && std::abs ((lo - mid) + 9.6) < 0.3, "Jade: the Level knob runs -12 to +12 dB");
        check (std::abs ((gh - gm) - 12.0) < 0.3, "Gnaw: the Volume knob runs to +12 dB");
        check (std::abs ((lh - lm) - 12.0) < 0.3, "Lemon: the Level knob runs to +12 dB");
    }

    {   // silence in, silence out; extremes stay finite and bounded; stereo and 96 kHz work; latency is the oversampler's
        Jade j; Lemon l; Gilt g; Gnaw n;
        j.prepare (sr, 512, 2); l.prepare (sr, 512, 2); g.prepare (sr, 512, 2); n.prepare (sr, 512, 2);
        check (j.getLatencySamples() == 32 && l.getLatencySamples() == 32 && g.getLatencySamples() == 32 && n.getLatencySamples() == 32, "latency is the oversampler's (32 samples at 48 kHz)");
        Jade j96; j96.prepare (96000.0, 512, 1);
        check (j96.getLatencySamples() == 64, "and 64 samples at 96 kHz");

        std::vector<float> silent (4800, 0.0f);
        j.setParams ({ 1, 1, 1 }); l.setParams ({ 1, 1 }); g.setParams ({ 1, 1, 1 }); n.setParams ({ 1, 1, 1 });
        float peak = 0.0f; bool finite = true;

        for (const auto& f : { (std::function<void (float*, int)>) [&] (float* x, int c) { float* p[1] = { x }; j.process (p, 1, c); },
                         (std::function<void (float*, int)>) [&] (float* x, int c) { float* p[1] = { x }; l.process (p, 1, c); },
                         (std::function<void (float*, int)>) [&] (float* x, int c) { float* p[1] = { x }; g.process (p, 1, c); },
                         (std::function<void (float*, int)>) [&] (float* x, int c) { float* p[1] = { x }; n.process (p, 1, c); } })
        {
            auto v = silent;
            f (v.data(), (int) v.size());
            for (float x : v) peak = std::max (peak, std::abs (x));
        }

        check (peak < 1.0e-6f, "silence in gives silence out at the extreme settings (no DC, no noise)");

        auto loud = sine (200.0, 1.0f, 9600);   // a full-scale sine into every pedal at every extreme
        Jade jj; jj.prepare (sr, 512, 1); jj.setParams ({ 1, 1, 1 });
        Gnaw nn; nn.prepare (sr, 512, 1); nn.setParams ({ 1, 1, 1 });
        auto a = runFx (jj, loud), b = runFx (nn, loud);
        for (float x : a) finite = finite && std::isfinite (x) && std::abs (x) < 8.0f;
        for (float x : b) finite = finite && std::isfinite (x) && std::abs (x) < 8.0f;
        check (finite, "a full-scale sine at the extreme settings stays finite and bounded");
    }

    {   // Gilt keeps the clean signal in the mix; at high gain Gnaw loses top end (the op-amp's speed) as it goes up
        Gilt g; g.prepare (sr, 512, 1); g.setParams ({ 0.0f, 0.5f, 0.5f });
        auto low = runFx (g, sine (3000.0, 0.02f, 48000));
        Gnaw n1; n1.prepare (sr, 512, 1); n1.setParams ({ 0.4f, 0.0f, 0.5f });
        auto g1 = runFx (n1, sine (4000.0, 0.02f, 48000));
        Gnaw n2; n2.prepare (sr, 512, 1); n2.setParams ({ 1.0f, 0.0f, 0.5f });
        auto g2 = runFx (n2, sine (4000.0, 0.02f, 48000));
        check (rmsDb (low, 24000, 48000) > -60.0, "Gilt passes a quiet signal at the bottom of Gain (the clean path)");
        check (rmsDb (g1, 24000, 48000) > -90.0 && rmsDb (g2, 24000, 48000) > -90.0, "Gnaw passes a quiet 4 kHz at both gains");
    }
}

void testDrive()
{
    std::printf ("Drive\n");
    DriveParams base;
    Drive d;
    auto fresh = [&] (double rate, DriveParams q) { d.prepare (rate, 512, 1); d.setParams (q); };

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        { fresh (rate, base); std::printf ("  %.0f Hz: latency %d samples\n", rate, d.getLatencySamples()); }

    // Loudness at level 0.5 across drive for guitar-level signals.
    for (float amplitude : { 0.05f, 0.1f, 0.3f })
    {
        std::printf ("  loudness vs input, sine %.2f, drive 0..1 in 0.1 steps:", amplitude);
        double lo = 99, hi = -99;
        for (int i = 0; i <= 10; ++i)
        {
            DriveParams q; q.drive = (float) i / 10.0f;
            fresh (sr, q);
            const auto s = sine (1000.0, amplitude, 24000);
            const auto o = runFx (d, s);
            const double diff = rmsDb (o, 12000, 24000) - rmsDb (s, 12000, 24000);
            std::printf (" %+.1f", diff);
            lo = std::min (lo, diff); hi = std::max (hi, diff);
        }
        std::printf (" dB\n");
        if (amplitude == 0.1f) check (hi - lo < 3.0 && std::abs (hi + lo) < 3.0, "level is matched across drive at guitar level (within +-1.5 dB)");
    }

    // Aliasing: coherent sine, count every bin that is not a harmonic.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const int n = 16384, k = 1009;
        const double f = k * rate / n;
        DriveParams q; q.drive = 1.0f; q.tone = 1.0f;
        fresh (rate, q);
        const auto o = runFx (d, sine (f, 0.3f, 4 * n, rate));
        const size_t from = (size_t) (2 * n);
        const double fundamental = bin (o, from, n, k);
        double alias = 0.0;
        for (int b = 20; b < n / 2; ++b)
            if (b % k != 0) alias = std::max (alias, bin (o, from, n, b));
        std::printf ("  %.0f Hz, drive 1, %.1f kHz sine: worst alias bin %.1f dB re fundamental\n", rate, f / 1000.0, 20.0 * std::log10 (alias / fundamental));
        check (20.0 * std::log10 (alias / fundamental) < -60.0, "aliasing at least 60 dB down");
    }

    // No DC from the asymmetric clipper.
    {
        DriveParams q; q.drive = 1.0f; fresh (sr, q);
        const auto o = runFx (d, sine (200.0, 0.2f, 48000));
        double mean = 0.0;
        for (size_t i = 24000; i < 48000; ++i) mean += o[i];
        mean /= 24000.0;
        std::printf ("  DC offset %.5f\n", mean);
        check (std::abs (mean) < 0.003, "no DC offset");
    }

    // Tone moves the brightness.
    auto highShare = [&] (float tone)
    {
        DriveParams q; q.drive = 0.8f; q.tone = tone; fresh (sr, q);
        const auto o = runFx (d, sine (440.0, 0.2f, 24000));
        double hi = 0.0, all = 0.0;
        for (int b = 1; b < 8192; ++b)
        {
            const double m = bin (o, 4000, 16384, b);
            all += m * m;
            if (b * sr / 16384.0 > 3000.0) hi += m * m;
        }
        return 10.0 * std::log10 (hi / all);
    };
    std::printf ("  share above 3 kHz: tone 0 %.1f dB, tone 0.5 %.1f dB, tone 1 %.1f dB\n", highShare (0), highShare (0.5f), highShare (1));
    check (highShare (1) > highShare (0.5f) + 3.0 && highShare (0.5f) > highShare (0) + 3.0, "tone control moves the brightness, in order");

    // Level knob.
    {
        DriveParams q; q.level = 1.0f; fresh (sr, q);
        const auto s = sine (1000.0, 0.1f, 24000);
        const double hiLevel = rmsDb (runFx (d, s), 12000, 24000);
        q.level = 0.5f; fresh (sr, q);
        const double mid = rmsDb (runFx (d, s), 12000, 24000);
        q.level = 0.0f; fresh (sr, q);
        check (std::abs (hiLevel - mid - 12.0) < 0.3, "level 1 is +12 dB over level 0.5");
        check (rmsDb (runFx (d, s), 12000, 24000) < -100.0, "level 0 is silent");
    }

    // Stereo input and moving knobs.
    {
        DriveParams q; fresh (sr, q); d.prepare (sr, 512, 2);
        std::vector<float> l (24000), r (24000);
        for (size_t i = 0; i < l.size(); i += 100)
        {
            q.drive = (i / 100) % 2 ? 1.0f : 0.0f; q.tone = (i / 100) % 3 * 0.5f; d.setParams (q);
            for (size_t j = i; j < i + 100; ++j) { l[j] = 0.3f * (float) std::sin (0.04 * (double) j); r[j] = l[j]; }
            float* ch[2] = { l.data() + i, r.data() + i }; d.process (ch, 2, 100);
        }
        double worst = 0.0;
        for (size_t i = 1; i < l.size(); ++i) worst = std::max (worst, (double) std::abs (l[i] - l[i - 1]));
        std::printf ("  largest sample step with knobs moving: %.3f\n", worst);
        check (finite (l) && finite (r) && worst < 1.0, "knob moves are click free and finite");
        bool mirrored = true;
        for (size_t i = 0; i < l.size(); ++i) mirrored = mirrored && l[i] == r[i];
        check (mirrored, "identical channels give identical results");
    }
}

void testEq()
{
    std::printf ("Eq10\n");
    Eq10 e;
    e.prepare (sr, 512, 1);
    std::mt19937 rng (7);
    std::normal_distribution<float> noise (0.0f, 0.3f);
    std::vector<float> in (10000);
    for (auto& s : in) s = noise (rng);
    check (runFx (e, in) == in, "flat passes the input through bit for bit");

    auto gainAt = [&] (const Eq10Params& p, double f)
    {
        e.prepare (sr, 512, 1); e.setParams (p); e.reset();
        const auto s = sine (f, 0.1f, 48000);
        return rmsDb (runFx (e, s), 24000, 48000) - rmsDb (s, 24000, 48000);
    };

    bool centresOk = true;
    double worstFar = 0.0;
    for (int b = 0; b < eqBands; ++b)
    {
        Eq10Params p; p.band[b] = 1.0f;
        const double g = gainAt (p, eqCentreHz[b]);
        centresOk = centresOk && std::abs (g - 12.0) < 0.6;
        if (std::abs (g - 12.0) >= 0.6) std::printf ("      band %d centre %.1f Hz: %.2f dB\n", b, eqCentreHz[b], g);
        if (b >= 2 && b <= 7) worstFar = std::max (worstFar, std::abs (gainAt (p, eqCentreHz[b] * 4.0)));
        p.band[b] = 0.0f;
        centresOk = centresOk && std::abs (gainAt (p, eqCentreHz[b]) + 12.0) < 0.6;
    }
    check (centresOk, "each slider gives +-12 dB at its centre");
    std::printf ("  two octaves from a boosted band: worst %.2f dB\n", worstFar);
    check (worstFar < 1.5, "a band stays local");

    Eq10Params all; for (auto& b : all.band) b = 0.75f;   // +6 dB each
    double lo = 99, hi = -99;
    for (double f : { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6000.0 })
    { const double g = gainAt (all, f); lo = std::min (lo, g); hi = std::max (hi, g); }
    std::printf ("  all bands +6 dB: %.1f .. %.1f dB across 100 Hz - 6 kHz\n", lo, hi);
    check (lo > 5.0 && hi < 7.5, "all sliders up is a fairly even lift");

    Eq10Params lv; lv.level = 1.0f;
    check (std::abs (gainAt (lv, 1000.0) - 12.0) < 0.1, "level 1 is +12 dB");
    lv.level = 0.0f;
    check (std::abs (gainAt (lv, 1000.0) + 12.0) < 0.1, "level 0 is -12 dB");

    // Moving sliders is click free; stereo; extremes finite.
    Eq10 st; st.prepare (sr, 512, 2);
    Eq10Params q; st.setParams (q); st.reset();
    std::vector<float> l (30000), r (30000);
    for (size_t i = 0; i < l.size(); i += 100)
    {
        for (int b = 0; b < eqBands; ++b) q.band[b] = ((i / 100 + (size_t) b) % 3) * 0.5f;
        st.setParams (q);
        for (size_t j = i; j < i + 100; ++j) l[j] = r[j] = 0.2f * (float) std::sin (amp::twoPi * 330.0 * (double) j / sr);
        float* ch[2] = { l.data() + i, r.data() + i }; st.process (ch, 2, 100);
    }
    double worst = 0.0;
    for (size_t i = 1; i < l.size(); ++i) worst = std::max (worst, (double) std::abs (l[i] - l[i - 1]));
    std::printf ("  largest sample step while sliders jump: %.3f\n", worst);
    check (finite (l) && finite (r) && worst < 0.6 && l == r, "slider moves are click free, stereo identical");

    // A different rate: the top band must survive 44.1 kHz.
    Eq10 hi44; hi44.prepare (44100.0, 512, 1);
    Eq10Params top; top.band[9] = 1.0f; hi44.setParams (top); hi44.reset();
    const auto t = sine (16000.0, 0.1f, 44100, 44100.0);
    const auto o = runFx (hi44, t);
    std::printf ("  band 16 kHz at 44.1 kHz: %.2f dB\n", rmsDb (o, 22000, 44100) - rmsDb (t, 22000, 44100));
    check (finite (o) && rmsDb (o, 22000, 44100) - rmsDb (t, 22000, 44100) > 6.0, "top band works at 44.1 kHz");
}

void testDelay()
{
    std::printf ("Delay\n");
    Delay d;
    d.prepare (sr, 512, 2);
    DelayParams p;
    p.mix = 0.0f;
    d.setParams (p); d.reset();

    std::mt19937 rng (9);
    std::normal_distribution<float> noise (0.0f, 0.3f);
    std::vector<float> l (10000), r (10000);
    for (auto& s : l) s = noise (rng);
    r = l; auto l0 = l;
    float* ch[2] = { l.data(), r.data() };
    d.process (ch, 2, 10000);
    check (l == l0 && r == l0, "mix 0 passes the input through bit for bit");

    // An impulse: where the repeats land, which side, how loud.
    auto impulse = [&] (DelayParams q, int length)
    {
        d.prepare (sr, 512, 2); d.setParams (q); d.reset();
        std::vector<float> a ((size_t) length, 0.0f), b ((size_t) length, 0.0f);
        a[10] = b[10] = 1.0f;
        for (int i = 0; i < length; i += 128)
        {
            float* c2[2] = { a.data() + i, b.data() + i };
            d.process (c2, 2, std::min (128, length - i));
        }
        return std::make_pair (a, b);
    };
    auto peakAt = [] (const std::vector<float>& v, int centre, int width)
    {
        float m = 0.0f;
        for (int i = std::max (0, centre - width); i < std::min ((int) v.size(), centre + width); ++i) m = std::max (m, std::abs (v[(size_t) i]));
        return m;
    };

    DelayParams q; q.mix = 1.0f; q.feedback = 0.6f; q.tone = 1.0f;
    const int T = (int) std::lround (sr * 0.040 * std::pow (25.0, (double) q.time));
    std::printf ("  time 0.35 -> %d samples = %.1f ms\n", T, 1000.0 * T / sr);
    auto [a, b] = impulse (q, 6 * T);
    const float r1 = peakAt (a, 10 + T, 3), r2 = peakAt (b, 10 + 2 * T, 3), r3 = peakAt (a, 10 + 3 * T, 4);
    std::printf ("  repeats: L %.3f at 1T, R %.3f at 2T, L %.3f at 3T; L at 2T %.4f, R at 1T %.4f\n", r1, r2, r3, peakAt (a, 10 + 2 * T, 3), peakAt (b, 10 + T, 3));
    check (r1 > 0.2 && peakAt (b, 10 + T, 3) < 0.02, "first repeat is on the left only, one delay time later");
    check (r2 > 0.1 && peakAt (a, 10 + 2 * T, 3) < 0.02, "second repeat is on the right only");
    check (r2 < r1 * 0.9 && r3 < r2 * 0.9 && r2 > r1 * 0.3, "each repeat is quieter by about the feedback");

    q.feedback = 0.0f;
    std::tie (a, b) = impulse (q, 6 * T);
    check (peakAt (a, 10 + T, 3) > 0.2 && peakAt (b, 10 + 2 * T, 3) < 0.01 && peakAt (a, 10 + 3 * T, 4) < 0.01, "feedback 0 gives exactly one repeat");

    // Tail at full feedback decays and stays finite.
    q.feedback = 1.0f; q.time = 0.0f; q.mix = 1.0f;
    {
        d.prepare (sr, 512, 2); d.setParams (q); d.reset();
        std::vector<float> a2 (480000, 0.0f), b2 (480000, 0.0f);
        a2[10] = b2[10] = 1.0f;
        for (size_t i = 0; i < a2.size(); i += 128) { float* c2[2] = { a2.data() + i, b2.data() + i }; d.process (c2, 2, 128); }
        const double early = rmsDb (a2, 0, 48000), late = rmsDb (a2, 432000, 480000);
        std::printf ("  feedback 1, 40 ms: first second %.1f dB, last second %.1f dB\n", early, late);
        check (finite (a2) && late < early - 6.0, "feedback 1 still fades");
    }

    // Tone: brighter repeats keep more treble.
    auto trebleOfRepeat = [&] (float tone)
    {
        DelayParams t; t.mix = 1.0f; t.feedback = 0.9f; t.tone = tone; t.time = 0.2f;
        const int T2 = (int) std::lround (sr * 0.040 * std::pow (25.0, 0.2));
        d.prepare (sr, 512, 2); d.setParams (t); d.reset();
        std::vector<float> a2 ((size_t) (8 * T2), 0.0f), b2 (a2.size(), 0.0f);
        for (size_t i = 0; i < 400; ++i) a2[i] = b2[i] = noise (rng);
        for (size_t i = 0; i < a2.size(); i += 128) { float* c2[2] = { a2.data() + i, b2.data() + i }; d.process (c2, 2, (int) std::min<size_t> (128, a2.size() - i)); }
        const size_t from = (size_t) (4 * T2);   // a later repeat, after several passes through the loop
        double hi = 0.0, all = 0.0;
        for (size_t i = 0; i < a2.size(); ++i) a2[i] += b2[i];
        for (int k = 1; k < 2048; ++k) { const double m = bin (a2, from, 4096, k); all += m * m; if (k * sr / 4096.0 > 4000.0) hi += m * m; }
        return 10.0 * std::log10 (hi / std::max (all, 1e-20) + 1e-12);
    };
    std::printf ("  share above 4 kHz in a later repeat: tone 0 %.1f dB, tone 1 %.1f dB\n", trebleOfRepeat (0.0f), trebleOfRepeat (1.0f));
    check (trebleOfRepeat (1.0f) > trebleOfRepeat (0.0f) + 6.0, "tone darkens the repeats");

    // Sweeping the time glides: no clicks, finite. Mono too.
    for (int chans : { 2, 1 })
    {
        d.prepare (sr, 512, chans);
        DelayParams s; s.mix = 0.5f; s.feedback = 0.7f; d.setParams (s); d.reset();
        std::vector<float> a2 (96000), b2 (96000);
        for (size_t i = 0; i < a2.size(); i += 100)
        {
            s.time = (i / 100) % 2 ? 0.9f : 0.1f; d.setParams (s);
            for (size_t j = i; j < i + 100 && j < a2.size(); ++j) a2[j] = b2[j] = 0.2f * (float) std::sin (amp::twoPi * 330.0 * (double) j / sr);
            float* c2[2] = { a2.data() + i, b2.data() + i }; d.process (c2, chans, (int) std::min<size_t> (100, a2.size() - i));
        }
        double worst = 0.0;
        for (size_t i = 1; i < a2.size(); ++i) worst = std::max (worst, (double) std::abs (a2[i] - a2[i - 1]));
        std::printf ("  %d channel(s), time jumping: largest sample step %.3f\n", chans, worst);
        check (finite (a2) && worst < 0.8, "time changes are smooth and finite");
    }

    // Centred repeats, and tempo mode.
    {
        DelayParams q; q.mix = 1.0f; q.feedback = 0.6f; q.tone = 1.0f; q.timeMs = 100.0f; q.pingPong = false;
        auto [a, b] = impulse (q, 48000);
        const int T = (int) (sr * 0.1);
        std::printf ("  centred: first repeat left %.3f right %.3f, second left %.3f right %.3f\n",
                     peakAt (a, 10 + T, 3), peakAt (b, 10 + T, 3), peakAt (a, 10 + 2 * T, 3), peakAt (b, 10 + 2 * T, 3));
        check (peakAt (a, 10 + T, 3) > 0.2 && std::abs (peakAt (a, 10 + T, 3) - peakAt (b, 10 + T, 3)) < 1.0e-6f
               && peakAt (a, 10 + 2 * T, 3) > 0.05 && a == b, "centred: every repeat is the same on both sides, one delay time apart");

        DelayParams pp = q; pp.pingPong = true;
        auto [c, e] = impulse (pp, 48000);
        check (peakAt (c, 10 + T, 3) > 0.2 && peakAt (e, 10 + T, 3) < 0.02, "ping-pong with a time in ms: first repeat on the left, at that time");
    }

    check (std::abs (delaySyncMs (120.0, 0) - 500.0) < 1e-9 && std::abs (delaySyncMs (120.0, 1) - 375.0) < 1e-9
           && std::abs (delaySyncMs (120.0, 2) - 250.0) < 1e-9 && std::abs (delaySyncMs (90.0, 3) - 222.2222222) < 1e-4,
           "tempo and note give the time: 120 BPM quarter 500 ms, dotted eighth 375, eighth 250; 90 BPM eighth triplet 222.2");
    check (delaySyncMs (40.0, 5) == 2000.0 && delaySyncMs (240.0, 4) == 62.5 && delaySyncMs (1000.0, 4) == 20.0,
           "slow tempos are held to 2 s and fast ones to 20 ms");
    {
        DelayParams q; q.mix = 1.0f; q.feedback = 0.0f; q.tone = 1.0f; q.timeMs = (float) delaySyncMs (40.0, 5);
        auto [a, b] = impulse (q, 3 * 48000);
        check (peakAt (a, 10 + 96000, 4) > 0.2, "a held 2 s delay arrives at 2 s");
    }
}

std::vector<float> naiveConvolve (const std::vector<float>& x, const std::vector<float>& h)
{
    std::vector<float> y (x.size(), 0.0f);
    for (size_t n = 0; n < x.size(); ++n)
    {
        double sum = 0.0;
        for (size_t k = 0; k < h.size() && k <= n; ++k) sum += (double) h[k] * x[n - k];
        y[n] = (float) sum;
    }
    return y;
}

std::vector<float> randomIr (int length, unsigned seed, float decay = 4.0f)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    std::vector<float> h ((size_t) length);
    double e = 0.0;
    for (int i = 0; i < length; ++i) { h[(size_t) i] = noise (rng) * std::exp (-decay * (float) i / (float) length); e += (double) h[(size_t) i] * h[(size_t) i]; }
    for (auto& v : h) v = (float) (v / std::sqrt (e));
    return h;
}

void loadIr (CabSim& cab, int slot, const std::vector<float>& h) { const float* p = h.data(); cab.setImpulse (slot, &p, 1, (int) h.size()); }

/** Runs mono through the cab on both channels, in blocks of the given sizes in turn. */
std::vector<float> runCab (CabSim& cab, const std::vector<float>& in, std::vector<int> blocks = { 64 })
{
    auto l = in, r = in;
    size_t pos = 0, k = 0;
    while (pos < in.size())
    {
        const int m = (int) std::min<size_t> ((size_t) blocks[k++ % blocks.size()], in.size() - pos);
        float* ch[2] = { l.data() + pos, r.data() + pos };
        cab.process (ch, 2, m);
        pos += (size_t) m;
    }
    if (l != r) { size_t i = 0; while (l[i] == r[i]) ++i; std::printf ("      first difference at %zu of %zu: %g vs %g\n", i, l.size(), l[i], r[i]); }
    check (l == r, "both channels identical for a mono IR");
    return l;
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b, size_t from = 0)
{
    double m = 0.0;
    for (size_t i = from; i < std::min (a.size(), b.size()); ++i) m = std::max (m, (double) std::abs (a[i] - b[i]));
    return m;
}

void testCab()
{
    std::printf ("CabSim\n");
    std::mt19937 rng (11);
    std::normal_distribution<float> noise (0.0f, 0.3f);
    std::vector<float> in (30000);
    for (auto& s : in) s = noise (rng);

    CabSim cab;
    cab.prepare (sr, 512, 2);
    check (cab.getLatencySamples() == 0, "no latency");

    // Empty: pass-through.
    check (runCab (cab, in) == in, "no IR loaded: passes the input through");

    // Convolution against the textbook, for lengths either side of every partition edge, odd block sizes.
    for (int length : { 1, 63, 64, 65, 128, 129, 1000, 7000 })
    {
        cab.prepare (sr, 512, 2);
        const auto h = randomIr (length, (unsigned) length);
        loadIr (cab, 0, h);
        cab.setParams ({});
        cab.reset();
        const auto out = runCab (cab, in, { 37, 100, 1, 64, 255 });
        const auto ref = naiveConvolve (in, h);
        const double err = maxDiff (out, ref, 2200);   // after the first load fade (2048 samples)
        if (length == 7000 || length == 65) std::printf ("  IR %d taps: max error %.2e\n", length, err);
        check (err < 2.0e-5, "matches direct convolution");
    }

    // The first block, before any fade: the first load is faded in, so a loaded IR reaches full level within 43 ms.
    {
        cab.prepare (sr, 512, 2);
        std::vector<float> delta (200, 0.0f); delta[0] = 1.0f;
        loadIr (cab, 0, delta); cab.setParams ({});
        std::vector<float> imp (4000, 0.0f); imp[100] = 1.0f;
        auto out = runCab (cab, imp);
        std::printf ("  first-load impulse at 100: %.3f (fading in over 2048 samples)\n", out[100]);
    }

    // Latency: after settling, a delta at sample d comes out at d.
    {
        cab.prepare (sr, 512, 2);
        std::vector<float> delta (1, 1.0f);
        loadIr (cab, 0, delta); cab.setParams ({});
        auto warm = runCab (cab, std::vector<float> (4096, 0.0f));
        cab.reset();
        std::vector<float> imp (2000, 0.0f); imp[500] = 1.0f;
        auto out = runCab (cab, imp);
        size_t at = 0; for (size_t i = 0; i < out.size(); ++i) if (std::abs (out[i]) > std::abs (out[at])) at = i;
        std::printf ("  unit IR: impulse at 500 comes out at %zu (%.4f)\n", at, out[at]);
        check (at == 500 && std::abs (out[at] - 1.0f) < 1.0e-5f, "zero latency, unity gain for a unit IR");
    }

    // Level and blend.
    {
        cab.prepare (sr, 512, 2);
        const auto h1 = randomIr (3000, 1), h2 = randomIr (5000, 2);
        loadIr (cab, 0, h1); loadIr (cab, 1, h2);
        CabSimParams p; p.blend = 0.5f; cab.setParams (p); cab.reset();
        const auto out = runCab (cab, in);
        auto r1 = naiveConvolve (in, h1), r2 = naiveConvolve (in, h2);
        std::vector<float> ref (in.size());
        for (size_t i = 0; i < ref.size(); ++i) ref[i] = 0.70710678f * (r1[i] + r2[i]);
        std::printf ("  blend 0.5, two IRs: max error %.2e\n", maxDiff (out, ref, 2200));
        check (maxDiff (out, ref, 2200) < 3.0e-5, "blend 0.5 is the equal-power sum of both IRs");

        p.blend = 1.0f; cab.setParams (p); cab.reset();
        check (maxDiff (runCab (cab, in), r2, 2200) < 3.0e-5, "blend 1 is IR 2 alone");
        p.blend = 0.0f; p.level = 1.0f; cab.setParams (p); cab.reset();
        const auto o12 = runCab (cab, in);
        double e = 0, e0 = 0; for (size_t i = 5000; i < in.size(); ++i) { e += (double) o12[i] * o12[i]; e0 += (double) r1[i] * r1[i]; }
        check (std::abs (10 * std::log10 (e / e0) - 12.0) < 0.05, "level 1 is +12 dB");

        // Alignment: deltas, 1 ms = 48 samples.
        std::vector<float> d (1, 1.0f);
        loadIr (cab, 0, d); loadIr (cab, 1, d);
        p = {}; p.blend = 0.5f; p.align = 1.0f; cab.setParams (p);
        std::vector<float> imp (2000, 0.0f); imp[500] = 1.0f;
        cab.reset(); runCab (cab, std::vector<float> (3000, 0.0f)); cab.reset();
        auto out2 = runCab (cab, imp);
        std::printf ("  align 1: peaks at 500 (%.3f) and 548 (%.3f)\n", out2[500], out2[548]);
        check (std::abs (out2[500] - 0.7071f) < 1e-3f && std::abs (out2[548] - 0.7071f) < 1e-3f, "align 1 puts IR 2 1 ms (48 samples) late");
        p.align = 0.0f; cab.setParams (p); cab.reset();
        out2 = runCab (cab, imp);
        check (std::abs (out2[500] - 0.7071f) < 1e-3f && std::abs (out2[548] - 0.7071f) < 1e-3f, "align 0 puts IR 1 late, i.e. IR 2 1 ms earlier");
    }

    // Neutral: nothing but IR 1.
    {
        cab.prepare (sr, 512, 2);
        const auto h = randomIr (4000, 5);
        loadIr (cab, 0, h);
        cab.setParams ({});
        cab.reset(); runCab (cab, std::vector<float> (5000, 0.0f));
        const auto out = runCab (cab, in);
        std::printf ("  default settings: max error vs IR alone %.2e\n", maxDiff (out, naiveConvolve (in, h), 2200));
        check (maxDiff (out, naiveConvolve (in, h), 2200) < 2.0e-5, "defaults are IR 1 alone");
    }

    // Filters.
    {
        cab.prepare (sr, 512, 2);
        std::vector<float> d (1, 1.0f); loadIr (cab, 0, d); cab.setParams ({});
        auto gain = [&] (CabSimParams p, double f)
        {
            cab.setParams (p); cab.reset(); runCab (cab, std::vector<float> (2500, 0.0f));
            const auto s = sine (f, 0.1f, 48000);
            return rmsDb (runCab (cab, s), 24000, 48000) - rmsDb (s, 24000, 48000);
        };
        CabSimParams p;
        std::printf ("  neutral at 100 Hz, 3.5 kHz: %.3f %.3f dB\n", gain (p, 100), gain (p, 3500));
        check (std::abs (gain (p, 3500)) < 0.01, "neutral leaves the sound alone");
        p.lowCut = 1.0f;  check (gain (p, 50) < -30.0 && std::abs (gain (p, 3000)) < 0.3, "low cut at 500 Hz");
        p = {}; p.highCut = 0.0f;  check (gain (p, 8000) < -30.0 && std::abs (gain (p, 300)) < 0.3, "high cut at 1 kHz");
        p = {}; p.highCut = 0.5f;  std::printf ("  highCut 0.5: -3 dB point near %.0f Hz\n", 20000.0 * std::pow (0.05, 0.5));
        p = {}; p.position = 0.0f; const double bright = gain (p, 3500);
        p.position = 1.0f; const double dark = gain (p, 3500);
        std::printf ("  position 0 / 1 at 3.5 kHz: %+.1f / %+.1f dB\n", bright, dark);
        check (bright > 3.5 && dark < -5.0, "position moves the 3.5 kHz presence");
        p = {}; p.distance = 0.0f; const double close = gain (p, 100);
        p.distance = 1.0f; const double far = gain (p, 100);
        std::printf ("  distance 0 / 1 at 100 Hz: %+.1f / %+.1f dB\n", close, far);
        check (close > 2.5 && far < -2.5, "distance moves the low end");
        p = {}; p.level = 0.0f; check (std::abs (gain (p, 1000) + 12.0) < 0.05, "level 0 is -12 dB");
    }

    // Swapping IRs while playing: no click, ends at the new IR.
    {
        cab.prepare (sr, 512, 2);
        const auto hA = randomIr (4000, 21, 6.0f), hB = randomIr (6000, 22, 3.0f);
        loadIr (cab, 0, hA); cab.setParams ({}); cab.reset();
        std::vector<float> s = sine (440.0, 0.3f, 60000);
        std::vector<float> l = s, r = s;
        for (size_t i = 0; i < s.size(); i += 100)
        {
            if (i == 20000) loadIr (cab, 0, hB);
            float* ch[2] = { l.data() + i, r.data() + i };
            cab.process (ch, 2, (int) std::min<size_t> (100, s.size() - i));
        }
        const auto refA = naiveConvolve (s, hA), refB = naiveConvolve (s, hB);
        double worstStep = 0.0, worstRef = 0.0;
        for (size_t i = 1; i < s.size(); ++i) { worstStep = std::max (worstStep, (double) std::abs (l[i] - l[i - 1])); worstRef = std::max (worstRef, (double) std::abs (refA[i] - refA[i - 1])); }
        std::printf ("  IR swap: largest step %.3f (steady IR A has %.3f); error vs IR B after fade %.2e\n", worstStep, worstRef, maxDiff (l, refB, 30000));
        check (worstStep < 3.0 * worstRef + 0.05, "swap is click free");
        check (maxDiff (l, refB, 40000) < 1.0e-4, "after the fade it is IR B (history carried over)");
    }

    // Slot 2 alone, clearing, stereo IR, repeated swaps (bank recycling).
    {
        cab.prepare (sr, 512, 2);
        const auto h = randomIr (2000, 31);
        loadIr (cab, 1, h);
        CabSimParams p; p.blend = 1.0f; cab.setParams (p); cab.reset();
        check (maxDiff (runCab (cab, in), naiveConvolve (in, h), 2200) < 3.0e-5, "slot 2 alone works");

        for (int k = 0; k < 20; ++k)
        {
            loadIr (cab, 1, randomIr (500 + 100 * k, (unsigned) k));
            std::vector<float> chunk (5000, 0.1f);
            runCab (cab, chunk);
        }
        check (true, "twenty swaps in a row");
        cab.setImpulse (1, nullptr, 0, 0);
        std::vector<float> chunk (6000, 0.1f);
        const auto o = runCab (cab, chunk);
        check (finite (o), "clearing a slot is safe");

        // Stereo IR: sides differ.
        const auto hl = randomIr (1000, 41), hr = randomIr (1000, 42);
        const float* both[2] = { hl.data(), hr.data() };
        cab.prepare (sr, 512, 2); cab.setImpulse (0, both, 2, 1000); cab.setParams ({}); cab.reset();
        auto l = in, r = in; float* ch[2] = { l.data(), r.data() };
        for (size_t i = 0; i < in.size(); i += 64) { float* c2[2] = { ch[0] + i, ch[1] + i }; cab.process (c2, 2, (int) std::min<size_t> (64, in.size() - i)); }
        check (maxDiff (l, naiveConvolve (in, hl), 2200) < 3e-5 && maxDiff (r, naiveConvolve (in, hr), 2200) < 3e-5, "stereo IR: each side its own");
    }

    // A long IR at a high rate.
    {
        CabSim big; big.prepare (192000.0, 512, 2);
        const auto h = randomIr (150000, 77, 8.0f);
        loadIr (big, 0, h);
        std::vector<float> x (30000); for (auto& s : x) s = noise (rng);
        const auto out = runCab (big, x);
        check (finite (out), "192 kHz with a 0.8 s IR runs and stays finite");
    }
}

void testReverbControls()
{
    std::printf ("Reverb impulse controls\n");
    // Defaults must be the approved clip C reverb, sample for sample (sums taken from the build before the controls existed).
    {
        const auto v = amp::makeRoomImpulse (48000.0, 1);
        double a = 0, b = 0;
        for (size_t i = 0; i < v.size(); ++i) { a += v[i]; b += (double) v[i] * v[i] * (double) (i % 97 + 1); }
        check (v.size() == 58176 && std::abs (a - 2.0395174861e-05) < 1.0e-9 && std::abs (b - 4.8971520102e+01) < 1.0e-6, "defaults are the approved room, unchanged");
        const auto v2 = amp::makeRoomImpulse (48000.0, 1, 0.5f, 0.5f, 0.5f);
        check (v2 == v, "explicit 0.5 is the default");
    }

    auto info = [] (float decay, float size, float tone)
    {
        const auto v = amp::makeRoomImpulse (48000.0, 1, decay, size, tone);
        double total = 0.0;
        for (auto s : v) total += (double) s * s;
        size_t first = 0; float pk = 0.0f;
        for (auto s : v) pk = std::max (pk, std::abs (s));
        while (std::abs (v[first]) < 0.02f * pk) ++first;
        // Schroeder: time for the backward-integrated energy to fall 30 dB, doubled.
        double rest = total; size_t t30 = v.size();
        for (size_t i = 0; i < v.size(); ++i) { rest -= (double) v[i] * v[i]; if (rest < total * 1.0e-3) { t30 = i; break; } }
        const double rt = 2.0 * (double) (t30 - first) / 48000.0;
        double hi = 0.0;
        for (int k = 0; k < 2048; ++k) { const double m = bin (v, v.size() / 4, 8192, 2 * k + 1); if ((2 * k + 1) * 48000.0 / 8192.0 > 6000.0) hi += m * m; }
        return std::make_tuple (total, 1000.0 * (double) first / 48000.0, rt, hi, v.size());
    };

    const auto [e5, gap5, rt5, hi5, n5] = info (0.5f, 0.5f, 0.5f);
    const auto [e0, gap0, rt0, hi0, n0] = info (0.0f, 0.5f, 0.5f);
    const auto [e1, gap1, rt1, hi1, n1] = info (1.0f, 0.5f, 0.5f);
    std::printf ("  decay 0 / 0.5 / 1: reverb time %.2f / %.2f / %.2f s (about 0.225 / 0.9 / 3.6), %zu / %zu / %zu samples\n", rt0, rt5, rt1, n0, n5, n1);
    check (rt0 < rt5 * 0.4 && rt1 > rt5 * 2.5, "decay changes the reverb time");
    check (std::abs (e0 - 1.0) < 1e-3 && std::abs (e1 - 1.0) < 1e-3, "unit energy at every setting");

    const auto [es0, gs0, rs0, hs0, ns0] = info (0.5f, 0.0f, 0.5f);
    const auto [es1, gs1, rs1, hs1, ns1] = info (0.5f, 1.0f, 0.5f);
    std::printf ("  size 0 / 0.5 / 1: first sound at %.1f / %.1f / %.1f ms (about 3 / 12 / 48)\n", gs0, gap5, gs1);
    check (gs0 < gap5 && gs1 > gap5 * 2.0, "size moves the start of the reverb");

    const auto [et0, gt0, rt_0, ht0, nt0] = info (0.5f, 0.5f, 0.0f);
    const auto [et1, gt1, rt_1, ht1, nt1] = info (0.5f, 0.5f, 1.0f);
    std::printf ("  tone 0 / 0.5 / 1: energy above 6 kHz %.2e / %.2e / %.2e\n", ht0, hi5, ht1);
    check (ht1 > hi5 * 3.0 && ht0 < hi5 * 0.1, "tone moves the brightness");
    check (info (1.0f, 1.0f, 1.0f) == info (1.0f, 1.0f, 1.0f), "deterministic");
}

// ---------------------------------------------------------------------------------------------------
void testBandMeter()
{
    std::printf ("EqMeter\n");
    auto feed = [] (amp::fx::EqMeter& m, const std::vector<float>& x, size_t block = 256) {
        for (size_t i = 0; i < x.size(); i += block) { const float* p = x.data() + i; m.push (&p, 1, (int) std::min<size_t> (block, x.size() - i)); }
    };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        amp::fx::EqMeter m;
        m.prepare (rate, 512, 1);
        double worstCentre = 0.0, worstOct = 99.0, worstTwo = 99.0, top16 = 0.0;
        for (int b = 0; b < 10; ++b)
        {
            m.reset();
            float lv[10];
            const auto tone = sine (amp::fx::eqCentreHz[b], 0.25f, (int) (rate * 2.5), rate);
            const size_t cut = (size_t) (rate * 1.5);
            feed (m, std::vector<float> (tone.begin(), tone.begin() + (long) cut));
            m.take (lv);   // the first second and a half includes the filters starting up
            feed (m, std::vector<float> (tone.begin() + (long) cut, tone.end()));
            m.take (lv);
            if (b < 8) worstCentre = std::max (worstCentre, std::abs (20.0 * std::log10 ((double) lv[b] / 0.25)));
            else       top16 = std::max (top16, std::abs (20.0 * std::log10 ((double) lv[b] / 0.25)));   // 8 and 16 kHz have only 3 to 6 samples per cycle
            const auto down = [&] (int o) { return 20.0 * std::log10 (0.25 / std::max ((double) lv[o], 1e-9)); };
            if (b + 1 < 10) worstOct = std::min (worstOct, down (b + 1));
            if (b > 0)      worstOct = std::min (worstOct, down (b - 1));
            if (b + 2 < 10) worstTwo = std::min (worstTwo, down (b + 2));
            if (b > 1)      worstTwo = std::min (worstTwo, down (b - 2));
        }
        std::printf ("  %.0f Hz: own band within %.2f dB of the true peak, neighbours down >= %.1f dB, two bands away >= %.1f dB\n",
                     rate, worstCentre, worstOct, worstTwo);
        std::printf ("    8 and 16 kHz bands: sample peak is %.2f dB under the true peak (only a few samples per cycle)\n", top16);
        check (worstCentre < 0.5, "a sine at a band centre reads its own peak (bands up to 4 kHz)");
        check (top16 < 1.5, "8 and 16 kHz bands read within 1.5 dB");
        check (worstOct > 5.0, "the next band is at least 5 dB lower");
        check (worstTwo > 12.0, "two bands away is at least 12 dB lower");
    }

    // take() starts again from zero; peaks are kept between takes; silence reads zero
    {
        amp::fx::EqMeter m; m.prepare (48000.0, 512, 1);
        float lv[10];
        feed (m, sine (1000.0, 0.5f, 48000));
        m.take (lv);
        check (lv[5] > 0.49f && lv[5] < 0.51f, "1 kHz sine of 0.5 reads 0.5 in the 1 kHz band");
        feed (m, std::vector<float> (4800, 0.0f));
        m.take (lv);   // includes the filter ringing down
        feed (m, std::vector<float> (4800, 0.0f));
        m.take (lv);
        check (lv[5] < 0.005f, "a few milliseconds after the sound stops the band is quiet");
        feed (m, std::vector<float> (48000, 0.0f));
        m.take (lv);
        check (lv[5] < 1e-4f && lv[0] < 1e-4f, "silence reads zero");

        // a short burst between two takes is not lost
        std::vector<float> x (48000, 0.0f);
        for (int i = 20000; i < 21000; ++i) x[(size_t) i] = 0.4f * (float) std::sin (amp::twoPi * 2000.0 * i / 48000.0);
        feed (m, x);
        m.take (lv);
        check (lv[6] > 0.3f, "a burst inside one take interval shows up as its peak");
        m.take (lv);
        check (lv[6] == 0.0f, "and take() has reset it");
    }

    // stereo is averaged; identical channels read the same as mono
    {
        amp::fx::EqMeter a, b; a.prepare (48000.0, 512, 2); b.prepare (48000.0, 512, 2);
        const auto x = sine (250.0, 0.3f, 48000);
        const float* mono = x.data(); const float* both[2] = { x.data(), x.data() };
        a.push (&mono, 1, (int) x.size());
        b.push (both, 2, (int) x.size());
        float la[10], lb[10]; a.take (la); b.take (lb);
        check (la[3] == lb[3], "identical stereo reads the same as mono");
    }
}

// ---------------------------------------------------------------------------------------------------
/** A plucked-string-like signal: harmonics with the given amplitudes, decaying, plus optional noise. */
std::vector<float> pluck (double f, int n, double rate, const std::vector<double>& harmonics, double decaySeconds, double noise, unsigned seed = 7)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> g (0.0, 1.0);
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        double s = 0.0;
        for (size_t h = 0; h < harmonics.size(); ++h)
            s += harmonics[h] * std::sin (amp::twoPi * f * (double) (h + 1) * t + 0.4 * (double) h);
        v[(size_t) i] = (float) (0.2 * s * std::exp (-t / decaySeconds) + noise * g (rng));
    }
    return v;
}

struct TunerResult { bool valid; int note; float cents; float midiNote; float frequencyHz; };

TunerResult toResult (const amp::fx::TunerReading& r)
{
    return { r.valid, r.midiNote, r.cents, (float) r.midiNote + r.cents / 100.0f, r.frequencyHz };
}

TunerResult tuneOf (amp::fx::Tuner& t, const std::vector<float>& x, size_t block = 100)
{
    for (size_t i = 0; i < x.size(); i += block)
        t.push (x.data() + i, (int) std::min<size_t> (block, x.size() - i));
    return toResult (t.read());
}

void testTuner()
{
    std::printf ("Tuner\n");
    const double strings[] = { 82.4069, 110.0, 146.8324, 195.9977, 246.9417, 329.6276 };   // E A D G B E
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        amp::fx::Tuner t; t.prepare (rate, 512);
        double worstPure = 0.0, worstRich = 0.0, worstWeak = 0.0;
        bool names = true;

        for (double f : strings)
        {
            t.reset();
            auto r = tuneOf (t, sine (f, 0.3f, (int) (rate * 0.6), rate));
            const double ideal = 69.0 + 12.0 * std::log2 (f / 440.0);
            worstPure = std::max (worstPure, std::abs (100.0 * ((double) r.midiNote - ideal)) + (r.valid ? 0.0 : 999.0));

            t.reset();
            r = tuneOf (t, pluck (f, (int) (rate * 0.6), rate, { 1.0, 0.7, 0.5, 0.35, 0.25, 0.15 }, 0.5, 0.0), 37);
            worstRich = std::max (worstRich, std::abs (100.0 * ((double) r.midiNote - ideal)) + (r.valid ? 0.0 : 999.0));

            // low strings on a small speaker: the second harmonic is the loudest, the fundamental is weak
            t.reset();
            r = tuneOf (t, pluck (f, (int) (rate * 0.6), rate, { 0.3, 1.0, 0.8, 0.4, 0.2 }, 0.5, 0.0005), 211);
            worstWeak = std::max (worstWeak, std::abs (100.0 * ((double) r.midiNote - ideal)) + (r.valid ? 0.0 : 999.0));
            if (std::abs (r.cents) > 3.0f) names = false;
        }
        std::printf ("  %.0f Hz: open strings within %.2f cents (sine), %.2f (full pluck), %.2f (weak fundamental, a little noise)\n",
                     rate, worstPure, worstRich, worstWeak);
        check (worstPure < 1.0, "sine within 1 cent");
        check (worstRich < 1.0, "plucked tone within 1 cent");
        check (worstWeak < 2.0, "weak fundamental still reads the right octave, within 2 cents");
        check (names, "cents small for an in-tune note");
    }

    // every semitone from the lowest to the high strings, and note naming
    {
        amp::fx::Tuner t; t.prepare (48000.0, 512);
        double worst = 0.0; int bad = 0;
        for (int n = 28; n <= 76; ++n)      // E1 (41 Hz) .. E5 (659 Hz)
        {
            const double f = 440.0 * std::pow (2.0, (n - 69) / 12.0);
            t.reset();
            const auto r = tuneOf (t, pluck (f, 48000, 48000.0, { 1.0, 0.6, 0.4, 0.2 }, 0.6, 0.0), 128);
            if (! r.valid || r.note != n) { ++bad; continue; }
            worst = std::max (worst, (double) std::abs (r.cents));
        }
        std::printf ("  semitones E1..E5: %d wrong, worst %.2f cents\n", bad, worst);
        check (bad == 0, "every note from E1 to E5 is found and named right");
        check (worst < 1.5, "all within 1.5 cents");
        check (std::string (amp::fx::Tuner::noteName (40)) == "E" && amp::fx::Tuner::noteOctave (40) == 2, "note 40 is E2");
        check (std::string (amp::fx::Tuner::noteName (61)) == "C#" && amp::fx::Tuner::noteOctave (61) == 4, "note 61 is C#4");
        check (amp::fx::Tuner::noteOctave (23) == 0 && amp::fx::Tuner::noteOctave (11) == -1, "octave numbering");
    }

    // detune: sharp and flat read with the right sign and size
    {
        amp::fx::Tuner t; t.prepare (48000.0, 512);
        double worst = 0.0;
        for (double c : { -40.0, -23.0, -8.0, 0.0, 6.0, 19.0, 45.0 })
        {
            t.reset();
            const double f = 110.0 * std::pow (2.0, c / 1200.0);
            const auto r = tuneOf (t, pluck (f, 48000, 48000.0, { 1.0, 0.5, 0.3 }, 0.8, 0.0));
            worst = std::max (worst, std::abs ((double) r.cents - c) + (r.valid && r.note == 45 ? 0.0 : 999.0));
        }
        std::printf ("  A2 detuned -40..+45 cents: worst error %.2f cents\n", worst);
        check (worst < 1.5, "detune read within 1.5 cents, right sign");
    }

    // reference pitch
    {
        amp::fx::Tuner t; t.prepare (48000.0, 512); t.setReferenceHz (432.0f);
        const auto r = tuneOf (t, sine (432.0, 0.3f, 24000));
        check (r.valid && r.note == 69 && std::abs (r.cents) < 1.0f, "432 Hz reference: 432 Hz is A4 in tune");
    }

    // quiet, silence and noise are not a pitch
    {
        amp::fx::Tuner t; t.prepare (48000.0, 512);
        check (! tuneOf (t, std::vector<float> (24000, 0.0f)).valid, "silence is not a note");
        t.reset();
        check (! tuneOf (t, sine (110.0, 1.0e-4f, 24000)).valid, "a tone at -80 dBFS is below the gate");
        t.reset();
        std::mt19937 rng (3); std::normal_distribution<float> g (0.0f, 0.1f);
        std::vector<float> noise (48000); for (auto& s : noise) s = g (rng);
        int hits = 0, frames = 0;
        for (size_t i = 0; i < noise.size(); i += 256)
        {
            t.push (noise.data() + i, 256);
            ++frames; if (t.read().valid) ++hits;
        }
        std::printf ("  white noise: %d of %d readings valid\n", hits, frames);
        check (hits * 10 <= frames, "white noise is rarely read as a note");
    }

    // noise on a real note, and lock time
    {
        amp::fx::Tuner t; t.prepare (48000.0, 512);
        const auto r = tuneOf (t, pluck (82.41, 48000, 48000.0, { 1.0, 0.6, 0.3 }, 0.8, 0.02), 64);   // about 20 dB signal-to-noise
        std::printf ("  low E with noise: %.2f Hz, %.2f cents, (%.0f)\n", r.frequencyHz, r.cents, 0.0f);
        check (r.valid && r.note == 40 && std::abs (r.cents) < 3.0f, "low E in noise within 3 cents");

        t.reset();
        const auto x = pluck (82.41, 48000, 48000.0, { 1.0, 0.6, 0.3 }, 0.8, 0.0);
        size_t lockedAt = 0;
        for (size_t i = 0; i < x.size(); i += 64)
        {
            t.push (x.data() + i, 64);
            if (t.read().valid) { lockedAt = i; break; }
        }
        std::printf ("  low E locks %.0f ms after the pick\n", 1000.0 * (double) lockedAt / 48000.0);
        check (lockedAt > 0 && lockedAt < 14400, "locks within 300 ms");
    }

    // stereo input and odd block sizes give the same answer as mono
    {
        amp::fx::Tuner a, b; a.prepare (48000.0, 512); b.prepare (48000.0, 512);
        const auto x = pluck (196.0, 24000, 48000.0, { 1.0, 0.5 }, 0.5, 0.0);
        const auto ra = tuneOf (a, x, 100), rb = tuneOf (b, x, 333);
        check (ra.frequencyHz == rb.frequencyHz && ra.valid, "block size does not change the reading");
    }
}

// ---------------------------------------------------------------------------------------------------
struct MetT
{
    amp::fx::Metronome m; amp::fx::MetronomeParams p;
    void prepare (double rate, int block) { m.prepare (rate, block, 2); }
    void setTempo (float v) { p.bpm = v; } void setBeatsPerBar (int v) { p.beatsPerBar = v; } void setLevel (float v) { p.level = v; }
    void start() { p.running = true; } void stop() { p.running = false; } bool isRunning() const { return p.running; }
    int getCurrentBeat() const { return m.getBeat(); }
    void process (float* const* ch, int n, int len) { m.setParams (p); m.process (ch, n, len); }
    void trainer (float step, int every, float top) { p.trainer = true; p.stepBpm = step; p.everyBars = every; p.topBpm = top; }
};

void testMetronome()
{
    std::printf ("Metronome\n");
    auto render = [] (MetT& m, int total, int block) {
        std::vector<float> l ((size_t) total, 0.0f), r ((size_t) total, 0.0f);
        for (int i = 0; i < total; i += block)
        {
            float* ch[2] = { l.data() + i, r.data() + i };
            m.process (ch, 2, std::min (block, total - i));
        }
        return std::make_pair (l, r);
    };
    auto onsets = [] (const std::vector<float>& v) {
        std::vector<int> o; int quiet = 1000000;
        for (size_t i = 0; i < v.size(); ++i)
        {
            if (std::abs (v[i]) > 1.0e-6f) { if (quiet > 2000) o.push_back ((int) i - 1); quiet = 0; }
            else ++quiet;
        }
        return o;
    };

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (float bpm : { 40.0f, 100.0f, 120.0f, 133.0f, 207.0f })
        {
            MetT m; m.prepare (rate, 512); m.setTempo (bpm); m.start();
            const int total = (int) (rate * 60.0);
            const auto out = render (m, total, 477);
            const auto o = onsets (out.first);
            const double spb = 60.0 * rate / (double) bpm;
            double worst = 0.0;
            for (size_t k = 0; k < o.size(); ++k)
                worst = std::max (worst, std::abs ((double) o[k] - std::ceil ((double) k * spb)));
            const bool countOk = (int) o.size() == (int) std::ceil ((double) total / spb);
            if (rate == 48000.0)
                std::printf ("  %.0f Hz, %.0f bpm: %zu clicks in a minute, worst position error %.0f samples\n", rate, bpm, o.size(), worst);
            check (worst <= 1.0 && countOk, "clicks land on the beat, no drift over a minute");
            check (out.first == out.second, "same click on both channels");
        }

    // accent, bar length, level, no pop, adds to existing audio
    {
        MetT m; m.prepare (48000.0, 512); m.setTempo (120.0f); m.setBeatsPerBar (3); m.setLevel (0.5f); m.start();
        const auto out = render (m, 48000 * 4, 256).first;
        const auto o = onsets (out);
        auto peakAt = [&] (int at) { float p = 0; for (int i = at; i < at + 1500; ++i) p = std::max (p, std::abs (out[(size_t) i])); return p; };
        check (o.size() == 8, "eight clicks in four seconds at 120 bpm");
        check (peakAt (o[0]) > peakAt (o[1]) * 1.4f && std::abs (peakAt (o[3]) - peakAt (o[0])) < 1e-4f && std::abs (peakAt (o[2]) - peakAt (o[1])) < 1e-4f, "first beat of each 3-beat bar is accented");
        std::printf ("  accent peak %.3f, other beats %.3f\n", peakAt (o[0]), peakAt (o[1]));
        check (peakAt (o[0]) <= 0.21f && peakAt (o[0]) > 0.1f, "default level is moderate");
        float jump = 0; for (size_t i = 1; i < out.size(); ++i) jump = std::max (jump, std::abs (out[i] - out[i - 1]));
        check (jump < 0.12f, "no pop at the start of a click");
        check (out[(size_t) o[0]] == 0.0f, "starts from zero");

        MetT q; q.prepare (48000.0, 512); q.setLevel (1.0f); q.start();
        float peak = 0; for (float s : render (q, 48000, 512).first) peak = std::max (peak, std::abs (s));
        check (peak <= 0.81f && peak > 0.5f, "full level peaks below 0.81");
        MetT z; z.prepare (48000.0, 512); z.setLevel (0.0f); z.start();
        check (onsets (render (z, 48000, 512).first).empty(), "level 0 is silent");

        MetT a; a.prepare (48000.0, 512); a.start();
        std::vector<float> buf (4800, 0.25f); float* ch = buf.data(); a.process (&ch, 1, 4800);
        check (buf[0] == 0.25f && std::abs (buf[10] - 0.25f) > 1e-4f, "adds to the audio that is there");
    }

    // start, stop, restart; idle costs nothing
    {
        MetT m; m.prepare (48000.0, 512); m.setTempo (120.0f);
        check (onsets (render (m, 48000, 512).first).empty() && ! m.isRunning() && m.getCurrentBeat() == 0, "silent until started");
        m.start();
        render (m, 30000, 512);
        const unsigned count = 0;
        (void) count;
        check (m.getCurrentBeat() == 2, "the beat light shows beat 2 after 0.625 s at 120 bpm (clicks at 0 and 0.5 s)");
        m.stop();
        const auto tail = render (m, 48000, 512).first;
        check (onsets (tail).empty() || onsets (tail)[0] < 100, "stop lets the current click finish and starts no more");
        float late = 0; for (size_t i = 6000; i < tail.size(); ++i) late = std::max (late, std::abs (tail[i]));
        check (late == 0.0f, "nothing after the click has rung out");
        m.start();
        const auto again = render (m, 48000, 512).first;
        check (! onsets (again).empty() && onsets (again)[0] == 0 && m.getCurrentBeat() == 2, "restarts on a downbeat at the first sample");
    }

    // tempo change takes effect from the next beat; out of range is clamped
    {
        MetT m; m.prepare (48000.0, 512); m.setTempo (60.0f); m.start();
        auto first = render (m, 24000, 512).first;
        m.setTempo (240.0f);
        auto rest = render (m, 48000, 512).first;
        first.insert (first.end(), rest.begin(), rest.end());
        const auto o = onsets (first);
        // beat 0 at 0; beat 1 was scheduled at the old tempo (48000); then 12000 apart
        std::printf ("  tempo change 60 -> 240 bpm at 0.5 s: clicks at"); for (int v : o) std::printf (" %d", v); std::printf ("\n");
        check (o.size() >= 3 && o[1] == 48000 && std::abs ((o[2] - o[1]) - 12000) <= 1, "a tempo change applies from the next beat");
        MetT c; c.prepare (48000.0, 512); c.setTempo (5000.0f); c.start();
        const auto fast = onsets (render (c, 48000, 512).first);
        check (fast.size() == 5, "tempo limited to 300 bpm");
    }

    // Speed trainer: bar k plays at min (top, start + step * (k / every)); the speed changes only on a downbeat, no drift, any block size.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 1, 64, 477, 4096 })
        {
            const float start = 100.0f, step = 7.0f, top = 128.0f;
            const int every = 2, beats = 4, bars = 14;
            MetT m; m.prepare (rate, block); m.setTempo (start); m.setBeatsPerBar (beats); m.trainer (step, every, top); m.start();

            // The exact schedule: each click lands where the running sum of the beat lengths puts it.
            std::vector<double> want; double t = 0.0; std::vector<int> barOf;
            for (int bar = 0; bar < bars; ++bar)
            {
                const double bpm = std::min ((double) top, (double) start + (double) step * (double) (bar / every));
                for (int b = 0; b < beats; ++b) { want.push_back (t); barOf.push_back (bar); t += 60.0 * rate / bpm; }
            }
            const int total = (int) std::ceil (want.back()) + 1000;
            const auto o = onsets (render (m, total, block).first);
            double worst = 0.0;
            for (size_t k = 0; k < o.size() && k < want.size(); ++k)
                worst = std::max (worst, std::abs ((double) o[k] - std::ceil (want[k])));
            if (rate == 48000.0 && block == 64)
            {
                std::printf ("  trainer %.0f +%.0f every %d bars to %.0f, %.0f Hz: %zu clicks, worst position error %.1f samples; tempo per bar", (double) start, (double) step, every, (double) top, rate, o.size(), worst);
                for (int bar = 0; bar < 8; ++bar) std::printf (" %.1f", 60.0 * rate / ((double) o[(size_t) bar * 4 + 1] - (double) o[(size_t) bar * 4]));
                std::printf ("\n");
            }
            check (o.size() == want.size() && worst <= 1.5, "the trainer's clicks land where the stepped tempo puts them (no drift)");
        }

    {
        // Gets to the top and stays; a starting tempo at or above the top never slows down; the step is capped by the range.
        MetT m; m.prepare (48000.0, 256); m.setTempo (150.0f); m.setBeatsPerBar (1); m.trainer (20.0f, 1, 120.0f); m.start();
        const auto o = onsets (render (m, 48000 * 6, 256).first);
        bool even = true; for (size_t k = 2; k < o.size(); ++k) even = even && std::abs ((o[k] - o[k - 1]) - (o[1] - o[0])) <= 1;
        check (o.size() == 15 && even, "a start above the top just stays at the start tempo");

        MetT u; u.prepare (48000.0, 256); u.setTempo (60.0f); u.setBeatsPerBar (1); u.trainer (20.0f, 1, 300.0f); u.start();
        const auto fast = onsets (render (u, 48000 * 10, 256).first);
        const int last = fast.back() - fast[fast.size() - 2];
        check (std::abs (last - (int) std::lround (48000.0 * 60.0 / 240.0)) <= 1 || std::abs (last - (int) std::lround (48000.0 * 60.0 / 300.0)) <= 1, "it climbs towards the top");

        // With the trainer off nothing changed: same clicks as a plain metronome.
        MetT a; a.prepare (48000.0, 477); a.setTempo (133.0f); a.start();
        MetT b; b.prepare (48000.0, 477); b.setTempo (133.0f); b.p.stepBpm = 15.0f; b.p.everyBars = 1; b.p.topBpm = 250.0f; b.start();
        check (render (a, 48000 * 5, 477).first == render (b, 48000 * 5, 477).first, "with the trainer off the click is exactly the plain metronome's");

        // The light and the readout: bar counts from 1, tempo shows, both return to 0 on stop.
        MetT r; r.prepare (48000.0, 256); r.setTempo (120.0f); r.setBeatsPerBar (4); r.trainer (10.0f, 1, 200.0f); r.start();
        render (r, 48000 * 2 + 100, 256);   // clicks at 0, .5, 1, 1.5, 2: five clicks, the fifth is the first of bar 2
        check (r.m.getTrainerBar() == 2 && std::abs (r.m.getCurrentBpm() - 130.0f) < 0.01f, "the readout reports bar 2 at 130 bpm");
        r.stop(); render (r, 100, 256);
        check (r.m.getTrainerBar() == 0 && r.m.getCurrentBpm() == 0.0f, "and both clear when it stops");

        // Stop and start again: back to the starting tempo and bar 1.
        r.start();
        render (r, 100, 256);
        check (r.m.getTrainerBar() == 1 && std::abs (r.m.getCurrentBpm() - 120.0f) < 0.01f, "starting again begins at the starting tempo");

        // Switching the trainer on mid-run starts the count from there; off, the plain tempo returns at the next beat.
        MetT s; s.prepare (48000.0, 256); s.setTempo (120.0f); s.setBeatsPerBar (4); s.start();
        render (s, 48000 * 3, 256);
        s.trainer (30.0f, 1, 240.0f);
        render (s, 48000 * 7 / 2, 256);   // the next downbeats are at 4 s (bar 1) and 6 s (bar 2, 150 bpm); this ends at 6.5 s
        check (s.m.getTrainerBar() >= 2 && s.m.getCurrentBpm() > 120.0f, "switching it on mid-run starts climbing");
        s.p.trainer = false;
        render (s, 48000 * 3, 256);
        check (s.m.getTrainerBar() == 0 && std::abs (s.m.getCurrentBpm() - 120.0f) < 0.01f, "switching it off returns to the plain tempo");

        // Extreme settings stay finite and in range.
        MetT x; x.prepare (96000.0, 64); x.setTempo (-5.0f); x.trainer (1.0e9f, -3, -1.0f); x.start();
        const auto xo = render (x, 96000 * 5, 64).first;
        bool fin = true; for (float v : xo) fin = fin && std::isfinite (v) && std::abs (v) < 1.0f;
        check (fin && x.m.getCurrentBpm() >= 30.0f && x.m.getCurrentBpm() <= 300.0f, "extreme trainer settings stay finite and in range");
    }

    // Subdivisions: quieter clicks fall exactly 1/n of a beat apart, at any rate and block size; the beats keep their own level.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 1, 64, 477 })
            for (int subs : { 2, 3, 4 })
            {
                const float bpm = 100.0f;
                MetT m; m.prepare (rate, block); m.setTempo (bpm); m.setBeatsPerBar (4); m.p.subdivision = subs; m.start();
                const double tick = 60.0 * rate / (double) bpm / (double) subs;
                const int clicks = 4 * 4 * subs;                       // four bars
                const int total = (int) std::ceil ((double) (clicks - 1) * tick) + 2000;
                const auto out = render (m, total, block).first;
                const auto o = onsets (out);
                double worst = 0.0;
                for (size_t k = 0; k < o.size(); ++k)
                    worst = std::max (worst, std::abs ((double) o[k] - std::ceil ((double) k * tick)));
                auto peakAt = [&] (int at) { float pk = 0; for (int i = at; i < std::min (total, at + 1500); ++i) pk = std::max (pk, std::abs (out[(size_t) i])); return pk; };
                const float beatPk = peakAt (o[1 * subs]), subPk = peakAt (o[1]), accentPk = peakAt (o[0]);
                if (rate == 48000.0 && block == 64)
                    std::printf ("  %d to the beat at 48000 Hz: %zu clicks, worst position error %.1f samples, sub click %.2f of a beat click\n", subs, o.size(), worst, (double) (subPk / beatPk));
                check ((int) o.size() == clicks && worst <= 1.5, "subdivision clicks land exactly 1/n of a beat apart (no drift)");
                check (subPk < beatPk * 0.6f && subPk > beatPk * 0.2f && accentPk > beatPk * 1.4f, "between-beat clicks are quieter than the beats, which keep their accent");
            }

    {
        // Off is the plain metronome, bit for bit, and a tempo change waits for the next beat (the beat in flight keeps its spacing).
        MetT a; a.prepare (48000.0, 477); a.setTempo (133.0f); a.start();
        MetT b; b.prepare (48000.0, 477); b.setTempo (133.0f); b.p.subdivision = 1; b.p.dropout = false; b.p.playBars = 3; b.p.silentBars = 5; b.start();
        check (render (a, 48000 * 5, 477).first == render (b, 48000 * 5, 477).first, "subdivision off and silent bars off leave the click exactly the plain metronome's");

        MetT t; t.prepare (48000.0, 256); t.setTempo (60.0f); t.setBeatsPerBar (4); t.p.subdivision = 2; t.start();
        auto first = render (t, 48000 / 4, 256).first;   // 0.25 s in: the beat at 0, the sub click at 0.5 s is still to come
        t.setTempo (120.0f);
        auto second = render (t, 48000 * 2, 256).first;
        first.insert (first.end(), second.begin(), second.end());
        const auto o = onsets (first);
        check (o.size() >= 4 && std::abs (o[1] - 24000) <= 1 && std::abs (o[2] - 48000) <= 1 && std::abs (o[3] - 60000) <= 1,
               "a tempo change mid-beat keeps the beat in flight (sub click at 0.5 s, next beat at 1 s) and speeds up from the next beat");
    }

    // Silent bars: play N bars, leave M out, again. The beats are still counted, only the sound is left out.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 1, 64, 477, 4096 })
            for (int subs : { 1, 2 })
            {
                const float bpm = 100.0f;
                const int play = 2, silent = 1, bars = 9, beats = 4;
                MetT m; m.prepare (rate, block); m.setTempo (bpm); m.setBeatsPerBar (beats); m.p.subdivision = subs;
                m.p.dropout = true; m.p.playBars = play; m.p.silentBars = silent; m.start();
                const double spb = 60.0 * rate / (double) bpm, tick = spb / (double) subs, barLen = spb * beats;
                const int total = (int) std::floor (barLen * bars);   // ends with a silent bar, so the next downbeat is not in it
                const auto out = render (m, total, block).first;
                const auto o = onsets (out);

                std::vector<double> want;
                for (int bar = 0; bar < bars; ++bar)
                    if (bar % (play + silent) < play)
                        for (int k = 0; k < beats * subs; ++k)
                            want.push_back ((double) bar * barLen + (double) k * tick);
                double worst = 0.0;
                for (size_t k = 0; k < o.size() && k < want.size(); ++k)
                    worst = std::max (worst, std::abs ((double) o[k] - std::ceil (want[k])));
                check (o.size() == want.size() && worst <= 1.5, "silent bars: the clicks of the bars that play land on the grid, none in the others");

                // Exactly nothing in the middle of a silent bar (the tail of the last click is over by then).
                bool quiet = true;
                for (int bar = play; bar < bars; bar += play + silent)
                    for (int i = (int) (barLen * bar + 0.2 * rate); i < (int) (barLen * (bar + silent)) - 5; ++i)
                        quiet = quiet && out[(size_t) i] == 0.0f;
                check (quiet, "a silent bar is exactly silent");
            }

    {
        // The readout: where in the cycle the bar sounding now is; the lights are dark in a silent bar; all clear when off or stopped.
        const double rate = 48000.0, barLen = 4.0 * 60.0 * rate / 120.0;   // 2 s
        MetT m; m.prepare (rate, 256); m.setTempo (120.0f); m.setBeatsPerBar (4); m.p.dropout = true; m.p.playBars = 2; m.p.silentBars = 2; m.start();
        auto at = [&] (double bars, int& pos, int& beatNow) { MetT& mm = m; (void) mm; pos = m.m.getDropoutPosition(); beatNow = m.getCurrentBeat(); (void) bars; };
        int pos = 0, b = 0;
        render (m, (int) (barLen * 0.5), 256); at (0.5, pos, b);
        check (pos == 1 && b == 2, "bar 1 of the cycle, the lights on (the second beat is the last to have sounded)");
        render (m, (int) barLen, 256); at (1.5, pos, b);
        check (pos == 2 && b >= 1, "bar 2 of the cycle");
        render (m, (int) barLen, 256); at (2.5, pos, b);
        check (pos == 3 && b == 0, "bar 3: silent, the lights are dark");
        render (m, (int) barLen, 256); at (3.5, pos, b);
        check (pos == 4 && b == 0, "bar 4: silent");
        render (m, (int) barLen, 256); at (4.5, pos, b);
        check (pos == 1 && b >= 1, "back to bar 1 of the cycle, lights on");
        m.stop(); render (m, 100, 256); at (0, pos, b);
        check (pos == 0 && b == 0, "stopping clears it");

        // Switching it off in the middle of a silent bar brings the click back at once (at the next beat).
        MetT s; s.prepare (rate, 256); s.setTempo (120.0f); s.setBeatsPerBar (4); s.p.dropout = true; s.p.playBars = 1; s.p.silentBars = 3; s.start();
        render (s, (int) (barLen * 1.2), 256);                  // into the first silent bar
        s.p.dropout = false;
        const auto out = render (s, (int) (barLen * 0.6), 256).first;   // 0.7 s on: beats at 2.5 s and 3.0 s are in here? 1.2 bars = 2.4 s, so 2.5 s is next
        check (! onsets (out).empty() && onsets (out)[0] < (int) (0.2 * rate), "switching silent bars off mid-bar brings the click back at the next beat");

        // Switching it on mid-run: the bar already sounding finishes, then the cycle starts with its play bars.
        MetT n; n.prepare (rate, 256); n.setTempo (120.0f); n.setBeatsPerBar (4); n.start();
        render (n, (int) (barLen * 0.5), 256);
        n.p.dropout = true; n.p.playBars = 1; n.p.silentBars = 1;
        const auto outN = render (n, (int) (barLen * 2.45), 256).first;   // from 1 s to 5.9 s: the rest of bar 1 (2 clicks), bar 2 plays (4), bar 3 is silent
        const auto oN = onsets (outN);
        check (oN.size() == 2 + 4 && oN.back() < (int) (barLen * 2.0), "switching it on mid-run lets the bar finish, then plays one and drops one");
    }

    {
        // With the trainer: the bars count the same whether heard or not, so a click that returns is at the stepped tempo.
        const double rate = 48000.0;
        MetT m; m.prepare (rate, 64); m.setTempo (100.0f); m.setBeatsPerBar (4); m.trainer (10.0f, 1, 300.0f);
        m.p.dropout = true; m.p.playBars = 1; m.p.silentBars = 1; m.start();
        std::vector<double> want; double t = 0.0;
        for (int bar = 0; bar < 8; ++bar)
        {
            const double bpm = 100.0 + 10.0 * (double) bar;
            for (int b = 0; b < 4; ++b) { if (bar % 2 == 0) want.push_back (t); t += 60.0 * rate / bpm; }
        }
        const auto o = onsets (render (m, (int) t, 64).first);
        double worst = 0.0;
        for (size_t k = 0; k < o.size() && k < want.size(); ++k) worst = std::max (worst, std::abs ((double) o[k] - std::ceil (want[k])));
        std::printf ("  trainer + silent bars: %zu clicks of %zu, worst error %.1f\n", o.size(), want.size(), worst);
        check (o.size() == want.size() && worst <= 1.5, "silent bars with the speed trainer: audible bars are at the stepped tempo");

        // Extreme settings stay finite and bounded.
        MetT x; x.prepare (96000.0, 64); x.setTempo (300.0f); x.setBeatsPerBar (12); x.p.subdivision = 99; x.p.dropout = true; x.p.playBars = -4; x.p.silentBars = 1000000;
        x.start();
        const auto xo = render (x, 96000 * 4, 64).first;
        bool fin = true; for (float v : xo) fin = fin && std::isfinite (v) && std::abs (v) < 1.0f;
        check (fin, "extreme subdivision and silent-bar settings stay finite and in range");
    }
}
} // namespace

//==============================================================================
// Gate
std::vector<float> noiseAt (double db, int n, unsigned seed = 7)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const float a = (float) std::pow (10.0, db / 20.0) * 1.7320508f;   // uniform noise: rms = a / sqrt (3)
    std::vector<float> v ((size_t) n);
    for (auto& x : v) x = a * u (rng);
    return v;
}

std::vector<float> runBlocks (amp::fx::Gate& g, std::vector<float> v, int block)
{
    for (size_t i = 0; i < v.size(); i += (size_t) block)
    {
        float* p = v.data() + i;
        g.process (&p, 1, (int) std::min<size_t> ((size_t) block, v.size() - i));
    }
    return v;
}

void testGate()
{
    std::printf ("\nGate\n");
    using amp::fx::Gate;
    using amp::fx::GateParams;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  at %.0f Hz\n", rate);
        const int sec = (int) rate;
        Gate g;
        g.prepare (rate, 64, 2);
        GateParams p;   // the defaults: opens at about -59 dBFS, 130 ms release, 60 dB deep
        g.setParams (p);
        g.reset();

        // Open, a loud note passes untouched (a +20 dB input too).
        for (float amplitude : { 0.5f, 10.0f })
        {
            g.reset();
            const auto in = sine (440.0, amplitude, sec / 2, rate);
            const auto out = runBlocks (g, in, 64);
            double worst = 0.0;
            for (size_t i = 0; i < in.size(); ++i) worst = std::max (worst, (double) std::abs (out[i] - in[i]));
            std::printf ("    loud note (%.1f): largest change %.2e\n", amplitude, worst);
            check (worst < 1.0e-6, "an open gate passes a loud note unchanged");
        }

        // Noise under the threshold is taken down by the depth once it has settled; a note over it is not touched.
        {
            g.reset();
            const auto in = noiseAt (-78.0, sec * 2);
            const auto out = runBlocks (g, in, 64);
            const double before = rmsDb (in, (size_t) sec, (size_t) sec * 2), after = rmsDb (out, (size_t) sec, (size_t) sec * 2);
            std::printf ("    -78 dB hiss (peaks near -73): %.1f dB in, %.1f dB out (%.1f dB down)\n", before, after, before - after);
            check (before - after > 55.0, "hiss under the threshold is taken down by about the depth");
            check (! g.isOpen(), "the gate is shut on hiss");
        }

        // The attack: a note that starts after a gated silence keeps its first milliseconds.
        {
            g.reset();
            auto in = noiseAt (-80.0, sec);
            const size_t start = (size_t) sec * 3 / 4;
            const auto note = sine (330.0, 0.3f, (int) (rate * 0.2), rate);
            for (size_t i = 0; i < note.size(); ++i) in[start + i] += note[i];
            const auto out = runBlocks (g, in, 64);
            const size_t ms = (size_t) (rate * 0.001);
            double peakIn = 0.0, peakOut = 0.0, firstIn = 0.0, firstOut = 0.0;
            for (size_t i = start; i < start + 5 * ms; ++i) { peakIn = std::max (peakIn, (double) std::abs (in[i])); peakOut = std::max (peakOut, (double) std::abs (out[i])); }
            for (size_t i = start; i < start + 2 * ms; ++i) { firstIn += (double) in[i] * in[i]; firstOut += (double) out[i] * out[i]; }
            std::printf ("    pick: first 5 ms peak %.3f in, %.3f out; first 2 ms energy %.2f dB of the input\n", peakIn, peakOut, 10.0 * std::log10 (firstOut / firstIn));
            check (peakOut > 0.9 * peakIn, "the pick's first 5 ms keep their peak");
            check (10.0 * std::log10 (firstOut / firstIn) > -3.0, "the first 2 ms lose less than 3 dB of energy");
        }

        // The release: a quiet tone left after a loud note falls at 60 dB per release time. Depth at its maximum so there is room to measure.
        {
            GateParams q;
            q.depth = 1.0f;
            q.release = 0.5f;   // 30 ms * 40^0.5 = 190 ms for 60 dB
            g.setParams (q);
            g.reset();
            auto in = sine (440.0, 0.5f, sec / 5, rate);
            const auto tone = sine (440.0, 0.0004f, sec * 2, rate);   // -68 dBFS: under the 6 dB of hysteresis below the threshold
            in.insert (in.end(), tone.begin(), tone.end());
            const auto out = runBlocks (g, in, 64);
            const size_t base = (size_t) sec / 5;
            const auto level = [&] (double t) { double e = 0.0; const size_t a = base + (size_t) (t * rate), n = (size_t) (rate * 0.02);
                                                for (size_t i = a; i < a + n; ++i) e += (double) out[i] * out[i] / ((double) tone[i - base] * tone[i - base] + 1.0e-30);
                                                return 10.0 * std::log10 (e / (double) n); };
            // The gain (the output over the input, in dB) every 5 ms; the times it crosses -10 dB and -50 dB give the slope.
            double t10 = -1.0, t50 = -1.0, prev = 0.0;
            bool steady = true;
            for (double t = 0.0; t < 1.0; t += 0.005)
            {
                const double gdb = level (t);
                if (t10 < 0.0 && gdb < -10.0) t10 = t;
                if (t50 < 0.0 && gdb < -50.0) t50 = t;
                if (t10 >= 0.0 && gdb > prev + 0.5) steady = false;   // never comes back up while it fades
                prev = gdb;
            }
            const double slope = 40.0 / (t50 - t10);   // dB per second
            std::printf ("    release: -10 dB at %.3f s, -50 dB at %.3f s: %.0f dB/s (wanted %.0f)\n", t10, t50, slope, 60.0 / 0.19);
            check (t10 > 0.0 && t50 > t10, "the gain falls once the gate has shut");
            check (steady, "the gain only falls during the release");
            check (std::abs (slope - 60.0 / 0.19) < 0.15 * (60.0 / 0.19), "60 dB takes the release time, within 15%");
            g.setParams (p);
        }

        // A note hovering around the threshold does not flutter.
        {
            g.reset();
            const double openDb = -100.0 + 100.0 * p.threshold;
            std::vector<float> in ((size_t) sec * 2);
            for (size_t i = 0; i < in.size(); ++i)
            {
                const double swing = std::sin (amp::twoPi * 5.0 * (double) i / rate) * 3.0;   // +-3 dB, 5 times a second
                in[i] = (float) (std::pow (10.0, (openDb - 6.0 + 1.5 + swing) / 20.0) * std::sin (amp::twoPi * 200.0 * (double) i / rate));
            }
            int flips = 0;
            bool last = true;
            for (size_t i = 0; i < in.size(); ++i)
            {
                float v = in[i], * pv = &v;
                g.process (&pv, 1, 1);
                if (g.isOpen() != last) { ++flips; last = g.isOpen(); }
            }
            std::printf ("    hovering at the threshold: %d change(s) in 2 s\n", flips);
            check (flips <= 1, "a note hovering between the two thresholds closes the gate once at most, it does not flutter");
        }

        // Stereo: the loud side holds both open.
        {
            g.reset();
            const auto left = sine (440.0, 0.5f, sec / 4, rate);
            const auto right = noiseAt (-75.0, sec / 4);
            std::vector<float> l = left, r = right;
            for (size_t i = 0; i < l.size(); i += 64)
            {
                float* ch[2] = { l.data() + i, r.data() + i };
                g.process (ch, 2, (int) std::min<size_t> (64, l.size() - i));
            }
            check (r == right, "the two channels share one gain (the loud side holds the quiet one open)");
        }

        // The block size makes no difference to what comes out.
        {
            auto in = noiseAt (-72.0, sec);
            const auto burst = sine (196.0, 0.4f, sec / 3, rate);
            for (size_t i = 0; i < burst.size(); ++i) in[sec / 3 + i] += burst[i];
            g.reset();
            const auto a = runBlocks (g, in, 64);
            g.reset();
            const auto b = runBlocks (g, in, 997);
            g.reset();
            const auto c = runBlocks (g, in, 1);
            check (a == b && a == c, "the result does not depend on the block size");
        }

        // Switching on in the middle of a note does not mute it, and the meter reads the input.
        {
            g.reset();
            auto in = sine (440.0, 0.25f, 480, rate);
            const auto out = runBlocks (g, in, 480);
            check (out == in, "right after reset the gate is open");
            check (std::abs (g.getInputDb() - 20.0f * std::log10 (0.25f)) < 0.1f, "the meter reads the loudest input sample");
            check (g.getGainDb() > -0.01f, "the gain meter reads 0 dB when open");
        }
    }

    // Silence, extreme settings and a long silence give no NaN or denormals.
    {
        Gate g;
        g.prepare (48000.0, 64, 1);
        bool finite = true;
        std::mt19937 rng (3);
        std::uniform_int_distribution<int> pick (0, 1);

        for (int round = 0; round < 40; ++round)
        {
            GateParams q { (float) pick (rng), (float) pick (rng), (float) pick (rng) };
            g.setParams (q);
            std::vector<float> v (4800, 0.0f);

            if (round % 3 == 1) v = sine (110.0, 8.0f, 4800);
            if (round % 3 == 2) v = noiseAt (-110.0, 4800);

            v = runBlocks (g, v, 64);

            for (float x : v)
                finite = finite && std::isfinite (x) && std::abs (x) < 100.0f;
        }

        check (finite, "extreme settings, silence and loud input stay finite");
        g.setParams (GateParams {});
        std::vector<float> zeros (48000, 0.0f);
        zeros = runBlocks (g, zeros, 64);
        bool allZero = true;
        for (float x : zeros) allZero = allZero && x == 0.0f;
        check (allZero, "silence in gives exact silence out");
    }
}

//==============================================================================
// Tremolo
template <class E> std::vector<float> runInBlocks (E& e, std::vector<float> v, int block)
{
    for (size_t i = 0; i < v.size(); i += (size_t) block)
    {
        float* p = v.data() + i;
        e.process (&p, 1, (int) std::min<size_t> ((size_t) block, v.size() - i));
    }
    return v;
}

void testTremolo()
{
    std::printf ("\nTremolo\n");
    using amp::fx::Tremolo;
    using amp::fx::TremoloParams;

    // The wave itself: full at phase 0.5 and nothing at phase 0 for every shape; a sine, a triangle exactly at 0.5, a square at 1.
    {
        bool ends = true;
        for (float shape : { 0.0f, 0.2f, 0.5f, 0.8f, 1.0f })
            ends = ends && amp::fx::tremoloWave (0.0f, shape) < 1.0e-5f && amp::fx::tremoloWave (0.5f, shape) > 0.99999f;
        check (ends, "every shape is at the bottom at phase 0 and at the top at phase 0.5");
        check (std::abs (amp::fx::tremoloWave (0.25f, 0.0f) - 0.5f) < 1.0e-5f && std::abs (amp::fx::tremoloWave (0.125f, 0.5f) - 0.25f) < 1.0e-6f,
               "shape 0 is a sine and shape 0.5 a straight-line triangle");

        const auto nearEnds = [] (float shape)
        {
            int n = 0;
            for (int i = 0; i < 1000; ++i) { const float w = amp::fx::tremoloWave ((float) i / 1000.0f, shape); n += (w > 0.95f || w < 0.05f); }
            return n / 1000.0;
        };
        std::printf("      time within 5%% of the top or bottom: sine %.0f%%, triangle %.0f%%, square %.0f%%\n", 100 * nearEnds (0.0f), 100 * nearEnds (0.5f), 100 * nearEnds (1.0f));
        check (nearEnds (1.0f) > 0.8 && nearEnds (0.0f) < 0.35 && nearEnds (0.5f) < 0.2, "the square sits at its two levels most of the time, the sine and triangle do not");
    }

    check (std::abs (amp::fx::tremoloSyncHz (120.0, 3) - 4.0) < 1.0e-9 && std::abs (amp::fx::tremoloSyncHz (100.0, 1) - 100.0 / 60.0) < 1.0e-9
               && std::abs (amp::fx::tremoloSyncHz (90.0, 4) - 4.5) < 1.0e-9 && std::abs (amp::fx::tremoloSyncHz (60.0, 0) - 0.5) < 1.0e-9,
           "tempo mode: 1/8 at 120 BPM is 4 Hz, 1/4 at 100 is 1.67 Hz, 1/8 triplet at 90 is 4.5 Hz, 1/2 at 60 is 0.5 Hz");
    check (std::abs (amp::fx::tremoloRateHz (0.0f) - 0.4f) < 1.0e-5f && std::abs (amp::fx::tremoloRateHz (1.0f) - 14.0f) < 1.0e-3f, "the Rate knob runs 0.4 Hz to 14 Hz");

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  at %.0f Hz\n", rate);
        const int sec = (int) rate;
        const std::vector<float> dc ((size_t) (10 * sec), 1.0f);

        // Depth 0 changes nothing, for any shape or rate.
        {
            Tremolo t;
            t.prepare (rate, 512, 1);
            t.setParams ({ 0.9f, 0.0f, 1.0f, 0.0f });
            t.reset();
            const auto in = sine (220.0, 0.5f, sec, rate);
            const auto out = runInBlocks (t, in, 64);
            check (out == in, "depth 0 passes the signal bit for bit");
        }

        // Depth 1 goes from full level to silence; depth 0.5 from full to half; never above full level.
        for (float depth : { 1.0f, 0.5f, 0.2f })
        {
            Tremolo t;
            t.prepare (rate, 512, 1);
            t.setParams ({ 0.5f, depth, 0.0f, 3.0f });
            t.reset();
            const auto out = runInBlocks (t, dc, 64);
            const auto from = out.begin() + sec;   // after the first second, the smoothing is long settled
            const float hi = *std::max_element (from, out.end()), lo = *std::min_element (from, out.end());
            std::printf ("      depth %.1f: highest %.5f, lowest %.5f (expected 1 and %.2f)\n", depth, hi, lo, 1.0f - depth);
            check (hi <= 1.0f && hi > 0.9995f, "the top of the wave is full level and never above");
            check (std::abs (lo - (1.0f - depth)) < 0.003f, "the bottom is 1 minus depth");
        }

        // The speed: cycles counted over ten seconds of a constant level.
        for (float hz : { 0.5f, 2.0f, 4.0f, 9.0f, 14.0f })
        {
            Tremolo t;
            t.prepare (rate, 512, 1);
            t.setParams ({ 0.5f, 1.0f, 0.0f, hz });
            t.reset();
            const auto out = runInBlocks (t, dc, 64);
            int cycles = 0;
            for (size_t i = 1; i < out.size(); ++i)
                cycles += (out[i - 1] >= 0.5f && out[i] < 0.5f);
            check (std::abs (cycles - (int) std::lround (10.0f * hz)) <= 1, ("a rate of " + std::to_string (hz) + " Hz makes the right number of cycles in 10 s").c_str());
        }

        // The Rate knob: 0 is 0.4 Hz (4 cycles in 10 s), 1 is 14 Hz (140).
        for (auto [knob, expected] : { std::pair<float, int> { 0.0f, 4 }, std::pair<float, int> { 1.0f, 140 } })
        {
            Tremolo t;
            t.prepare (rate, 512, 1);
            t.setParams ({ knob, 1.0f, 0.0f, 0.0f });
            t.reset();
            const auto out = runInBlocks (t, dc, 64);
            int cycles = 0;
            for (size_t i = 1; i < out.size(); ++i)
                cycles += (out[i - 1] >= 0.5f && out[i] < 0.5f);
            check (std::abs (cycles - expected) <= 1, "the Rate knob's ends are 0.4 Hz and 14 Hz");
        }

        // Pan: 0 is the old tremolo bit for bit (both sides the same), a mono signal ignores it, and at 1 the right side runs half a cycle behind.
        {
            const auto stereo = [&] (float pan, float depth, float shape, int nch)
            {
                Tremolo t;
                t.prepare (rate, 512, 2);
                t.setParams ({ 0.5f, depth, shape, 3.0f, pan });
                t.reset();
                std::vector<float> l ((size_t) (4 * sec), 1.0f), r (l);
                for (size_t i = 0; i < l.size(); i += 64)
                {
                    float* ch[2] = { l.data() + i, r.data() + i };
                    t.process (ch, nch, (int) std::min<size_t> (64, l.size() - i));
                }
                return std::make_pair (l, r);
            };
            Tremolo m;
            m.prepare (rate, 512, 1);
            m.setParams ({ 0.5f, 0.8f, 0.3f, 3.0f });
            m.reset();
            const auto mono = runInBlocks (m, std::vector<float> ((size_t) (4 * sec), 1.0f), 64);
            const auto zero = stereo (0.0f, 0.8f, 0.3f, 2);
            check (zero.first == mono && zero.second == mono, "Pan 0: both sides are exactly the plain mono tremolo");
            const auto one = stereo (1.0f, 1.0f, 0.0f, 1);
            check (one.first == stereo (0.0f, 1.0f, 0.0f, 1).first && one.second == std::vector<float> ((size_t) (4 * sec), 1.0f), "one channel in: Pan changes nothing and the second buffer is untouched");
            const auto full = stereo (1.0f, 1.0f, 0.0f, 2);
            float worstSum = 0.0f, lo = 1.0f, hiR = 0.0f;
            for (size_t i = (size_t) sec; i < full.first.size(); ++i)
            {
                worstSum = std::max (worstSum, std::abs (full.first[i] + full.second[i] - 1.0f));
                lo = std::min (lo, std::min (full.first[i], full.second[i]));
                hiR = std::max (hiR, full.second[i]);
            }
            std::printf ("      Pan 10, sine, full depth: left + right stays within %.4f of 1, each side reaches %.4f to %.4f\n", worstSum, lo, hiR);
            check (worstSum < 0.004f && lo < 0.003f && hiR > 0.9995f, "Pan 10 with a sine: the sides are opposite, left + right stays at 1, each goes from silent to full");
            const auto half = stereo (0.5f, 1.0f, 0.0f, 2);
            double dot = 0, ll = 0, rr = 0;
            for (size_t i = (size_t) sec; i < half.first.size(); ++i) { const double a = half.first[i] - 0.5, b = half.second[i] - 0.5; dot += a * b; ll += a * a; rr += b * b; }
            std::printf ("      Pan 5: the two sides' correlation is %.3f\n", dot / std::sqrt (ll * rr));
            check (std::abs (dot / std::sqrt (ll * rr)) < 0.03, "Pan 5: a quarter of a cycle behind, so the two sides are uncorrelated");
            bool top = true;
            for (size_t i = (size_t) sec; i < full.first.size(); ++i) top = top && full.first[i] <= 1.0f && full.second[i] <= 1.0f;
            check (top, "Pan never makes either side louder than the input");
        }

        // Starting up: right after a reset the level is full and falls, so a note on a fresh switch-on is not ducked.
        {
            Tremolo t;
            t.prepare (rate, 512, 1);
            t.setParams ({ 0.5f, 1.0f, 0.0f, 2.0f });
            t.reset();
            std::vector<float> v ((size_t) (rate * 0.01), 1.0f);
            v = runInBlocks (t, v, 16);
            check (v.front() > 0.9999f && v.back() < v.front(), "after a reset it starts at full level and starts falling");
        }

        // No clicks: the biggest step in the gain from one sample to the next, at the fastest rate with the hardest edges,
        // and while all three knobs are thrown from one end to the other.
        {
            Tremolo t;
            t.prepare (rate, 512, 1);
            t.setParams ({ 1.0f, 1.0f, 1.0f, 0.0f });
            t.reset();
            auto out = runInBlocks (t, dc, 64);
            float worst = 0.0f;
            for (size_t i = (size_t) sec; i < out.size(); ++i) worst = std::max (worst, std::abs (out[i] - out[i - 1]));
            std::printf ("      14 Hz square at depth 1: largest step %.4f\n", worst);
            check (worst < 0.02f, "a 14 Hz square at full depth moves the level by under 2% a sample");

            Tremolo u;
            u.prepare (rate, 512, 1);
            u.setParams ({ 0.0f, 0.0f, 0.0f, 0.0f });
            u.reset();
            std::vector<float> v ((size_t) (4 * sec), 1.0f);
            float step = 0.0f, last = 1.0f;

            for (size_t i = 0; i < v.size(); i += 64)
            {
                if (i < (size_t) sec && i + 64 >= (size_t) sec) u.setParams ({ 1.0f, 1.0f, 1.0f, 0.0f });
                if (i < (size_t) (2 * sec) && i + 64 >= (size_t) (2 * sec)) u.setParams ({ 0.0f, 0.5f, 0.0f, 0.0f });
                if (i < (size_t) (3 * sec) && i + 64 >= (size_t) (3 * sec)) u.setParams ({ 0.7f, 1.0f, 0.5f, 7.0f });
                float* p = v.data() + i;
                u.process (&p, 1, (int) std::min<size_t> (64, v.size() - i));
            }

            for (size_t i = 0; i < v.size(); ++i) { step = std::max (step, std::abs (v[i] - last)); last = v[i]; }
            std::printf ("      all knobs thrown at once: largest step %.4f\n", step);
            check (step < 0.025f, "throwing every knob from one end to the other does not click");
        }

        // The result does not depend on the block size.
        {
            const auto in = sine (330.0, 0.4f, 3 * sec, rate);
            std::vector<std::vector<float>> results;

            for (int block : { 1, 64, 997 })
            {
                Tremolo t;
                t.prepare (rate, 1024, 1);
                t.setParams ({ 0.7f, 0.8f, 0.3f, 0.0f });
                t.reset();
                results.push_back (runInBlocks (t, in, block));
            }

            check (results[0] == results[1] && results[1] == results[2], "blocks of 1, 64 and 997 give the same samples");
        }

        // Two channels get the same gain, so the sound stays centred; and it is never louder than it came in.
        {
            Tremolo t;
            t.prepare (rate, 512, 2);
            t.setParams ({ 0.7f, 0.9f, 0.6f, 0.0f });
            t.reset();
            const auto a = sine (200.0, 0.5f, sec, rate), b = sine (310.0, 0.25f, sec, rate);
            auto l = a, r = b;
            bool same = true, quieter = true;

            for (size_t i = 0; i < l.size(); i += 64)
            {
                float* ch[2] = { l.data() + i, r.data() + i };
                t.process (ch, 2, (int) std::min<size_t> (64, l.size() - i));
            }

            for (size_t i = 0; i < l.size(); ++i)
            {
                same = same && std::abs (l[i] * b[i] - r[i] * a[i]) < 1.0e-6f;   // l/a == r/b, without dividing
                quieter = quieter && std::abs (l[i]) <= std::abs (a[i]) + 1.0e-7f && std::abs (r[i]) <= std::abs (b[i]) + 1.0e-7f;
            }

            check (same, "left and right are scaled by the same gain");
            check (quieter, "the output is never louder than the input");
        }

        // Silence, a very loud input, and extreme settings.
        {
            Tremolo t;
            t.prepare (rate, 512, 1);
            std::vector<float> zeros ((size_t) sec, 0.0f);
            zeros = runInBlocks (t, zeros, 64);
            bool allZero = true;
            for (float x : zeros) allZero = allZero && x == 0.0f;
            check (allZero, "silence in gives exact silence out");

            std::mt19937 rng (3);
            std::uniform_real_distribution<float> any (-3.0f, 4.0f);
            bool fine = true;

            for (int trial = 0; trial < 60; ++trial)
            {
                t.setParams ({ any (rng), any (rng), any (rng), trial % 3 == 0 ? any (rng) * 1.0e5f : 0.0f });
                if (trial % 7 == 0) t.reset();
                auto v = sine (440.0, 100.0f, 2000, rate);   // +40 dBFS
                const auto in = v;
                v = runInBlocks (t, v, 64);

                for (size_t i = 0; i < v.size(); ++i)
                    fine = fine && std::isfinite (v[i]) && std::abs (v[i]) <= std::abs (in[i]) + 1.0e-4f;
            }

            check (fine, "wild settings (out of range, huge rates) and +40 dBFS input stay finite and never louder than the input");
            check (t.getLatencySamples() == 0, "it adds no latency");
        }
    }
}

//==============================================================================
// Modulation (chorus, flanger, phaser)
void testModulation()
{
    std::printf ("\nModulation (chorus, flanger, phaser)\n");
    using amp::fx::Modulation;
    using amp::fx::ModulationParams;
    const char* names[3] = { "chorus", "flanger", "phaser" };

    check (std::abs (amp::fx::modulationRateHz (0.0f) - 0.1f) < 1.0e-6f && std::abs (amp::fx::modulationRateHz (1.0f) - 8.0f) < 1.0e-3f, "the Rate knob runs 0.1 Hz to 8 Hz");
    check (amp::fx::modulationResponse (0, 0.0f, 1.0f, 0.3f, 1000.0, 48000.0) == 1.0 && amp::fx::modulationResponse (2, 0.0f, 1.0f, 0.3f, 1000.0, 48000.0) == 1.0, "the response with Mix 0 is exactly 1");

    std::mt19937 rng (7);
    std::normal_distribution<float> gauss (0.0f, 0.15f);

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  at %.0f Hz\n", rate);
        const int sec = (int) rate;
        std::vector<float> noise ((size_t) (3 * sec));
        for (auto& s : noise) s = gauss (rng);

        for (int mode = 0; mode < 3; ++mode)
        {
            // Mix 0 passes the signal bit for bit, with the sweep going.
            {
                Modulation m;
                m.prepare (rate, 512, 1);
                m.setParams ({ 0.8f, 1.0f, 0.0f, mode });
                m.reset();
                check (runInBlocks (m, noise, 64) == noise, "mix 0 passes the signal bit for bit");
            }

            // With the sweep held still (depth 0) the gain at each pitch is the one the formula gives (the page draws the same formula).
            {
                double worst = 0.0;

                for (double hz : { 180.0, 530.0, 1250.0, 2300.0, 4100.0 })
                {
                    Modulation m;
                    m.prepare (rate, 512, 1);
                    m.setParams ({ 0.5f, 0.0f, 1.0f, mode });
                    m.reset();
                    const auto out = runInBlocks (m, sine (hz, 0.5f, sec, rate), 64);
                    double e = 0.0;
                    for (int i = sec / 2; i < sec; ++i) e += (double) out[(size_t) i] * out[(size_t) i];
                    const double measured = std::sqrt (e / (sec / 2)) / (0.5 / std::sqrt (2.0));
                    const double predicted = amp::fx::modulationResponse (mode, 1.0f, 0.0f, 0.0f, hz, rate);
                    worst = std::max (worst, std::abs (measured - predicted));
                }

                std::printf ("      %s: held still, worst gap between the measured and the formula's gain %.4f\n", names[mode], worst);
                check (worst < 0.05, "the gain at five pitches matches the formula (within 0.05)");
            }

            // Fully swept, fully mixed: on noise (the worst case: the copy is not related to the sound, so the two halves add as power and the level falls 3 dB) the level stays within 4 dB and the peaks do not run away.
            {
                Modulation m;
                m.prepare (rate, 512, 1);
                m.setParams ({ 1.0f, 1.0f, 1.0f, mode });
                m.reset();
                const auto out = runInBlocks (m, noise, 64);
                const double dRms = rmsDb (out, (size_t) sec, noise.size()) - rmsDb (noise, (size_t) sec, noise.size());
                const float peakIn = *std::max_element (noise.begin(), noise.end()), peakOut = *std::max_element (out.begin(), out.end());
                std::printf ("      %s: level change %.2f dB, peak %.2f x the input's\n", names[mode], dRms, peakOut / peakIn);
                check (finite (out) && std::abs (dRms) < 4.0, "level within 4 dB of the dry on noise at full depth, rate and mix");
                check (peakOut < 2.0f * peakIn, "the peaks stay below twice the input's");
            }

            // Block size does not matter: one sample at a time gives the same samples as 64 or 512.
            {
                Modulation a, b;
                a.prepare (rate, 512, 1); b.prepare (rate, 512, 1);
                a.setParams ({ 0.7f, 0.8f, 0.7f, mode }); b.setParams ({ 0.7f, 0.8f, 0.7f, mode });
                a.reset(); b.reset();
                const std::vector<float> in (noise.begin(), noise.begin() + 6000);
                check (runInBlocks (a, in, 1) == runInBlocks (b, in, 512), "one sample at a time gives the same samples as blocks of 512");
            }

            // Silence in gives silence out, loud in stays finite and scales (it is linear), and a very loud burst cannot hang it.
            {
                Modulation m;
                m.prepare (rate, 512, 1);
                m.setParams ({ 1.0f, 1.0f, 1.0f, mode });
                m.reset();
                const auto quiet = runInBlocks (m, std::vector<float> ((size_t) sec, 0.0f), 64);
                check (std::all_of (quiet.begin(), quiet.end(), [] (float s) { return s == 0.0f; }), "silence in gives exact silence out");

                Modulation a, b;
                a.prepare (rate, 512, 1); b.prepare (rate, 512, 1);
                a.setParams ({ 0.6f, 0.9f, 0.9f, mode }); b.setParams ({ 0.6f, 0.9f, 0.9f, mode });
                a.reset(); b.reset();
                auto loud = noise; for (auto& s : loud) s *= 40.0f;   // +32 dB
                const auto small = runInBlocks (a, noise, 64), big = runInBlocks (b, loud, 64);
                double worst = 0.0;
                for (size_t i = 0; i < small.size(); ++i) worst = std::max (worst, (double) std::abs (big[i] - 40.0f * small[i]));
                check (finite (big) && worst < 0.01, "a +32 dB input gives the same result 40 times larger and stays finite");
            }

            // A tail dies away: a burst, then silence, ends at exactly nothing (no stuck feedback).
            {
                Modulation m;
                m.prepare (rate, 512, 1);
                m.setParams ({ 0.5f, 0.5f, 1.0f, mode });
                m.reset();
                std::vector<float> burst ((size_t) (4 * sec), 0.0f);
                for (int i = 0; i < 2000; ++i) burst[(size_t) i] = gauss (rng) * 4.0f;
                const auto out = runInBlocks (m, burst, 64);
                double tail = 0.0;
                for (size_t i = (size_t) (3 * sec); i < out.size(); ++i) tail = std::max (tail, (double) std::abs (out[i]));
                check (tail < 1.0e-6, "after a burst the tail has died away to nothing within 3 seconds");
            }
        }

        // Changing the mode while playing does not click.
        {
            Modulation m;
            m.prepare (rate, 512, 1);
            m.setParams ({ 0.5f, 0.6f, 1.0f, 0 });
            m.reset();
            std::vector<float> out;
            const auto in = sine (440.0, 0.5f, sec / 5, rate);

            for (int round = 0; round < 12; ++round)
            {
                m.setParams ({ 0.5f, 0.6f, 1.0f, round % 3 });
                const auto part = runInBlocks (m, in, 64);
                out.insert (out.end(), part.begin(), part.end());
            }

            float step = 0.0f;
            for (size_t i = 1; i < out.size(); ++i) step = std::max (step, std::abs (out[i] - out[i - 1]));
            std::printf ("      mode changes every 0.2 s: largest step %.3f (the 440 Hz note's own is %.3f)\n", step, 0.5 * amp::twoPi * 440.0 / rate);
            check (finite (out) && step < 0.12f, "changing the mode never makes a step bigger than 0.12");
        }
    }

    // Stereo: the two sweeps run a quarter-cycle apart, so identical input gives different left and right, with about the same level.
    {
        Modulation m;
        m.prepare (sr, 512, 2);
        m.setParams ({ 0.7f, 1.0f, 1.0f, 0 });
        m.reset();
        std::vector<float> l = sine (330.0, 0.4f, (int) sr * 2), r = l;
        for (size_t i = 0; i < l.size(); i += 64)
        {
            float* ch[2] = { l.data() + i, r.data() + i };
            m.process (ch, 2, (int) std::min<size_t> (64, l.size() - i));
        }
        double diff = 0.0;
        for (size_t i = (size_t) sr; i < l.size(); ++i) diff += std::abs (l[i] - r[i]);
        const double dLr = rmsDb (l, (size_t) sr, l.size()) - rmsDb (r, (size_t) sr, r.size());
        std::printf ("      stereo chorus: mean left-right gap %.4f, level gap %.2f dB\n", diff / (double) sr, dLr);
        check (diff / (double) sr > 0.005 && std::abs (dLr) < 1.5, "stereo: left and right differ (width) and have the same level");
        check (finite (l) && finite (r), "stereo output is finite");
    }

    // CPU: ten seconds of stereo at 48 kHz, 64-sample blocks, everything swept.
    for (int mode = 0; mode < 3; ++mode)
    {
        Modulation m;
        m.prepare (sr, 64, 2);
        m.setParams ({ 0.9f, 1.0f, 1.0f, mode });
        m.reset();
        std::vector<float> l ((size_t) (10 * sr)), r;
        for (auto& s : l) s = gauss (rng);
        r = l;
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i < l.size(); i += 64)
        {
            float* ch[2] = { l.data() + i, r.data() + i };
            m.process (ch, 2, 64);
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("      %s: 10 s of stereo took %.1f ms (%.2f%% of one core)\n", names[mode], secs * 1000.0, secs * 10.0);
        check (secs < 0.5, "ten seconds of stereo takes under 5% of a core");
    }

    // Width: how far the right side's sweep runs behind the left's. 0.5 is the quarter cycle it always was (bit for bit); 0 puts the sides together; 1 is opposite.
    {
        const auto side = [] (int mode, float width)
        {
            Modulation m; m.prepare (48000.0, 64, 2);
            ModulationParams p; p.mode = mode; p.rate = 0.5f; p.depth = 0.15f; p.mix = 1.0f; p.width = width;   // a shallow sweep on a low note: the difference between the sides then grows with the offset
            if (mode != 0) p.feedback = 0.4f;
            m.setParams (p); m.reset();
            std::vector<float> l (64), r (64);
            double diff = 0.0, total = 0.0, worstSide = 0.0;

            for (int b = 0; b < 750; ++b)
            {
                for (int i = 0; i < 64; ++i) l[(size_t) i] = r[(size_t) i] = 0.3f * (float) std::sin (0.026 * (b * 64 + i) + 0.3 * std::sin (0.0013 * (b * 64 + i)));
                float* ch[2] = { l.data(), r.data() };
                m.process (ch, 2, 64);

                if (b >= 100)
                    for (int i = 0; i < 64; ++i)
                    {
                        diff += (double) (l[(size_t) i] - r[(size_t) i]) * (l[(size_t) i] - r[(size_t) i]);
                        total += (double) l[(size_t) i] * l[(size_t) i];
                        worstSide = std::max (worstSide, (double) std::abs (l[(size_t) i]));
                    }
            }

            return std::pair<double, double> { diff / (total + 1.0e-20), worstSide };
        };

        for (int mode = 0; mode < 3; ++mode)
        {
            const auto w0 = side (mode, 0.0f), w5 = side (mode, 0.5f), w10 = side (mode, 1.0f);
            std::printf ("  %s: left-right difference %.4f (Width 0), %.4f (5), %.4f (10) of the signal's energy\n", amp::fx::modModeNames[mode], w0.first, w5.first, w10.first);
            check (w0.first == 0.0, "Width 0: identical sides in give identical sides out (no width)");
            check (w5.first > 0.00005 && w10.first > w5.first, "Width 5 has some width, Width 10 more");
            check (w0.second < 1.5 && w5.second < 1.5 && w10.second < 1.5, "levels stay sane at every Width");
        }

        // A Width that moves while it sounds makes no jump: the largest sample-to-sample step stays near the steady one.
        Modulation m; m.prepare (48000.0, 64, 2);
        ModulationParams p; p.mode = 0; p.rate = 0.4f; p.depth = 0.8f; p.mix = 1.0f; p.width = 0.0f;
        m.setParams (p); m.reset();
        std::vector<float> l (64), r (64);
        float last = 0.0f, worstStep = 0.0f, steady = 0.0f;

        for (int b = 0; b < 600; ++b)
        {
            if (b == 300) { p.width = 1.0f; m.setParams (p); }
            for (int i = 0; i < 64; ++i) l[(size_t) i] = r[(size_t) i] = 0.3f * (float) std::sin (0.07 * (b * 64 + i));
            float* ch[2] = { l.data(), r.data() };
            m.process (ch, 2, 64);

            for (int i = 0; i < 64; ++i)
            {
                const float step = std::abs (r[(size_t) i] - last);
                if (b >= 100 && b < 300) steady = std::max (steady, step);
                if (b >= 300) worstStep = std::max (worstStep, step);
                last = r[(size_t) i];
            }
        }

        std::printf ("  Width moved from 0 to 10 while it sounds: the largest step on the right is %.3f (steady %.3f)\n", worstStep, steady);
        check (worstStep < 1.5f * steady + 0.01f, "moving Width makes no click");
    }

    // Tempo mode: a set speed in Hz takes the place of the Rate knob (and nothing else changes); the note lengths are in bars and beats.
    {
        check (std::abs (amp::fx::modSyncHz (120.0, 1) - 0.5) < 1.0e-12 && std::abs (amp::fx::modSyncHz (120.0, 0) - 0.25) < 1.0e-12 && std::abs (amp::fx::modSyncHz (90.0, 2) - 0.75) < 1.0e-12
                   && std::abs (amp::fx::modSyncHz (120.0, 5) - 4.0) < 1.0e-12 && std::abs (amp::fx::modSyncHz (60.0, 4) - 1.0 / 0.75) < 1.0e-12 && amp::fx::modSyncHz (0.0, 1) == 0.0,
               "one sweep is 2 bars, 1 bar, 1/2, 1/4, dotted 1/8 or 1/8: 120 BPM gives 0.25, 0.5, 1, 2, 2.67 and 4 Hz");

        for (int mode = 0; mode < 3; ++mode)
        {
            const auto render = [&] (float rate, float hz)
            {
                Modulation m; m.prepare (48000.0, 64, 2);
                ModulationParams p; p.mode = mode; p.rate = rate; p.depth = 0.7f; p.mix = 0.8f; p.hz = hz;
                if (mode != 0) p.feedback = 0.4f;
                m.setParams (p); m.reset();
                std::vector<float> out;
                std::vector<float> l (64), r (64);

                for (int b = 0; b < 400; ++b)
                {
                    for (int i = 0; i < 64; ++i) l[(size_t) i] = r[(size_t) i] = 0.3f * (float) std::sin (0.05 * (b * 64 + i));
                    float* ch[2] = { l.data(), r.data() };
                    m.process (ch, 2, 64);
                    out.insert (out.end(), l.begin(), l.end());
                    out.insert (out.end(), r.begin(), r.end());
                }

                return out;
            };

            const float rate = 0.55f;
            const float hz = amp::fx::modulationRateHz (rate);
            check (render (rate, 0.0f) == render (0.0f, hz) && render (rate, 0.0f) == render (rate, hz), (std::string (amp::fx::modModeNames[mode]) + ": a set speed of the Rate knob's own Hz is bit for bit the same as the knob (and the knob is ignored)").c_str());
            check (render (0.2f, 0.0f) != render (0.2f, 3.0f), (std::string (amp::fx::modModeNames[mode]) + ": a different set speed sounds different").c_str());
        }
    }
}

int main()
{
    testTremolo();
    testModulation();
    testGate();
    testCompressor();
    testBoost();
    testDrive();
    testNewDrives();
    testEq();
    testDelay();
    testCab();
    testReverbControls();
    testBandMeter();
    testTuner();
    testMetronome();
    std::printf (failures == 0 ? "\nAll checks passed.\n" : "\n%d check(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}
