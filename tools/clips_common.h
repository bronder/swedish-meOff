/*  clips_common.h -- shared pieces of the listening-clip tools (round 11 on): read the newest clean guitar take, put it through the rig the clips have always used
    (the amp's drive channel at gain 6 and the built-in cabinet), and write a numbered, level-matched set with one shared gain (loudest peak -3 dBFS).
    A tool includes this file after "dsp/AmpDSP.h". The dry recording and the clips are never part of the repository. */
#pragma once
#include "dsp/AmpDSP.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace clips
{
namespace fs = std::filesystem;
inline double rate = 48000.0;
constexpr int block = 64;
using Channels = std::vector<std::vector<float>>;   // one or two channels

inline bool readWav (const fs::path& path, std::vector<float>& mono, double& sr)
{
    std::ifstream f (path, std::ios::binary);
    std::vector<unsigned char> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    if (b.size() < 44 || std::memcmp (b.data(), "RIFF", 4) != 0 || std::memcmp (b.data() + 8, "WAVE", 4) != 0) return false;
    const auto u32 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8 | (uint32_t) b[o + 2] << 16 | (uint32_t) b[o + 3] << 24; };
    const auto u16 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8; };
    int ch = 0, bits = 0, format = 0;
    size_t pos = 12;
    while (pos + 8 <= b.size())
    {
        const uint32_t size = u32 (pos + 4);
        if (std::memcmp (b.data() + pos, "fmt ", 4) == 0 && pos + 8 + 16 <= b.size())
        {
            format = (int) u16 (pos + 8); ch = (int) u16 (pos + 10); sr = (double) u32 (pos + 12); bits = (int) u16 (pos + 22);
            if (format == 0xFFFE && size >= 26) format = (int) u16 (pos + 8 + 24);
        }
        else if (std::memcmp (b.data() + pos, "data", 4) == 0)
        {
            if (ch < 1 || ch > 2 || ! ((format == 1 && (bits == 16 || bits == 24)) || (format == 3 && bits == 32))) return false;
            const size_t bytes = (size_t) bits / 8, n = std::min ((size_t) size, b.size() - pos - 8) / (bytes * (size_t) ch);
            const auto sample = [&] (size_t i, int c)
            {
                const size_t o = pos + 8 + (i * (size_t) ch + (size_t) c) * bytes;
                if (format == 3) { float v; std::memcpy (&v, &b[o], 4); return (double) v; }
                if (bits == 16) return (double) (int16_t) u16 (o) / 32768.0;
                int32_t v = (int32_t) ((uint32_t) b[o] << 8 | (uint32_t) b[o + 1] << 16 | (uint32_t) b[o + 2] << 24);
                return (double) (v >> 8) / 8388608.0;
            };
            std::vector<double> energy ((size_t) ch, 0.0);
            for (size_t i = 0; i < n; ++i) for (int c = 0; c < ch; ++c) energy[(size_t) c] += sample (i, c) * sample (i, c);
            const int loud = (int) (std::max_element (energy.begin(), energy.end()) - energy.begin());
            mono.assign (n, 0.0f);
            for (size_t i = 0; i < n; ++i) mono[i] = (float) sample (i, loud);
            return true;
        }
        pos += 8 + size + (size & 1);
    }
    return false;
}

inline void writeWav (const fs::path& path, const Channels& s)
{
    std::vector<char> b;
    const auto u32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto u16 = [&] (uint16_t v) { for (int i = 0; i < 2; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto tag = [&] (const char* t) { for (int i = 0; i < 4; ++i) b.push_back (t[i]); };
    const uint32_t nch = (uint32_t) s.size(), data = (uint32_t) (s[0].size() * 3 * nch), sr = (uint32_t) rate;
    tag ("RIFF"); u32 (36 + data); tag ("WAVE"); tag ("fmt "); u32 (16); u16 (1); u16 ((uint16_t) nch); u32 (sr); u32 (sr * 3 * nch); u16 ((uint16_t) (3 * nch)); u16 (24); tag ("data"); u32 (data);
    for (size_t i = 0; i < s[0].size(); ++i)
        for (const auto& c : s)
        {
            const int32_t q = (int32_t) std::lround (std::clamp (c[i], -1.0f, 1.0f) * 8388607.0f);
            b.push_back ((char) (q & 0xff)); b.push_back ((char) ((q >> 8) & 0xff)); b.push_back ((char) ((q >> 16) & 0xff));
        }
    std::ofstream (path, std::ios::binary).write (b.data(), (std::streamsize) b.size());
}

inline double rmsDb (const std::vector<float>& v, size_t from = 0, size_t to = (size_t) -1)
{
    to = std::min (to, v.size());
    double e = 0.0;
    for (size_t i = from; i < to; ++i) e += (double) v[i] * v[i];
    return 10.0 * std::log10 (e / (double) std::max<size_t> (1, to - from) + 1e-20);
}

/** Fast convolution (FFT overlap-add, radix 2): the first x.size() samples of x * ir, plus the tail when `tail` is true. */
inline std::vector<float> convolve (const std::vector<float>& x, const std::vector<float>& ir, bool tail = false)
{
    const size_t outLen = x.size() + (tail ? ir.size() - 1 : 0);
    size_t n = 1;
    while (n < ir.size() * 2) n <<= 1;
    using cpx = std::complex<double>;
    const auto fft = [] (std::vector<cpx>& a, bool inverse)
    {
        const size_t N = a.size();
        for (size_t i = 1, j = 0; i < N; ++i)
        {
            size_t bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= N; len <<= 1)
        {
            const double ang = 2.0 * 3.14159265358979323846 / (double) len * (inverse ? 1.0 : -1.0);
            const cpx wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < N; i += len)
            {
                cpx w (1.0);
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const cpx u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
                }
            }
        }
        if (inverse) for (auto& v : a) v /= (double) N;
    };
    std::vector<cpx> H (n);
    for (size_t i = 0; i < ir.size(); ++i) H[i] = ir[i];
    fft (H, false);
    const size_t step = n - ir.size() + 1;
    std::vector<float> y (outLen + n, 0.0f);
    for (size_t pos = 0; pos < x.size(); pos += step)
    {
        std::vector<cpx> X (n);
        for (size_t i = 0; i < step && pos + i < x.size(); ++i) X[i] = x[pos + i];
        fft (X, false);
        for (size_t i = 0; i < n; ++i) X[i] *= H[i];
        fft (X, true);
        for (size_t i = 0; i < n && pos + i < y.size(); ++i) y[pos + i] += (float) X[i].real();
    }
    y.resize (outLen);
    return y;
}

