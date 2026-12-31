// Measures how loud each profile is with a guitar-like signal, so the levels can be compared and matched:
//     nam_levels [--wav dry.wav] <folder or .nam files...>
// Prints, for each profile: the loudness it carries in its file (if any), its output level for the test signal, and the level after the file's own correction.
#include "NamModel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// A plucked-string signal: a few notes and a chord, each a decaying sum of harmonics with a little noise at the pick, about 9 seconds, peak 0.3.
static std::vector<float> guitar (double rate)
{
    const double secs = 9.0;
    std::vector<float> x ((size_t) (rate * secs), 0.0f);
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> nz (-1.0, 1.0);
    struct Note { double start, hz, amp; };
    const Note notes[] = { { 0.1, 82.4, 1.0 }, { 1.0, 110.0, 0.9 }, { 1.9, 146.8, 0.8 }, { 2.8, 196.0, 0.7 }, { 3.7, 246.9, 0.7 }, { 4.6, 329.6, 0.6 },
                           { 5.6, 82.4, 1.0 }, { 5.6, 123.5, 0.9 }, { 5.6, 164.8, 0.8 }, { 7.0, 110.0, 0.8 }, { 7.0, 164.8, 0.8 }, { 7.0, 220.0, 0.7 } };

    for (const auto& n : notes)
    {
        const size_t s0 = (size_t) (n.start * rate);
        double phase[12] = {};

        for (size_t i = s0; i < x.size() && i < s0 + (size_t) (1.6 * rate); ++i)
        {
            const double t = (double) (i - s0) / rate;
            double v = 0.0;

            for (int h = 1; h <= 10; ++h)
            {
                phase[h] += 2.0 * 3.14159265358979 * n.hz * h / rate;
                v += std::sin (phase[h]) * std::exp (-t * (2.0 + 1.1 * h)) / (double) h;
            }

            v += nz (rng) * std::exp (-t * 90.0) * 0.4;
            x[i] += (float) (v * n.amp * 0.3);
        }
    }

    float peak = 0.0f;

    for (float v : x)
        peak = std::max (peak, std::abs (v));

    for (auto& v : x)
        v *= 0.3f / peak;

    return x;
}

static bool readWav (const std::string& path, std::vector<float>& mono, double& rate)
{
    std::ifstream f (path, std::ios::binary);

    if (! f)
        return false;

    std::vector<char> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());

    if (b.size() < 44 || std::memcmp (b.data(), "RIFF", 4) != 0)
        return false;

    int fmt = 0, ch = 1, bits = 16;
    size_t pos = 12;

    while (pos + 8 <= b.size())
    {
        const uint32_t sz = *(uint32_t*) (b.data() + pos + 4);
        const std::string id (b.data() + pos, 4);

        if (id == "fmt ")
        {
            fmt = *(uint16_t*) (b.data() + pos + 8);
            ch = *(uint16_t*) (b.data() + pos + 10);
            rate = *(uint32_t*) (b.data() + pos + 12);
            bits = *(uint16_t*) (b.data() + pos + 22);
        }
        else if (id == "data")
        {
            const char* d = b.data() + pos + 8;
            const size_t frames = std::min<size_t> (sz, b.size() - pos - 8) / (size_t) (ch * bits / 8);
            mono.assign (frames, 0.0f);

            for (size_t i = 0; i < frames; ++i)
            {
                const char* p = d + i * (size_t) (ch * bits / 8);
                float v = 0.0f;

                if (bits == 16)      v = *(const int16_t*) p / 32768.0f;
                else if (bits == 24) v = (float) ((int32_t) ((uint8_t) p[0] << 8 | (uint8_t) p[1] << 16 | (uint8_t) p[2] << 24) >> 8) / 8388608.0f;
                else if (bits == 32 && fmt == 3) v = *(const float*) p;
                else if (bits == 32) v = *(const int32_t*) p / 2147483648.0f;

                mono[i] = v;
            }

            return true;
        }

        pos += 8 + sz + (sz & 1);
    }

    return false;
}

