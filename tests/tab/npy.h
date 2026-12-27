#pragma once
// Minimal reader for the .npy files the Python reference dumps write (float32/float64, C order).
#include <vector>
#include <string>
#include <fstream>
#include <cstdint>
#include <stdexcept>
#include <cstring>
struct Npy { std::vector<size_t> shape; std::vector<double> data; };
inline Npy loadNpy (const std::string& path)
{
    std::ifstream f (path, std::ios::binary); if (!f) throw std::runtime_error ("cannot open " + path);
    char magic[6]; f.read (magic, 6); uint8_t ver[2]; f.read ((char*) ver, 2);
    uint32_t hl = 0; if (ver[0] == 1) { uint16_t h; f.read ((char*) &h, 2); hl = h; } else f.read ((char*) &hl, 4);
    std::string hdr (hl, ' '); f.read (&hdr[0], hl);
    const bool f32 = hdr.find ("<f4") != std::string::npos, f64 = hdr.find ("<f8") != std::string::npos;
    if (!f32 && !f64) throw std::runtime_error ("npy dtype not supported: " + hdr);
    Npy r; auto p = hdr.find ("'shape': ("); p += 10; size_t q = hdr.find (')', p);
    std::string sh = hdr.substr (p, q - p); size_t total = 1; size_t i = 0;
    while (i < sh.size()) { while (i < sh.size() && (sh[i] == ' ' || sh[i] == ',')) ++i; if (i >= sh.size()) break; size_t j = i; while (j < sh.size() && isdigit ((unsigned char) sh[j])) ++j; if (j == i) break; r.shape.push_back (std::stoul (sh.substr (i, j - i))); total *= r.shape.back(); i = j; }
    r.data.resize (total);
    if (f32) { std::vector<float> t (total); f.read ((char*) t.data(), (std::streamsize) (total * 4)); for (size_t k = 0; k < total; ++k) r.data[k] = t[k]; }
    else f.read ((char*) r.data.data(), (std::streamsize) (total * 8));
    return r;
}
