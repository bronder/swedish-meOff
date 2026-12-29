#include "Fusion.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace tab
{
namespace
{
const int kOpen[6] = { 40, 45, 50, 55, 59, 64 };
std::vector<std::pair<int, int>> cands (int midi)           // (string, fret) places for a pitch, standard tuning, up to fret 22
{
    std::vector<std::pair<int, int>> o; for (int s = 0; s < 6; ++s) { const int f = midi - kOpen[s]; if (f >= 0 && f <= 22) o.push_back ({ s, f }); } return o;
}
double median (std::vector<double> v) { std::sort (v.begin(), v.end()); const size_t n = v.size(); return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }
}

Fuser::Fuser (const Calib& calib, const std::vector<std::vector<HandPoints>>& h, const std::vector<std::optional<Affine>>& r, double f, int w, int hh, double l)
    : c (calib), hands (h), reg (r), fps (f), lag (l), W (w), H (hh) {}

std::optional<std::array<Fuser::Tip, 4>> Fuser::fingertips (int fi) const
{
    if (! (0 <= fi && fi < (int) hands.size())) return std::nullopt;
    if (fi >= (int) reg.size() || ! reg[(size_t) fi]) return hands[(size_t) fi].empty() ? std::optional<std::array<Tip, 4>> {} : std::nullopt;
    const auto& A = reg[(size_t) fi]->a; bool have = false; double bestU = 0; std::array<std::array<double, 2>, 21> best {};
    for (auto& hl : hands[(size_t) fi])
    {
        std::array<std::array<double, 2>, 21> pl;
        for (size_t i = 0; i < 21; ++i)
        {
            const double x = hl.x[i] * W, y = hl.y[i] * H;
            pl[i] = c.toPlane (A[0] * x + A[1] * y + A[2], A[3] * x + A[4] * y + A[5]);
        }
        const double palm = (pl[0][0] + pl[5][0] + pl[9][0] + pl[13][0] + pl[17][0]) / 5.0;           // the fretting hand is the one nearer the nut
        if (! have || palm < bestU) { have = true; bestU = palm; best = pl; }
    }
    if (! have) return std::nullopt;
    std::array<Tip, 4> out; const int tips[4] = { 8, 12, 16, 20 };
    for (int j = 0; j < 4; ++j)
    {
        const double u = best[(size_t) tips[j]][0], v = best[(size_t) tips[j]][1];
        if (! (-0.05 <= u && u < 0.74)) return std::nullopt;                  // off the neck
        out[(size_t) j] = { c.fretOf (u, v), c.stringCoord (v) };
    }
    return out;
}

std::optional<std::array<Fuser::Tip, 4>> Fuser::state (double t) const
{
    const int f0 = (int) std::nearbyint ((t + lag) * fps); std::vector<std::array<Tip, 4>> sets;
    for (int f = f0 - 1; f <= f0 + 1; ++f) if (auto s = fingertips (f)) sets.push_back (*s);
    if (sets.empty()) return std::nullopt;
    std::array<Tip, 4> out;
    for (size_t j = 0; j < 4; ++j)
    {
        std::vector<double> fr, st; for (auto& s : sets) { fr.push_back (s[j].fret); st.push_back (s[j].str); }
        out[j] = { median (fr), median (st) };
    }
    // (Done on the median of the few frames, so one finger is not mixed with another.) The hand model sometimes reads a hand back to front (index where the little finger is, middle where the ring finger is). Fingers of a
    // fretting hand lie in order along the neck, index nearest the nut, so a reading that runs clearly the other way is turned back.
    {
        double mean = 0, fm = 0, num = 0, den = 0, lo = 1e18, hi = -1e18;
        for (auto& tip : out) { fm += tip.fret / 4; lo = std::min (lo, tip.fret); hi = std::max (hi, tip.fret); }
        mean = 1.5;
        double dd = 0; for (int j = 0; j < 4; ++j) { num += (j - mean) * (out[(size_t) j].fret - fm); dd += (out[(size_t) j].fret - fm) * (out[(size_t) j].fret - fm); den += (j - mean) * (j - mean); }
        const double corr = (dd > 0 && den > 0) ? num / std::sqrt (dd * den) : 0.0;
        if (corr < -0.3 && hi - lo > 0.8) { std::swap (out[0], out[3]); std::swap (out[1], out[2]); }
    }
    return out;
}

PlacedNote Fuser::finger (int i, int k, double t0, double t1, bool bend) const
{
    PlacedNote r; if (k == 0) { r.finger = 0; r.fingerSure = false; return r; }
    const double wstr = bend ? 0.4 : 0.8; int votes[4] = { 0, 0, 0, 0 }; std::vector<double> ds; int n = 0;
    const double stop = std::max (t1, t0 + 0.05); const int count = (int) std::ceil ((stop - t0) / 0.04);
    const double delta = (t0 + 0.04) - t0;            // numpy's arange steps by this, not by 0.04, so the sample times match the prototype's to the last bit
    for (int q = 0; q < count; ++q)
    {
        const double t = t0 + q * delta; auto fs = state (t); if (! fs) continue;
        double d[4];
        for (int j = 0; j < 4; ++j)
        {
            const double st = (*fs)[(size_t) j].str, f = (*fs)[(size_t) j].fret; const bool onBoard = -0.8 <= st && st <= 5.8;
            d[j] = onBoard ? std::hypot (f - (k - 0.45), wstr * (st - i)) : 9.0;
        }
        ++n; int o = 0; for (int j = 1; j < 4; ++j) if (d[j] < d[o]) o = j;
        if (d[o] <= 1.2) { ++votes[o]; ds.push_back (d[o]); }
    }
    const int total = votes[0] + votes[1] + votes[2] + votes[3];
    if (n == 0 || total == 0) { r.finger = -1; r.fingerSure = false; return r; }
    int w = 0; for (int j = 1; j < 4; ++j) if (votes[j] > votes[w]) w = j;
    const double share = (double) votes[w] / n, mean = std::accumulate (ds.begin(), ds.end(), 0.0) / (double) ds.size();
    r.finger = w + 1; r.fingerDist = mean; r.fingerSure = share >= 0.6 && mean <= 0.8; return r;
}

std::optional<double> Fuser::handMoved (double t0, double t1) const
{
    const auto a = state (t0), b = state (t1); if (! a || ! b) return std::nullopt;
    double ma = 0, mb = 0; for (int j = 0; j < 4; ++j) { ma += (*a)[(size_t) j].fret; mb += (*b)[(size_t) j].fret; }
    return std::fabs (mb / 4 - ma / 4);
}

std::vector<PlacedNote> Fuser::run (const std::vector<HeardNote>& notes) const
{
    std::vector<PlacedNote> out;
    for (auto& n : notes)
    {
        PlacedNote r; auto cs = cands (n.midi);
        if (cs.empty()) { out.push_back (r); continue; }
        auto fs = state (n.start);
        if (! fs) { r.string = cs[0].first; r.fret = cs[0].second; r.decided = cs.size() == 1; out.push_back (r); continue; }
        struct Sc { double cost; std::pair<int, int> c; }; std::vector<Sc> sc;
        for (auto& cc : cs)
        {
            double cost; if (cc.second == 0) cost = 1.0; else { cost = 1e18; for (auto& t : *fs) cost = std::min (cost, std::hypot (t.fret - (cc.second - 0.45), 0.8 * (t.str - cc.first))); }
            sc.push_back ({ cost, cc });
        }
        std::stable_sort (sc.begin(), sc.end(), [] (const Sc& a, const Sc& b) { return a.cost < b.cost; });
        Sc b = sc[0]; double margin = sc.size() > 1 ? sc[1].cost - b.cost : 9.0; bool opened = false;
        if (b.c.second == 0)          // an open string sounds the same as a fretted note one string lower: a fingertip at that fret means it is probably fretted
            for (size_t q = 1; q < sc.size(); ++q)
            {
                if (sc[q].c.second <= 0) continue; bool near = false;
                for (auto& t : *fs) if (std::fabs (t.fret - (sc[q].c.second - 0.45)) <= 1.0 && std::fabs (t.str - sc[q].c.first) <= 2.0) near = true;
                if (near) { b = sc[q]; opened = true; margin = 0.0; break; }
            }
        const bool only = cs.size() == 1;
        double nxt = n.start + 0.8; for (auto& m : notes) if (! m.hidden && m.start > n.start + 0.01) { nxt = m.start; break; }
        PlacedNote fin = finger (b.c.first, b.c.second, n.start + 0.03, std::min (n.start + 0.8, nxt - 0.05), n.bend);
        r = fin; r.string = b.c.first; r.fret = b.c.second; r.score = b.cost; r.margin = margin;
        r.decided = only || (! opened && b.cost <= 0.8 && margin >= 0.4 && b.c.second > 0);
        out.push_back (r);
    }
    return out;
}
}
