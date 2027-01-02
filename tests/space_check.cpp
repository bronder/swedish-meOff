/*  space_check.cpp -- measures the Space block (Source/dsp/fx/Space.h) and prints what it finds.

        g++ -std=c++17 -O2 -I Source -I tools tests/space_check.cpp Source/dsp/AmpDSP.cpp -o space_check
        space_check [recordings folder or dry.wav]      (real guitar is used if there is a take; otherwise a synthetic pluck)

    Checks (each prints PASS or FAIL; the exit code is the number of failures):
      1  amount 0 leaves every sample untouched (bit for bit), also after the room has been on and faded out again
      2  the room is exactly the impulse response: an impulse and a noise burst come out as  dry + gain * (dry convolved with each side), to 1e-4
      3  it adds no latency: the dry sound is not delayed and the room's first tap lands on the first sample
      4  the same result whatever the block size (1, 17, 64, 480, 4096)
      5  turning it on and off never makes a click (largest step between samples), and it is silent again, bit for bit, 30 ms after 0
      6  the two sides of the room are different sounds (the room is stereo), a mono input gives a stereo output, one channel gets the two sides averaged
      7  level: what the room adds, against the guitar, at 1, 2, 3, 5, 7 and 10 (5 is clearly there, 10 is about as loud as the dry sound, it only grows)
      8  the built-in room: stereo, energy 1, rings for about 0.6 s, no offset, the same every time
      9  files: a 16 bit mono and a 24 bit stereo file at other rates come out at the right length and place; a broken file falls back; ToneGrid's is read if installed
      10 other sample rates (44.1, 96 kHz) give the same room in seconds
      11 the cost: seconds of processing for ten seconds of sound */
#include "clips_common.h"
#include "dsp/fx/Space.h"

#include <chrono>
#include <cstdio>
#include <random>

