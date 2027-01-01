// WavIO.h -- reads a 16-bit wav (the louder channel of a stereo file) and writes a mono 16-bit wav. Used by the octave study tools.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace wavio
{
inline double rate = 48000.0;

inline bool readWav (const char* path, std::vector<float>& mono, double& sr)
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
            std::vector<double> energy ((size_t) ch, 0.0);

            for (size_t i = 0; i < n; ++i)
                for (int c = 0; c < ch; ++c)
                {
                    const double v = (double) (int16_t) u16 (pos + 8 + (i * (size_t) ch + (size_t) c) * 2);
                    energy[(size_t) c] += v * v;
                }

            const int loud = (int) (std::max_element (energy.begin(), energy.end()) - energy.begin());
            mono.assign (n, 0.0f);

            for (size_t i = 0; i < n; ++i)
                mono[i] = (float) (int16_t) u16 (pos + 8 + (i * (size_t) ch + (size_t) loud) * 2) / 32768.0f;

            return true;
        }

        pos += 8 + size + (size & 1);
    }

    return false;
}

inline void writeWav (const std::filesystem::path& path, const std::vector<float>& s)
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
}
