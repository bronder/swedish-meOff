// Measure.h -- numbers for "how steady is an octave effect": pitch error against the ideal octave, dropouts, level flutter, and stray energy on chords.
// Offline, non-causal, for the study tools only (not part of the app).
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace meas
{
struct F0 { float hz = 0.0f, clarity = 0.0f; };

/** A plain decimate-by-4 (two biquad lowpass at 0.2*rate, then every 4th sample). */
inline std::vector<float> decimate4 (const std::vector<float>& x, double rate)
{
    const double fc = std::min (2600.0, rate * 0.1), w = 2.0 * 3.14159265358979 * fc / rate, cw = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
    const double a0 = 1 + al, b0 = (1 - cw) / 2 / a0, b1 = (1 - cw) / a0, b2 = b0, a1 = -2 * cw / a0, a2 = (1 - al) / a0;
    std::vector<float> y (x.size() / 4 + 1);
    double z[2][2] = {};

    for (size_t i = 0; i < x.size(); ++i)
    {
        double v = x[i];

        for (auto& s : z)
        {
            const double o = b0 * v + s[0];
            s[0] = b1 * v - a1 * o + s[1];
            s[1] = b2 * v - a2 * o;
            v = o;
        }

        if ((i & 3) == 3) y[i >> 2] = (float) v;
    }

    return y;
}

/** McLeod pitch: the normalised square difference over [tauLo, tauHi] on the segment x[0..n-1]; the first key maximum within 90% of the best. */
inline F0 nsdfPitch (const float* x, int n, double rate, double fmin, double fmax)
{
    const int tauLo = std::max (2, (int) (rate / fmax)), tauHi = std::min (n / 2, (int) (rate / fmin) + 1);

    if (tauHi <= tauLo + 2) return {};

    static thread_local std::vector<float> nsdf;
    nsdf.assign ((size_t) tauHi + 2, 0.0f);

    for (int tau = tauLo - 1; tau <= tauHi + 1 && tau < n - 8; ++tau)
    {
        double acf = 0.0, en = 0.0;
        const int m = n - tau;

        for (int j = 0; j < m; ++j) { acf += (double) x[j] * x[j + tau]; en += (double) x[j] * x[j] + (double) x[j + tau] * x[j + tau]; }

        nsdf[(size_t) tau] = en > 1e-12 ? (float) (2.0 * acf / en) : 0.0f;
    }

    float best = 0.0f;
    std::vector<int> peaks;

    for (int tau = tauLo; tau <= tauHi; ++tau)
        if (nsdf[(size_t) tau] > 0.0f && nsdf[(size_t) tau] >= nsdf[(size_t) tau - 1] && nsdf[(size_t) tau] > nsdf[(size_t) tau + 1])
        {
            peaks.push_back (tau);
            best = std::max (best, nsdf[(size_t) tau]);
        }

    if (peaks.empty() || best < 0.3f) return {};

    for (int tau : peaks)
        if (nsdf[(size_t) tau] >= 0.9f * best)
        {
            const float a = nsdf[(size_t) tau - 1], b = nsdf[(size_t) tau], c = nsdf[(size_t) tau + 1];
            const float d = a - 2 * b + c, off = std::abs (d) > 1e-9f ? 0.5f * (a - c) / d : 0.0f;
            return { (float) (rate / ((double) tau + off)), nsdf[(size_t) tau] };
        }

    return {};
}

struct Frame { double t = 0; float levelDb = -120; F0 in, out; };

inline float rmsDb (const std::vector<float>& x, long from, long to)
{
    from = std::max (0L, from); to = std::min ((long) x.size(), to);
    double e = 0; for (long i = from; i < to; ++i) e += (double) x[(size_t) i] * x[(size_t) i];
    return (float) (10.0 * std::log10 (e / std::max (1L, to - from) + 1e-12));
}

/** Frames every `hop` seconds over both signals: level of the input, pitch of the input and of the output (`outRatio` is only used by the caller).
    The output is read `lagSamples` late. */
inline std::vector<Frame> frames (const std::vector<float>& in, const std::vector<float>& out, double rate, double hop, long lagSamples, double outFmin)
{
    const auto din = decimate4 (in, rate), dout = decimate4 (out, rate);
    const double dr = rate / 4.0;
    const int winIn = (int) (0.090 * dr), winOut = (int) (0.090 * dr);   // the same window on both, so a smear across two notes is measured alike
    std::vector<Frame> fr;

    for (double t = 0.05; t < (double) in.size() / rate - 0.06; t += hop)
    {
        Frame f; f.t = t;
        const long c = (long) (t * rate);
        f.levelDb = rmsDb (in, c - (long) (0.015 * rate), c + (long) (0.015 * rate));
        const long ci = (long) (t * dr) - winIn / 2, co = (long) ((t * rate + (double) lagSamples) / 4.0) - winOut / 2;

        if (ci >= 0 && ci + winIn < (long) din.size()) f.in = nsdfPitch (din.data() + ci, winIn, dr, 70.0, 1300.0);
        if (co >= 0 && co + winOut < (long) dout.size()) f.out = nsdfPitch (dout.data() + co, winOut, dr, outFmin, 1300.0);
        fr.push_back (f);
    }

    return fr;
}

/** In-place radix-2 FFT. */
inline void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();

    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }

    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto w = std::polar (1.0, -2.0 * 3.14159265358979 / (double) len);

        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> wn (1.0, 0.0);

            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * wn;
                a[i + k] = u + v; a[i + k + len / 2] = u - v; wn *= w;
            }
        }
    }
}

