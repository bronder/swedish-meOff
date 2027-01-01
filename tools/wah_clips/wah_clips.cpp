/*  wah_clips.cpp -- renders short, labelled, level-matched listening clips of the Wah pedal from a dry guitar recording, for choosing by ear.

        g++ -std=c++17 -O2 -I Source tools/wah_clips/wah_clips.cpp Source/dsp/AmpDSP.cpp -o wah_clips
        wah_clips [dry.wav|recordings folder] [outFolder] [start seconds] [length seconds]

    With no arguments it takes the newest "* (clean guitar).wav" in C:\Users\scott\AmpSim\Recordings and writes to C:\Users\scott\AmpSim\WahClips.
    Every clip goes through the same rig the other listening clips use: the amp's drive channel (gain 6) and the built-in cabinet, with the wah in front of
    the amp. One shared gain is applied to the whole set (so the levels against each other are real), set so the loudest peak is -3 dBFS, and each clip's
    level against "1 off" is printed. A stereo file is read on its louder channel. The dry recording and the clips are not part of the repository. */
#include "dsp/AmpDSP.h"
#include "dsp/fx/Wah.h"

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
constexpr int block = 64;
namespace fs = std::filesystem;

bool readWav (const fs::path& path, std::vector<float>& mono, double& sr)
{
    std::ifstream f (path, std::ios::binary);
    std::vector<unsigned char> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());

    if (b.size() < 44 || std::memcmp (b.data(), "RIFF", 4) != 0 || std::memcmp (b.data() + 8, "WAVE", 4) != 0)
        return false;

    const auto u32 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8 | (uint32_t) b[o + 2] << 16 | (uint32_t) b[o + 3] << 24; };
    const auto u16 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8; };
    int ch = 0, bits = 0, format = 0;
    size_t pos = 12;

    while (pos + 8 <= b.size())
    {
        const uint32_t size = u32 (pos + 4);

        if (std::memcmp (b.data() + pos, "fmt ", 4) == 0 && pos + 8 + 16 <= b.size())
        {
            format = (int) u16 (pos + 8);
            ch = (int) u16 (pos + 10);
            sr = (double) u32 (pos + 12);
            bits = (int) u16 (pos + 22);

            if (format == 0xFFFE && size >= 26)
                format = (int) u16 (pos + 8 + 24);
        }
        else if (std::memcmp (b.data() + pos, "data", 4) == 0)
        {
            if (ch < 1 || ch > 2 || ! ((format == 1 && (bits == 16 || bits == 24)) || (format == 3 && bits == 32)))
                return false;

            const size_t bytes = (size_t) bits / 8, n = std::min ((size_t) size, b.size() - pos - 8) / (bytes * (size_t) ch);
            const auto sample = [&] (size_t i, int c)
            {
                const size_t o = pos + 8 + (i * (size_t) ch + (size_t) c) * bytes;

                if (format == 3) { float v; std::memcpy (&v, &b[o], 4); return (double) v; }
                if (bits == 16)  return (double) (int16_t) u16 (o) / 32768.0;

                int32_t v = (int32_t) ((uint32_t) b[o] << 8 | (uint32_t) b[o + 1] << 16 | (uint32_t) b[o + 2] << 24);
                return (double) (v >> 8) / 8388608.0;
            };
            std::vector<double> energy ((size_t) ch, 0.0);

            for (size_t i = 0; i < n; ++i)
                for (int c = 0; c < ch; ++c)
                    energy[(size_t) c] += sample (i, c) * sample (i, c);

            const int loud = (int) (std::max_element (energy.begin(), energy.end()) - energy.begin());
            mono.assign (n, 0.0f);

            for (size_t i = 0; i < n; ++i)
                mono[i] = (float) sample (i, loud);

            return true;
        }

        pos += 8 + size + (size & 1);
    }

    return false;
}

void writeWav (const fs::path& path, const std::vector<float>& s)
{
    std::vector<char> b;
    const auto u32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto u16 = [&] (uint16_t v) { for (int i = 0; i < 2; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto tag = [&] (const char* t) { for (int i = 0; i < 4; ++i) b.push_back (t[i]); };
    const uint32_t data = (uint32_t) (s.size() * 3), sr = (uint32_t) rate;
    tag ("RIFF"); u32 (36 + data); tag ("WAVE"); tag ("fmt "); u32 (16); u16 (1); u16 (1); u32 (sr); u32 (sr * 3); u16 (3); u16 (24); tag ("data"); u32 (data);

    for (float v : s)
    {
        const int32_t q = (int32_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 8388607.0f);
        b.push_back ((char) (q & 0xff)); b.push_back ((char) ((q >> 8) & 0xff)); b.push_back ((char) ((q >> 16) & 0xff));
    }

    std::ofstream (path, std::ios::binary).write (b.data(), (std::streamsize) b.size());
}

double rmsDb (const std::vector<float>& v, size_t from)
{
    double e = 0.0;
    for (size_t i = from; i < v.size(); ++i) e += (double) v[i] * v[i];
    return 10.0 * std::log10 (e / (double) (v.size() - from) + 1e-20);
}

struct Clip
{
    std::string name;
    bool wah = false;
    amp::fx::WahParams params;
    double rockHz = 0.0;        // a foot rocking the treadle: the Pedal position moves as a sine between lo and hi at this rate
    float lo = 0.0f, hi = 1.0f;
};

std::vector<float> render (const std::vector<float>& dry, const Clip& c)
{
    std::vector<float> x = dry;

    if (c.wah)
    {
        amp::fx::Wah w;
        w.prepare (rate, block, 1);
        w.setParams (c.params);
        w.reset();

        for (size_t i = 0; i < x.size(); i += block)
        {
            auto p = c.params;

            if (c.rockHz > 0.0)
                p.pedal = c.lo + (c.hi - c.lo) * (0.5f + 0.5f * (float) std::sin (6.283185307179586 * c.rockHz * (double) i / rate - 1.5707963));

            w.setParams (p);
            float* ch[1] = { x.data() + i };
            w.process (ch, 1, (int) std::min ((size_t) block, x.size() - i));
        }
    }

    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (rate));
    amp::Amp a;
    a.prepare (rate, block);
    amp::Params p;
    p.channel = 1.0f;  p.gain2 = 0.60f;  p.volume2 = 0.75f;

    for (size_t i = 0; i < x.size(); i += block)
    {
        float* ch[1] = { x.data() + i };
        const int m = (int) std::min ((size_t) block, x.size() - i);
        a.process (ch, 1, m, p);
        for (int j = 0; j < m; ++j) ch[0][j] = cab.process (ch[0][j]) * amp::cabMakeupGain;
    }

    return x;
}
}