/** The newest "(clean guitar).wav" (or the file/folder in argv[1]), cut to [start, start+length] and scaled to a hot pickup (peak 0.35). Returns false with a message if it cannot. */
inline bool loadDry (int argc, char** argv, std::vector<float>& seg, double defaultStart = 0.0, double defaultLength = 10.0)
{
    fs::path in = argc > 1 ? fs::path (argv[1]) : fs::path ("C:/Users/scott/AmpSim/Recordings");
    if (fs::is_directory (in))
    {
        fs::path newest;
        for (const auto& e : fs::directory_iterator (in))
            if (e.path().filename().string().find ("(clean guitar).wav") != std::string::npos && e.path().filename() > newest.filename())
                newest = e.path();
        if (newest.empty()) { std::printf ("no \"(clean guitar).wav\" in %s\n", in.string().c_str()); return false; }
        in = newest;
    }
    std::vector<float> dry;
    if (! readWav (in, dry, rate)) { std::printf ("cannot read %s\n", in.string().c_str()); return false; }
    const double start = argc > 3 ? std::atof (argv[3]) : defaultStart, length = argc > 4 ? std::atof (argv[4]) : defaultLength;
    const size_t from = std::min ((size_t) (start * rate), dry.size()), n = std::min ((size_t) (length * rate), dry.size() - from);
    seg.assign (dry.begin() + (std::ptrdiff_t) from, dry.begin() + (std::ptrdiff_t) (from + n));
    float peak = 0.0f;
    for (float v : seg) peak = std::max (peak, std::abs (v));
    for (float& v : seg) v *= 0.35f / std::max (peak, 1.0e-6f);
    std::printf ("source %s (%.1f s from %.1f s)\n", in.filename().string().c_str(), (double) n / rate, start);
    return true;
}

/** The amp (drive channel at gain 6 unless told otherwise) into the built-in cabinet, in place, mono. */
inline void throughRig (std::vector<float>& x, float channel = 1.0f, float gain = 0.60f)
{
    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (rate));
    amp::Amp a;
    a.prepare (rate, block);
    amp::Params p;
    p.channel = channel;
    if (channel < 0.5f) { p.gain1 = gain; p.volume1 = 0.75f; } else { p.gain2 = gain; p.volume2 = 0.75f; }
    for (size_t i = 0; i < x.size(); i += block)
    {
        float* ch[1] = { x.data() + i };
        const int m = (int) std::min ((size_t) block, x.size() - i);
        a.process (ch, 1, m, p);
        for (int j = 0; j < m; ++j) ch[0][j] = cab.process (ch[0][j]) * amp::cabMakeupGain;
    }
}

/** One shared gain for the whole set (loudest peak -3 dBFS), files "<n> <name>.wav" (the first is the reference), level against clip 1 printed. */
inline void writeSet (const fs::path& out, const std::vector<std::string>& names, std::vector<Channels>& renders, double skipSeconds = 0.3)
{
    float loudest = 0.0f;
    for (const auto& r : renders) for (const auto& c : r) for (float v : c) loudest = std::max (loudest, std::abs (v));
    const float gain = std::pow (10.0f, -3.0f / 20.0f) / std::max (loudest, 1.0e-6f);
    fs::create_directories (out);
    const size_t skip = (size_t) (skipSeconds * rate);
    const auto level = [&] (const Channels& r) { double e = 0.0; for (const auto& c : r) e += std::pow (10.0, rmsDb (c, skip) / 10.0); return 10.0 * std::log10 (e / (double) r.size() + 1e-20); };
    const double ref = level (renders[0]);
    for (size_t i = 0; i < renders.size(); ++i)
    {
        for (auto& c : renders[i]) for (float& v : c) v *= gain;
        const auto file = std::to_string (i + 1) + " " + names[i] + ".wav";
        writeWav (out / file, renders[i]);
        std::printf ("%-64s %+5.1f dB against 1\n", file.c_str(), level (renders[i]) - (ref + 20.0 * std::log10 (gain)));
    }
    std::printf ("one shared gain of %+.1f dB for the set, loudest peak -3 dBFS; written to %s\n", 20.0 * std::log10 (gain), out.string().c_str());
}
}
