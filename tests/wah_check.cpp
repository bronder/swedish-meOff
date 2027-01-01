// Checks for the wah pedal (Wah.h). Build: g++ -std=c++17 -O2 -I Source tests/wah_check.cpp -o wah_check && ./wah_check
// Run with "table" as the first argument to print the level-match table instead (paste it into Wah.h's matchDb).
#include "dsp/fx/Wah.h"
#include <cstdio>
#include <cstring>
#include <vector>

using namespace amp::fx;
static int fails = 0, passes = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); ok ? ++passes : ++fails; }

static const double twoPiD = 6.283185307179586;

static void run (Wah& w, std::vector<float>& x, int block, int channels = 1)
{
    for (size_t i = 0; i < x.size(); i += (size_t) block)
    {
        float* c[2] = { x.data() + i, x.data() + i };
        w.process (c, channels, (int) std::min<size_t> ((size_t) block, x.size() - i));
    }
}

static Wah make (double sr, const WahParams& p)
{
    Wah w;
    w.prepare (sr, 512, 1);
    w.setParams (p);
    w.reset();
    return w;
}

/** Gain in dB at one frequency for a steady sine (after it settles). */
static double gainDb (const WahParams& p, double hz, double sr = 48000.0)
{
    Wah w = make (sr, p);
    const int n = (int) sr;
    std::vector<float> x ((size_t) n), in;
    for (int i = 0; i < n; ++i) x[(size_t) i] = 0.05f * (float) std::sin (twoPiD * hz * i / sr);
    in = x;
    run (w, x, 256);
    double a = 0, b = 0;
    for (int i = n / 2; i < n; ++i) { a += (double) x[(size_t) i] * x[(size_t) i]; b += (double) in[(size_t) i] * in[(size_t) i]; }
    return 10.0 * std::log10 (a / b);
}

/** Frequency of the response's highest point, found on a fine log grid. */
static double peakHz (const WahParams& p, double sr = 48000.0, double* peakDb = nullptr)
{
    double best = -1e9, at = 0;
    for (double f = 150.0; f < 6000.0; f *= 1.02)
    {
        const double g = gainDb (p, f, sr);
        if (g > best) { best = g; at = f; }
    }
    if (peakDb) *peakDb = best;
    return at;
}

/** Pink-ish noise (1/f), limited to 80 Hz .. 6 kHz: a stand-in for a guitar's spectrum. Deterministic. */
static std::vector<float> pinkNoise (int n, double sr, float rms)
{
    unsigned s = 12345;
    auto white = [&] { s = s * 1664525u + 1013904223u; return ((s >> 8) & 0xffff) / 32768.0f - 1.0f; };
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    std::vector<float> v ((size_t) n);
    const double hp = std::exp (-twoPiD * 80.0 / sr), lp = std::exp (-twoPiD * 6000.0 / sr);
    double hpState = 0, lpState = 0;
    for (int i = 0; i < n; ++i)
    {
        const double w = white();
        b0 = 0.99886 * b0 + w * 0.0555179;  b1 = 0.99332 * b1 + w * 0.0750759;  b2 = 0.96900 * b2 + w * 0.1538520;
        b3 = 0.86650 * b3 + w * 0.3104856;  b4 = 0.55000 * b4 + w * 0.5329522;  b5 = -0.7616 * b5 - w * 0.0168980;
        const double pink = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;  b6 = w * 0.115926;
        lpState = (1 - lp) * pink + lp * lpState;
        hpState = (1 - hp) * lpState + hp * hpState;
        v[(size_t) i] = (float) (lpState - hpState);
    }
    double e = 0;  for (float x : v) e += (double) x * x;
    const float g = rms / (float) std::sqrt (e / n);
    for (auto& x : v) x *= g;
    return v;
}

static double rmsDb (const std::vector<float>& v, size_t from)
{
    double e = 0;  for (size_t i = from; i < v.size(); ++i) e += (double) v[i] * v[i];
    return 10.0 * std::log10 (e / (double) (v.size() - from) + 1e-20);
}

