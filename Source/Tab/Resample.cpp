#include "Resample.h"
#include <cmath>
#include <numeric>
#include <algorithm>

namespace tab
{
static constexpr double kPi = 3.14159265358979323846;
static double bessel0 (double x)
{
    double sum = 1.0, term = 1.0, q = x * x / 4.0;
    for (int k = 1; k < 60; ++k) { term *= q / (double) (k * k); sum += term; if (term < 1e-14 * sum) break; }
    return sum;
}

std::vector<float> resample (const float* x, size_t n, int rateIn, int rateOut)
{
    if (rateIn == rateOut) return std::vector<float> (x, x + n);
    const int g = std::gcd (rateIn, rateOut), L = rateOut / g, M = rateIn / g;       // output sample j sits at input time j * M / L
    const double fc = 0.5 * std::min (1.0, (double) rateOut / rateIn) * 0.98;         // cut-off in cycles per input sample
    const double scale = 2.0 * fc;                                                    // low-pass gain
    const int half = (int) std::ceil (24.0 * std::max (1.0, (double) rateIn / rateOut)); // half width in input samples
    const double beta = 9.0, i0b = bessel0 (beta);
    std::vector<std::vector<float>> table ((size_t) L);
    std::vector<int> first ((size_t) L);
    for (int p = 0; p < L; ++p)
    {
        const double frac = (double) p / L;                                           // fractional offset of the output sample
        // output time (in input samples) = base + frac' where base = floor, so taps at k = base - half + 1 ... base + half
        first[(size_t) p] = -half + 1;
        auto& t = table[(size_t) p]; t.resize ((size_t) (2 * half));
        double sum = 0.0;
        for (int i = 0; i < 2 * half; ++i)
        {
            const double d = (double) (-half + 1 + i) - frac;                          // input sample position minus output position
            const double w = d / half;
            const double win = std::fabs (w) < 1.0 ? bessel0 (beta * std::sqrt (1.0 - w * w)) / i0b : 0.0;
            const double s = std::fabs (d) < 1e-12 ? 1.0 : std::sin (2.0 * kPi * fc * d) / (kPi * d);
            t[(size_t) i] = (float) (s * win); sum += s * win;
        }
        for (auto& v : t) v = (float) (v / sum);
    }
    const size_t nOut = (size_t) ((double) n * L / M);
    std::vector<float> out (nOut);
    for (size_t j = 0; j < nOut; ++j)
    {
        const long long num = (long long) j * M;
        const long long base = num / L; const int p = (int) (num % L);
        const auto& t = table[(size_t) p];
        const long long k0 = base + first[(size_t) p];
        double acc = 0.0;
        for (int i = 0; i < 2 * half; ++i)
        {
            const long long k = k0 + i;
            if (k >= 0 && k < (long long) n) acc += (double) t[(size_t) i] * x[k];
        }
        out[j] = (float) acc;
    }
    return out;
}
}
