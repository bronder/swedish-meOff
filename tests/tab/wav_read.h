// Minimal WAV reader for the checks: PCM 16/24/32 or float32, any channel count, mixed to mono.
#pragma once
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>

inline bool readWav (const std::string& path, std::vector<float>& mono, int& sr)      // PCM 16/24/32 or float32, any channel count, mixed to mono
{
    std::ifstream f (path, std::ios::binary); if (! f) return false; std::vector<char> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    if (b.size() < 44 || std::memcmp (b.data(), "RIFF", 4) || std::memcmp (b.data() + 8, "WAVE", 4)) return false;
    int fmt = 0, ch = 0, bits = 0; size_t pos = 12, dataAt = 0, dataLen = 0;
    while (pos + 8 <= b.size())
    {
        uint32_t len; std::memcpy (&len, &b[pos + 4], 4); const char* id = &b[pos];
        if (! std::memcmp (id, "fmt ", 4)) { uint16_t a, c, bt; uint32_t r; std::memcpy (&a, &b[pos + 8], 2); std::memcpy (&c, &b[pos + 10], 2); std::memcpy (&r, &b[pos + 12], 4); std::memcpy (&bt, &b[pos + 22], 2); fmt = a; ch = c; sr = (int) r; bits = bt;
            if (fmt == 0xFFFE) { uint16_t sub; std::memcpy (&sub, &b[pos + 32], 2); fmt = sub; } }
        else if (! std::memcmp (id, "data", 4)) { dataAt = pos + 8; dataLen = std::min<size_t> (len, b.size() - dataAt); break; }
        pos += 8 + len + (len & 1);
    }
    if (! ch || ! dataAt) return false; const int bytes = bits / 8; const size_t frames = dataLen / (size_t) (bytes * ch); mono.assign (frames, 0.f);
    for (size_t i = 0; i < frames; ++i) { double s = 0; for (int c = 0; c < ch; ++c) { const char* p = &b[dataAt + (i * ch + c) * bytes]; double v = 0;
        if (fmt == 3 && bytes == 4) { float x; std::memcpy (&x, p, 4); v = x; } else if (bytes == 2) { int16_t x; std::memcpy (&x, p, 2); v = x / 32768.0; }
        else if (bytes == 3) { int32_t x = ((uint8_t) p[0] << 8 | (uint8_t) p[1] << 16 | (uint8_t) p[2] << 24) >> 8; v = x / 8388608.0; } else if (bytes == 4) { int32_t x; std::memcpy (&x, p, 4); v = x / 2147483648.0; }
        s += v; } mono[i] = (float) (s / ch); }
    return true;
}

