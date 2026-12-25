// Scratch, for comparing the amp model with a reference recording: renders a
// held note and a short riff through channel 2 and the built-in cabinet at
// 48 kHz, plus the unprocessed input.
//
//     g++ -std=c++17 -O2 -I Source tools/voicing/render_probe.cpp Source/dsp/AmpDSP.cpp -o render_probe
//     render_probe <output directory> <gain 0-1> <label>   (writes <label>-note.wav, <label>-soft.wav, <label>-riff.wav)
#include "dsp/AmpDSP.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr double rate      = 48000.0;
constexpr int    blockSize = 512;

/** A plucked string built from its harmonics, as a pickup sees it: every
    harmonic dying away faster than the one below it, and a touch of pick
    noise. The same note as design.cpp, so the two can be compared. */
std::vector<float> plucked (double frequency, int numSamples, double decaySeconds, std::mt19937& rng,
                            double vibratoCents = 0.0)
{
    const int harmonics = std::min (48, (int) (rate * 0.45 / frequency));
    std::vector<double> amplitude ((size_t) harmonics), phase ((size_t) harmonics);

    for (int n = 0; n < harmonics; ++n)
    {
        amplitude[(size_t) n] = 1.0 / (n + 1);
        phase[(size_t) n]     = 0.0;
    }

    std::normal_distribution<double> noise (0.0, 1.0);
    std::vector<float> out ((size_t) numSamples, 0.0f);
    double time = 0.0;
    const double step = 1.0 / rate;

    for (auto& s : out)
    {
        // Vibrato comes in after the note has settled, the way a hand finds the string.
        const double depth = vibratoCents * std::min (1.0, std::max (0.0, (time - 0.25) / 0.2));
        const double cents = depth * std::sin (2.0 * amp::pi * 5.5 * time);
        const double pitch = frequency * std::pow (2.0, cents / 1200.0);
        double value = 0.0;

        for (int n = 0; n < harmonics; ++n)
        {
            value += amplitude[(size_t) n] * std::exp (-time * (n + 1) / decaySeconds) * std::sin (phase[(size_t) n]);
            phase[(size_t) n] += 2.0 * amp::pi * (n + 1) * pitch * step;
        }

        s = (float) (value + 0.02 * noise (rng) * std::exp (-time / 0.0015));
        time += step;
    }

    return out;
}

float loudest (const std::vector<float>& v)
{
    float peak = 0.0f;

    for (auto s : v)
        peak = std::max (peak, std::abs (s));

    return peak;
}

std::vector<float> heldNote (float peakLevel = 0.25f)
{
    std::mt19937 rng (11);
    auto note = plucked (185.0, (int) (1.7 * rate), 2.5, rng, 12.0);
    const float peak = loudest (note);

    for (auto& s : note)
        s *= peakLevel / peak;

    return note;
}

std::vector<float> riff()
{
    std::mt19937 rng (7);
    std::vector<float> mix ((size_t) (7.5 * rate), 0.0f);

    struct Chord { std::vector<double> notes; double seconds; };
    const Chord Em { { 82.41, 123.47, 164.81 }, 0.30 };
    const Chord E5 { { 82.41, 123.47, 164.81 }, 1.20 };
    const Chord G5 { { 98.00, 146.83, 196.00 }, 1.20 };
    const Chord A5 { { 110.00, 164.81, 220.00 }, 1.20 };
    const Chord C5 { { 130.81, 196.00, 261.63 }, 1.20 };
    const Chord D5 { { 146.83, 220.00, 293.66 }, 1.80 };
    const std::pair<double, const Chord*> events[] = {
        { 0.0, &Em }, { 0.3, &Em }, { 0.6, &Em }, { 0.9, &E5 }, { 2.1, &G5 },
        { 3.3, &A5 }, { 4.5, &C5 }, { 5.7, &D5 } };

    for (const auto& [at, chord] : events)
    {
        const size_t start  = (size_t) (at * rate);
        const int    length = (int) (chord->seconds * rate);

        for (double note : chord->notes)
        {
            const auto voice = plucked (note, length, 1.6, rng);

            for (size_t i = 0; i < voice.size() && start + i < mix.size(); ++i)
                mix[start + i] += voice[i] / (float) chord->notes.size();
        }
    }

    const float peak = loudest (mix);

    for (auto& s : mix)
        s *= 0.35f / peak;

    return mix;
}

// Through channel 2 at the given gain with the tone flat and the volume wide
// open, then through the built-in cabinet with its make-up gain.
std::vector<float> throughAmp (const std::vector<float>& input, float gain)
{
    amp::Amp amp;
    amp.prepare (rate, blockSize);

    amp::Params p;
    p.channel = 1.0f;
    p.gain2   = gain;
    p.volume1 = p.volume2 = 1.0f;

    std::vector<float> lead ((size_t) (1.0 * rate), 0.0f);   // lets the channel crossfade finish
    std::vector<float> all (lead);
    all.insert (all.end(), input.begin(), input.end());

    for (size_t start = 0; start < all.size(); start += (size_t) blockSize)
    {
        const int n = (int) std::min ((size_t) blockSize, all.size() - start);
        float* channel = all.data() + start;
        amp.process (&channel, 1, n, p);
    }

    amp::detail::FirFilter cabinet;
    cabinet.prepare (amp::makeDefaultCabImpulse (rate));

    for (size_t i = lead.size(); i < all.size(); ++i)
        all[i] = cabinet.process (all[i]) * amp::cabMakeupGain;

    return std::vector<float> (all.begin() + (long) lead.size(), all.end());
}

void writeWav (const std::filesystem::path& path, const std::vector<float>& samples)
{
    std::vector<char> bytes;
    auto u32 = [&bytes] (uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back ((char) (v >> (8 * i))); };
    auto u16 = [&bytes] (uint16_t v) { for (int i = 0; i < 2; ++i) bytes.push_back ((char) (v >> (8 * i))); };
    auto tag = [&bytes] (const char* t) { for (int i = 0; i < 4; ++i) bytes.push_back (t[i]); };

    const uint32_t dataBytes = (uint32_t) (samples.size() * 2);
    tag ("RIFF"); u32 (36 + dataBytes);
    tag ("WAVE"); tag ("fmt "); u32 (16); u16 (1); u16 (1); u32 ((uint32_t) rate); u32 ((uint32_t) rate * 2); u16 (2); u16 (16);
    tag ("data"); u32 (dataBytes);

    for (auto s : samples)
        u16 ((uint16_t) (int16_t) std::lround (std::clamp (s, -1.0f, 1.0f) * 32767.0f));

    std::ofstream file (path, std::ios::binary);
    file.write (bytes.data(), (std::streamsize) bytes.size());
}
} // namespace

int main (int, char** argv)
{
    const std::filesystem::path folder = argv[1];
    const float gain                 = std::stof (argv[2]);
    const std::string label          = argv[3];

    std::filesystem::create_directories (folder);
    const auto note = heldNote();
    const auto part = riff();

    writeWav (folder / (label + "-note.wav"), throughAmp (note, gain));
    writeWav (folder / (label + "-soft.wav"), throughAmp (heldNote (0.06f), gain));
    writeWav (folder / (label + "-riff.wav"), throughAmp (part, gain));
    writeWav (folder / "input-note.wav", note);
    writeWav (folder / "input-riff.wav", part);
    std::printf ("wrote %s-note.wav and %s-riff.wav at gain %.2f\n", label.c_str(), label.c_str(), gain);
    return 0;
}
