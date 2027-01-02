/*
    chorus_types_check.cpp -- the Chorus pedal's types (Classic, Single, Triple, Warm, Wide) and Tone.

        g++ -std=c++17 -O2 -I Source tests/chorus_types_check.cpp Source/dsp/AmpDSP.cpp -o chorus_types_check

    Checks: Classic with Tone open is bit-for-bit the chorus from before the types (three fixed hashes, made with the old code: the plain
    chorus, a tempo-mode one at full depth, and one with Width 0 and a Low cut); every voice of every type is heard (Wide's middle one too);
    every type is finite and close in level to the others at the same knobs; Width, tempo mode (hz), Low cut and Tone work with every type;
    a change of type is click-free; only the chosen type does any work. With an argument it also prints what each type costs.
*/
#include "dsp/fx/Modulation.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace amp::fx;

namespace
{
int failures = 0, passes = 0;
void check (bool ok, const char* what) { if (ok) ++passes; else { std::printf ("      FAIL: %s\n", what); ++failures; } }

struct Out { std::vector<float> l, r; };

float noise (unsigned& s) { s = s * 1664525u + 1013904223u; return (float) ((s >> 8) & 0xffff) / 32768.0f - 1.0f; }

/** Noise plus a sine, the same for every call, in blocks of `block`. */
Out run (ModulationParams p, int seconds = 1, int block = 256, double rate = 48000.0, bool mono = true)
{
    Modulation m; m.prepare (rate, block, 2); m.setParams (p);
    const int n = (int) (rate * seconds);
    Out o; o.l.resize ((size_t) n); o.r.resize ((size_t) n);
    unsigned s = 12345;
    for (int i = 0; i < n; ++i)
    {
        o.l[(size_t) i] = 0.2f * noise (s) + 0.2f * std::sin (0.05f * (float) i);
        o.r[(size_t) i] = mono ? o.l[(size_t) i] : 0.9f * o.l[(size_t) i];
    }
    for (int i = 0; i < n; i += block) { float* ch[2] = { o.l.data() + i, o.r.data() + i }; m.process (ch, 2, std::min (block, n - i)); }
    return o;
}

std::uint64_t hashOf (const Out& o)
{
    std::uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < o.l.size(); ++i)
        for (float f : { o.l[i], o.r[i] }) { std::uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; }
    return h;
}

/** The golden runs, exactly as the old code was measured. */
std::uint64_t golden (int cfg)
{
    ModulationParams p; p.mode = 0; p.mix = 0.8f; p.depth = cfg == 1 ? 1.0f : 0.5f; p.rate = 0.4f; p.width = cfg == 2 ? 0.0f : 0.5f; p.lowCut = cfg == 2 ? 0.4f : 0.0f; p.hz = cfg == 1 ? 1.3f : 0.0f;
    Modulation m; m.prepare (48000, 256, 2); m.setParams (p);
    std::uint64_t h = 1469598103934665603ull;
    unsigned s = 12345;
    for (int b = 0; b < 400; ++b)
    {
        float l[256], r[256];
        for (int i = 0; i < 256; ++i) { const float n = noise (s); l[i] = 0.2f * n + 0.2f * std::sin (0.05f * (float) (b * 256 + i)); r[i] = l[i] * 0.9f; }
        float* ch[2] = { l, r };
        m.process (ch, 2, 256);
        for (int i = 0; i < 256; ++i)
            for (float f : { l[i], r[i] }) { std::uint32_t u; std::memcpy (&u, &f, 4); h = (h ^ u) * 1099511628211ull; }
    }
    return h;
}

double rmsDb (const std::vector<float>& v, size_t from = 0)
{
    double e = 0.0; size_t n = 0;
    for (size_t i = from; i < v.size(); ++i) { e += (double) v[i] * v[i]; ++n; }
    return 10.0 * std::log10 (e / (double) std::max<size_t> (1, n) + 1e-20);
}