static double noiseDb (const WahParams& p, double sr = 48000.0)
{
    Wah w = make (sr, p);
    auto x = pinkNoise ((int) sr * 3, sr, 0.05f);
    run (w, x, 100);
    return rmsDb (x, (size_t) sr);
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::strcmp (argv[1], "table") == 0)
    {
        WahParams base;
        const double ref = 20.0 * std::log10 (0.05);   // the input's own level: the pedal is matched to itself switched off
        std::printf ("matchDb for Peak 0.5 (reference: the input, %.2f dB RMS):\n{ ", ref);
        for (int i = 0; i <= 10; ++i)
        {
            auto p = base;  p.pedal = (float) i / 10.0f;
            std::printf ("%.1ff%s", ref - noiseDb (p), i < 10 ? ", " : " };\n");
        }
        return 0;
    }

    WahParams base;

    // --- where the peak is, at three pedal positions and three sample rates
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (float pos : { 0.0f, 0.5f, 1.0f })
        {
            auto p = base;  p.pedal = pos;
            double db = 0;
            const double hz = peakHz (p, sr, &db);
            const double want = wahCentreHz (pos);
            char text[160];
            std::snprintf (text, sizeof text, "pedal %.1f at %.0f Hz: the peak is at %.0f Hz (want %.0f, within 10%%), %.1f dB high", pos, sr, hz, want, db);
            check (std::abs (hz / want - 1.0) < 0.10, text);
        }

    // --- the drawing on the page is the same curve the filter makes
    {
        double worst = 0.0;
        for (float pos : { 0.0f, 0.4f, 1.0f })
            for (float peak : { 0.1f, 0.5f, 0.9f })
                for (double hz : { 120.0, 350.0, 900.0, 2200.0, 5000.0 })
                {
                    auto p = base;  p.pedal = pos;  p.peak = peak;
                    const double measured = gainDb (p, hz) - 20.0 * std::log10 (Wah::matchGain (pos));
                    worst = std::max (worst, std::abs (measured - wahResponseDb (pos, peak, hz)));
                }
        char text[160];
        std::snprintf (text, sizeof text, "the page's response curve matches the measured filter to within %.2f dB (27 points)", worst);
        check (worst < 0.25, text);
    }

    // --- the centre really moves up as the pedal goes down (equal musical steps)
    {
        std::vector<double> c;
        for (float pos : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) { auto p = base; p.pedal = pos; c.push_back (peakHz (p)); }
        bool up = true;  for (size_t i = 1; i < c.size(); ++i) up = up && c[i] > c[i - 1];
        check (up && c.back() / c.front() > 5.5 && c.back() / c.front() < 7.0, "the centre rises from heel to toe by 6.3 times (350 Hz to 2.2 kHz)");
    }

    // --- Peak: a higher Q is a narrower and taller peak
    {
        auto low = base;  low.peak = 0.0f;  low.pedal = 0.5f;
        auto high = low;  high.peak = 1.0f;
        const double hz = wahCentreHz (0.5f);
        auto widthOctaves = [&] (const WahParams& p)
        {
            double db = 0;  peakHz (p, 48000.0, &db);
            double lo = hz, hi = hz;
            while (lo > 60.0 && gainDb (p, lo) > db - 3.0) lo /= 1.03;
            while (hi < 12000.0 && gainDb (p, hi) > db - 3.0) hi *= 1.03;
            return std::log2 (hi / lo);
        };
        const double broad = widthOctaves (low), narrow = widthOctaves (high);
        char text[160];
        std::snprintf (text, sizeof text, "Peak up: the -3 dB width goes from %.2f octaves (Q 2) down to %.2f octaves (Q 12)", broad, narrow);
        check (narrow < broad * 0.5 && narrow > 0.05, text);
    }

    // --- loudness stays even as the pedal rocks (pink noise), at the default Peak and at the extremes
    for (float peak : { 0.5f, 0.2f, 0.9f })
    {
        double lo = 1e9, hi = -1e9;
        for (int i = 0; i <= 10; ++i)
        {
            auto p = base;  p.pedal = (float) i / 10.0f;  p.peak = peak;
            const double d = noiseDb (p);
            lo = std::min (lo, d);  hi = std::max (hi, d);
        }
        char text[160];
        std::snprintf (text, sizeof text, "loudness of pink noise over the whole pedal travel at Peak %.1f: %.2f dB spread (want under %.1f)", peak, hi - lo, peak == 0.5f ? 1.5 : 3.0);
        check (hi - lo < (peak == 0.5f ? 1.5 : 3.0), text);
    }

    // --- Level: 0.5 is unity (matched), the ends are +-12 dB, and 0 is silence
    {
        auto at = [&] (float lv) { auto p = base;  p.level = lv;  return noiseDb (p); };
        const double mid = at (0.5f);
        char text[160];
        std::snprintf (text, sizeof text, "Level 1 is %+.2f dB and Level 0.25 is %+.2f dB against 0.5 (want +12 and -6)", at (1.0f) - mid, at (0.25f) - mid);
        check (std::abs (at (1.0f) - mid - 12.0) < 0.2 && std::abs (at (0.25f) - mid + 6.0) < 0.2, text);
        check (at (0.0f) < mid - 90.0, "Level 0 is silence");
        std::snprintf (text, sizeof text, "with Level at 5 the pedal is %+.2f dB against its own input (pink noise, Peak 5, Pedal 5)", mid - 20.0 * std::log10 (0.05));
        check (std::abs (mid - 20.0 * std::log10 (0.05)) < 1.0, text);
    }

    // --- Auto = 0 is a plain manual wah: the input level changes nothing about the sweep
    {
        auto p = base;  p.pedal = 0.3f;  p.autoSweep = 0.0f;
        Wah w = make (48000.0, p);
        std::vector<float> loud (48000), soft (48000);
        for (size_t i = 0; i < loud.size(); ++i) { loud[i] = 0.5f * (float) std::sin (twoPiD * 440.0 * (double) i / 48000.0);  soft[i] = loud[i] * 0.01f; }
        run (w, loud, 64);
        const float posLoud = w.currentPosition();
        run (w, soft, 64);
        check (posLoud == 0.3f && w.currentPosition() == 0.3f, "Auto 0: the sweep stays exactly where Pedal is, however hard the input");
    }

    // --- Auto = 1: a hard pick opens the filter toward the toe, a soft one does not, and it falls back
    {
        auto p = base;  p.pedal = 0.0f;  p.autoSweep = 1.0f;
        const double sr = 48000.0;
        Wah w = make (sr, p);
        std::vector<float> x ((size_t) sr * 2, 0.0f);
        const size_t hitAt = (size_t) (sr * 0.2);
        for (size_t i = 0; i < (size_t) (sr * 0.4); ++i) x[hitAt + i] = 0.35f * (float) std::sin (twoPiD * 330.0 * (double) i / sr) * std::exp (-(double) i / (sr * 0.25));
        std::vector<float> peaks;
        float top = 0.0f, atHit = 1.0f, late = 1.0f, before = 1.0f;
        for (size_t i = 0; i < x.size(); i += 64)
        {
            float* c[1] = { x.data() + i };
            w.process (c, 1, 64);
            if (i < hitAt) before = std::min (before, w.currentPosition());
            if (i >= hitAt && i < hitAt + (size_t) (sr * 0.2)) top = std::max (top, w.currentPosition());
            if (i > hitAt && i < hitAt + (size_t) (sr * 0.02)) atHit = w.currentPosition();
            late = w.currentPosition();
        }
        char text[200];
        std::snprintf (text, sizeof text, "Auto 1: before the pick it rests at %.2f, a hard pick opens it to %.2f (%.2f after 20 ms), and it is back to %.2f two seconds on", before, top, atHit, late);
        check (before == 0.0f && top > 0.6f && atHit > 0.15f && late < 0.05f, text);

        Wah soft = make (sr, p);
        std::vector<float> y ((size_t) sr / 2);
        for (size_t i = 0; i < y.size(); ++i) y[i] = 0.004f * (float) std::sin (twoPiD * 330.0 * (double) i / sr);
        float topSoft = 0.0f;
        for (size_t i = 0; i < y.size(); i += 64) { float* c[1] = { y.data() + i }; soft.process (c, 1, 64); topSoft = std::max (topSoft, soft.currentPosition()); }
        std::snprintf (text, sizeof text, "Auto 1: a very soft note (-48 dBFS) only moves it to %.3f", topSoft);
        check (topSoft < 0.02f, text);

        auto half = p;  half.autoSweep = 0.5f;
        Wah h = make (sr, half);
        std::vector<float> z ((size_t) sr / 2);
        for (size_t i = 0; i < z.size(); ++i) z[i] = 0.35f * (float) std::sin (twoPiD * 330.0 * (double) i / sr);
        float topHalf = 0.0f;
        for (size_t i = 0; i < z.size(); i += 64) { float* c[1] = { z.data() + i }; h.process (c, 1, 64); topHalf = std::max (topHalf, h.currentPosition()); }
        std::snprintf (text, sizeof text, "Auto 0.5 goes about half as far as Auto 1 (%.2f)", topHalf);
        check (topHalf > 0.4f && topHalf < 0.6f, text);

        auto toe = p;  toe.pedal = 1.0f;
        Wah t = make (sr, toe);
        float topToe = 1.0f;
        for (size_t i = 0; i < z.size(); i += 64) { float* c[1] = { z.data() + i }; t.process (c, 1, 64); }
        topToe = t.currentPosition();
        check (topToe == 1.0f, "Pedal at the toe leaves nothing to sweep");
    }

    // --- the result does not depend on the block size
    {
        auto p = base;  p.pedal = 0.7f;  p.autoSweep = 0.6f;
        std::vector<float> reference;
        bool same = true;
        for (int block : { 1, 64, 997 })
        {
            Wah w = make (48000.0, p);
            auto x = pinkNoise (48000, 48000.0, 0.1f);
            run (w, x, block);
            if (reference.empty()) reference = x; else same = same && x == reference;
        }
        check (same, "the output is the same bit for bit with blocks of 1, 64 and 997");
    }

    // --- silence in, silence out; wild input stays finite; a stereo pair stays identical
    {
        auto p = base;  p.pedal = 1.0f;  p.peak = 1.0f;  p.level = 1.0f;  p.autoSweep = 1.0f;
        Wah w = make (48000.0, p);
        std::vector<float> z (4800, 0.0f);
        run (w, z, 64);
        bool silent = true;  for (float v : z) silent = silent && v == 0.0f;
        check (silent, "silence in, silence out");

        auto x = pinkNoise (96000, 48000.0, 0.05f);
        for (auto& v : x) v *= 40.0f;   // +32 dBFS
        run (w, x, 100);
        bool finite = true;  float peak = 0;
        for (float v : x) { finite = finite && std::isfinite (v);  peak = std::max (peak, std::abs (v)); }
        check (finite && peak < 1000.0f, "a +32 dBFS input at the wildest settings stays finite");

        Wah s;  s.prepare (48000.0, 512, 2);  s.setParams (p);  s.reset();
        auto left = pinkNoise (9600, 48000.0, 0.1f), right = left;
        for (size_t i = 0; i < left.size(); i += 64) { float* c[2] = { left.data() + i, right.data() + i };  s.process (c, 2, 64); }
        check (left == right, "a stereo pair with the same signal on both sides stays identical (one shared sweep)");
    }

    // --- rocking the pedal fast does not click (a 1 kHz sine, the pedal jumping from heel to toe and back)
    {
        auto p = base;  p.pedal = 0.0f;
        Wah w = make (48000.0, p);
        std::vector<float> x (48000);
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.1f * (float) std::sin (twoPiD * 1000.0 * (double) i / 48000.0);
        float worst = 0.0f, last = 0.0f;
        for (size_t i = 0; i < x.size(); i += 64)
        {
            if (i % 12800 == 0) { auto q = p;  q.pedal = (i / 12800) % 2 == 0 ? 1.0f : 0.0f;  w.setParams (q); }
            float* c[1] = { x.data() + i };
            w.process (c, 1, 64);
            for (size_t j = 0; j < 64; ++j) { if (i + j > 0) worst = std::max (worst, std::abs (x[i + j] - last)); last = x[i + j]; }
        }
        char text[160];
        std::snprintf (text, sizeof text, "jumping the pedal heel to toe and back: the largest sample step is %.3f (a 1 kHz sine of 0.1 steps 0.013 by itself)", worst);
        check (worst < 0.06f, text);
    }

    // --- reset forgets everything
    {
        auto p = base;  p.autoSweep = 1.0f;  p.pedal = 0.0f;
        Wah w = make (48000.0, p);
        auto x = pinkNoise (9600, 48000.0, 0.3f);
        run (w, x, 64);
        w.reset();
        std::vector<float> z (480, 0.0f);
        run (w, z, 64);
        bool silent = true;  for (float v : z) silent = silent && v == 0.0f;
        check (silent && w.currentPosition() == 0.0f, "reset clears the filter and the follower (the pedal comes back at rest)");
    }

    std::printf ("\n%d passed, %d failed\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
