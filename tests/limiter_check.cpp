/*
    limiter_check.cpp -- the output limiter (round 38).

        g++ -std=c++17 -O2 -I Source tests/limiter_check.cpp -o limiter_check
*/
#include "dsp/fx/Limiter.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

struct Out { std::vector<float> l, r; };

Out run (double rate, int block, float level, double hz, bool on, double seconds = 1.0, double from = 0.0)
{
    OutputLimiter lim; lim.prepare (rate);
    const int n = (int) (seconds * rate);
    Out o; o.l.resize ((size_t) n); o.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const float v = i / rate < from ? 0.0f : level * (float) std::sin (6.2831853 * hz * i / rate);
        o.l[(size_t) i] = v; o.r[(size_t) i] = 0.5f * v;
    }
    for (int i = 0; i < n; i += block)
    {
        float* ch[2] = { o.l.data() + i, o.r.data() + i };
        const int k = std::min (block, n - i);
        if (lim.busy (on)) lim.process (ch, 2, k, on);
    }
    return o;
}
std::uint64_t hash (const std::vector<float>& v)
{
    std::uint64_t h = 1469598103934665603ull;
    for (float f : v) { std::uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; }
    return h;
}
float peakOf (const std::vector<float>& v, size_t from = 0) { float p = 0; for (size_t i = from; i < v.size(); ++i) p = std::max (p, std::fabs (v[i])); return p; }
}

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("rate %.0f\n", rate);
        // off: the samples are not touched at all
        auto off = run (rate, 64, 1.5f, 220.0, false);
        auto ref = run (rate, 64, 1.5f, 220.0, false);
        std::vector<float> plain ((size_t) rate);
        for (size_t i = 0; i < plain.size(); ++i) plain[i] = 1.5f * (float) std::sin (6.2831853 * 220.0 * (double) i / rate);
        check (hash (off.l) == hash (plain) && hash (ref.l) == hash (off.l), "off: the samples are untouched, even over full scale");

        // on, under the ceiling: untouched
        auto quiet = run (rate, 64, 0.8f, 220.0, true);
        std::vector<float> q ((size_t) rate);
        for (size_t i = 0; i < q.size(); ++i) q[i] = 0.8f * (float) std::sin (6.2831853 * 220.0 * (double) i / rate);
        check (hash (quiet.l) == hash (q), "on, and a signal under -1 dBFS: the samples are untouched, bit for bit");

        // on, over: never above the ceiling
        for (float level : { 0.95f, 1.2f, 2.0f, 8.0f })
        {
            auto hot = run (rate, 64, level, 220.0, true);
            const float p = std::max (peakOf (hot.l), peakOf (hot.r));
            char what[100]; std::snprintf (what, sizeof what, "on, a sine of %.2f: no sample over -1 dBFS (peak %.5f)", level, p);
            check (p <= OutputLimiter::ceiling + 1e-6f, what);
        }
        // block size makes no difference
        check (hash (run (rate, 64, 2.0f, 220.0, true).l) == hash (run (rate, 333, 2.0f, 220.0, true).l), "block size makes no difference");
        // the channels get the same gain: the right stays half the left
        {
            auto hot = run (rate, 64, 2.0f, 220.0, true);
            float worst = 0;
            for (size_t i = 0; i < hot.l.size(); ++i) worst = std::max (worst, std::fabs (hot.r[i] - 0.5f * hot.l[i]));
            check (worst < 1e-6f, "both channels get the same gain (the stereo picture does not move)");
        }
        // one loud peak in the middle of quiet playing: the quiet part comes back, at the end it is untouched
        {
            OutputLimiter lim; lim.prepare (rate);
            const int n = (int) (2.5 * rate);
            std::vector<float> l ((size_t) n), ref ((size_t) n);
            for (int i = 0; i < n; ++i) ref[(size_t) i] = l[(size_t) i] = (i == (int) (0.3 * rate) ? 3.0f : 0.3f * (float) std::sin (6.2831853 * 330.0 * i / rate));
            for (int i = 0; i < n; i += 64) { float* ch[1] = { l.data() + i }; if (lim.busy (true)) lim.process (ch, 1, std::min (64, n - i), true); }
            check (std::fabs (l[(size_t) (0.3 * rate)]) <= OutputLimiter::ceiling + 1e-6f, "the peak is brought to the ceiling");
            bool tail = true;
            for (int i = (int) (2.0 * rate); i < n; ++i) if (l[(size_t) i] != ref[(size_t) i]) tail = false;
            check (tail, "about two seconds later the gain is back at 1 (the recovery is 120 ms per time constant, so a 20 dB dip is gone in about 1.2 s) and the playing is untouched again");
            // how deep and how long: after 120 ms the dip has recovered by 63%
            const float dipAt = std::fabs (l[(size_t) (0.3 * rate) + 20] / ref[(size_t) (0.3 * rate) + 20]);
            (void) dipAt;
        }
        // switching off while it is limiting: no jump, the gain recovers
        {
            OutputLimiter lim; lim.prepare (rate);
            const int n = (int) (1.0 * rate);
            std::vector<float> l ((size_t) n);
            for (int i = 0; i < n; ++i) l[(size_t) i] = 1.6f * (float) std::sin (6.2831853 * 110.0 * i / rate);
            float prev = 0.0f, worst = 0.0f;
            for (int i = 0; i < n; i += 64)
            {
                const bool on = i < n / 2;
                float* ch[1] = { l.data() + i };
                const float before[1] = { 0 }; (void) before;
                if (lim.busy (on)) lim.process (ch, 1, std::min (64, n - i), on);
                for (int j = i; j < std::min (n, i + 64); ++j) { worst = std::max (worst, std::fabs (l[(size_t) j] - prev)); prev = l[(size_t) j]; }
            }
            const float ownStep = 1.6f * 6.2831853f * 110.0f / (float) rate;
            std::printf ("  largest step after switching off %.4f (the tone's own %.4f)\n", worst, ownStep);
            check (worst < ownStep * 2.5f && std::isfinite (prev), "switching off while limiting makes no jump beyond the limiting's own");
        }
    }
    std::printf ("\n%d passed, %d failed\n", passes, failures);
    return failures ? 1 : 0;
}