// RMS over the stretches where something is playing (windows of 50 ms louder than 40 dB below the loudest), in dB full scale.
static double playingDb (const std::vector<float>& x, double rate)
{
    const size_t win = (size_t) (0.05 * rate);
    std::vector<double> p;

    for (size_t at = 0; at + win <= x.size(); at += win)
    {
        double s = 0.0;

        for (size_t i = at; i < at + win; ++i)
            s += (double) x[i] * x[i];

        p.push_back (s / (double) win);
    }

    const double top = *std::max_element (p.begin(), p.end());
    double sum = 0.0;
    int n = 0;

    for (double v : p)
        if (v > top * 1.0e-4) { sum += v; ++n; }

    return n > 0 ? 10.0 * std::log10 (sum / n + 1.0e-20) : -200.0;
}

int main (int argc, char** argv)
{
    const double rate = 48000.0;
    std::vector<std::string> files;
    std::vector<float> signal = guitar (rate);
    std::string source = "synthetic guitar";

    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];

        if (a == "--wav" && i + 1 < argc)
        {
            std::vector<float> w;
            double r = 0.0;

            if (readWav (argv[++i], w, r) && std::abs (r - rate) < 1.0)
            {
                signal = w;
                source = "recording";
            }
            else
                std::printf ("could not use that wav (needs 48000 Hz)\n");
        }
        else if (fs::is_directory (a))
        {
            for (auto& e : fs::recursive_directory_iterator (a))
                if (e.path().extension() == ".nam")
                    files.push_back (e.path().string());
        }
        else
            files.push_back (a);
    }

    std::sort (files.begin(), files.end());
    std::printf ("signal: %s, %.1f s, in %.1f dB (playing RMS)\n\n", source.c_str(), (double) signal.size() / rate, playingDb (signal, rate));
    std::printf ("%-60s %9s %9s %9s\n", "profile", "file dB", "raw dB", "by file");
    std::vector<double> raw, byFile;

    for (const auto& f : files)
    {
        shrednam::Info info;
        auto m = shrednam::Model::load (f, rate, 512, info);

        if (m == nullptr)
        {
            std::printf ("%-60s could not be loaded\n", fs::path (f).filename().string().substr (0, 58).c_str());
            continue;
        }

        std::vector<float> out (signal.size());

        for (size_t at = 0; at < signal.size(); at += 512)
        {
            const int n = (int) std::min<size_t> (512, signal.size() - at);
            m->process (signal.data() + at, out.data() + at, n);
        }

        const double r = playingDb (out, rate);
        const double corrected = r + 20.0 * std::log10 (m->levelMatchGain());
        raw.push_back (r);

        if (info.hasLoudness)
            byFile.push_back (corrected);

        std::printf ("%-60s %9s %9.1f %9s\n", fs::path (f).filename().string().substr (0, 58).c_str(),
                     info.hasLoudness ? std::to_string (info.loudnessDb).substr (0, 6).c_str() : "none", r, info.hasLoudness ? std::to_string (corrected).substr (0, 6).c_str() : "-");
    }

    const auto stats = [] (const char* what, std::vector<double> v)
    {
        if (v.empty()) return;
        std::sort (v.begin(), v.end());
        double mean = 0.0;
        for (double d : v) mean += d;
        mean /= (double) v.size();
        double var = 0.0;
        for (double d : v) var += (d - mean) * (d - mean);
        std::printf ("%-28s n=%zu  min %.1f  median %.1f  max %.1f  spread (max-min) %.1f dB  std %.1f dB\n", what, v.size(), v.front(), v[v.size() / 2], v.back(), v.back() - v.front(), std::sqrt (var / (double) v.size()));
    };

    std::printf ("\n");
    stats ("raw output", raw);
    stats ("with the file's loudness", byFile);
    return 0;
}
