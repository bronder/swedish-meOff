#include "Notes.h"
#include "Resample.h"
#include <algorithm>
#include <complex>
#include <numeric>

namespace tab
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
double round3 (double v) { return std::nearbyint (v * 1000.0) / 1000.0; }
double nanMedian (std::vector<double> v) { std::sort (v.begin(), v.end()); const size_t n = v.size(); return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }
std::vector<double> sliceNoNaN (const std::vector<double>& m, long a, long b)
{
    std::vector<double> r; a = std::max (0L, a); b = std::min ((long) m.size(), b);
    for (long i = a; i < b; ++i) if (!std::isnan (m[(size_t) i])) r.push_back (m[(size_t) i]);
    return r;
}

// technique._dips: does the sound die away between two attacks?
bool dips (const std::vector<double>& E, double a, double b, double minDip = 8.0)
{
    if (E.empty() || b - a < 0.06) return false;
    const long ia = (long) ((a - 0.01) / 0.005), ib = (long) ((b - 0.01) / 0.005);
    if (ib >= (long) E.size() || ib - ia < 8 || ia < 0) return false;
    double peak = -1e300; for (long i = ia; i < ia + 7; ++i) peak = std::max (peak, E[(size_t) i]);
    double low = peak; if (ib - 1 > ia + 7) { low = 1e300; for (long i = ia + 7; i < ib - 1; ++i) low = std::min (low, E[(size_t) i]); }
    return peak - low >= minDip && E[(size_t) std::min (ib + 4, (long) E.size() - 1)] - low >= minDip;
}

void fftInPlace (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2 * kPi / (double) len; const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w (1); for (size_t k = 0; k < len / 2; ++k) { auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
}

// ideas.partial_rise: how much louder (dB) the upper partials of `midi` are just after t than just before.
double partialRise (const std::vector<float>& xp, double t, int midi)
{
    const double sr = kCurveRate, f0 = 440.0 * std::pow (2.0, (midi - 69) / 12.0), df = sr / 16384.0; const int N = 16384;
    auto level = [&] (double u0, double u1, std::vector<double>& out) -> bool
    {
        const long a = (long) (std::max (0.0, u0) * sr), b = std::min ((long) xp.size(), (long) (std::max (0.0, u1) * sr));
        const long len = b - a; if (len < 256) return false;
        std::vector<std::complex<double>> buf ((size_t) N, 0.0); double wsum = 0;
        for (long i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) (len - 1)); wsum += w; buf[(size_t) i] = xp[(size_t) (a + i)] * w; }
        fftInPlace (buf);
        out.clear();
        for (int h = 2; h <= 4; ++h)
        {
            const long lo = (long) (f0 * h * 0.985 / df), hi = (long) (f0 * h * 1.015 / df) + 1; double mx = 0;
            for (long k = lo; k < hi && k <= N / 2; ++k) mx = std::max (mx, std::abs (buf[(size_t) k]) / (wsum / 2));
            out.push_back (mx);
        }
        return true;
    };
    std::vector<double> A, B;
    if (!level (t + 0.02, t + 0.08, A) || !level (t - 0.10, t - 0.03, B)) return -99.0;
    double best = -1e300; for (size_t i = 0; i < 3; ++i) best = std::max (best, 20 * std::log10 ((A[i] + 1e-6) / (B[i] + 1e-6)));
    return best;
}
}

Curves computeCurves (const float* mono, size_t n, int sampleRate, double peakLevel)
{
    float peak = 1e-9f; for (size_t i = 0; i < n; ++i) peak = std::max (peak, std::fabs (mono[i]));
    std::vector<float> x (n); for (size_t i = 0; i < n; ++i) x[i] = peakLevel > 0 ? mono[i] / peak * (float) peakLevel : mono[i];
    Curves c; c.x22k = resample (x.data(), n, sampleRate, kCurveRate);
    c.pitch = pitchCurve (c.x22k); c.env = envCurve (c.x22k); c.attack = attackCurve (c.x22k);
    return c;
}