int main (int argc, char** argv)
{
    const fs::path recordings = "C:/Users/scott/AmpSim/Recordings";
    fs::path in = argc > 1 ? fs::path (argv[1]) : recordings;
    const fs::path out = argc > 2 ? fs::path (argv[2]) : fs::path ("C:/Users/scott/AmpSim/WahClips");

    if (fs::is_directory (in))
    {
        fs::path newest;

        for (const auto& e : fs::directory_iterator (in))
            if (e.path().filename().string().find ("(clean guitar).wav") != std::string::npos && e.path().filename() > newest.filename())
                newest = e.path();

        if (newest.empty()) { std::printf ("no \"(clean guitar).wav\" in %s\n", in.string().c_str()); return 1; }

        in = newest;
    }

    std::vector<float> dry;

    if (! readWav (in, dry, rate)) { std::printf ("cannot read %s (16 or 24 bit PCM or 32 bit float wav, mono or stereo)\n", in.string().c_str()); return 1; }

    const double start = argc > 3 ? std::atof (argv[3]) : 0.0, length = argc > 4 ? std::atof (argv[4]) : 10.0;
    const size_t from = (size_t) (start * rate), n = std::min ((size_t) (length * rate), dry.size() - std::min (from, dry.size()));
    std::vector<float> seg (dry.begin() + (std::ptrdiff_t) from, dry.begin() + (std::ptrdiff_t) (from + n));
    {   // a hot pickup into an interface: the same level the amp checks use (peak 0.35)
        float peak = 0.0f;
        for (float v : seg) peak = std::max (peak, std::abs (v));
        for (float& v : seg) v *= 0.35f / std::max (peak, 1.0e-6f);
    }

    using amp::fx::WahParams;
    const auto P = [] (float pedal, float peak, float autoSweep) { return WahParams { pedal / 10.0f, peak / 10.0f, autoSweep / 10.0f, 0.5f }; };
    const std::vector<Clip> clips =
    {
        { "off" },
        { "wah parked at the heel (Pedal 0, Peak 5)",        true, P (0, 5, 0) },
        { "wah parked at 3 (Pedal 3, Peak 5)",               true, P (3, 5, 0) },
        { "wah parked at 5, the cocked wah (Pedal 5, Peak 5)", true, P (5, 5, 0) },
        { "wah parked at 7 (Pedal 7, Peak 5)",               true, P (7, 5, 0) },
        { "wah parked at the toe (Pedal 10, Peak 5)",        true, P (10, 5, 0) },
        { "auto wah, gentle (Pedal 1, Peak 5, Auto 5)",      true, P (1, 5, 5) },
        { "auto wah, full sweep (Pedal 0, Peak 7, Auto 10)", true, P (0, 7, 10) },
        { "foot rocking slowly, 1.5 times a second (Peak 5)", true, P (0, 5, 0), 1.5, 0.05f, 0.95f },
        { "foot rocking fast, 3 times a second (Peak 7)",    true, P (0, 7, 0), 3.0, 0.10f, 0.90f },
    };

    std::vector<std::vector<float>> renders;
    float loudest = 0.0f;

    for (const auto& c : clips)
    {
        renders.push_back (render (seg, c));

        for (float v : renders.back())
            loudest = std::max (loudest, std::abs (v));
    }

    const float gain = std::pow (10.0f, -3.0f / 20.0f) / std::max (loudest, 1.0e-6f);
    fs::create_directories (out);
    const size_t skip = (size_t) (0.3 * rate);
    const double offLevel = rmsDb (renders[0], skip);

    for (size_t i = 0; i < clips.size(); ++i)
    {
        for (float& v : renders[i]) v *= gain;

        const auto file = std::to_string (i + 1) + " " + clips[i].name + ".wav";
        writeWav (out / file, renders[i]);
        std::printf ("%-62s %+5.1f dB against off\n", file.c_str(), rmsDb (renders[i], skip) - (offLevel + 20.0 * std::log10 (gain)));
    }

    std::printf ("one shared gain of %+.1f dB for the set, loudest peak -3 dBFS; source %s (%.1f s from %.1f s)\n", 20.0 * std::log10 (gain), in.filename().string().c_str(), (double) n / rate, start);
    return 0;
}
