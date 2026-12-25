/*
    fx_tests.cpp -- checks for the effect modules. Builds with any C++17 compiler:

        g++ -std=c++17 -O2 -I Source tests/fx_tests.cpp -o fx_tests
*/
#include "dsp/fx/Compressor.h"
#include "dsp/fx/Boost.h"
#include "dsp/fx/Drive.h"
#include "dsp/fx/Eq10.h"
#include "dsp/fx/Delay.h"

#include <cstdio>
#include <random>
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
    p.level = 0.0f;
    b.prepare (sr, 512, 1);
    b.setParams (p);
    b.reset();

    std::mt19937 rng (5);
    std::normal_distribution<float> noise (0.0f, 0.3f);
    std::vector<float> in (10000);
    for (auto& s : in) s = noise (rng);
    check (runFx (b, in) == in, "level 0, tone 0.5 passes the input through bit for bit");

    auto gainAt = [&] (double f, float level, float tone)
    {
        BoostParams q; q.level = level; q.tone = tone;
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

    b.prepare (sr, 512, 1); BoostParams q; q.level = 1.0f; b.setParams (q);
    std::vector<float> v (12000);
    for (size_t i = 0; i < v.size(); i += 100)
    {
        q.level = (i / 100) % 2 ? 1.0f : 0.0f; q.tone = (i / 100) % 3 * 0.5f; b.setParams (q);
        for (size_t j = i; j < i + 100; ++j) v[j] = 0.1f * (float) std::sin (0.05 * (double) j);
        float* ptr = v.data() + i; b.process (&ptr, 1, 100);
    }
    check (finite (v), "finite while knobs move");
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
}
} // namespace

int main()
{
    testCompressor();
    testBoost();
    testDrive();
    testEq();
    testDelay();
    std::printf (failures == 0 ? "\nAll checks passed.\n" : "\n%d check(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}
