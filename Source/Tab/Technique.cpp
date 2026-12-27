#include "Technique.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace tab
{
namespace
{
using Vec = std::vector<double>;

double median (Vec v) { std::sort (v.begin(), v.end()); const size_t n = v.size(); return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }

// numpy slicing m[int(a*100):int(b*100)] (clipped to the array)
Vec slice (const Vec& m, long a, long b) { a = std::max (0L, std::min ((long) m.size(), a)); b = std::max (a, std::min ((long) m.size(), b)); return Vec (m.begin() + a, m.begin() + b); }
Vec noNaN (const Vec& v) { Vec r; for (double x : v) if (! std::isnan (x)) r.push_back (x); return r; }

// scipy.signal.medfilt: the edges are padded with zeros
Vec medfilt (const Vec& x, int k)
{
    const int h = k / 2, n = (int) x.size(); Vec out ((size_t) n), w ((size_t) k);
    for (int i = 0; i < n; ++i) { for (int j = 0; j < k; ++j) { const int q = i - h + j; w[(size_t) j] = (q < 0 || q >= n) ? 0.0 : x[(size_t) q]; } std::nth_element (w.begin(), w.begin() + h, w.end()); out[(size_t) i] = w[(size_t) h]; }
    return out;
}
// numpy.interp over the good samples (ends held)
Vec fillNaN (const Vec& c)
{
    Vec idx, val; for (size_t i = 0; i < c.size(); ++i) if (! std::isnan (c[i])) { idx.push_back ((double) i); val.push_back (c[i]); }
    Vec out (c.size());
    for (size_t i = 0; i < c.size(); ++i)
    {
        const double x = (double) i;
        if (x <= idx.front()) out[i] = val.front(); else if (x >= idx.back()) out[i] = val.back();
        else { size_t hi = (size_t) (std::lower_bound (idx.begin(), idx.end(), x) - idx.begin()); if (idx[hi] == x) { out[i] = val[hi]; continue; } const size_t lo = hi - 1; out[i] = val[lo] + (val[hi] - val[lo]) * (x - idx[lo]) / (idx[hi] - idx[lo]); }
    }
    return out;
}

struct Pick { double t, d; };
std::vector<Pick> pickEvents (const Vec& E, double minDb = 5.0)
{
    const size_t n = E.size(); if (n < 12) return {};
    Vec J (n, 0.0); for (size_t i = 4; i + 4 < n; ++i) J[i] = E[i + 4] - E[i - 4];
    const double emax = *std::max_element (E.begin(), E.end()); Vec use (n);
    for (size_t i = 0; i < n; ++i) { const bool loud = E[std::min (i + 4, n - 1)] >= emax - 40; use[i] = loud ? J[i] : 0.0; }
    std::vector<Pick> out; for (int p : findPeaks (use, 0.0, 16, minDb)) out.push_back ({ p * 0.005 + 0.01, J[(size_t) p] });
    return out;
}
bool dipsE (const Vec& E, double a, double b, double minDip = 8.0)
{
    if (E.empty() || b - a < 0.06) return false;
    const long ia = (long) ((a - 0.01) / 0.005), ib = (long) ((b - 0.01) / 0.005);
    if (ib >= (long) E.size() || ib - ia < 8 || ia < 0) return false;
    double peak = -1e300; for (long i = ia; i < ia + 7; ++i) peak = std::max (peak, E[(size_t) i]);
    double low = peak; if (ib - 1 > ia + 7) { low = 1e300; for (long i = ia + 7; i < ib - 1; ++i) low = std::min (low, E[(size_t) i]); }
    return peak - low >= minDip && E[(size_t) std::min (ib + 4, (long) E.size() - 1)] - low >= minDip;
}
std::vector<Pick> thin (const std::vector<Pick>& picks, const Vec& E, double gap = 0.15)
{
    std::vector<Pick> out;
    for (auto& p : picks)
    {
        if (! out.empty() && p.t - out.back().t < gap && ! dipsE (E, out.back().t, p.t)) { if (p.d > out.back().d) out.back() = p; }
        else out.push_back (p);
    }
    return out;
}

struct Vib { double amp, rate; };
std::optional<Vib> vibrato (const Vec& cc)
{
    if (cc.size() < 25) return std::nullopt;
    const int w = cc.size() > 60 ? 41 : 21; const Vec mf = medfilt (cc, w | 1); const size_t n = cc.size();
    Vec d0 (n); for (size_t i = 0; i < n; ++i) d0[i] = cc[i] - mf[i];
    Vec d (n); for (size_t i = 0; i < n; ++i) d[i] = ((i > 0 ? d0[i - 1] : 0.0) + d0[i] + (i + 1 < n ? d0[i + 1] : 0.0)) / 3.0;
    Vec nd (n); for (size_t i = 0; i < n; ++i) nd[i] = -d[i];
    const auto pk = findPeaks (d, 7, 8), tr = findPeaks (nd, 7, 8);
    if (pk.size() < 3 || tr.size() < 3) return std::nullopt;
    int best = 0, cur = 0, bs = 0;
    for (size_t i = 0; i + 1 < pk.size(); ++i)
    {
        const double g = (pk[i + 1] - pk[i]) / 100.0; const bool ok = g > 0.11 && g < 0.30;
        cur = ok ? cur + 1 : 0; if (cur > best) { best = cur; bs = (int) i - cur + 1; }
    }
    if (best < 2) return std::nullopt;
    const int a = pk[(size_t) bs], b = pk[(size_t) (bs + best)]; const double rate = best / ((b - a) / 100.0);
    Vec amps; for (int q = bs; q <= bs + best; ++q) { const int p = pk[(size_t) q]; size_t bi = 0; int bd = 1 << 30; for (size_t t = 0; t < tr.size(); ++t) if (std::abs (tr[t] - p) < bd) { bd = std::abs (tr[t] - p); bi = t; } amps.push_back (d[(size_t) p] - d[(size_t) tr[bi]]); }
    return Vib { median (amps), rate };
}

struct Ev { double t0, t1, a, b; };
bool events (const Vec& c, std::optional<double> startLevel, std::vector<Ev>& merged)
{
    merged.clear(); size_t good = 0; for (double x : c) good += ! std::isnan (x); if (good < 10) return false;
    const Vec ci = fillNaN (c); const Vec tr = medfilt (ci, ci.size() > 20 ? 9 : 3); const long n = (long) tr.size();
    double level = startLevel ? *startLevel : median (Vec (tr.begin(), tr.begin() + std::min<long> (12, n)));
    std::vector<Ev> evs; long k = 12;
    while (k < n - 6)
    {
        if (std::fabs (tr[(size_t) k] - level) > 35)
        {
            long j = k; while (j > 0 && std::fabs (tr[(size_t) j] - level) > 12) --j;
            long e = k; while (e < n - 1 && std::fabs (tr[(size_t) std::min (n - 1, e + 5)] - tr[(size_t) e]) > 10 && e - k < 60) ++e;
            const double nw = median (Vec (tr.begin() + e, tr.begin() + std::min (n, e + 10))); const double t0 = (double) j * 0.01, t1 = (double) e * 0.01;
            if (std::fabs (nw - level) > 35) { evs.push_back ({ t0, t1, level, nw }); level = nw; }
            k = e + 1;
        }
        else ++k;
    }
    for (auto& ev : evs)
    {
        if (! merged.empty() && (ev.b - ev.a) * (merged.back().b - merged.back().a) > 0 && ev.t0 - merged.back().t1 < 0.15 && std::fabs (merged.back().t1 - merged.back().t0) < 0.8)
        { const Ev p = merged.back(); merged.back() = { p.t0, ev.t1, p.a, ev.b }; }
        else merged.push_back (ev);
    }
    return true;
}
inline double pyRound (double v) { return std::nearbyint (v); }       // Python's round(): halves go to the even number
}

std::vector<TechNote> analyseTechnique (const Curves& cv, const std::vector<Note>& notes, const HandMovedFn& handMoved)
{
    const Vec& m = cv.pitch; const auto picks = thin (pickEvents (cv.env), cv.env);
    auto pickFor = [&] (double t) -> std::optional<double>
    {
        std::optional<double> best; double bd = 1e300;
        for (auto& p : picks) if (p.t >= t - 0.15 && p.t <= t + 0.06 && std::fabs (p.t - t) < bd) { bd = std::fabs (p.t - t); best = p.t; }
        return best;
    };
    std::vector<std::optional<double>> pkT; for (auto& n : notes) pkT.push_back (pickFor (n.start));
    for (size_t i = 1; i < pkT.size(); ++i) if (pkT[i]) for (size_t q = 0; q < i; ++q) if (pkT[q] && *pkT[q] == *pkT[i]) { pkT[i].reset(); break; }
    std::vector<TechNote> out; for (size_t i = 0; i < notes.size(); ++i) { TechNote t; t.note = notes[i]; t.picked = pkT[i].has_value(); out.push_back (t); }
    if (! out.empty() && ! out[0].picked) { out[0].picked = true; pkT[0] = notes[0].start; }
    std::vector<size_t> heads; for (size_t i = 0; i < out.size(); ++i) if (out[i].picked) heads.push_back (i);

    for (size_t hi = 0; hi < heads.size(); ++hi)
    {
        const size_t i = heads[hi], j = hi + 1 < heads.size() ? heads[hi + 1] : out.size();
        std::vector<size_t> members; for (size_t q = i + 1; q < j; ++q) members.push_back (q);
        const double s0 = std::min (notes[i].start, pkT[i] ? *pkT[i] : notes[i].start), e0 = notes[j - 1].end; const long i0 = (long) (s0 * 100);
        for (size_t q : members) out[q].hidden = true;
        Vec v = noNaN (slice (m, (long) ((s0 + 0.03) * 100), (long) ((s0 + 0.5) * 100))); if (v.size() > 6) v.resize (6);
        if (v.size() < 3 || e0 - s0 < 0.12) continue;
        const double first = median (v); const Vec segM = slice (m, i0, (long) (e0 * 100)); const Vec segG = noNaN (segM);
        const double top = segG.empty() ? kNaN : percentile (segG, 90);
        const bool rising = (v.back() - v.front()) > 0.15 && (v.back() - v[v.size() - 3]) >= 0.08 && (top - pyRound (first) >= 0.6);
        const double base = rising ? std::floor (first + 0.15) : (std::fabs (first - pyRound (first)) < 0.35 ? pyRound (first) : first);
        Vec c (segM.size()); for (size_t q = 0; q < segM.size(); ++q) c[q] = (segM[q] - base) * 100.0;
        std::vector<Ev> evs; const bool haveTr = events (c, rising ? std::optional<double> (0.0) : std::nullopt, evs);
        TechNote& head = out[i];
        std::optional<Vib> vib;
        if (haveTr && c.size() >= 40 && ! noNaN (c).empty())
        {
            vib = vibrato (fillNaN (c));
            if (vib && vib->amp >= 18) { std::vector<Ev> keep; for (auto& e : evs) if (std::fabs (e.b - e.a) >= 2.0 * vib->amp) keep.push_back (e); evs = keep; } else vib.reset();
        }
        for (size_t k = 0; k < evs.size(); ++k)
        {
            const Ev ev = evs[k]; const double amt = (ev.b - ev.a) / 100.0, dur = ev.t1 - ev.t0, ta = s0 + ev.t0, tb = s0 + ev.t1;
            std::optional<size_t> tgt; for (size_t q : members) if (std::fabs (notes[q].start - tb) < 0.12 || std::fabs (notes[q].start - ta) < 0.12) { tgt = q; break; }
            const std::optional<double> hint = handMoved ? handMoved (ta - 0.3, tb + 0.3) : std::nullopt;
            if (dur <= 0.06 && tgt && (int) pyRound (amt) != 0)
            {
                out[*tgt].hidden = false; TechMark t; t.type = amt > 0 ? TechType::Hammer : TechType::Pull; t.semis = (int) pyRound (amt); out[*tgt].tech.push_back (t);
            }
            else if (amt > 0 && std::fabs (amt) < 3.0 && ! (hint && *hint >= 0.8))
            {
                const bool rel = k + 1 < evs.size() && evs[k + 1].b < 0.4 * ev.b && evs[k + 1].b <= 45;
                TechMark t; t.type = TechType::Bend; t.semis = std::max (0.5, pyRound (amt * 2) / 2); t.release = rel; t.riseSeconds = std::nearbyint (dur * 100) / 100;
                head.tech.push_back (t); head.conf = hint ? Confidence::Video : Confidence::SoundOnly;
                if (rel) ++k;
            }
            else
            {
                TechMark t; t.type = TechType::Slide; t.semis = (int) pyRound (amt);
                if (tgt) { out[*tgt].hidden = false; out[*tgt].tech.push_back (t); out[*tgt].conf = hint ? Confidence::Video : Confidence::SoundOnly; }
                else head.tech.push_back (t);
            }
        }
        auto bends = [&] { std::vector<TechMark> r; for (auto& t : head.tech) if (t.type == TechType::Bend) r.push_back (t); return r; };
        auto bs = bends();
        auto dropBends = [&] { std::vector<TechMark> r; for (auto& t : head.tech) if (t.type != TechType::Bend) r.push_back (t); head.tech = r; };
        if (! bs.empty())
        {
            bool support = false; for (size_t q : members) { const int d = notes[q].midi - notes[i].midi; if (d > 0 && d < 3) support = true; }
            if (! support) { dropBends(); bs.clear(); }       // a bend the sound never reached a higher note in: not shown as one
        }
        if (! bs.empty())
        {
            TechMark topB = bs[0]; for (auto& b : bs) if (b.semis > topB.semis) topB = b;
            topB.release = false; for (auto& b : bs) topB.release = topB.release || b.release;
            int up = 0; for (size_t q : members) up = std::max (up, notes[q].midi - notes[i].midi);
            if (up > 0 && up < 3) topB.semis = std::max (topB.semis, (double) up);
            dropBends(); head.tech.push_back (topB);
            int hiM = notes[i].midi; for (size_t q : members) hiM = std::max (hiM, notes[q].midi);
            if (hiM > notes[i].midi) { head.midiHeard = notes[i].midi; head.note.midi = (int) (hiM - pyRound (topB.semis)); }
        }
        if (vib) { TechMark t; t.type = TechType::Vibrato; t.depthCents = (int) pyRound (vib->amp); t.rateHz = std::nearbyint (vib->rate * 10) / 10; head.tech.push_back (t); }
    }

    // a soft note found from the pitch curve alone is a hammer-on (up) or a pull-off (down) from the note before it (the viewer's step after the analysis)
    const TechNote* prev = nullptr;
    for (auto& n : out)
    {
        if (n.note.legato && prev)
        {
            n.hidden = false; const int d = n.note.midi - prev->note.midi; bool has = false; for (auto& t : n.tech) has = has || t.type == TechType::Hammer || t.type == TechType::Pull || t.type == TechType::Slide;
            if (! has && d != 0 && std::abs (d) <= 5) { TechMark t; t.type = d > 0 ? TechType::Hammer : TechType::Pull; t.semis = d; n.tech.push_back (t); }
        }
        if (! n.hidden) prev = &n;
    }
    return out;
}

std::vector<TechMark> plausibleMarks (const std::vector<TechMark>& marks, int fret)
{
    std::vector<TechMark> out;
    for (auto& t : marks)
    {
        if (t.type == TechType::Bend && (fret == 0 || (t.semis <= 0.5 && t.release))) continue;
        if (t.type == TechType::Hammer && fret == 0) continue;
        if (t.type == TechType::Slide && (t.semis == 0 || fret - (int) t.semis < 0)) continue;
        out.push_back (t);
    }
    return out;
}
}
