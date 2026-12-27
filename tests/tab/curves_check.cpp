// Stage 1b check: pitch curve (pYIN), loudness and attack curves against the Python prototype.
#include "../../Source/Tab/Curves.h"
#include "../../Source/Tab/Resample.h"
#include "npy.h"
#include <cstdio>
#include <chrono>
#include <fstream>
#include <algorithm>

int main (int argc, char** argv)
{
    const std::string dir = argv[1]; bool ok = true;
    for (int a = 2; a < argc; ++a)
    {
        const std::string d = dir + "/" + argv[a] + "/"; std::printf ("take %s\n", argv[a]);
        auto raw = loadNpy (d + "in_raw.npy"); int sr = 48000; { std::ifstream f (d + "in_rate.txt"); f >> sr; }
        std::vector<float> x (raw.data.begin(), raw.data.end());
        float peak = 1e-9f; for (float v : x) peak = std::max (peak, std::fabs (v)); for (auto& v : x) v = v / peak * 0.7f;
        const auto x22 = tab::resample (x.data(), x.size(), sr, 22050);
        auto t0 = std::chrono::steady_clock::now();
        const auto m = tab::pitchCurve (x22);
        const double tp = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        auto rm = loadNpy (d + "pitch_curve.npy");
        const size_t n = std::min (m.size(), rm.data.size()); int both = 0, same = 0, close = 0, nanMismatch = 0; double maxd = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const bool a1 = std::isnan (m[i]), b1 = std::isnan (rm.data[i]);
            if (a1 != b1) { ++nanMismatch; continue; }
            if (a1) { ++same; continue; }
            ++both; const double df = std::fabs (m[i] - rm.data[i]); maxd = std::max (maxd, df); if (df < 0.01) ++same; if (df < 0.1) ++close;
        }
        std::printf ("  pitch: %zu vs %zu frames; voiced-state mismatch %d (%.2f%%); both voiced %d, within 0.01 st %d, within 0.1 st %d, largest %.2f st; %.2f s\n",
                     m.size(), rm.data.size(), nanMismatch, 100.0 * nanMismatch / (double) n, both, same, close, maxd, tp);
        const auto e = tab::envCurve (x22); auto re = loadNpy (d + "env_curve.npy"); double me = 0;
        for (size_t i = 0; i < std::min (e.size(), re.data.size()); ++i) me = std::max (me, std::fabs (e[i] - re.data[i]));
        std::printf ("  loudness: %zu vs %zu values, largest difference %.3f dB\n", e.size(), re.data.size(), me);
        const auto at = tab::attackCurve (x22); auto rf = loadNpy (d + "attack_f.npy"); auto rt = loadNpy (d + "attack_t.npy");
        double mf = 0, mt = 0, mx = 0; for (size_t i = 0; i < std::min (at.flux.size(), rf.data.size()); ++i) { mf = std::max (mf, std::fabs (at.flux[i] - rf.data[i])); mt = std::max (mt, std::fabs (at.t[i] - rt.data[i])); mx = std::max (mx, rf.data[i]); }
        std::printf ("  attack: %zu vs %zu values, largest difference %.3f (signal max %.1f), time difference %.5f s\n", at.flux.size(), rf.data.size(), mf, mx, mt);
        if (nanMismatch > (int) n / 50 || me > 0.5 || mf > 0.05 * mx) ok = false;
    }
    std::printf (ok ? "CURVES OK\n" : "CURVES DIFFER\n"); return ok ? 0 : 1;
}
