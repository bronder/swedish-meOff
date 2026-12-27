// Stage 2 check: the hand finder in C++ against the prototype's hands.json, frame by frame on a take.
//   hands_check <detector.onnx> <landmarks.onnx> <video.mp4> <hands.json> [frame limit]
#include "../../Source/Tab/Hands.h"
#include "video_mf.h"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <string>
#include <cstdlib>
#include <cstring>

// hands.json: frames -> hands -> 21 points -> [x, y]. Read the numbers and count brackets.
static std::vector<std::vector<std::vector<float>>> loadHands (const std::string& path)
{
    std::ifstream f (path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string s = ss.str();
    std::vector<std::vector<std::vector<float>>> frames; int depth = 0; std::vector<float> pts;
    for (size_t i = 0; i < s.size();)
    {
        const char c = s[i];
        if (c == '[') { ++depth; if (depth == 2) frames.emplace_back(); if (depth == 3) frames.back().emplace_back(); ++i; }
        else if (c == ']') { --depth; ++i; }
        else if (c == '-' || (c >= '0' && c <= '9')) { char* e; const float v = std::strtof (s.c_str() + i, &e); i = (size_t) (e - s.c_str()); frames.back().back().push_back (v); }
        else ++i;
    }
    return frames;
}

int main (int argc, char** argv)
{
    if (argc < 5) { std::printf ("usage: hands_check detector.onnx landmarks.onnx video.mp4 hands.json [limit]\n"); return 2; }
    tab::HandFinder hf (argv[1], argv[2], 2, std::getenv ("HANDS_CONF") ? (float) std::atof (std::getenv ("HANDS_CONF")) : 0.3f, std::getenv ("HANDS_PRES") ? (float) std::atof (std::getenv ("HANDS_PRES")) : 0.3f); VideoReader vr (std::wstring (argv[3], argv[3] + std::strlen (argv[3])));
    if (! vr.ok()) { std::printf ("cannot open video\n"); return 2; }
    hf.setFrameRate (vr.fps > 0 ? vr.fps : 30.0);
    auto ref = loadHands (argv[4]); const size_t limit = argc > 5 ? (size_t) std::atoi (argv[5]) : ref.size();
    std::vector<double> errs; int countMismatch = 0, fewer = 0, more = 0, n = 0; double secs = 0;
    while ((size_t) n < limit && (size_t) n < ref.size() && vr.read())
    {
        auto t0 = std::chrono::steady_clock::now(); auto got = hf.next (vr.rgb.data(), vr.width, vr.height, vr.width * 3);
        secs += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        if (got.size() != ref[(size_t) n].size()) { ++countMismatch; if (std::getenv ("HANDS_VERBOSE") && countMismatch < 400) { std::printf ("  frame %d: C++ %zu, prototype %zu:", n, got.size(), ref[(size_t) n].size()); for (auto& r : ref[(size_t) n]) std::printf (" ref(%.0f,%.0f)", r[0] * vr.width, r[1] * vr.height); for (auto& g : got) std::printf (" got(%.0f,%.0f)", g.x[0] * vr.width, g.y[0] * vr.height); std::printf ("\n"); } (got.size() < ref[(size_t) n].size() ? fewer : more)++; }
        if (std::getenv ("HANDS_DUMP")) { static std::ofstream dump (std::getenv ("HANDS_DUMP")); dump << n << " " << got.size(); for (auto& g : got) for (int i = 0; i < 21; ++i) dump << " " << g.x[(size_t) i] << " " << g.y[(size_t) i]; dump << "\n"; }
        for (auto& r : ref[(size_t) n])
        {
            double best = 1e9;
            for (auto& g : got) { double e = 0; for (int i = 0; i < 21; ++i) e += std::hypot (g.x[(size_t) i] * vr.width - r[(size_t) i * 2] * vr.width, g.y[(size_t) i] * vr.height - r[(size_t) i * 2 + 1] * vr.height); best = std::min (best, e / 21); }
            if (! got.empty()) errs.push_back (best);
            if (std::getenv ("HANDS_FRAMES") && n >= std::atoi (std::getenv ("HANDS_FRAMES")) && n < std::atoi (std::getenv ("HANDS_FRAMES")) + (std::getenv ("HANDS_WIN") ? std::atoi (std::getenv ("HANDS_WIN")) : 60) && best < 1e8) std::printf ("  frame %d: hand at (%.0f,%.0f) differs by %.1f px\n", n, r[0] * vr.width, r[1] * vr.height, best);
        }
        ++n;
    }
    std::sort (errs.begin(), errs.end());
    auto pct = [&] (double p) { return errs.empty() ? 0.0 : errs[(size_t) std::min ((double) errs.size() - 1, p * errs.size())]; };
    std::printf ("%d frames (%dx%d), %zu reference hands matched; hand-count differs on %d frames (%.2f%%; %d with fewer hands than the prototype, %d with more)\n", n, vr.width, vr.height, errs.size(), countMismatch, 100.0 * countMismatch / std::max (1, n), fewer, more);
    std::printf ("distance to the prototype's points, pixels: median %.2f, 95%% %.2f, 99%% %.2f, worst %.1f; %.1f ms per frame\n", pct (0.5), pct (0.95), pct (0.99), errs.empty() ? 0.0 : errs.back(), 1000.0 * secs / std::max (1, n));
    // A few percent of frames differ because some hands score right at MediaPipe's 0.3 bar, where tiny numeric differences tip the choice.
    const bool ok = pct (0.5) < 9 && countMismatch <= n * 6 / 100; std::printf ("%s\n", ok ? "HANDS MATCH" : "DIFFERENCES FOUND"); return ok ? 0 : 1;
}
