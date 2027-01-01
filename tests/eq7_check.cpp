// Checks for the seven-band EQ pedal (Eq7). Build: g++ -std=c++17 -O2 -I Source tests/eq7_check.cpp -o eq7_check && ./eq7_check
#include "dsp/fx/Eq7.h"
#include <cstdio>
#include <vector>

using namespace amp::fx;
static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); fails += ok ? 0 : 1; }

/** Gain in dB of the pedal at one frequency (a sine, measured after it has settled). */
static double gainDb (const Eq7Params& p, double hz)
{
    const double sr = 48000.0;
    Eq7 e; e.prepare (sr, 512, 1); e.setParams (p); e.reset();
    const int n = 48000;
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) x[(size_t) i] = 0.1f * (float) std::sin (2.0 * 3.14159265358979 * hz * i / sr);
    auto in = x;
    float* ch[1] = { x.data() };
    for (int i = 0; i < n; i += 512) { float* c[1] = { x.data() + i }; e.process (c, 1, std::min (512, n - i)); }
    (void) ch;
    double a = 0, b = 0;
    for (int i = n / 2; i < n; ++i) { a += (double) x[(size_t) i] * x[(size_t) i]; b += (double) in[(size_t) i] * in[(size_t) i]; }
    return 10.0 * std::log10 (a / b);
}

int main()
{
    Eq7Params flat;
    {
        Eq7 e; e.prepare (48000, 512, 1);
        std::vector<float> x (4800), y;
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3f * std::sin (0.05f * (float) i) + 0.1f * std::sin (0.9f * (float) i);
        y = x;
        float* c[1] = { y.data() };
        e.process (c, 1, (int) y.size());
        check (x == y, "flat: the output is the input, bit for bit");
    }

    for (int b = 0; b < eq7Bands; ++b)
    {
        char msg[96];
        Eq7Params up = flat, down = flat;
        up.band[b] = 1.0f; down.band[b] = 0.0f;
        const double hz = eq7CentreHz[b];
        const double gu = gainDb (up, hz), gd = gainDb (down, hz);
        std::snprintf (msg, sizeof msg, "slider %d (%g Hz): +15 gives %+.2f dB and -15 gives %+.2f dB at its own frequency (the shelf does half its move there)", b + 1, hz, gu, gd);
        check (std::abs (gu - (b == 6 ? 7.5 : 15.0)) < (b == 6 ? 1.0 : 0.6) && std::abs (gd + (b == 6 ? 7.5 : 15.0)) < (b == 6 ? 1.0 : 0.6), msg);
    }

    {
        Eq7Params p = flat; p.band[6] = 1.0f;
        const double lo = gainDb (p, 200.0), hi = gainDb (p, 12000.0);
        char msg[96]; std::snprintf (msg, sizeof msg, "the top slider is a shelf: %+.2f dB at 200 Hz, %+.2f dB at 12 kHz", lo, hi);
        check (std::abs (lo) < 0.5 && hi > 13.5 && hi < 15.5 && gainDb (p, 3000.0) < 1.5, msg);
    }
    {
        Eq7Params p = flat; p.band[3] = 1.0f;
        char msg[96]; const double far = gainDb (p, 100.0), near = gainDb (p, 1600.0);
        std::snprintf (msg, sizeof msg, "a bell stays narrow: the 800 Hz slider gives %+.2f dB at 100 Hz and %+.2f dB at 1.6 kHz", far, near);
        check (std::abs (far) < 1.0 && near > 2.0 && near < 9.0, msg);
    }
    {
        Eq7Params p = flat; p.level = 1.0f;
        const double g = gainDb (p, 1000.0); char msg[64]; std::snprintf (msg, sizeof msg, "Level at the top is +15 dB (%+.2f)", g);
        check (std::abs (g - 15.0) < 0.1, msg);
        p.level = 0.0f; const double g2 = gainDb (p, 1000.0); std::snprintf (msg, sizeof msg, "Level at the bottom is -15 dB (%+.2f)", g2);
        check (std::abs (g2 + 15.0) < 0.1, msg);
    }
    {   // stereo: both channels get the same treatment, and a moving slider never produces a non-finite sample
        Eq7 e; e.prepare (48000, 256, 2);
        std::vector<float> l (256), r (256); bool fin = true;
        for (int blk = 0; blk < 200; ++blk)
        {
            Eq7Params p; for (int b = 0; b < eq7Bands; ++b) p.band[b] = 0.5f + 0.5f * std::sin (0.07f * (float) (blk + b * 9));
            e.setParams (p);
            for (int i = 0; i < 256; ++i) l[(size_t) i] = r[(size_t) i] = 0.5f * std::sin (0.3f * (float) (blk * 256 + i));
            float* c[2] = { l.data(), r.data() };
            e.process (c, 2, 256);
            for (int i = 0; i < 256; ++i) fin = fin && std::isfinite (l[(size_t) i]) && l[(size_t) i] == r[(size_t) i];
        }
        check (fin, "stereo: both channels identical and finite while every slider moves");
    }
    {   // the curve drawn on the pedal's page agrees with what the pedal really does
        Eq7Params p = flat; float db[eq7Bands] = {};
        const float settings[eq7Bands] = { 0.9f, 0.3f, 0.5f, 0.75f, 0.2f, 1.0f, 0.65f };
        double worst = 0.0;
        for (int b = 0; b < eq7Bands; ++b) { p.band[b] = settings[b]; db[b] = (settings[b] - 0.5f) * 2.0f * eq7RangeDb; }
        for (double hz : { 60.0, 100.0, 250.0, 700.0, 1600.0, 2500.0, 5000.0, 9000.0 })
            worst = std::max (worst, std::abs (gainDb (p, hz) - eq7ResponseDb (db, hz)));
        char msg[96]; std::snprintf (msg, sizeof msg, "the page's response curve matches the real gain (worst difference %.2f dB)", worst);
        check (worst < 0.5, msg);
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
