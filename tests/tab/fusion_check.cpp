// Stage 3 check: geometry and fusion in C++ against the prototype's saved result for a take.
//   fusion_check <folder written by scripts/dump_fusion_ref.py> ...
#include "../../Source/Tab/Fusion.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <cmath>
#include <chrono>
#include <string>

int main (int argc, char** argv)
{
    bool all = true; int tot = 0, totSame = 0;
    for (int a = 1; a < argc; ++a)
    {
        const std::string d = std::string (argv[a]) + "/";
        std::ifstream mf (d + "meta.txt"); double fps, lag, refTime; int w, h, nh, np, fan; mf >> fps >> w >> h >> lag >> nh >> np;
        std::vector<std::array<double, 2>> pts (np); for (auto& p : pts) mf >> p[0] >> p[1]; mf >> refTime >> fan;
        tab::Calib calib (pts, refTime, fan);
        std::vector<std::optional<tab::Affine>> reg; { std::ifstream f (d + "reg.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); int ok; s >> ok; if (! ok) { reg.push_back (std::nullopt); continue; } tab::Affine A; for (auto& v : A.a) s >> v; reg.push_back (A); } }
        std::vector<std::vector<tab::HandPoints>> hands; { std::ifstream f (d + "hands.txt"); std::string line; while (std::getline (f, line)) { const int cnt = std::stoi (line); hands.emplace_back(); for (int i = 0; i < cnt; ++i) { std::getline (f, line); std::istringstream s (line); tab::HandPoints hp; for (int k = 0; k < 21; ++k) { double x, y; s >> x >> y; hp.x[(size_t) k] = (float) x; hp.y[(size_t) k] = (float) y; } hands.back().push_back (hp); } } }
        struct Exp { int s, f, dec, fing, fok; double score, margin, fdist; }; std::vector<tab::HeardNote> notes; std::vector<Exp> exp;
        { std::ifstream f (d + "notes.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); tab::HeardNote n; int hid, bend; char bar; s >> n.start >> n.end >> n.midi >> hid >> bend >> bar; n.hidden = hid; n.bend = bend; Exp e; s >> e.s >> e.f >> e.dec >> e.fing >> e.fok >> e.score >> e.margin >> e.fdist; notes.push_back (n); exp.push_back (e); } }
        auto t0 = std::chrono::steady_clock::now(); tab::Fuser fz (calib, hands, reg, fps, w, h, lag); auto got = fz.run (notes);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        int same = 0; double maxScore = 0, maxMargin = 0, maxFd = 0;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto& g = got[i]; auto& e = exp[i];
            const bool ok = g.string == e.s && g.fret == e.f && (int) g.decided == e.dec && g.finger == e.fing && (int) g.fingerSure == e.fok;
            maxScore = std::max (maxScore, std::fabs (g.score - e.score)); maxMargin = std::max (maxMargin, std::fabs (g.margin - e.margin)); if (e.fdist >= 0) { maxFd = std::max (maxFd, std::fabs (g.fingerDist - e.fdist)); if (std::fabs (g.fingerDist - e.fdist) > 0.011) std::printf ("    note at %.3f: finger distance C++ %.3f, prototype %.3f\n", notes[i].start, g.fingerDist, e.fdist); }
            if (ok) ++same; else std::printf ("    note at %.3f: C++ string %d fret %d decided %d finger %d sure %d | prototype %d %d %d %d %d\n", notes[i].start, g.string, g.fret, (int) g.decided, g.finger, (int) g.fingerSure, e.s, e.f, e.dec, e.fing, e.fok);
        }
        std::printf ("%s: %d of %zu notes identical (string, fret, decided, finger, finger sure); largest score difference %.4f, margin %.4f, finger distance %.4f; %.0f ms\n", argv[a], same, notes.size(), maxScore, maxMargin, maxFd, secs * 1000);
        tot += (int) notes.size(); totSame += same; if (same != (int) notes.size() || maxScore > 0.011 || maxMargin > 0.011 || maxFd > 0.011) all = false;
    }
    std::printf ("total: %d of %d notes identical\n%s\n", totSame, tot, all ? "ALL MATCH" : "DIFFERENCES FOUND"); return all ? 0 : 1;
}
