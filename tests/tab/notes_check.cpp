// Stage 1 check: the whole v6 note finder in C++ against the prototype's final notes on every take.
#include "../../Source/Tab/Notes.h"
#include "npy.h"
#include <cstdio>
#include <chrono>
#include <fstream>
#include <sstream>
#include <algorithm>

int main (int argc, char** argv)
{
    tab::BasicPitch bp (argv[1]); const std::string dir = argv[2]; bool ok = true; int totalRef = 0, totalMatch = 0, totalExtra = 0;
    for (int a = 3; a < argc; ++a)
    {
        const std::string d = dir + "/" + argv[a] + "/";
        auto raw = loadNpy (d + "in_raw.npy"); int sr = 48000; { std::ifstream f (d + "in_rate.txt"); f >> sr; }
        std::vector<float> x (raw.data.begin(), raw.data.end());
        auto t0 = std::chrono::steady_clock::now();
        auto got = tab::findNotes (bp, x.data(), x.size(), sr);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        struct R { double s, e; int m; double st; int leg, rep; }; std::vector<R> ref;
        { std::ifstream f (d + "notes_v6.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); R r; if (s >> r.s >> r.e >> r.m >> r.st >> r.leg >> r.rep) ref.push_back (r); } }
        std::vector<bool> used (got.size(), false); int matched = 0, flagDiff = 0; double maxDs = 0, maxDe = 0;
        for (auto& r : ref)
        {
            int best = -1; double bd = 1e9;
            for (size_t i = 0; i < got.size(); ++i) if (!used[i] && got[i].midi == r.m && std::fabs (got[i].start - r.s) < bd) { bd = std::fabs (got[i].start - r.s); best = (int) i; }
            if (best >= 0 && bd <= 0.012)
            {
                used[(size_t) best] = true; ++matched; maxDs = std::max (maxDs, bd); maxDe = std::max (maxDe, std::fabs (got[(size_t) best].end - r.e));
                if ((int) got[(size_t) best].legato != r.leg || (int) got[(size_t) best].repeat != r.rep) { ++flagDiff; std::printf ("    flag differs at %.3f\n", r.s); }
            }
            else std::printf ("    missing: %.3f-%.3f midi %d%s%s\n", r.s, r.e, r.m, r.leg ? " legato" : "", r.rep ? " repeat" : "");
        }
        int extra = 0; for (size_t i = 0; i < got.size(); ++i) if (!used[i]) { ++extra; std::printf ("    extra: %.3f-%.3f midi %d%s%s\n", got[i].start, got[i].end, got[i].midi, got[i].legato ? " legato" : "", got[i].repeat ? " repeat" : ""); }
        std::printf ("take %s: ref %zu, C++ %zu, matched %d, extra %d, flag differences %d, max start diff %.3f s, max end diff %.3f s; %.2f s for %.1f s of sound\n",
                     argv[a], ref.size(), got.size(), matched, extra, flagDiff, maxDs, maxDe, secs, (double) x.size() / sr);
        totalRef += (int) ref.size(); totalMatch += matched; totalExtra += extra; if (matched != (int) ref.size() || extra) ok = false;
    }
    std::printf ("total: %d of %d reference notes matched, %d extra\n%s\n", totalMatch, totalRef, totalExtra, ok ? "ALL MATCH" : "DIFFERENCES FOUND"); return ok ? 0 : 1;
}