namespace
{
int failures = 0;
void check (bool ok, const std::string& what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (! ok) ++failures;
}

using amp::fx::Space;
using amp::fx::SpaceRoom;
using Stereo = clips::Channels;

/** Runs `in` (mono, copied to both channels) through Space in blocks; the amount stays as given. */
Stereo run (const std::vector<float>& in, float amount, const std::shared_ptr<const SpaceRoom>& room, double rate = 48000.0, int blockSize = 128, float settleSeconds = 0.2f)
{
    Space space;
    space.prepare (rate, blockSize, room);
    space.setAmount (amount);
    const size_t lead = (size_t) (settleSeconds * rate);
    std::vector<float> l (lead + in.size(), 0.0f), r;
    std::copy (in.begin(), in.end(), l.begin() + (std::ptrdiff_t) lead);
    r = l;

    for (size_t i = 0; i < l.size(); i += (size_t) blockSize)
    {
        float* ch[2] = { l.data() + i, r.data() + i };
        space.process (ch, 2, (int) std::min<size_t> ((size_t) blockSize, l.size() - i));
    }

    return { { l.begin() + (std::ptrdiff_t) lead, l.end() }, { r.begin() + (std::ptrdiff_t) lead, r.end() } };
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0.0;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
    return d;
}

double peak (const std::vector<float>& a)
{
    double p = 0.0;
    for (float v : a) p = std::max (p, (double) std::abs (v));
    return p;
}

std::vector<float> pluck (double rate, double seconds)
{
    std::vector<float> x ((size_t) (rate * seconds));
    std::mt19937 gen (7);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    for (size_t note = 0; note < 8; ++note)
    {
        const double f = 110.0 * std::pow (2.0, (double) (note * 3 % 12) / 12.0);
        const size_t from = note * x.size() / 8;
        for (size_t i = from; i < (note + 1) * x.size() / 8; ++i)
        {
            const double t = (double) (i - from) / rate;
            x[i] += (float) (std::exp (-3.0 * t) * (0.5 * std::sin (2.0 * 3.14159265358979 * f * t) + 0.25 * std::sin (2.0 * 3.14159265358979 * 2.0 * f * t) + 0.02 * u (gen)));
        }
    }
    return x;
}

void writeMonoWav16 (const std::filesystem::path& path, const std::vector<float>& x, int rate)
{
    std::vector<char> b;
    const auto u32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto u16 = [&] (uint16_t v) { for (int i = 0; i < 2; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto tag = [&] (const char* t) { for (int i = 0; i < 4; ++i) b.push_back (t[i]); };
    tag ("RIFF"); u32 (36 + (uint32_t) x.size() * 2); tag ("WAVE"); tag ("fmt "); u32 (16); u16 (1); u16 (1); u32 ((uint32_t) rate); u32 ((uint32_t) rate * 2); u16 (2); u16 (16); tag ("data"); u32 ((uint32_t) x.size() * 2);
    for (float v : x) u16 ((uint16_t) (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f));
    std::ofstream (path, std::ios::binary).write (b.data(), (std::streamsize) b.size());
}

void writeStereoWav24 (const std::filesystem::path& path, const std::vector<float>& l, const std::vector<float>& r, int rate)
{
    std::vector<char> b;
    const auto u32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto u16 = [&] (uint16_t v) { for (int i = 0; i < 2; ++i) b.push_back ((char) (v >> (8 * i))); };
    const auto tag = [&] (const char* t) { for (int i = 0; i < 4; ++i) b.push_back (t[i]); };
    tag ("RIFF"); u32 (36 + (uint32_t) l.size() * 6); tag ("WAVE"); tag ("fmt "); u32 (16); u16 (1); u16 (2); u32 ((uint32_t) rate); u32 ((uint32_t) rate * 6); u16 (6); u16 (24); tag ("data"); u32 ((uint32_t) l.size() * 6);
    for (size_t i = 0; i < l.size(); ++i)
        for (float v : { l[i], r[i] })
        {
            const int32_t q = (int32_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 8388607.0f);
            b.push_back ((char) (q & 0xff)); b.push_back ((char) ((q >> 8) & 0xff)); b.push_back ((char) ((q >> 16) & 0xff));
        }
    std::ofstream (path, std::ios::binary).write (b.data(), (std::streamsize) b.size());
}
}

int main (int argc, char** argv)
{
    std::vector<float> guitar;
    if (! clips::loadDry (argc, argv, guitar, 0.0, 12.0))
    {
        std::printf ("(no recording: a synthetic pluck is used)\n");
        guitar = pluck (48000.0, 12.0);
    }
    clips::rate = 48000.0;

    const auto builtIn = amp::fx::makeBuiltInRoom (48000.0);
    const auto toneGridFile = amp::fx::toneGridRoomPath();
    const auto room = amp::fx::findSpaceRoom (48000.0, {}, toneGridFile);
    std::printf ("room for the checks: %s, %zu frames\n", room->source == SpaceRoom::toneGrid ? "ToneGrid's (installed here)" : "built-in", room->size());

    // 1. off is off.
    {
        const auto in = std::vector<float> (guitar.begin(), guitar.begin() + 48000 * 3);
        const auto out = run (in, 0.0f, room);
        check (maxDiff (out[0], in) == 0.0 && maxDiff (out[1], in) == 0.0, "amount 0: every sample is untouched, bit for bit");

        Space space;
        space.prepare (48000.0, 128, room);
        std::vector<float> l (48000 * 2), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = in[i % in.size()];
        r = l;
        const auto original = l;
        space.setAmount (0.8f);
        for (size_t i = 0; i < 48000; i += 128) { float* ch[2] = { l.data() + i, r.data() + i }; space.process (ch, 2, 128); }
        space.setAmount (0.0f);
        for (size_t i = 48000; i + 128 <= l.size(); i += 128) { float* ch[2] = { l.data() + i, r.data() + i }; space.process (ch, 2, 128); }
        const size_t clear = 48000 + 48000 / 20;   // 50 ms after switching off (the ramp is 30 ms)
        check (std::equal (l.begin() + (std::ptrdiff_t) clear, l.end() - 128, original.begin() + (std::ptrdiff_t) clear) && ! space.engaged(),
               "after the room has been on and faded out it is untouched again, bit for bit, and the block has stopped");
    }

    // 2. exactly the impulse response.
    {
        std::mt19937 gen (1);
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        std::vector<float> burst (48000);
        for (size_t i = 0; i < burst.size(); ++i) burst[i] = u (gen) * 0.3f;
        const float amount = 0.7f;
        const float g = Space::gainFor (amount);

        for (int which = 0; which < 2; ++which)
        {
            std::vector<float> x (which == 0 ? std::vector<float> (room->size() + 1000, 0.0f) : burst);
            if (which == 0) x[5] = 1.0f;
            const auto out = run (x, amount, room);
            const auto wetL = clips::convolve (x, room->left), wetR = clips::convolve (x, room->right);
            double worst = 0.0, scale = 0.0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                worst = std::max ({ worst, (double) std::abs (out[0][i] - (x[i] + g * wetL[i])), (double) std::abs (out[1][i] - (x[i] + g * wetR[i])) });
                scale = std::max ({ scale, (double) std::abs (x[i] + g * wetL[i]) });
            }
            std::printf ("   %s: largest difference from the reference %.3g (signal peak %.3g)\n", which == 0 ? "impulse" : "noise burst", worst, scale);
            check (worst < 1.0e-4 * std::max (1.0, scale), std::string (which == 0 ? "an impulse" : "a noise burst") + " comes out as dry + gain * (dry convolved with each side)");
        }
    }

    // 3. no latency.
    {
        std::vector<float> x (2000, 0.0f);
        x[0] = 1.0f;
        const auto out = run (x, 1.0f, room);
        const float g = Space::gainFor (1.0f);
        check (std::abs (out[0][0] - (1.0f + g * room->left[0])) < 1.0e-6f && std::abs (out[1][0] - (1.0f + g * room->right[0])) < 1.0e-6f, "the impulse at sample 0 is there at sample 0: the dry sound is not delayed and the room's first tap is on time");
    }

    // 4. block size.
    {
        const auto in = std::vector<float> (guitar.begin(), guitar.begin() + 48000 * 4);
        const auto ref = run (in, 0.6f, room, 48000.0, 128);
        double worst = 0.0;
        for (int blockSize : { 1, 17, 64, 480, 4096 })
        {
            const auto out = run (in, 0.6f, room, 48000.0, blockSize);
            worst = std::max ({ worst, maxDiff (out[0], ref[0]), maxDiff (out[1], ref[1]) });
        }
        std::printf ("   largest difference between block sizes %.3g\n", worst);
        check (worst < 1.0e-5, "the same result whatever the block size");
    }

    // 5. clicks.
    {
        Space space;
        space.prepare (48000.0, 128, room);
        std::vector<float> l (48000 * 3), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = guitar[(i + 48000) % guitar.size()];
        r = l;
        const auto dry = l;
        double worst = 0.0;
        for (size_t i = 0; i + 128 <= l.size(); i += 128)
        {
            if (i == 128 * 100) space.setAmount (1.0f);
            if (i == 128 * 700) space.setAmount (0.0f);
            float* ch[2] = { l.data() + i, r.data() + i };
            space.process (ch, 2, 128);
        }
        // The step of the wet part (out - dry) from one sample to the next, against the steepest step it has while it is simply on (real guitar, switched on and off while it plays).
        double steady = 0.0;
        for (size_t i = 1; i < l.size(); ++i)
        {
            const double step = std::abs ((l[i] - dry[i]) - (l[i - 1] - dry[i - 1]));
            worst = std::max (worst, step);
            if (i > 128 * 300 && i < 128 * 690) steady = std::max (steady, step);
        }
        std::printf ("   largest step of what the room adds: %.4g (while it is simply on: %.4g)\n", worst, steady);
        check (worst < 1.5 * steady, "turning it up to 10 and back to 0 while the guitar plays makes no click (no step more than 50% steeper than the room has while it is on)");
        check (std::equal (l.begin() + 128 * 700 + 2000, l.end() - 128, dry.begin() + 128 * 700 + 2000), "and 30 ms after 0 the output is the dry sound again, bit for bit");
    }

    // 6. stereo.
    {
        const auto in = std::vector<float> (guitar.begin(), guitar.begin() + 48000 * 3);
        const auto out = run (in, 1.0f, room);
        double e = 0.0, d = 0.0;
        for (size_t i = 0; i < in.size(); ++i) { e += (double) (out[0][i] - in[i]) * (out[0][i] - in[i]); d += (double) (out[0][i] - out[1][i]) * (out[0][i] - out[1][i]); }
        check (d > 0.2 * e, "a mono input comes out different on the two sides (the room is stereo): the sides differ by " + std::to_string (10.0 * std::log10 (d / e)) + " dB against what the room adds");

        Space space;
        space.prepare (48000.0, 128, room);
        space.setAmount (1.0f);
        std::vector<float> a (48000 * 3, 0.0f), b (48000 * 3, 0.0f);
        for (size_t i = 0; i < a.size(); ++i) a[i] = b[i] = i < 48000 ? 0.0f : in[i - 48000];
        std::vector<float> one = a;
        for (size_t i = 0; i + 128 <= a.size(); i += 128)
        {
            float* two[2] = { a.data() + i, b.data() + i };
            space.process (two, 2, 128);
        }
        Space mono;
        mono.prepare (48000.0, 128, room);
        mono.setAmount (1.0f);
        for (size_t i = 0; i + 128 <= one.size(); i += 128)
        {
            float* ch[1] = { one.data() + i };
            mono.process (ch, 1, 128);
        }
        double worst = 0.0;
        for (size_t i = 0; i < one.size(); ++i)
        {
            const float dry = i < 48000 ? 0.0f : in[i - 48000];
            worst = std::max (worst, (double) std::abs (one[i] - 0.5f * (a[i] + b[i])) + 0.0 * dry);
        }
        check (worst < 1.0e-5, "with one channel the two sides of the room are averaged into it");
    }

    // 7. level. The wet part against the guitar.
    {
        const auto in = std::vector<float> (guitar.begin(), guitar.begin() + std::min<size_t> (guitar.size(), 48000 * 10));
        const double dryDb = clips::rmsDb (in);
        double last = -200.0, at5 = 0.0, at10 = 0.0;
        bool rising = true;
        for (int knob : { 1, 2, 3, 5, 7, 10 })
        {
            const auto out = run (in, (float) knob * 0.1f, room);
            std::vector<float> wet (in.size());
            for (size_t i = 0; i < in.size(); ++i) wet[i] = 0.5f * ((out[0][i] - in[i]) + (out[1][i] - in[i]));
            std::vector<float> wetL (in.size());
            for (size_t i = 0; i < in.size(); ++i) wetL[i] = out[0][i] - in[i];
            const double db = clips::rmsDb (wetL) - dryDb;
            std::printf ("   Space %2d: the room adds %+.1f dB against the guitar (left side)\n", knob, db);
            rising = rising && db > last;
            last = db;
            if (knob == 5) at5 = db;
            if (knob == 10) at10 = db;
        }
        check (rising, "it only grows as the knob goes up");
        check (at5 > -12.0 && at5 < -4.0, "at 5 the room is clearly there (between -12 and -4 dB against the guitar)");
        check (at10 > -3.0 && at10 < 3.0, "at 10 it is about as loud as the dry sound (within 3 dB)");
    }

    // 8. the built-in room.
    {
        const auto& r = *builtIn;
        double energy = 0.0, sum = 0.0;
        for (float v : r.left) { energy += (double) v * v; sum += v; }
        for (float v : r.right) { energy += (double) v * v; sum += v; }
        const auto second = amp::fx::makeBuiltInRoom (48000.0);
        // Ring time: when the smoothed energy has fallen 60 dB under its peak.
        std::vector<double> tailEnergy (r.size() / 240 + 1, 0.0);
        for (size_t i = 0; i < r.size(); ++i) tailEnergy[i / 240] += (double) r.left[i] * r.left[i] + (double) r.right[i] * r.right[i];
        const double top = *std::max_element (tailEnergy.begin(), tailEnergy.end());
        size_t lastLoud = 0;
        for (size_t i = 0; i < tailEnergy.size(); ++i) if (tailEnergy[i] > top * 1.0e-6) lastLoud = i;
        double cross = 0.0, el = 0.0, er = 0.0;
        for (size_t i = 0; i < r.size(); ++i) { cross += (double) r.left[i] * r.right[i]; el += (double) r.left[i] * r.left[i]; er += (double) r.right[i] * r.right[i]; }
        const double correlation = cross / std::sqrt (el * er);
        std::printf ("   built-in room: %zu frames, energy %.4f, rings to -60 dB at %.2f s, left/right correlation %.3f\n", r.size(), energy, (double) lastLoud * 0.005, correlation);
        check (std::abs (energy - 1.0) < 1.0e-3, "the built-in room has an energy of 1");
        check (std::abs (sum) < 1.0e-3 * std::sqrt (energy * (double) r.size()), "and no constant offset");
        check (std::abs (correlation) < 0.3, "its two sides are different sounds (correlation under 0.3)");
        check ((double) lastLoud * 0.005 > 0.3 && (double) lastLoud * 0.005 < 0.7, "it rings for 0.3 to 0.7 seconds");
        check (second->left == r.left && second->right == r.right, "and it is the same every time");
    }

    // 9. files.
    {
        const auto folder = std::filesystem::temp_directory_path() / "SpaceCheck";
        std::filesystem::create_directories (folder);
        std::vector<float> a (22050, 0.0f), b (22050, 0.0f);
        a[1000] = 1.0f; a[5000] = -0.5f; b[2000] = 0.8f; b[9000] = 0.4f;
        writeStereoWav24 (folder / "stereo44.wav", a, b, 44100);
        writeMonoWav16 (folder / "mono22.wav", std::vector<float> (a.begin(), a.begin() + 11025), 22050);
        { std::ofstream (folder / "broken.wav", std::ios::binary) << "RIFF....WAVEfmt this is not a wav file"; }

        const auto stereo = amp::fx::spacedetail::roomFromFile (folder / "stereo44.wav", 48000.0, SpaceRoom::yourFile);
        check (stereo != nullptr && std::abs ((double) stereo->size() - 22050.0 * 48000.0 / 44100.0) < 2.0, "a 24 bit stereo file at 44.1 kHz comes out at 48 kHz with the right length");
        if (stereo)
        {
            size_t pl = 0, pr = 0;
            for (size_t i = 0; i < stereo->size(); ++i) { if (std::abs (stereo->left[i]) > std::abs (stereo->left[pl])) pl = i; if (std::abs (stereo->right[i]) > std::abs (stereo->right[pr])) pr = i; }
            check (std::abs ((double) pl - 1000.0 * 48000.0 / 44100.0) < 1.5 && std::abs ((double) pr - 2000.0 * 48000.0 / 44100.0) < 1.5, "the peaks of each side are where they were, in seconds");
        }
        const auto mono = amp::fx::spacedetail::roomFromFile (folder / "mono22.wav", 48000.0, SpaceRoom::yourFile);
        check (mono != nullptr && mono->left == mono->right && std::abs ((double) mono->size() - 11025.0 * 48000.0 / 22050.0) < 2.0, "a 16 bit mono file gives the same on both sides, at the right length");
        check (amp::fx::spacedetail::roomFromFile (folder / "broken.wav", 48000.0, SpaceRoom::yourFile) == nullptr, "a file that is not a WAV is refused");
        check (amp::fx::findSpaceRoom (48000.0, folder / "broken.wav", folder / "missing.wav")->source == SpaceRoom::builtIn, "with a broken file of yours and no ToneGrid, the built-in room is used");
        check (amp::fx::findSpaceRoom (48000.0, folder / "stereo44.wav", toneGridFile)->source == SpaceRoom::yourFile, "a file of yours comes before ToneGrid's");

        if (std::filesystem::exists (toneGridFile))
        {
            const auto tg = amp::fx::findSpaceRoom (48000.0, {}, toneGridFile);
            double energy = 0.0;
            for (float v : tg->left) energy += (double) v * v;
            for (float v : tg->right) energy += (double) v * v;
            check (tg->source == SpaceRoom::toneGrid && tg->size() == 28800 && std::abs (energy - 1.0) < 1.0e-3, "ToneGrid's installed room is read in place: 28800 frames, energy 1");
        }
        else
            std::printf ("SKIP  ToneGrid is not installed here\n");

        std::filesystem::remove_all (folder);
    }

    // 10. other sample rates: the same room in seconds.
    for (double rate : { 44100.0, 96000.0 })
    {
        const auto r = amp::fx::findSpaceRoom (rate, {}, toneGridFile);
        const auto r48 = amp::fx::findSpaceRoom (48000.0, {}, toneGridFile);
        const auto centroid = [] (const std::vector<float>& x, double fs) { double e = 0.0, t = 0.0; for (size_t i = 0; i < x.size(); ++i) { e += (double) x[i] * x[i]; t += (double) x[i] * x[i] * (double) i / fs; } return t / e; };
        const double at = centroid (r->left, rate), at48 = centroid (r48->left, 48000.0);
        const bool sameLength = std::abs ((double) r->size() / rate - (double) r48->size() / 48000.0) < 0.001;
        check (sameLength && std::abs (at - at48) < 0.0005, "the room at " + std::to_string ((int) rate) + " Hz is the same length and its energy sits at the same time as at 48000 Hz");
        const auto in = pluck (rate, 2.0);
        const auto out = run (in, 0.5f, r, rate);
        check (peak (out[0]) > 0.0 && std::isfinite (peak (out[0])), "it runs at " + std::to_string ((int) rate) + " Hz");
    }

    // 11. cost.
    {
        const auto in = std::vector<float> (guitar.begin(), guitar.begin() + std::min<size_t> (guitar.size(), 48000 * 10));
        Space space;
        space.prepare (48000.0, 128, room);
        space.setAmount (0.5f);
        std::vector<float> l = in, r = in;
        const auto start = std::chrono::steady_clock::now();
        for (size_t i = 0; i + 128 <= l.size(); i += 128) { float* ch[2] = { l.data() + i, r.data() + i }; space.process (ch, 2, 128); }
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("   %.2f s of processing for %.1f s of sound (%.1f%% of one core)\n", seconds, (double) l.size() / 48000.0, 100.0 * seconds / ((double) l.size() / 48000.0));
        check (seconds < 0.25 * (double) l.size() / 48000.0, "it costs under 25% of one core");
    }

    std::printf ("\n%d failure(s)\n", failures);
    return failures;
}
