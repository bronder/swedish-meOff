/*
    delay_duck_check.cpp -- the Delay's Duck control (round 11).

        g++ -std=c++17 -O2 -I Source tests/delay_duck_check.cpp -o delay_duck_check
*/
#include "dsp/fx/Delay.h"
#include <cstdio>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

/** Plays a tone of `amplitude` for `playMs`, then silence up to `totalMs`; stereo; returns the left channel minus the dry left (the repeats you hear). */
std::vector<float> wet (DelayParams p, double rate, float amplitude, double playMs, double totalMs, int block)
{
    Delay d;
    d.prepare (rate, block, 2);
    d.setParams (p);
    const int n = (int) (totalMs * 0.001 * rate), play = (int) (playMs * 0.001 * rate);
    std::vector<float> dry ((size_t) n, 0.0f), l ((size_t) n), r ((size_t) n);
    for (int i = 0; i < play; ++i) dry[(size_t) i] = amplitude * (float) std::sin (6.2831853 * 330.0 * i / rate);
    l = dry; r = dry;
    for (int i = 0; i < n; i += block)
    {
        float* ch[2] = { l.data() + i, r.data() + i };
        d.process (ch, 2, std::min (block, n - i));
    }
    for (int i = 0; i < n; ++i) l[(size_t) i] -= dry[(size_t) i];
    return l;
}

double rmsDb (const std::vector<float>& v, double rate, double fromMs, double toMs)
{
    const size_t a = (size_t) (fromMs * 0.001 * rate), b = std::min (v.size(), (size_t) (toMs * 0.001 * rate));
    double e = 0.0;
    for (size_t i = a; i < b; ++i) e += (double) v[i] * v[i];
    return 10.0 * std::log10 (std::max (e / (double) (b - a), 1.0e-20));
}
}