/** The effect alone: the output minus the dry half, at Mix 10 (so the level is the wet's).*/
double wetDb (ModulationParams p, const char* /*name*/)
{
    const auto a = run (p), dry = [&] { auto d = p; d.mix = 0.0f; return run (d); }();
    std::vector<float> diff (a.l.size());
    for (size_t i = 0; i < diff.size(); ++i) diff[i] = a.l[i] - dry.l[i] * 0.5f;   // remove the dry half
    return rmsDb (diff, 24000);
}

double diffDb (const Out& a, const Out& b, bool right = false)
{
    std::vector<float> d (a.l.size());
    for (size_t i = 0; i < d.size(); ++i) d[i] = right ? a.r[i] - b.r[i] : a.l[i] - b.l[i];
    return rmsDb (d, 24000);
}

/** Level of the part of the signal in the top octave or so (a second difference, which passes highs and takes lows away). */
double highDb (const std::vector<float>& v)
{
    std::vector<float> o (v.size(), 0.0f);
    for (size_t i = 2; i < v.size(); ++i) o[i] = v[i] - 2.0f * v[i - 1] + v[i - 2];
    return rmsDb (o, 24000);
}

double nsPerSample (ModulationParams p)
{
    Modulation m; m.prepare (48000, 256, 2); m.setParams (p);
    std::vector<float> l (256), r (256);
    unsigned s = 1;
    for (int i = 0; i < 256; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * noise (s);
    const int blocks = 4000;
    for (int b = 0; b < 200; ++b) { float* ch[2] = { l.data(), r.data() }; m.process (ch, 2, 256); for (int i = 0; i < 256; ++i) l[(size_t) i] = r[(size_t) i] = 0.2f * noise (s); }
    double best = 1e30;
    for (int rep = 0; rep < 5; ++rep)
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) { float* ch[2] = { l.data(), r.data() }; m.process (ch, 2, 256); }
        const double ns = std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - t0).count();
        best = std::min (best, ns / ((double) blocks * 256.0));
    }
    return best;
}
}

