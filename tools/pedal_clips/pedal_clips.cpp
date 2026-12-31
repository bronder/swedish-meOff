/*  pedal_clips.cpp -- renders short, labelled, level-matched listening clips of the drive pedals from a dry guitar recording.

        g++ -std=c++17 -O2 -I Source tools/pedal_clips/pedal_clips.cpp Source/dsp/AmpDSP.cpp -o pedal_clips
        pedal_clips <dry.wav (16-bit PCM)> <outFolder> [startSeconds] [lengthSeconds]

    Every clip is the same stretch of the recording: dry; the amp's channel 2 alone; Drive and each new pedal at a low and a high setting,
    each into channel 2 and the cabinet. Every clip is then brought to the same loudness (RMS), and the gain used is printed, so the
    comparison is about tone, not volume. The dry recording is not part of the repository. */
#include "dsp/AmpDSP.h"
#include "dsp/fx/Drive.h"
#include "dsp/fx/Pedals.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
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

template <class P, class Q>
std::function<void (float*, int)> fxStep (P& p, Q q)
{
    p.prepare (rate, block, 1);
    p.setParams (q);
    return [&p] (float* x, int n) { float* c[1] = { x }; p.process (c, 1, n); };
}

double rmsDb (const std::vector<float>& v)
{
    double e = 0.0;
    for (float s : v) e += (double) s * s;
    return 10.0 * std::log10 (e / (double) v.size() + 1e-20);
}

struct Clip { std::string file, label; std::function<std::function<void (float*, int)> ()> pedal; bool amp; float ampGain; };
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("usage: pedal_clips dry.wav outFolder [start] [length]\n"); return 1; }

    std::vector<float> dry;

    if (! readWav (argv[1], dry, rate)) { std::printf ("cannot read %s (16-bit PCM wav expected)\n", argv[1]); return 1; }

    const double start = argc > 3 ? std::atof (argv[3]) : 0.0, length = argc > 4 ? std::atof (argv[4]) : 8.0;
    const size_t from = (size_t) (start * rate), n = std::min ((size_t) (length * rate), dry.size() - std::min (from, dry.size()));
    std::vector<float> seg (dry.begin() + (std::ptrdiff_t) from, dry.begin() + (std::ptrdiff_t) (from + n));
    {   // a hot pickup into an interface: the same level the amp checks use (peak 0.35)
        float peak = 0.0f;
        for (float v : seg) peak = std::max (peak, std::abs (v));
        for (float& v : seg) v *= 0.35f / std::max (peak, 1.0e-6f);
    }

    std::filesystem::create_directories (argv[2]);

    amp::fx::Drive drive;  amp::fx::Jade jade;  amp::fx::Lemon lemon;  amp::fx::Gilt gilt;  amp::fx::Gnaw gnaw;
    using namespace amp::fx;
    const float G = 0.40f;   // the amp's channel 2 gain for the pedal clips: low enough that the pedal does the pushing

    const std::vector<Clip> clips =
    {
        { "00_dry.wav",             "Dry recording, no pedal, no amp", nullptr, false, 0 },
        { "01_amp_only.wav",        "Amp channel 2 only (gain 4), cabinet", nullptr, true, G },
        { "02_drive_low.wav",       "Existing Drive: drive 2, tone 7.5, level 5", [&] { return fxStep (drive, DriveParams { 0.2f, 0.75f, 0.5f }); }, true, G },
        { "03_drive_high.wav",      "Existing Drive: drive 7, tone 7.5, level 5", [&] { return fxStep (drive, DriveParams { 0.7f, 0.75f, 0.5f }); }, true, G },
        { "04_jade_low.wav",        "Jade: drive 2, tone 5, level 5", [&] { return fxStep (jade, JadeParams { 0.2f, 0.5f, 0.5f }); }, true, G },
        { "05_jade_high.wav",       "Jade: drive 7, tone 5, level 5", [&] { return fxStep (jade, JadeParams { 0.7f, 0.5f, 0.5f }); }, true, G },
        { "06_lemon_low.wav",       "Lemon: gain 4, level 5", [&] { return fxStep (lemon, LemonParams { 0.4f, 0.5f }); }, true, G },
        { "07_lemon_high.wav",      "Lemon: gain 9, level 5", [&] { return fxStep (lemon, LemonParams { 0.9f, 0.5f }); }, true, G },
        { "08_gilt_low.wav",        "Gilt: gain 2, treble 5, level 5", [&] { return fxStep (gilt, GiltParams { 0.2f, 0.5f, 0.5f }); }, true, G },
        { "09_gilt_high.wav",       "Gilt: gain 7, treble 5, level 5", [&] { return fxStep (gilt, GiltParams { 0.7f, 0.5f, 0.5f }); }, true, G },
        { "10_gnaw_low.wav",        "Gnaw: distortion 3, filter 3, volume 5", [&] { return fxStep (gnaw, GnawParams { 0.3f, 0.3f, 0.5f }); }, true, G },
        { "11_gnaw_high.wav",       "Gnaw: distortion 7, filter 3, volume 5", [&] { return fxStep (gnaw, GnawParams { 0.7f, 0.3f, 0.5f }); }, true, G },
    };

    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (rate));
    double target = 0.0;

    for (size_t k = 0; k < clips.size(); ++k)
    {
        const auto& c = clips[k];
        std::vector<float> x = seg;

        if (c.pedal)
        {
            auto step = c.pedal();
            for (size_t i = 0; i < x.size(); i += block) step (x.data() + i, (int) std::min ((size_t) block, x.size() - i));
        }

        if (c.amp)
        {
            amp::Amp a;
            a.prepare (rate, block);
            amp::Params p;
            p.channel = 1.0f;  p.gain2 = c.ampGain;  p.volume2 = 0.75f;
            cab.reset();

            for (size_t i = 0; i < x.size(); i += block)
            {
                float* ch[1] = { x.data() + i };
                const int m = (int) std::min ((size_t) block, x.size() - i);
                a.process (ch, 1, m, p);
                for (int j = 0; j < m; ++j) ch[0][j] = cab.process (ch[0][j]) * amp::cabMakeupGain;
            }
        }

        // skip the first 0.3 s for the loudness (the filters settling), and match every clip to -22 dB RMS
        const std::vector<float> body (x.begin() + (std::ptrdiff_t) (0.3 * rate), x.end());
        const double level = rmsDb (body);

        target = -22.0;
        const double gain = target - level;
        float peak = 0.0f;
        for (auto& s : x) { s *= (float) std::pow (10.0, gain / 20.0); peak = std::max (peak, std::abs (s)); }

        writeWav (std::filesystem::path (argv[2]) / c.file, x);
        std::printf ("%-18s %-52s raw %.1f dB, matched by %+.1f dB, peak after %.2f\n", c.file.c_str(), c.label.c_str(), level, gain, peak);
    }

    std::printf ("matched loudness (RMS, after the cabinet) = %.1f dB\n", target);
    return 0;
}
