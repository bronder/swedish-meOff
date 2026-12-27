// Stage 4 / end-to-end check: video -> hands -> guitar tracking -> fusion, against the prototype's saved result for a take.
//   engine_check <fusion ref folder> <video.mp4> <detector.onnx> <landmarks.onnx> <saved|cpp> [limit]
// "saved" feeds the prototype's own hand points (tests the tracker alone); "cpp" uses the C++ hand finder (tests everything).
#include "../../Source/Tab/Tracker.h"
#include "../../Source/Tab/Fusion.h"
#include "video_mf.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <chrono>
#include <string>

int main (int argc, char** argv)
{
    if (argc < 6) { std::printf ("usage: engine_check <ref folder> <video> <detector.onnx> <landmarks.onnx> <saved|cpp> [limit]\n"); return 2; }
    const std::string d = std::string (argv[1]) + "/"; const bool useSaved = std::string (argv[5]) == "saved"; const int limit = argc > 6 ? std::atoi (argv[6]) : 1 << 30;
    std::ifstream mf (d + "meta.txt"); double fps, lag, refTime; int w, h, nh, np, fan; mf >> fps >> w >> h >> lag >> nh >> np;
    std::vector<std::array<double, 2>> pts ((size_t) np); for (auto& p : pts) mf >> p[0] >> p[1]; mf >> refTime >> fan;
    tab::Calib calib (pts, refTime, fan);
    std::vector<std::optional<tab::Affine>> expReg; { std::ifstream f (d + "reg.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); int ok; s >> ok; if (! ok) { expReg.push_back (std::nullopt); continue; } tab::Affine A; for (auto& v : A.a) s >> v; expReg.push_back (A); } }
    std::vector<std::vector<tab::HandPoints>> savedHands; { std::ifstream f (d + "hands.txt"); std::string line; while (std::getline (f, line)) { const int cnt = std::stoi (line); savedHands.emplace_back(); for (int i = 0; i < cnt; ++i) { std::getline (f, line); std::istringstream s (line); tab::HandPoints hp; for (int k = 0; k < 21; ++k) { double x, y; s >> x >> y; hp.x[(size_t) k] = (float) x; hp.y[(size_t) k] = (float) y; } savedHands.back().push_back (hp); } } }
    struct Exp { int s, f, dec, fing, fok; double score, margin, fdist; }; std::vector<tab::HeardNote> notes; std::vector<Exp> exp;
    { std::ifstream f (d + "notes.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); tab::HeardNote n; int hid, bend; char bar; s >> n.start >> n.end >> n.midi >> hid >> bend >> bar; n.hidden = hid; n.bend = bend; Exp e; s >> e.s >> e.f >> e.dec >> e.fing >> e.fok >> e.score >> e.margin >> e.fdist; notes.push_back (n); exp.push_back (e); } }
    const std::wstring wv (argv[2], argv[2] + std::strlen (argv[2]));
    const int refI = std::max (0, (int) std::nearbyint (refTime * fps));
    tab::Tracker tracker (calib, w, h);
    auto savedAt = [&] (int i) { return savedHands.empty() ? std::vector<tab::HandPoints> {} : savedHands[(size_t) std::min<int> (i, (int) savedHands.size() - 1)]; };
    {   // the reference frame, with the hands of that frame (as the prototype does)
        VideoReader vr (wv); if (! vr.ok()) { std::printf ("cannot open video\n"); return 2; }
        tab::HandFinder hf0 (argv[3], argv[4]); hf0.setFrameRate (fps); std::vector<tab::HandPoints> hh;
        for (int i = 0; i <= refI; ++i) { if (! vr.read()) { std::printf ("cannot read the reference frame\n"); return 2; } if (! useSaved) hh = hf0.next (vr.rgb.data(), vr.width, vr.height, vr.width * 3); }
        tracker.setReference (vr.rgb.data(), useSaved ? savedAt (refI) : hh);
    }
    std::vector<std::vector<tab::HandPoints>> hands; std::vector<std::optional<tab::Affine>> reg;
    const char* cache = std::getenv ("ENGINE_CACHE");      // hands and placements of a finished run, so the fusion can be tried again in a second
    auto t0 = std::chrono::steady_clock::now(); int i = 0; bool fromCache = false;
    if (cache && ! useSaved)
    {
        std::ifstream f (std::string (cache) + ".txt");
        if (f) { size_t n; f >> n; for (size_t k = 0; k < n; ++k) { int nh, ok; f >> nh >> ok; hands.emplace_back(); for (int q = 0; q < nh; ++q) { tab::HandPoints hp; for (int j = 0; j < 21; ++j) f >> hp.x[(size_t) j] >> hp.y[(size_t) j]; hands.back().push_back (hp); } if (ok) { tab::Affine A; for (auto& v : A.a) f >> v; reg.push_back (A); } else reg.push_back (std::nullopt); } fromCache = true; i = (int) n; }
    }
    VideoReader vr (wv); tab::HandFinder hf (argv[3], argv[4]); hf.setFrameRate (fps);
    while (! fromCache && i < limit && vr.read())
    {
        auto hh = useSaved ? savedAt (i) : hf.next (vr.rgb.data(), vr.width, vr.height, vr.width * 3);
        hands.push_back (hh); reg.push_back (tracker.next (vr.rgb.data(), hh)); ++i;
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    if (cache && ! useSaved && ! fromCache) { std::ofstream f (std::string (cache) + ".txt"); f.precision (17); f << hands.size() << "\n"; for (size_t k = 0; k < hands.size(); ++k) { f << hands[k].size() << " " << (reg[k] ? 1 : 0) << "\n"; for (auto& hp : hands[k]) { for (int j = 0; j < 21; ++j) f << hp.x[(size_t) j] << " " << hp.y[(size_t) j] << " "; f << "\n"; } if (reg[k]) { for (auto v : reg[k]->a) f << v << " "; f << "\n"; } } }
    // compare the placement: where the four neck corners land in the reference picture
    const double cu[4][2] = { { 0, 0 }, { 0, 1 }, { 0.5, 0 }, { 0.5, 1 } }; std::vector<double> dist; int bothNone = 0, onlyMine = 0, onlyTheirs = 0, n = (int) reg.size();
    for (int k = 0; k < n && k < (int) expReg.size(); ++k)
    {
        const bool a = reg[(size_t) k].has_value(), b = expReg[(size_t) k].has_value();
        if (! a && ! b) { ++bothNone; continue; } if (a && ! b) { ++onlyMine; continue; } if (! a && b) { ++onlyTheirs; continue; }
        double worst = 0; const auto &A = reg[(size_t) k]->a, &B = expReg[(size_t) k]->a;
        for (auto& c : cu)
        {
            auto p = calib.toImage (c[0], c[1]); const double ax = A[0] * p[0] + A[1] * p[1] + A[2], ay = A[3] * p[0] + A[4] * p[1] + A[5], bx = B[0] * p[0] + B[1] * p[1] + B[2], by = B[3] * p[0] + B[4] * p[1] + B[5];
            worst = std::max (worst, std::hypot (ax - bx, ay - by));
        }
        dist.push_back (worst);
    }
    std::sort (dist.begin(), dist.end());
    auto pc = [&] (double q) { return dist.empty() ? 0.0 : dist[(size_t) std::min<double> ((double) dist.size() - 1, q * (double) dist.size())]; };
    std::printf ("registration (%s hands): %d frames; placement differs from the prototype by median %.2f px, 95%% %.2f px, worst %.2f px; found-or-not differs on %d frames (mine only %d, theirs only %d); %.0f ms per frame\n",
                 useSaved ? "saved" : "C++", n, pc (0.5), pc (0.95), pc (1.0), onlyMine + onlyTheirs, onlyMine, onlyTheirs, secs * 1000.0 / std::max (1, n));
    if (limit < (1 << 30)) return 0;
    tab::Fuser fz (calib, hands, reg, fps, w, h, lag); auto got = fz.run (notes); int same = 0, place = 0, finger = 0;
    for (size_t k = 0; k < notes.size(); ++k)
    {
        auto& g = got[k]; auto& e = exp[k]; const bool pl = g.string == e.s && g.fret == e.f, ok = pl && (int) g.decided == e.dec && g.finger == e.fing && (int) g.fingerSure == e.fok;
        same += ok; place += pl; finger += g.finger == e.fing;
        if (! ok) std::printf ("    note at %.3f: C++ string %d fret %d decided %d finger %d sure %d | prototype %d %d %d %d %d\n", notes[k].start, g.string, g.fret, (int) g.decided, g.finger, (int) g.fingerSure, e.s, e.f, e.dec, e.fing, e.fok);
    }
    if (const char* o = std::getenv ("ENGINE_OUT")) { std::ofstream f (o); for (auto& g : got) f << g.string << " " << g.fret << " " << (int) g.decided << " " << g.finger << " " << (int) g.fingerSure << "\n"; }
    std::printf ("fusion on top: %d of %zu notes identical; string and fret agree on %d, finger on %d\n", same, notes.size(), place, finger);
    return 0;
}
