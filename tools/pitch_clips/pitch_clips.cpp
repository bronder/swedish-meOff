/*  pitch_clips.cpp -- renders short, labelled, level-matched listening clips of the Harmonizer, Octave and Fuzz pedals from a dry guitar recording,
    and can report what the tracker hears in that recording (which notes, how much of it is single notes).

        g++ -std=c++17 -O2 -I Source tools/pitch_clips/pitch_clips.cpp Source/dsp/AmpDSP.cpp -o pitch_clips
        pitch_clips analyse <dry.wav>                                 notes per second, and the pitch classes the tracker found
        pitch_clips check <dry.wav> [start] [length]                  the Harmonizer against the notes that were played
        pitch_clips clips <dry.wav> <outFolder> [start] [length]      the clips (default: 8 s from `start`), each on its own

    A stereo file is read on its louder channel (an interface with one guitar input leaves the other side empty). The pedal clips go through the amp's
    channel 2 (gain 4) and the default cabinet, as the drive-pedal clips do; every clip is brought to the same loudness (RMS, after the cabinet) and the
    gain used is printed, so the comparison is about tone, not volume. The dry recording and the cabinet impulses are not part of the repository. */
#include "dsp/AmpDSP.h"
#include "dsp/fx/Drive.h"
#include "dsp/fx/Pedals.h"
#include "dsp/fx/Pitch.h"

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

/** Runs the Harmonizer over the recording and checks the harmony voice against the note that was played (the voice alone is output minus input, and
    a second tracker listens to it). */
int checkHarmony (const std::vector<float>& dry, int scale, int interval)
{
    using namespace amp::fx;
    Harmonizer h;
    h.prepare (rate, block, 1);
    h.setParams ({ 4.0f / 11.0f, scale / 5.0f, interval / 7.0f, 1.0f, 1.0f });
    pitch::PitchTracker td, th;
    td.prepare (rate);  th.prepare (rate);
    long dryVoiced = 0, harmVoiced = 0, inTune = 0, rightInterval = 0;
    double devSum = 0.0;
    int histo[25] = {};

    for (size_t i = 0; i < dry.size(); ++i)
    {
        float x = dry[i];
        float* c[1] = { &x };
        h.process (c, 1, 1);
        const float voice = x - dry[i];
        const bool a = td.push (dry[i]), b = th.push (voice);

        if (! (a && b))
            continue;

        const auto& rd = td.get();
        const auto& rh = th.get();

        if (! rd.voiced)
            continue;

        ++dryVoiced;

        if (! rh.voiced)
            continue;

        ++harmVoiced;
        const double fd = rate / rd.period, fh = rate / rh.period, semis = 12.0 * std::log2 (fh / fd);
        const int k = (int) std::lround (semis);
        const double dev = (semis - k) * 100.0;
        devSum += std::abs (dev);
        histo[std::max (0, std::min (24, k + 12))]++;

        if (std::abs (dev) < 25.0)
            ++inTune;

        const int note = (int) std::lround (69.0 + 12.0 * std::log2 (fd / 440.0));

        if (k == pitch::harmonyInterval (note, 4, scale, pitch::intervalSteps[interval]))
            ++rightInterval;
    }

    std::printf ("scale %s, %s: dry single-note steps %ld; harmony heard in %.0f%% of them; of those in tune (within 25 cents) %.0f%%, the interval the key and scale call for %.0f%% (mean error %.1f cents)\n",
                 pitch::scales[scale].name, pitch::intervalNames[interval], dryVoiced, 100.0 * harmVoiced / std::max (1L, dryVoiced),
                 100.0 * inTune / std::max (1L, harmVoiced), 100.0 * rightInterval / std::max (1L, harmVoiced), devSum / std::max (1L, harmVoiced));
    std::printf ("  intervals heard (semitones: share):");

    for (int k = 0; k < 25; ++k)
        if (histo[k] > 0.01 * harmVoiced)
            std::printf ("  %+d: %.0f%%", k - 12, 100.0 * histo[k] / harmVoiced);

    std::printf ("\n");
    return 0;
}