/** Power spectrum (Hann window, 8192 points) of the samples around `centre`. */
inline std::vector<double> powerSpectrum (const std::vector<float>& x, long centre, int n = 8192)
{
    std::vector<std::complex<double>> a ((size_t) n);

    for (int i = 0; i < n; ++i)
    {
        const long j = centre - n / 2 + i;
        const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * i / n);
        a[(size_t) i] = (j >= 0 && j < (long) x.size()) ? w * (double) x[(size_t) j] : 0.0;
    }

    fft (a);
    std::vector<double> p ((size_t) n / 2);
    for (size_t i = 0; i < p.size(); ++i) p[i] = std::norm (a[i]);
    return p;
}

/** For a chord: the share of the output's energy (60 Hz to 5 kHz) that sits within 3.5% of where an octave shift of the input's strongest partials should put it. */
inline double wantedShare (const std::vector<float>& in, const std::vector<float>& out, long centre, double rate, double ratio, int n = 8192)
{
    const auto pin = powerSpectrum (in, centre, n), pout = powerSpectrum (out, centre, n);
    const double hzPerBin = rate / n;
    const size_t lo = (size_t) (60.0 / hzPerBin), hi = std::min (pin.size() - 2, (size_t) (5000.0 / hzPerBin));
    double top = 0.0;
    for (size_t k = lo; k < hi; ++k) top = std::max (top, pin[k]);
    std::vector<double> ideal;

    for (size_t k = lo + 1; k < hi; ++k)
        if (pin[k] > 1e-4 * top && pin[k] >= pin[k - 1] && pin[k] > pin[k + 1]) ideal.push_back ((double) k * hzPerBin * ratio);

    double wanted = 0.0, total = 0.0;

    for (size_t k = (size_t) (30.0 / hzPerBin); k < std::min (pout.size(), (size_t) (5000.0 / hzPerBin)); ++k)
    {
        total += pout[k];
        const double f = (double) k * hzPerBin;

        for (double t : ideal)
            if (std::abs (f - t) < 0.035 * t + hzPerBin * 1.5) { wanted += pout[k]; break; }
    }

    return total > 0.0 ? wanted / total : 0.0;
}
}
