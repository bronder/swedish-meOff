#include "Curves.h"
#include <algorithm>
#include <complex>
#include <numeric>

namespace tab
{
namespace
{
using cd = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

void fft (std::vector<cd>& a, bool inverse)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2 * kPi / (double) len * (inverse ? 1 : -1); const cd wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { cd w (1); for (size_t k = 0; k < len / 2; ++k) { cd u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
    if (inverse) for (auto& v : a) v /= (double) n;
}

// regularised incomplete beta for integer shape parameters a=2, b=18 (what pYIN uses for its threshold prior)
double betaCdf218 (double x)
{
    const int n = 19; double s = 0;
    auto binom = [] (int nn, int k) { double r = 1; for (int i = 1; i <= k; ++i) r = r * (nn - k + i) / i; return r; };
    for (int j = 2; j <= n; ++j) s += binom (n, j) * std::pow (x, j) * std::pow (1 - x, n - j);
    return s;
}
}

std::vector<double> pitchCurve (const std::vector<float>& y)
{
    const double sr = kCurveRate, fmin = 70, fmax = 1400; const int frameLen = 2048, hop = kCurveHop;
    const int pad = frameLen / 2;
    std::vector<double> yp ((size_t) pad * 2 + y.size(), 0.0); for (size_t i = 0; i < y.size(); ++i) yp[(size_t) pad + i] = y[i];
    const int nFrames = 1 + (int) (yp.size() - (size_t) frameLen) / hop;
    const int minPeriod = (int) std::floor (sr / fmax), maxPeriod = std::min ((int) std::ceil (sr / fmin), frameLen - 1);
    const int nLag = maxPeriod - minPeriod + 1;
    const int nThr = 100;
    std::vector<double> thr (nThr + 1), betaProbs (nThr);
    for (int i = 0; i <= nThr; ++i) thr[(size_t) i] = (double) i / nThr;
    for (int i = 0; i < nThr; ++i) betaProbs[(size_t) i] = betaCdf218 (thr[(size_t) i + 1]) - betaCdf218 (thr[(size_t) i]);
    const int binsPerSemi = 10;                                                  // resolution 0.1
    const int nBins = (int) std::floor (12.0 * binsPerSemi * std::log2 (fmax / fmin)) + 1;
    const double boltz = 2.0, noTroughProb = 0.01;
    const double tiny = 1.1754944e-38;
    const int nStates = 2 * nBins;

    // observation probabilities per frame, kept sparse: (state, prob) pairs, plus the unvoiced floor
    std::vector<std::vector<std::pair<int,double>>> obs ((size_t) nFrames);
    std::vector<double> voicedProb ((size_t) nFrames, 0.0);
    std::vector<cd> buf (4096); std::vector<double> yin ((size_t) maxPeriod + 1), acf ((size_t) maxPeriod + 1), cm ((size_t) maxPeriod + 1);
    for (int f = 0; f < nFrames; ++f)
    {
        const double* fr = yp.data() + (size_t) f * hop;
        std::fill (buf.begin(), buf.end(), cd (0));
        for (int i = 0; i < frameLen; ++i) buf[(size_t) i] = fr[i];
        fft (buf, false); for (auto& v : buf) v = std::norm (v); fft (buf, true);
        for (int k = 0; k <= maxPeriod; ++k) acf[(size_t) k] = buf[(size_t) k].real();
        double cs = 0; std::vector<double> csum ((size_t) maxPeriod + 1);
        for (int i = 0; i <= maxPeriod; ++i) { cs += fr[i] * fr[i]; csum[(size_t) i] = cs; }
        yin[0] = 0; for (int k = 1; k <= maxPeriod; ++k) yin[(size_t) k] = 2 * (acf[0] - acf[(size_t) k]) - csum[(size_t) k - 1];
        double run = 0; for (int k = 1; k <= maxPeriod; ++k) { run += yin[(size_t) k]; cm[(size_t) k] = run / k; }
        std::vector<double> yf ((size_t) nLag);
        for (int k = minPeriod; k <= maxPeriod; ++k) yf[(size_t) (k - minPeriod)] = yin[(size_t) k] / (cm[(size_t) k] + tiny);
        // troughs (librosa.util.localmin; the first and last element have their own rule)
        std::vector<int> tr;
        for (int i = 0; i < nLag; ++i)
        {
            bool t;
            if (i == 0) t = yf[0] < yf[1]; else if (i == nLag - 1) t = yf[(size_t) i] < yf[(size_t) i - 1]; else t = yf[(size_t) i] < yf[(size_t) i - 1] && yf[(size_t) i] <= yf[(size_t) i + 1];
            if (t) tr.push_back (i);
        }
        if (tr.empty()) continue;
        const int nT = (int) tr.size();
        std::vector<double> probs ((size_t) nT, 0.0);
        std::vector<int> cnt ((size_t) nT, 0);                                   // running position among troughs below this threshold
        for (int th = 0; th < nThr; ++th)
        {
            int below = 0; for (int i = 0; i < nT; ++i) if (yf[(size_t) tr[(size_t) i]] < thr[(size_t) th + 1]) ++below;
            if (!below) continue;
            const double norm = (1 - std::exp (-boltz)) / (1 - std::exp (-boltz * below));
            int pos = 0;
            for (int i = 0; i < nT; ++i) if (yf[(size_t) tr[(size_t) i]] < thr[(size_t) th + 1]) { probs[(size_t) i] += norm * std::exp (-boltz * pos) * betaProbs[(size_t) th]; ++pos; }
        }
        int gm = 0; for (int i = 1; i < nT; ++i) if (yf[(size_t) tr[(size_t) i]] < yf[(size_t) tr[(size_t) gm]]) gm = i;
        int nBelowMin = 0; for (int th = 0; th < nThr; ++th) if (!(yf[(size_t) tr[(size_t) gm]] < thr[(size_t) th + 1])) ++nBelowMin;
        double sb = 0; for (int i = 0; i < nBelowMin; ++i) sb += betaProbs[(size_t) i];
        probs[(size_t) gm] += noTroughProb * sb;
        double vp = 0;
        for (int i = 0; i < nT; ++i)
        {
            if (probs[(size_t) i] == 0.0) continue;                              // librosa keeps only non-zero entries
            const int p = tr[(size_t) i];                                        // index into yin_frames (period = minPeriod + p)
            double shift = 0;
            if (p > 0 && p < nLag - 1)
            {
                const double vc = yf[(size_t) p], vpl = yf[(size_t) p + 1], vm = yf[(size_t) p - 1];
                const double a = vpl + vm - 2 * vc, b = 0.5 * (vpl - vm);
                if (std::fabs (b) < std::fabs (a)) shift = -b / a;
            }
            const double period = minPeriod + p + shift, f0 = sr / period;
            double bi = 12.0 * binsPerSemi * std::log2 (f0 / fmin);
            int bin = (int) std::nearbyint (bi); bin = std::clamp (bin, 0, nBins);
            obs[(size_t) f].push_back ({ bin, probs[(size_t) i] });
        }
        // observation_probs[bin, frame] = prob (last write wins if two candidates land in one bin)
        std::vector<std::pair<int,double>> merged;
        for (auto& pr : obs[(size_t) f]) { bool found = false; for (auto& m : merged) if (m.first == pr.first) { m.second = pr.second; found = true; } if (!found) merged.push_back (pr); }
        obs[(size_t) f] = merged;
        for (auto& pr : merged) if (pr.first < nBins) vp += pr.second;
        voicedProb[(size_t) f] = std::clamp (vp, 0.0, 1.0);
    }

    // transition model: 41-wide triangle band, 1% chance of switching voiced/unvoiced, pruned below 1e-4
    const int width = (int) std::lround (35.92 * 12 * hop / sr) * binsPerSemi + 1, half = width / 2;
    std::vector<std::vector<double>> local ((size_t) nBins);
    for (int i = 0; i < nBins; ++i)
    {
        const int lo = std::max (0, i - half), hi = std::min (nBins - 1, i + half);
        std::vector<double> row ((size_t) (hi - lo + 1)); double s = 0;
        for (int j = lo; j <= hi; ++j) { row[(size_t) (j - lo)] = 1.0 - std::fabs ((double) (j - i)) / ((width + 1) / 2.0); s += row[(size_t) (j - lo)]; }
        for (auto& v : row) v /= s;
        local[(size_t) i] = row;
    }
    const double eps = 2.2250738585072014e-308;                                    // tiny() of the float64 probabilities
    const double logThresh = std::log (1e-4 + eps);
    struct Pred { int k; double lt; };
    std::vector<std::vector<Pred>> pred ((size_t) nStates);
    for (int j = 0; j < nStates; ++j)
    {
        const int jb = j % nBins, jv = j / nBins;
        for (int sv = 0; sv < 2; ++sv)
        {
            const double pswitch = sv == jv ? 0.99 : 0.01;
            const int lo = std::max (0, jb - half), hi = std::min (nBins - 1, jb + half);
            for (int kb = lo; kb <= hi; ++kb)
            {
                const int i = kb; const auto& row = local[(size_t) i]; const int rlo = std::max (0, i - half);
                const int off = jb - rlo; if (off < 0 || off >= (int) row.size()) continue;
                const double p = pswitch * row[(size_t) off]; const double lt = std::log (p + eps);
                if (lt >= logThresh) pred[(size_t) j].push_back ({ sv * nBins + kb, lt });
            }
        }
        std::sort (pred[(size_t) j].begin(), pred[(size_t) j].end(), [] (const Pred& a, const Pred& b) { return a.k < b.k; });
    }
    // Viterbi
    std::vector<double> val ((size_t) nStates), nv ((size_t) nStates);
    std::vector<uint16_t> ptr ((size_t) nFrames * nStates);
    const double logInit = std::log (1.0 / nStates + eps);
    auto logObs = [&] (int f, std::vector<double>& out)
    {
        const double un = (1 - voicedProb[(size_t) f]) / nBins;
        std::fill (out.begin(), out.begin() + nBins, std::log (eps));
        std::fill (out.begin() + nBins, out.end(), std::log (un + eps));
        for (auto& pr : obs[(size_t) f]) out[(size_t) pr.first] = std::log (pr.second + eps);
    };
    std::vector<double> lo ((size_t) nStates);
    logObs (0, lo); for (int j = 0; j < nStates; ++j) val[(size_t) j] = lo[(size_t) j] + logInit;
    for (int f = 1; f < nFrames; ++f)
    {
        logObs (f, lo);
        for (int j = 0; j < nStates; ++j)
        {
            double best = -INFINITY; int bk = 0;
            for (auto& p : pred[(size_t) j]) { const double c = val[(size_t) p.k] + p.lt; if (c > best) { best = c; bk = p.k; } }
            ptr[(size_t) f * nStates + (size_t) j] = (uint16_t) bk; nv[(size_t) j] = lo[(size_t) j] + best;
        }
        val.swap (nv);
    }
    std::vector<int> state ((size_t) nFrames);
    state[(size_t) nFrames - 1] = (int) (std::max_element (val.begin(), val.end()) - val.begin());
    for (int f = nFrames - 2; f >= 0; --f) state[(size_t) f] = ptr[(size_t) (f + 1) * nStates + (size_t) state[(size_t) f + 1]];
    std::vector<double> m ((size_t) nFrames, kNaN);
    for (int f = 0; f < nFrames; ++f)
        if (state[(size_t) f] < nBins) { const double f0 = fmin * std::pow (2.0, (double) state[(size_t) f] / (12.0 * binsPerSemi)); m[(size_t) f] = 12 * std::log2 (f0 / 440.0) + 69; }
    return m;
}

std::vector<double> envCurve (const std::vector<float>& x)
{
    const int hop = (int) (kCurveRate * 0.005), w = (int) (kCurveRate * 0.02);
    std::vector<double> e;
    for (size_t i = 0; (long long) i < (long long) x.size() - w; i += (size_t) hop)
    {
        double s = 0; for (int k = 0; k < w; ++k) s += (double) x[i + (size_t) k] * x[i + (size_t) k];
        e.push_back (20 * std::log10 (std::sqrt (s / w) + 1e-6));
    }
    return e;
}

AttackCurve attackCurve (const std::vector<float>& x)
{
    const int nper = 1024, hop = kCurveHop / 2;
    std::vector<double> win ((size_t) nper); double wsum = 0;
    for (int i = 0; i < nper; ++i) { win[(size_t) i] = 0.5 - 0.5 * std::cos (2 * kPi * i / nper); wsum += win[(size_t) i]; }   // periodic Hann
    const long long n = (long long) x.size();
    long long padded = n + nper; long long extra = (hop - (padded - nper) % hop) % hop; padded += extra;
    std::vector<double> xp ((size_t) padded, 0.0); for (long long i = 0; i < n; ++i) xp[(size_t) (i + nper / 2)] = x[(size_t) i];
    const int frames = (int) ((padded - nper) / hop + 1);
    const int k0 = (int) std::floor (400.0 * nper / kCurveRate) , k1 = nper / 2;
    std::vector<int> bins; for (int k = 0; k <= nper / 2; ++k) { const double f = (double) k * kCurveRate / nper; if (f > 400 && f < 4000) bins.push_back (k); }
    (void) k0; (void) k1;
    std::vector<std::vector<double>> L ((size_t) frames, std::vector<double> (bins.size()));
    std::vector<cd> buf ((size_t) nper);
    for (int f = 0; f < frames; ++f)
    {
        for (int i = 0; i < nper; ++i) buf[(size_t) i] = xp[(size_t) f * hop + (size_t) i] * win[(size_t) i];
        fft (buf, false);
        for (size_t b = 0; b < bins.size(); ++b) L[(size_t) f][b] = std::log1p (std::abs (buf[(size_t) bins[b]]) / wsum * 1e3);
    }
    AttackCurve out; out.t.reserve ((size_t) frames); out.flux.reserve ((size_t) frames);
    for (int f = 1; f < frames; ++f)
    {
        double s = 0; for (size_t b = 0; b < bins.size(); ++b) s += std::max (L[(size_t) f][b] - L[(size_t) f - 1][b], 0.0);
        out.t.push_back ((double) (f * hop) / kCurveRate); out.flux.push_back (s);
    }
    return out;
}

double percentile (std::vector<double> v, double q)
{
    std::sort (v.begin(), v.end()); const double pos = q / 100.0 * (double) (v.size() - 1);
    const size_t lo = (size_t) std::floor (pos), hi = (size_t) std::ceil (pos); return v[lo] + (v[hi] - v[lo]) * (pos - (double) lo);
}

std::vector<int> findPeaks (const std::vector<double>& x, double prominence, int distance, double height)
{
    const int n = (int) x.size(); std::vector<int> pk;
    for (int i = 1; i < n - 1;)                                                   // local maxima, flat tops take their middle
    {
        if (x[(size_t) i - 1] < x[(size_t) i])
        {
            int ahead = i + 1; while (ahead < n - 1 && x[(size_t) ahead] == x[(size_t) i]) ++ahead;
            if (x[(size_t) ahead] < x[(size_t) i]) { pk.push_back ((i + ahead - 1) / 2); i = ahead; }
        }
        ++i;
    }
    if (height > -1e299) { std::vector<int> r; for (int q : pk) if (x[(size_t) q] >= height) r.push_back (q); pk = r; }
    if (distance > 1)                                                             // keep the highest peak within `distance`
    {
        std::vector<int> order (pk.size()); std::iota (order.begin(), order.end(), 0);
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return x[(size_t) pk[(size_t) a]] < x[(size_t) pk[(size_t) b]]; });
        std::vector<char> keep (pk.size(), 1);
        for (int ii = (int) order.size() - 1; ii >= 0; --ii)
        {
            const int j = order[(size_t) ii]; if (!keep[(size_t) j]) continue;
            int k = j - 1; while (k >= 0 && pk[(size_t) j] - pk[(size_t) k] < distance) { keep[(size_t) k] = 0; --k; }
            k = j + 1; while (k < (int) pk.size() && pk[(size_t) k] - pk[(size_t) j] < distance) { keep[(size_t) k] = 0; ++k; }
        }
        std::vector<int> r; for (size_t j = 0; j < pk.size(); ++j) if (keep[j]) r.push_back (pk[j]); pk = r;
    }
    std::vector<int> out;                                                         // prominence over the whole signal
    for (int p : pk)
    {
        double lmin = x[(size_t) p]; for (int i = p; i >= 0 && x[(size_t) i] <= x[(size_t) p]; --i) lmin = std::min (lmin, x[(size_t) i]);
        double rmin = x[(size_t) p]; for (int i = p; i < n && x[(size_t) i] <= x[(size_t) p]; ++i) rmin = std::min (rmin, x[(size_t) i]);
        if (x[(size_t) p] - std::max (lmin, rmin) >= prominence) out.push_back (p);
    }
    return out;
}
}
