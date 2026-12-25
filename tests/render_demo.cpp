/*
    render_demo.cpp -- pushes a synthesised guitar riff through the amp model
    and writes WAV files, so the core can be judged by ear before the plugin
    itself can be built. Not part of the plugin.

        g++ -std=c++17 -O2 -I Source tests/render_demo.cpp Source/dsp/AmpDSP.cpp -o render_demo
        render_demo <output directory>
*/
#include "dsp/AmpDSP.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <vector>

namespace
{
constexpr double sampleRate = 44100.0;
constexpr int blockSize     = 512;

/** Karplus-Strong plucked string. `damping` is the decay per pass through the
    delay line (lower dies faster), `brightness` how much of the noise
    excitation survives. */
std::vector<float> pluck (double frequency, int numSamples, double damping, double brightness, std::mt19937& rng)
{
    const int period = std::max (2, (int) std::round (sampleRate / frequency));
    std::vector<float> delay ((size_t) period, 0.0f);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
    float filtered = 0.0f;

    for (auto& s : delay)
    {
        filtered = brightness * noise (rng) + (1.0f - brightness) * filtered;
        s = filtered;
    }

    std::vector<float> out ((size_t) numSamples, 0.0f);
    int pos = 0;

    for (auto& s : out)
    {
        const float current = delay[(size_t) pos];
        const float next    = delay[(size_t) ((pos + 1) % period)];
        delay[(size_t) pos] = (float) damping * 0.5f * (current + next);
        s = current;
        pos = (pos + 1) % period;
    }

    return out;
}

struct Chord
{
    std::vector<double> notes;
    double damping;
};

void addChord (std::vector<float>& mix, double startSeconds, const Chord& chord, double lengthSeconds, std::mt19937& rng)
{
    const size_t start  = (size_t) (startSeconds * sampleRate);
    const int    length = (int) (lengthSeconds * sampleRate);

    for (double note : chord.notes)
    {
        const auto voice = pluck (note, length, chord.damping, 0.6, rng);

        for (size_t i = 0; i < voice.size() && start + i < mix.size(); ++i)
            mix[start + i] += voice[i] / (float) chord.notes.size();
    }
}

std::vector<float> makeRiff()
{
    std::mt19937 rng (7);
    std::vector<float> riff ((size_t) (7.5 * sampleRate), 0.0f);

    const Chord E5 { {  82.41, 123.47, 164.81 }, 0.9960 };
    const Chord G5 { {  98.00, 146.83, 196.00 }, 0.9960 };
    const Chord A5 { { 110.00, 164.81, 220.00 }, 0.9960 };
    const Chord C5 { { 130.81, 196.00, 261.63 }, 0.9960 };
    const Chord D5 { { 146.83, 220.00, 293.66 }, 0.9960 };
    const Chord Em { E5.notes, 0.9750 };   // palm-muted

    addChord (riff, 0.0, Em, 0.30, rng);
    addChord (riff, 0.3, Em, 0.30, rng);
    addChord (riff, 0.6, Em, 0.30, rng);
    addChord (riff, 0.9, E5, 1.20, rng);
    addChord (riff, 2.1, G5, 1.20, rng);
    addChord (riff, 3.3, A5, 1.20, rng);
    addChord (riff, 4.5, C5, 1.20, rng);
    addChord (riff, 5.7, D5, 1.80, rng);

    float loudest = 0.0f;
    for (auto s : riff)
        loudest = std::max (loudest, std::abs (s));

    for (auto& s : riff)
        s *= 0.35f / loudest;   // a hot pickup into an interface

    return riff;
}

amp::Params makeParams (float channel, float gain)
{
    amp::Params p;
    p.channel = channel;
    p.gain1 = p.gain2 = gain;
    p.volume1 = p.volume2 = 1.0f;
    return p;
}

void writeWav (const std::filesystem::path& path, const std::vector<float>& samples)
{
    std::vector<char> bytes;
    bytes.reserve (44 + samples.size() * 2);

    auto u32 = [&bytes] (uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back ((char) (v >> (8 * i))); };
    auto u16 = [&bytes] (uint16_t v) { for (int i = 0; i < 2; ++i) bytes.push_back ((char) (v >> (8 * i))); };
    auto tag = [&bytes] (const char* t) { for (int i = 0; i < 4; ++i) bytes.push_back (t[i]); };

    const uint32_t dataBytes = (uint32_t) (samples.size() * 2);
    const uint32_t rate      = (uint32_t) sampleRate;

    tag ("RIFF"); u32 (36 + dataBytes);
    tag ("WAVE"); tag ("fmt ");
    u32 (16); u16 (1); u16 (1); u32 (rate); u32 (rate * 2); u16 (2); u16 (16);
    tag ("data"); u32 (dataBytes);

    for (auto s : samples)
    {
        const auto pcm = (uint16_t) (int16_t) std::lround (std::clamp (s, -1.0f, 1.0f) * 32767.0f);
        u16 (pcm);
    }

    std::ofstream file (path, std::ios::binary);
    file.write (bytes.data(), (std::streamsize) bytes.size());
}
} // namespace