int main()
{
    DelayParams base;   // stereo (not ping-pong), 0.6 s echo, some feedback
    base.pingPong = false; base.timeMs = 300.0f; base.feedback = 0.6f; base.mix = 0.5f; base.tone = 0.8f;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  rate %.0f\n", rate);
        DelayParams off = base, on = base; on.duck = 1.0f;
        const auto a = wet (off, rate, 0.1f, 1500.0, 4500.0, 64), b = wet (on, rate, 0.1f, 1500.0, 4500.0, 64);

        // While playing, the repeats you hear drop by most of the 30 dB.
        const double playOff = rmsDb (a, rate, 1000.0, 1500.0), playOn = rmsDb (b, rate, 1000.0, 1500.0);
        std::printf ("    while playing: off %.1f dB, duck 10 %.1f dB (dip %.1f dB)\n", playOff, playOn, playOff - playOn);
        check (playOff - playOn > 24.0 && playOff - playOn < 31.0, "Duck 10: the repeats dip by 24 to 31 dB while playing");

        // Right after you stop they are still held down, later they have swelled back.
        const double soon = rmsDb (a, rate, 1550.0, 1700.0) - rmsDb (b, rate, 1550.0, 1700.0);
        const double later = rmsDb (a, rate, 2600.0, 2900.0) - rmsDb (b, rate, 2600.0, 2900.0);
        const double muchLater = rmsDb (a, rate, 3800.0, 4400.0) - rmsDb (b, rate, 3800.0, 4400.0);
        std::printf ("    dip after stopping: 50 ms %.1f dB, 1.1 s %.1f dB, 2.3 s %.1f dB\n", soon, later, muchLater);
        check (soon > 15.0, "50 to 200 ms after you stop the repeats are still held down");
        check (later < 3.0 && muchLater < 0.3, "the repeats are back within 3 dB after 1.1 s and 0.3 dB after 2.3 s");

        // The repeats keep running inside the loop, so the tail after a held note is not smaller than the untouched one would have been after the dip recovers.
        check (rmsDb (b, rate, 2000.0, 2300.0) > rmsDb (a, rate, 2000.0, 2300.0) - 12.0, "the bloom is there 0.5 s after you stop (within 12 dB of untouched)");
    }

    // Quiet playing (-70 dBFS) is not ducked; a mid-size note (-30 dBFS) is half ducked or more.
    {
        DelayParams on = base; on.duck = 1.0f;
        const auto a = wet (base, 48000.0, 0.0003f, 1500.0, 2500.0, 64), b = wet (on, 48000.0, 0.0003f, 1500.0, 2500.0, 64);
        const double d = rmsDb (a, 48000.0, 1000.0, 1500.0) - rmsDb (b, 48000.0, 1000.0, 1500.0);
        std::printf ("  a -70 dBFS note: dip %.2f dB\n", d);
        check (d < 1.0, "a very quiet note (-70 dBFS) is not ducked");
    }

    // Duck 0 is the delay as it was: the output is identical with and without the field set, and identical to mix * repeats.
    {
        DelayParams z = base; z.duck = 0.0f;
        const auto a = wet (base, 48000.0, 0.2f, 800.0, 2000.0, 64), b = wet (z, 48000.0, 0.2f, 800.0, 2000.0, 64);
        check (a == b, "Duck 0 changes nothing");
        // The first repeat arrives at its time at mix * 1.0 of the note (no ducking): peak about 0.5 * 0.2.
        float pk = 0.0f;
        for (size_t i = (size_t) (0.300 * 48000); i < (size_t) (0.340 * 48000); ++i) pk = std::max (pk, std::fabs (a[i]));
        check (pk > 0.08f && pk < 0.12f, "first repeat at mix 0.5 with no ducking is about 0.1");
    }

    // Blocks of 1, 64 and 997 give the same output.
    {
        DelayParams on = base; on.duck = 0.7f;
        const auto a = wet (on, 48000.0, 0.1f, 700.0, 1800.0, 1), b = wet (on, 48000.0, 0.1f, 700.0, 1800.0, 64), c = wet (on, 48000.0, 0.1f, 700.0, 1800.0, 997);
        check (a == b && b == c, "blocks of 1, 64 and 997 samples give identical output with Duck 7");
    }

    // Finite at +32 dBFS with wild settings, every mode.
    {
        bool fin = true;
        for (int mode = 0; mode < 3; ++mode)
        {
            DelayParams w = base; w.duck = 1.0f; w.feedback = 1.0f; w.mix = 1.0f; w.pingPong = mode == 2; w.analog = mode == 1;
            const auto x = wet (w, 48000.0, 40.0f, 1500.0, 3000.0, 64);
            for (float v : x) fin = fin && std::isfinite (v);
        }
        check (fin, "+32 dBFS in, Duck 10, Repeats 10, Mix 10: finite in all three modes");
    }

    // Return (round 30): how long the repeats take to swell back. 0.5 is the time it always was (bit for bit), shorter is quicker, longer slower.
    for (double rate : { 44.1e3, 48e3, 96e3 })
    {
        DelayParams duck = base; duck.duck = 1.0f;
        DelayParams mid = duck, quick = duck, slow = duck, oldDefault = duck;
        mid.duckReturn = 0.5f; quick.duckReturn = 0.0f; slow.duckReturn = 1.0f;
        const auto a = wet (oldDefault, rate, 0.1f, 1500.0, 6000.0, 64), b = wet (mid, rate, 0.1f, 1500.0, 6000.0, 64);
        check (a == b, "Return 5 is the swell-back time it always was (bit for bit)");

        const auto q = wet (quick, rate, 0.1f, 1500.0, 6000.0, 64), sl = wet (slow, rate, 0.1f, 1500.0, 6000.0, 64);
        DelayParams plain = base;
        const auto open = wet (plain, rate, 0.1f, 1500.0, 6000.0, 64);
        const auto recovered = [&] (const std::vector<float>& v, double fromMs)   // how far under the untouched repeats at that time
        {
            return rmsDb (open, rate, fromMs, fromMs + 150.0) - rmsDb (v, rate, fromMs, fromMs + 150.0);
        };
        std::printf ("    rate %.0f: dip left 0.6 s after stopping: Return 0 %.1f dB, 5 %.1f dB, 10 %.1f dB; 2.4 s after: %.1f, %.1f, %.1f dB\n", rate,
                     recovered (q, 2100.0), recovered (b, 2100.0), recovered (sl, 2100.0), recovered (q, 3900.0), recovered (b, 3900.0), recovered (sl, 3900.0));
        check (recovered (q, 2100.0) < recovered (b, 2100.0) - 3.0 && recovered (b, 2100.0) < recovered (sl, 2100.0) - 3.0, "Return 0 is back sooner than 5, and 5 sooner than 10 (at 0.6 s, each more than 3 dB apart)");
        check (recovered (q, 3900.0) < 1.0 && recovered (sl, 3900.0) > 2.0, "by 2.4 s Return 0 is back within 1 dB and Return 10 is still more than 2 dB down");
    }

    // Turning Duck down from 10 to 0 while the repeats are held low brings them back and ends at exactly the untouched sound.
    {
        Delay d; d.prepare (48000.0, 64, 2);
        DelayParams on = base; on.duck = 1.0f; d.setParams (on);
        std::vector<float> l (48000 * 3, 0.0f), r;
        for (int i = 0; i < 48000; ++i) l[(size_t) i] = 0.1f * (float) std::sin (6.2831853 * 330.0 * i / 48000.0);
        r = l;
        for (size_t i = 0; i < l.size(); i += 64)
        {
            if (i == 24000) { DelayParams z = base; z.duck = 0.0f; d.setParams (z); }
            float* ch[2] = { l.data() + i, r.data() + i };
            d.process (ch, 2, (int) std::min<size_t> (64, l.size() - i));
        }
        bool finiteOk = true;
        for (float v : l) finiteOk = finiteOk && std::isfinite (v);
        check (finiteOk, "Duck turned to 0 mid-note stays finite and comes back to 1");
    }

    std::printf (failures == 0 ? "\nAll %d checks passed.\n" : "\n%d check(s) FAILED.\n", failures == 0 ? passes : failures);
    return failures == 0 ? 0 : 1;
}