std::vector<Note> recoverLegato (const Curves& c, std::vector<Note> notes, double minLen)
{
    const auto& m = c.pitch; const long n = (long) m.size(); std::vector<Note> added;
    std::vector<double> r (m.size()); for (size_t i = 0; i < m.size(); ++i) r[i] = std::isnan (m[i]) ? kNaN : std::nearbyint (m[i]);
    long i = 0;
    while (i < n)
    {
        if (std::isnan (m[(size_t) i])) { ++i; continue; }
        long j = i; while (j + 1 < n && !std::isnan (m[(size_t) j + 1]) && r[(size_t) j + 1] == r[(size_t) i]) ++j;
        const double t0 = (double) i / 100.0, t1 = (double) (j + 1) / 100.0; const int mid = (int) r[(size_t) i];
        double dev = 0; for (long k = i; k <= j; ++k) dev += std::fabs (m[(size_t) k] - r[(size_t) i]); dev /= (double) (j - i + 1);
        if ((double) (j - i + 1) * 0.01 >= minLen - 1e-12 && mid >= 40 && mid <= 88 && dev < 0.3)
        {
            bool near = false, octave = false;
            for (auto& nt : notes)
            {
                if (nt.midi == mid && nt.start <= t1 && nt.end + 0.12 >= t0) near = true;
                const int d = std::abs (nt.midi - mid);
                if ((d == 12 || d == 19 || d == 24) && nt.start <= t0 && t0 <= nt.end + 0.12) octave = true;
            }
            const Note* before = nullptr; for (auto& nt : notes) if (nt.start < t0) before = &nt;
            auto prior = sliceNoNaN (m, std::max (0L, i - 8), std::max (0L, i - 2));
            const bool step = prior.size() >= 3 && std::fabs (nanMedian (prior) - mid) >= 0.6 && std::fabs (nanMedian (prior) - mid) <= 7.0;
            if (!near && !octave && step && before && before->end + 0.5 >= t0 && before->midi != mid)
            { Note a; a.start = round3 (t0); a.end = round3 (t1); a.midi = mid; a.strength = 0.3; a.legato = true; added.push_back (a); }
        }
        i = j + 1;
    }
    notes.insert (notes.end(), added.begin(), added.end());
    std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    return notes;
}

std::vector<Note> recoverRepeats (const Curves& c, std::vector<Note> notes)
{
    const auto& at = c.attack.t; const auto& af = c.attack.flux; const auto& E = c.env; const auto& m = c.pitch;
    if (af.size() < 3) return notes;
    const double prom = std::max (percentile (af, 75), 4.0); const int dist = (int) (0.05 / (at[1] - at[0]));
    const auto pk = findPeaks (af, prom, dist);
    std::vector<Note> added;
    for (int p : pk)
    {
        const double t = at[(size_t) p];
        if (af[(size_t) p] < 12) continue;
        bool taken = false; for (auto& nt : notes) if (nt.start - t >= -0.06 && nt.start - t <= 0.15) taken = true;
        for (auto& nt : added) if (nt.start - t >= -0.06 && nt.start - t <= 0.15) taken = true;
        if (taken) continue;
        const Note* prior = nullptr;
        for (auto& nt : notes) if (nt.start < t && (!prior || nt.start >= prior->start)) prior = &nt;
        for (auto& nt : added) if (nt.start < t && (!prior || nt.start >= prior->start)) prior = &nt;
        if (!prior || !(t - prior->start >= 0.06 && t - prior->start <= 0.6)) continue;
        const bool dip = dips (E, t - 0.12, t, 6.0) || dips (E, std::max (prior->start, t - 0.2), t, 6.0);
        int mid = prior->midi; const double rise = partialRise (c.x22k, t, mid);
        const long i5 = (long) (t / 0.005); double jump = 0;
        if (i5 > 18 && i5 < (long) E.size() - 10)
        {
            double hi = -1e300, lo = 1e300;
            for (long i = i5 + 2; i < i5 + 9; ++i) hi = std::max (hi, E[(size_t) i]);
            for (long i = std::max (0L, i5 - 18); i < std::max (1L, i5 - 2); ++i) lo = std::min (lo, E[(size_t) i]);
            jump = hi - lo;
        }
        const double a = af[(size_t) p];
        const bool ok = (a >= 18 && dip) || (a >= 25 && rise >= 7.0) || rise >= 20.0 || (a >= 20 && jump >= 9.0);
        if (!ok) continue;
        double nxt = t + 0.30;
        for (int q : pk) if (at[(size_t) q] > t + 0.03) nxt = std::min (nxt, at[(size_t) q]);
        for (auto& nt : notes) if (nt.start > t + 0.03) nxt = std::min (nxt, nt.start);
        const long la = (long) ((t + 0.10) * 100), lb = (long) (std::min (t + 0.30, nxt - 0.02) * 100);
        auto late = sliceNoNaN (m, la, lb);
        if (late.size() >= 3)
        {
            std::vector<double> half (late.begin() + (long) (late.size() / 2), late.end()); const double med = nanMedian (half);
            if (med <= mid - 0.45) mid -= 1; else if (med >= mid + 1.4) mid = (int) std::nearbyint (med);
        }
        Note nn; nn.start = round3 (t); nn.end = round3 (t + 0.12); nn.midi = mid; nn.strength = 0.3; nn.repeat = true; added.push_back (nn);
    }
    notes.insert (notes.end(), added.begin(), added.end());
    std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    return notes;
}

std::vector<Note> findNotes (const BasicPitch& model, const float* mono, size_t n, int sr, Curves* curvesOut)
{
    auto ev = tidyNotes (decodeNotes (model.run (mono, n, sr)));
    std::vector<Note> notes; for (auto& e : ev) { Note k; k.start = round3 (e.start); k.end = round3 (e.end); k.midi = e.midi; k.strength = e.strength; notes.push_back (k); }
    Curves c = computeCurves (mono, n, sr);
    notes = recoverRepeats (c, recoverLegato (c, notes));
    if (curvesOut) *curvesOut = std::move (c);
    return notes;
}
}