int analyse (const std::vector<float>& dry)
{
    amp::fx::pitch::PitchTracker t;
    t.prepare (rate);
    const int perSecond = (int) rate;
    std::vector<int> voiced ((dry.size() / (size_t) perSecond) + 1, 0), hops (voiced.size(), 0);
    double classes[12] = {};

    for (size_t i = 0; i < dry.size(); ++i)
        if (t.push (dry[i]))
        {
            const auto& r = t.get();
            const size_t s = i / (size_t) perSecond;
            ++hops[s];

            if (r.voiced)
            {
                ++voiced[s];
                const double midi = 69.0 + 12.0 * std::log2 (rate / (r.period * 440.0));
                const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
                classes[pc] += r.level;
            }
        }

    std::printf ("second  voiced%%   (the share of 2 ms steps where the tracker found one clear note)\n");

    for (size_t s = 0; s < voiced.size(); ++s)
        std::printf ("%5zu   %5.0f\n", s, 100.0 * voiced[s] / std::max (1, hops[s]));

    const char* names[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    double total = 0.0;
    for (double c : classes) total += c;
    std::printf ("\npitch classes found (share of the loudness-weighted single-note time):\n");

    for (int i = 0; i < 12; ++i)
        std::printf ("  %-3s %5.1f%%\n", names[i], 100.0 * classes[i] / std::max (1e-9, total));

    return 0;
}
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("usage: pitch_clips analyse dry.wav | pitch_clips clips dry.wav outFolder [start] [length]\n"); return 1; }

    std::vector<float> dry;

    if (! readWav (argv[2], dry, rate)) { std::printf ("cannot read %s (16-bit PCM wav expected)\n", argv[2]); return 1; }

    if (std::strcmp (argv[1], "analyse") == 0)
        return analyse (dry);

    if (std::strcmp (argv[1], "check") == 0)   // pitch_clips check dry.wav : the Harmonizer against the recording
    {
        const size_t from = argc > 3 ? (size_t) (std::atof (argv[3]) * rate) : 0, to = argc > 4 ? std::min (dry.size(), from + (size_t) (std::atof (argv[4]) * rate)) : dry.size();
        const std::vector<float> part (dry.begin() + (std::ptrdiff_t) from, dry.begin() + (std::ptrdiff_t) to);

        for (int iv : { 3, 5, 2, 4 })
            checkHarmony (part, 1, iv);

        checkHarmony (part, 0, 3);
        return 0;
    }

    if (argc < 4) { std::printf ("clips needs an output folder\n"); return 1; }

    const double start = argc > 4 ? std::atof (argv[4]) : 0.0, length = argc > 5 ? std::atof (argv[5]) : 8.0;
    const size_t from = (size_t) (start * rate), n = std::min ((size_t) (length * rate), dry.size() - std::min (from, dry.size()));
    std::vector<float> seg (dry.begin() + (std::ptrdiff_t) from, dry.begin() + (std::ptrdiff_t) (from + n));
    {   // a hot pickup into an interface: the same level the amp checks use (peak 0.35)
        float peak = 0.0f;
        for (float v : seg) peak = std::max (peak, std::abs (v));
        for (float& v : seg) v *= 0.35f / std::max (peak, 1.0e-6f);
    }

    std::filesystem::create_directories (argv[3]);
    using namespace amp::fx;
    amp::fx::Drive drive;  Fuzz fuzz;  Harmonizer harm;  Octave oct;
    const float G = 0.40f;
    const float A = 4.0f / 11.0f;   // key E (the recording is mostly E, G, B, D and C: E minor / C major)
    const auto H = [&] (float scale, float interval, float harmony) { return HarmonizerParams { A, scale / 5.0f, interval / 7.0f, harmony, 0.6f }; };

    const std::vector<Clip> clips =
    {
        { "00_dry.wav",              "Dry recording, no pedal, no amp", nullptr, false, 0 },
        { "01_amp_only.wav",         "Amp channel 2 only, cabinet", nullptr, true, G },
        { "02_harm_3rd_up_minor.wav", "Harmonizer: E minor, 3rd up, harmony 5 (as loud as you)", [&] { return fxStep (harm, H (1, 3, 0.5f)); }, true, G },
        { "03_harm_3rd_up_major.wav", "Harmonizer: E major, 3rd up, harmony 5", [&] { return fxStep (harm, H (0, 3, 0.5f)); }, true, G },
        { "04_harm_5th_up_minor.wav", "Harmonizer: E minor, 5th up, harmony 5", [&] { return fxStep (harm, H (1, 5, 0.5f)); }, true, G },
        { "05_harm_3rd_down_minor.wav", "Harmonizer: E minor, 3rd down, harmony 5", [&] { return fxStep (harm, H (1, 2, 0.5f)); }, true, G },
        { "06_harm_4th_up_dorian.wav", "Harmonizer: E dorian, 4th up, harmony 5", [&] { return fxStep (harm, H (2, 4, 0.5f)); }, true, G },
        { "07_octave_down.wav",      "Octave: down 6, up 0, dry 7, tone 6", [&] { return fxStep (oct, OctaveParams { 0.6f, 0.0f, 0.7f, 0.6f }); }, true, G },
        { "08_octave_up.wav",        "Octave: down 0, up 5, dry 7, tone 6", [&] { return fxStep (oct, OctaveParams { 0.0f, 0.5f, 0.7f, 0.6f }); }, true, G },
        { "09_octave_both.wav",      "Octave: down 6, up 3, dry 7, tone 6 (the default)", [&] { return fxStep (oct, OctaveParams {}); }, true, G },
        { "10_fuzz_low.wav",         "Fuzz: fuzz 3, tone 6, level 5", [&] { return fxStep (fuzz, FuzzParams { 0.3f, 0.6f, 0.5f }); }, true, G },
        { "11_fuzz_mid.wav",         "Fuzz: fuzz 6, tone 6, level 5 (the default)", [&] { return fxStep (fuzz, FuzzParams {}); }, true, G },
        { "12_fuzz_full.wav",        "Fuzz: fuzz 10, tone 6, level 5", [&] { return fxStep (fuzz, FuzzParams { 1.0f, 0.6f, 0.5f }); }, true, G },
        { "13_fuzz_dark.wav",        "Fuzz: fuzz 7, tone 2, level 5", [&] { return fxStep (fuzz, FuzzParams { 0.7f, 0.2f, 0.5f }); }, true, G },
    };

    amp::detail::FirFilter cab;
    cab.prepare (amp::makeDefaultCabImpulse (rate));

    for (const auto& c : clips)
    {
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

        const std::vector<float> body (x.begin() + (std::ptrdiff_t) (0.3 * rate), x.end());
        const double level = rmsDb (body), gain = -26.0 - level;
        float peak = 0.0f;
        for (auto& s : x) { s *= (float) std::pow (10.0, gain / 20.0); peak = std::max (peak, std::abs (s)); }

        writeWav (std::filesystem::path (argv[3]) / c.file, x);
        std::printf ("%-28s %-56s raw %.1f dB, matched by %+.1f dB, peak after %.2f\n", c.file.c_str(), c.label.c_str(), level, gain, peak);
    }

    std::printf ("matched loudness (RMS, after the cabinet) = -26.0 dB\n");
    return 0;
}
