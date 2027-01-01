/*  presence_clips.cpp -- measures and renders the Presence knob.

        g++ -std=c++17 -O2 -I Source tools/presence_clips/presence_clips.cpp Source/dsp/AmpDSP.cpp -o presence_clips
        presence_clips <outFolder> [dry.wav (16-bit PCM)] [startSeconds] [lengthSeconds]

    First it prints what Presence does to the sound through the amp and the cabinet: the change, in decibels, against the knob at noon, in
    third-octave bands, measured with a quiet noise (so the amp stays in its clean range) on both channels. Then, when a dry recording is
    given, it writes a short clip of that recording at Presence 0, 5 and 10 for each channel, every clip brought to the same loudness
    (RMS after the cabinet). The dry recording is not part of the repository. */
#include "dsp/AmpDSP.h"

#include <algorithm>
#include <complex>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace
{
double rate = 48000.0;
constexpr int block = 256;

bool readWav (const char* path, std::vector<float>& mono, double& sr)
{
    std::ifstream f (path, std::ios::binary);
    std::vector<unsigned char> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());

    if (b.size() < 44 || std::memcmp (b.data(), "RIFF", 4) != 0 || std::memcmp (b.data() + 8, "WAVE", 4) != 0)
        return false;

    const auto u32 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8 | (uint32_t) b[o + 2] << 16 | (uint32_t) b[o + 3] << 24; };
    const auto u16 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8; };
    int ch = 0, bits = 0;
    size_t pos = 12;

    while (pos + 8 <= b.size())
    {
        const uint32_t size = u32 (pos + 4);

        if (std::memcmp (b.data() + pos, "fmt ", 4) == 0 && pos + 8 + 16 <= b.size())
        {
            ch = (int) u16 (pos + 10);
            sr = (double) u32 (pos + 12);
            bits = (int) u16 (pos + 22);
        }
        else if (std::memcmp (b.data() + pos, "data", 4) == 0)
        {
            if (bits != 16 || ch < 1 || ch > 2)
                return false;

            const size_t n = std::min ((size_t) size, b.size() - pos - 8) / (size_t) (2 * ch);
            mono.assign (n, 0.0f);

            for (size_t i = 0; i < n; ++i)
            {
                float sum = 0.0f;

                for (int c = 0; c < ch; ++c)
                    sum += (float) (int16_t) u16 (pos + 8 + (i * (size_t) ch + (size_t) c) * 2) / 32768.0f;

                mono[i] = sum / (float) ch;
            }

            return true;
        }

        pos += 8 + size + (size & 1);
    }

    return false;
}

void writeWav (const std::filesystem::path& path, const std::vector<float>& s)
{
    std::vector<char> b;
    const auto u32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto u16 = [&] (uint16_t v) { for (int i = 0; i < 2; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto tag = [&] (const char* t) { for (int i = 0; i < 4; ++i) b.push_back (t[i]); };
    const uint32_t data = (uint32_t) (s.size() * 2), sr = (uint32_t) rate;
    tag ("RIFF"); u32 (36 + data); tag ("WAVE"); tag ("fmt "); u32 (16); u16 (1); u16 (1); u32 (sr); u32 (sr * 2); u16 (2); u16 (16); tag ("data"); u32 (data);

    for (float v : s)
        u16 ((uint16_t) (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f));

    std::ofstream (path, std::ios::binary).write (b.data(), (std::streamsize) b.size());
}
double rmsDb (const std::vector<float>& v)
{
    double e = 0.0;
    for (float s : v) e += (double) s * s;
    return 10.0 * std::log10 (e / (double) v.size() + 1e-20);
}
}


namespace
{
void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * 3.14159265358979323846 / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;  a[i + k + len / 2] = u - v;  w *= wl;
            }
        }
    }
}

std::vector<float> run (const std::vector<float>& in, int channel, float gain, float presence)
{
    std::vector<float> x = in;
    amp::Amp a;
    a.prepare (rate, block);
    amp::Params p;
    p.channel = (float) channel;  p.gain1 = gain;  p.gain2 = gain;  p.volume1 = 0.75f;  p.volume2 = 0.75f;  p.presence = presence;
    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (rate));

    for (size_t i = 0; i < x.size(); i += block)
    {
        float* ch[1] = { x.data() + i };
        const int m = (int) std::min ((size_t) block, x.size() - i);
        a.process (ch, 1, m, p);
        for (int j = 0; j < m; ++j) ch[0][j] = cab.process (ch[0][j]) * amp::cabMakeupGain;
    }
    return x;
}

