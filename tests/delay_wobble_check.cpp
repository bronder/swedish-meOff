/*
    delay_wobble_check.cpp -- the Delay's Wobble knob (round 33): how far the Analog type's echo time drifts.

        g++ -std=c++17 -O2 -I Source tests/delay_wobble_check.cpp -o delay_wobble_check
*/
#include "dsp/fx/Delay.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

/** A 330 Hz tone (0.2 s) into the analog delay; the left channel of the result. */
std::vector<float> run (DelayParams p, double rate, int block, double seconds = 3.0)
{
    Delay d;
    d.prepare (rate, block, 2);
    d.setParams (p);
    const int n = (int) (seconds * rate);
    std::vector<float> l ((size_t) n), r ((size_t) n);
    for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = i < (int) (0.2 * rate) ? 0.2f * (float) std::sin (6.2831853 * 330.0 * i / rate) : 0.0f;
    for (int i = 0; i < n; i += block)
    {
        float* ch[2] = { l.data() + i, r.data() + i };
        d.process (ch, 2, std::min (block, n - i));
    }
    return l;
}

std::uint64_t hash (const std::vector<float>& v)
{
    std::uint64_t h = 1469598103934665603ull;
    for (float f : v) { std::uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; }
    return h;
}

/** Impulses every 90 ms for 2.2 s into the Analog delay (no repeats of repeats, all wet); how far the echoes' arrival times move: the spread of
    (echo time minus impulse time) in ms. */
double spreadMs (DelayParams p, double rate)
{
    p.feedback = 0.0f; p.mix = 1.0f; p.tone = 1.0f;
    const int n = (int) (3.2 * rate), gap = (int) (0.09 * rate);
    std::vector<float> l ((size_t) n, 0.0f), r ((size_t) n, 0.0f);
    std::vector<int> at;
    for (int i = (int) (0.6 * rate); i < (int) (2.8 * rate); i += gap) { l[(size_t) i] = r[(size_t) i] = 0.5f; at.push_back (i); }
    const auto dry = l;
    float* ch[2] = { l.data(), r.data() };
    Delay d; d.prepare (rate, 64, 2); d.setParams (p);
    for (int i = 0; i < n; i += 64) { float* c[2] = { l.data() + i, r.data() + i }; d.process (c, 2, std::min (64, n - i)); }
    (void) ch;
    double lo = 1e9, hi = -1e9;
    for (int i0 : at)
    {
        const int from = i0 + (int) (0.15 * rate), to = std::min (n - 1, i0 + (int) (0.25 * rate));
        int best = from; float bv = 0.0f;
        for (int i = from; i < to; ++i) { const float v = std::fabs (l[(size_t) i] - dry[(size_t) i]); if (v > bv) { bv = v; best = i; } }
        const double ms = (best - i0) * 1000.0 / rate;
        lo = std::min (lo, ms); hi = std::max (hi, ms);
    }
    return hi - lo;
}
}

int main()
{
    DelayParams base;
    base.pingPong = false; base.analog = true; base.timeMs = 200.0f; base.feedback = 0.5f; base.mix = 0.5f; base.tone = 0.8f;

    const std::uint64_t golden = 15797911695329913746ull;   // the hash of what the Analog delay gave before the Wobble knob existed

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("  rate %.0f\n", rate);
        DelayParams def = base;
        std::printf ("    hash default %llu\n", (unsigned long long) hash (run (def, rate, 64)));

        if (rate == 48000.0)
            check (hash (run (def, rate, 64)) == golden, "the default Wobble is the Analog delay bit for bit as it was");

        DelayParams five = base; five.wobble = 0.5f;
        check (run (five, rate, 64) == run (def, rate, 64), "Wobble 5 is the default");

        DelayParams zero = base; zero.wobble = 0.0f;
        DelayParams ten = base; ten.wobble = 1.0f;
        const auto z = run (zero, rate, 64), f = run (five, rate, 64), t = run (ten, rate, 64);
        (void) z; (void) f;
        const double cz = spreadMs (zero, rate), cf = spreadMs (five, rate), ct = spreadMs (ten, rate);
        std::printf ("    how far the echo time moves (spread, ms): wobble 0 %.3f, 5 %.3f, 10 %.3f (expect about 0, 1.4, 5.6)\n", cz, cf, ct);
        check (cz < 0.4 && cf > 3.0 * cz, "Wobble 0: the echo time is steady (what is left, under 0.4 ms, is how exactly the peak can be placed)");
        check (std::abs (cf - 1.4) < 0.15, "Wobble 5: the echo time moves 1.4 ms peak to peak (the old wobble)");
        check (std::abs (ct - 5.6) < 0.3, "Wobble 10: four times as far (5.6 ms)");

        // The same DelayParams but not analog: Wobble does nothing in Stereo or Ping-pong.
        DelayParams st = base; st.analog = false; DelayParams st0 = st; st0.wobble = 0.0f, st.wobble = 1.0f;
        check (run (st, rate, 64) == run (st0, rate, 64), "Wobble does nothing in the Stereo type");
        DelayParams pp = base; pp.analog = false; pp.pingPong = true; DelayParams pp0 = pp; pp0.wobble = 0.0f, pp.wobble = 1.0f;
        check (run (pp, rate, 64) == run (pp0, rate, 64), "Wobble does nothing in the Ping-pong type");

        // Block size makes no difference, everything stays finite at the extremes.
        const auto a = run (ten, rate, 1), b = run (ten, rate, 997);
        check (a == t && b == t, "blocks of 1, 64 and 997 give identical samples at Wobble 10");
        bool finite = true; float peak = 0.0f;
        for (float s : t) { finite = finite && std::isfinite (s); peak = std::max (peak, std::abs (s)); }
        check (finite && peak < 2.0f, "Wobble 10 stays finite and bounded");
        DelayParams wild = ten; wild.timeMs = 20.0f; wild.feedback = 1.0f;
        bool ok = true; for (float s : run (wild, rate, 64)) ok = ok && std::isfinite (s) && std::abs (s) < 20.0f;
        check (ok, "Wobble 10 at the shortest time (20 ms) with full repeats is finite");
    }

    std::printf ("%d checks passed, %d failed\n", passes, failures);
    return failures == 0 ? 0 : 1;
}
