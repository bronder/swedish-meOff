#include "Geometry.h"
#include <cmath>
#include <algorithm>

namespace tab
{
namespace
{
void solveLinear (double a[8][9])                          // Gauss with partial pivoting, 8 unknowns
{
    for (int c = 0; c < 8; ++c)
    {
        int p = c; for (int r = c + 1; r < 8; ++r) if (std::fabs (a[r][c]) > std::fabs (a[p][c])) p = r;
        for (int k = 0; k < 9; ++k) std::swap (a[c][k], a[p][k]);
        for (int r = 0; r < 8; ++r) if (r != c) { const double f = a[r][c] / a[c][c]; for (int k = c; k < 9; ++k) a[r][k] -= f * a[c][k]; }
    }
    for (int c = 0; c < 8; ++c) a[c][8] /= a[c][c];
}
void invert3 (const double m[9], double o[9])
{
    const double a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5], g = m[6], h = m[7], i = m[8];
    const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    o[0] = (e * i - f * h) / det; o[1] = (c * h - b * i) / det; o[2] = (b * f - c * e) / det;
    o[3] = (f * g - d * i) / det; o[4] = (a * i - c * g) / det; o[5] = (c * d - a * f) / det;
    o[6] = (d * h - e * g) / det; o[7] = (b * g - a * h) / det; o[8] = (a * e - b * d) / det;
}
inline double hfun (double f, double c) { return f * (1 + c) / (1 + c * f); }
}

Calib::Calib (const std::vector<std::array<double, 2>>& ptsIn, double rt, int fanFret) : refTime (rt)
{
    std::vector<std::array<double, 2>> P; for (auto& p : ptsIn) P.push_back ({ (double) (float) p[0], (double) (float) p[1] });   // the prototype keeps them as 32-bit numbers
    const double plane[4][2] = { { 0, 0 }, { 0, 1 }, { 0.5, 0 }, { 0.5, 1 } };
    double a[8][9];
    for (int i = 0; i < 4; ++i)
    {
        const double x = plane[i][0], y = plane[i][1], X = P[(size_t) i][0], Y = P[(size_t) i][1];
        const double r0[9] = { x, y, 1, 0, 0, 0, -x * X, -y * X, X }, r1[9] = { 0, 0, 0, x, y, 1, -x * Y, -y * Y, Y };
        for (int k = 0; k < 9; ++k) { a[2 * i][k] = r0[k]; a[2 * i + 1][k] = r1[k]; }
    }
    solveLinear (a); for (int k = 0; k < 8; ++k) H[k] = a[k][8]; H[8] = 1.0; invert3 (H, Hi);
    if (P.size() >= 6) { vE = toPlane (P[4][0], P[4][1])[1]; ve = toPlane (P[5][0], P[5][1])[1]; }
    if (! (0 <= vE && vE < ve && ve <= 1.2)) { vE = 0.10; ve = 0.90; }
    if (fanFret > 0 && P.size() >= 8)
    {
        const double f = (1 - std::pow (2.0, -fanFret / 12.0)) / 0.5;
        auto solve = [&] (const std::array<double, 2>& pt) { const double g = toPlane (pt[0], pt[1])[0] / 0.5; return std::fabs (g - 1) > 1e-6 ? std::min (3.0, std::max (-0.6, (f - g) / (f * (g - 1.0)))) : 0.0; };
        cb = solve (P[6]); ct = solve (P[7]);
    }
}
std::array<double, 2> Calib::toPlane (double x, double y) const
{
    const double X = Hi[0] * x + Hi[1] * y + Hi[2], Y = Hi[3] * x + Hi[4] * y + Hi[5], Z = Hi[6] * x + Hi[7] * y + Hi[8]; return { X / Z, Y / Z };
}
std::array<double, 2> Calib::toImage (double u, double v) const
{
    const double X = H[0] * u + H[1] * v + H[2], Y = H[3] * u + H[4] * v + H[5], Z = H[6] * u + H[7] * v + H[8]; return { X / Z, Y / Z };
}
double Calib::uEdge (double x, int side) const
{
    const double f = (1 - std::pow (2.0, -x / 12.0)) / 0.5; return 0.5 * hfun (f, side == 0 ? cb : ct);
}
double Calib::fretOf (double u, double v) const
{
    double lo = -1.0, hi = 27.0;
    for (int i = 0; i < 40; ++i)
    {
        const double mid = (lo + hi) / 2, ub = uEdge (mid, 0), ut = uEdge (mid, 1);
        if (ub + (ut - ub) * v < u) lo = mid; else hi = mid;
    }
    return (lo + hi) / 2;
}
}