// Power per third-octave band (dB), from averaged 16384-point spectra.
std::vector<double> bands (const std::vector<float>& x, const std::vector<double>& centres)
{
    const size_t n = 16384;
    std::vector<double> power (n / 2, 0.0);
    int frames = 0;
    for (size_t s = (size_t) (0.5 * rate); s + n <= x.size(); s += n / 2, ++frames)
    {
        std::vector<std::complex<double>> a (n);
        for (size_t i = 0; i < n; ++i) a[i] = (double) x[s + i] * (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * (double) i / (double) n));
        fft (a);
        for (size_t k = 0; k < n / 2; ++k) power[k] += std::norm (a[k]);
    }
    std::vector<double> out;
    for (double c : centres)
    {
        const double lo = c / std::pow (2.0, 1.0 / 6.0), hi = c * std::pow (2.0, 1.0 / 6.0);
        double e = 0.0;
        for (size_t k = 1; k < n / 2; ++k)
        {
            const double f = (double) k * rate / (double) n;
            if (f >= lo && f < hi) e += power[k];
        }
        out.push_back (10.0 * std::log10 (e / std::max (frames, 1) + 1e-30));
    }
    return out;
}
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("usage: presence_clips outFolder [dry.wav] [start] [length]\n"); return 1; }
    std::filesystem::create_directories (argv[1]);

    // A quiet noise: 6 seconds of white noise at -46 dB RMS, so neither channel clips.
    std::mt19937 gen (7);
    std::normal_distribution<float> dist (0.0f, 0.005f);
    std::vector<float> noise ((size_t) (6.0 * rate));
    for (auto& v : noise) v = dist (gen);

    const std::vector<double> centres { 250, 500, 1000, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000 };
    std::printf ("Presence through the amp and the cabinet: change against noon, in dB per third-octave band\n");
    std::printf ("%-26s", "band (Hz)");
    for (double c : centres) std::printf ("%6.0f", c);
    std::printf ("\n");

    for (int channel = 0; channel < 2; ++channel)
    {
        const float gain = channel == 0 ? 0.3f : 0.4f;
        const auto ref = bands (run (noise, channel, gain, 0.5f), centres);
        for (float pres : { 0.0f, 0.25f, 0.75f, 1.0f })
        {
            const auto b = bands (run (noise, channel, gain, pres), centres);
            std::printf ("ch %d presence %4.1f          ", channel + 1, pres * 10.0f);
            for (size_t i = 0; i < b.size(); ++i) std::printf ("%+6.1f", b[i] - ref[i]);
            std::printf ("\n");
        }
    }

    if (argc > 2)
    {
        std::vector<float> dry;
        if (! readWav (argv[2], dry, rate)) { std::printf ("cannot read %s\n", argv[2]); return 1; }
        const double start = argc > 3 ? std::atof (argv[3]) : 0.0, length = argc > 4 ? std::atof (argv[4]) : 8.0;
        const size_t from = (size_t) (start * rate), n = std::min ((size_t) (length * rate), dry.size() - std::min (from, dry.size()));
        std::vector<float> seg (dry.begin() + (std::ptrdiff_t) from, dry.begin() + (std::ptrdiff_t) (from + n));
        float peak = 0.0f;
        for (float v : seg) peak = std::max (peak, std::abs (v));
        for (float& v : seg) v *= 0.35f / std::max (peak, 1.0e-6f);

        for (int channel = 0; channel < 2; ++channel)
            for (int step : { 0, 5, 10 })
            {
                auto x = run (seg, channel, channel == 0 ? 0.3f : 0.5f, (float) step / 10.0f);
                const std::vector<float> body (x.begin() + (std::ptrdiff_t) (0.3 * rate), x.end());
                const double gain = -22.0 - rmsDb (body);
                for (auto& s : x) s *= (float) std::pow (10.0, gain / 20.0);
                char name[64];
                std::snprintf (name, sizeof name, "ch%d_presence_%02d.wav", channel + 1, step);
                writeWav (std::filesystem::path (argv[1]) / name, x);
                std::printf ("%s  matched by %+.1f dB\n", name, gain);
            }
    }
    return 0;
}