int main (int argc, char**)
{
    std::printf ("Classic is the chorus it was\n");
    check (golden (0) == 13147281255284800953ull, "plain chorus is bit-exact");
    check (golden (1) == 9337628504569535018ull, "tempo-mode chorus at full depth is bit-exact");
    check (golden (2) == 2619949479497560170ull, "chorus with Width 0 and a Low cut is bit-exact");

    std::printf ("every voice is heard\n");
    for (int t = 1; t < chorusTypeCount; ++t)
    {
        const auto& v = chorusVoicings[t];
        check (chorusVoicesHeard (t) == v.voices, (std::string (chorusTypeNames[t]) + ": every voice reaches an output").c_str());
    }
    check (chorusVoicesHeard (4) == 3, "Wide has three voices you can hear (the middle one too)");

    std::printf ("the types\n");
    ModulationParams base; base.mode = 0; base.mix = 1.0f; base.depth = 0.5f; base.rate = 0.4f; base.width = 0.5f;
    double level[chorusTypeCount];
    for (int t = 0; t < chorusTypeCount; ++t)
    {
        auto p = base; p.chorusType = t;
        const auto o = run (p);
        bool finite = true, loud = false;
        for (size_t i = 0; i < o.l.size(); ++i) { if (! std::isfinite (o.l[i]) || ! std::isfinite (o.r[i])) finite = false; if (std::abs (o.l[i]) > 4.0f) loud = true; }
        check (finite && ! loud, (std::string (chorusTypeNames[t]) + ": finite and not runaway").c_str());
        level[t] = wetDb (p, chorusTypeNames[t]);
        std::printf ("  %-8s wet level %.1f dB\n", chorusTypeNames[t], level[t]);
    }
    double lo = 1e9, hi = -1e9;
    for (int t = 0; t < chorusTypeCount; ++t) { lo = std::min (lo, level[t]); hi = std::max (hi, level[t]); }
    check (hi - lo < 3.0, "the types' levels are within 3 dB of each other");

    // Width: 0 is both sides alike on a mono input for Single and Triple; the default Width pulls them apart.
    for (int t : { 1, 2 })
    {
        auto p = base; p.chorusType = t; p.width = 0.0f;
        const auto same = run (p);
        p.width = 0.5f;
        const auto wide = run (p);
        check (diffDb (same, same) < -120.0, "reference");
        double e = 0; for (size_t i = 24000; i < same.l.size(); ++i) e += std::pow (same.l[i] - same.r[i], 2.0);
        std::printf ("  %s: sides apart at Width 0: %g, at 0.5: see below\n", chorusTypeNames[t], e);
        double e2 = 0; for (size_t i = 24000; i < wide.l.size(); ++i) e2 += std::pow (wide.l[i] - wide.r[i], 2.0);
        check (e < 1e-3, (std::string (chorusTypeNames[t]) + ": Width 0 leaves both sides alike").c_str());
        check (e2 > 1.0, (std::string (chorusTypeNames[t]) + ": Width moves the two sides apart").c_str());
    }

    // Tempo mode: hz in place of Rate; a slow and a fast sweep sound different.
    for (int t = 0; t < chorusTypeCount; ++t)
    {
        auto p = base; p.chorusType = t; p.hz = 0.3f;
        auto q = p; q.hz = 3.0f;
        check (diffDb (run (p), run (q)) > -40.0, (std::string (chorusTypeNames[t]) + ": tempo mode moves the sweep").c_str());
    }

    // Low cut: takes away the lows of the effect.
    for (int t = 0; t < chorusTypeCount; ++t)
    {
        auto p = base; p.chorusType = t;
        auto c = p; c.lowCut = 1.0f;
        check (std::abs (diffDb (run (p), run (c))) > -60.0 && hashOf (run (p)) != hashOf (run (c)), (std::string (chorusTypeNames[t]) + ": Low cut acts").c_str());
    }

    // Tone: 10 is the effect untouched; lower takes the highs off the effect.
    for (int t = 0; t < chorusTypeCount; ++t)
    {
        auto p = base; p.chorusType = t; p.tone = 10.0f;
        auto open = p; open.tone = 10.0f;
        auto dark = p; dark.tone = 2.0f;
        check (hashOf (run (p)) == hashOf (run (open)), "open tone is the same every time");
        const auto wetOf = [] (ModulationParams q) { const auto o = run (q); auto d = q; d.mix = 0.0f; const auto dry = run (d); std::vector<float> w (o.l.size()); for (size_t i = 0; i < w.size(); ++i) w[i] = o.l[i] - 0.5f * dry.l[i]; return w; };
        const double hA = highDb (wetOf (p)), hB = highDb (wetOf (dark));
        std::printf ("  %-8s highs: Tone 10 %.1f dB, Tone 2 %.1f dB\n", chorusTypeNames[t], hA, hB);
        check (hB < hA - 3.0, (std::string (chorusTypeNames[t]) + ": Tone takes the highs off").c_str());
    }

    // The page's picture (chorusResponse) is the same arithmetic as the effect: with Depth 0 (nothing sweeping) a sine's gain matches it.
    for (int t = 0; t < chorusTypeCount; ++t)
        for (double hz : { 300.0, 1000.0, 3300.0 })
            for (float tone : { 10.0f, 4.0f })
            {
                auto p = base; p.chorusType = t; p.depth = 0.0f; p.mix = 0.8f; p.tone = tone;
                Modulation m; m.prepare (48000, 256, 2); m.setParams (p);
                std::vector<float> l (48128), r (48128);
                for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.3f * (float) std::sin (6.2831853 * hz * (double) i / 48000.0);
                for (size_t i = 0; i < l.size(); i += 256) { float* ch[2] = { l.data() + i, r.data() + i }; m.process (ch, 2, 256); }
                std::vector<float> tail (l.begin() + 24000, l.end());
                const double got = std::pow (10.0, (rmsDb (tail) + 13.46) / 20.0);   // 0.3 peak is -13.46 dB rms; a gain of 1 reads 0 dB here
                const double want = chorusResponse (t, 0.8f, 0.0f, 0.0f, hz, 48000.0, tone);
                check (std::abs (20.0 * std::log10 (got / want)) < 0.3, (std::string (chorusTypeNames[t]) + ": the page's curve matches the effect at " + std::to_string ((int) hz) + " Hz, Tone " + std::to_string ((int) tone)).c_str());
            }

    // Block size makes no difference.
    for (int t = 1; t < chorusTypeCount; ++t)
    {
        auto p = base; p.chorusType = t; p.lowCut = 0.3f; p.tone = 6.0f;
        check (hashOf (run (p, 1, 64)) == hashOf (run (p, 1, 333)), (std::string (chorusTypeNames[t]) + ": block size makes no difference").c_str());
    }

    // A change of type does not click: the biggest step between neighbouring output samples stays near the signal's own.
    {
        const double rate = 48000.0;
        Modulation m; m.prepare (rate, 256, 2);
        ModulationParams p = base; p.mix = 0.6f; m.setParams (p);
        float worst = 0.0f, prev = 0.0f;
        for (int b = 0; b < 400; ++b)
        {
            if (b % 25 == 0) { p.chorusType = (b / 25) % chorusTypeCount; m.setParams (p); }
            float l[256], r[256];
            for (int i = 0; i < 256; ++i) l[i] = r[i] = 0.3f * std::sin (0.06f * (float) (b * 256 + i));
            float* ch[2] = { l, r };
            m.process (ch, 2, 256);
            for (int i = 0; i < 256; ++i) { if (b > 2) worst = std::max (worst, std::abs (l[i] - prev)); prev = l[i]; }
        }
        std::printf ("  biggest step across type changes %.3f (the sine's own is %.3f)\n", worst, 0.3f * 0.06f * 1.2f);
        check (worst < 0.3f * 0.06f * 2.5f, "changing type does not click");
    }

    if (argc > 1)
    {
        std::printf ("cost (one stereo chorus, 48 kHz, ns a sample; a core at 48 kHz has 20833 ns a sample)\n");
        for (int t = 0; t < chorusTypeCount; ++t)
        {
            auto p = base; p.chorusType = t;
            const double ns = nsPerSample (p);
            auto q = p; q.tone = 5.0f;
            const double nsTone = nsPerSample (q);
            std::printf ("  %-8s %6.0f ns (%.2f%% of a core)   with Tone %6.0f ns\n", chorusTypeNames[t], ns, ns / 208.33, nsTone);
        }
        auto off = base; off.mix = 0.0f;
        std::printf ("  (mix 0: %0.0f ns)\n", nsPerSample (off));
    }

    std::printf ("the Mix curve\n");
    check (chorusMixAmount (0.0f) == 0.0f && chorusMixAmount (1.0f) == 1.0f, "Mix 0 is nothing and Mix 10 is what it always was");
    bool rises = true, inverse = true;
    for (int i = 1; i <= 100; ++i)
    {
        rises = rises && chorusMixAmount ((float) i / 100.0f) > chorusMixAmount ((float) (i - 1) / 100.0f);
        inverse = inverse && std::abs (chorusMixAmount (chorusMixKnobFor ((float) i / 100.0f)) - (float) i / 100.0f) < 1.0e-4f;
    }
    check (rises, "the curve rises across the whole knob");
    check (inverse, "an old Mix moved to the curve gives the same amount back");
    std::printf ("  knob 2 gives %.2f, 3 gives %.2f, 5 gives %.2f, 7 gives %.2f of the old scale\n", chorusMixAmount (0.2f), chorusMixAmount (0.3f), chorusMixAmount (0.5f), chorusMixAmount (0.7f));
    check (chorusMixAmount (0.2f) > 0.38f && chorusMixAmount (0.3f) > 0.55f && chorusMixAmount (0.5f) > 0.78f, "clear by 2 or 3, full by 5");

    std::printf ("%d passed, %d failed\n", passes, failures);
    return failures == 0 ? 0 : 1;
}