int main (int argc, char** argv)
{
    const std::filesystem::path folder = argc > 1 ? argv[1] : "demo";
    std::filesystem::create_directories (folder);

    const auto riff = makeRiff();

    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (sampleRate));

    struct Take
    {
        const char* file;
        const char* what;
        bool bypass;
        bool withCab;
        amp::Params params;
    };

    const Take takes[] =
    {
        { "riff_dry.wav",             "riff straight, no amp",          true,  false, {} },
        { "riff_ch1_clean.wav",       "channel 1, gain 2.5",            false, false, makeParams (0.0f, 0.25f) },
        { "riff_ch1_clean_cab.wav",   "channel 1, gain 2.5, + cabinet", false, true,  makeParams (0.0f, 0.25f) },
        { "riff_ch1_breakup.wav",     "channel 1, gain 8.5",            false, false, makeParams (0.0f, 0.85f) },
        { "riff_ch1_breakup_cab.wav", "channel 1, gain 8.5, + cabinet", false, true,  makeParams (0.0f, 0.85f) },
        { "riff_ch2_mid.wav",         "channel 2, gain 5.5",            false, false, makeParams (1.0f, 0.55f) },
        { "riff_ch2_mid_cab.wav",     "channel 2, gain 5.5, + cabinet", false, true,  makeParams (1.0f, 0.55f) },
        { "riff_ch2_high.wav",        "channel 2, gain 9.5",            false, false, makeParams (1.0f, 0.95f) },
        { "riff_ch2_high_cab.wav",    "channel 2, gain 9.5, + cabinet", false, true,  makeParams (1.0f, 0.95f) },
    };

    for (const auto& take : takes)
    {
        std::vector<float> out (riff.size(), 0.0f);

        if (take.bypass)
        {
            out = riff;
        }
        else
        {
            amp::Amp amp;
            amp.prepare (sampleRate, blockSize);

            for (size_t start = 0; start < riff.size(); start += (size_t) blockSize)
            {
                const size_t n = std::min ((size_t) blockSize, riff.size() - start);
                float* channels[1] = { out.data() + start };
                std::copy_n (riff.begin() + (std::ptrdiff_t) start, n, out.begin() + (std::ptrdiff_t) start);
                amp.process (channels, 1, (int) n, take.params);

                if (take.withCab)
                    for (size_t i = start; i < start + n; ++i)
                        out[i] = cab.process (out[i]) * amp::cabMakeupGain;
            }

            if (take.withCab)
                cab.reset();
        }

        float loudest = 0.0f;
        for (auto s : out)
            loudest = std::max (loudest, std::abs (s));

        writeWav (folder / take.file, out);
        std::printf ("  %-26s %-33s peak %.3f\n", take.file, take.what, loudest);
    }

    std::printf ("Written to %s\n", folder.string().c_str());
    return 0;
}
