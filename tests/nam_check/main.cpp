#include "NamModel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

static int failures = 0;
static void check (bool ok, const std::string& what) { std::printf ("   %s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); failures += ok ? 0 : 1; }

static std::vector<float> tone (double rate, double hz, double seconds, float amp)
{
    std::vector<float> x ((size_t) (rate * seconds));

    for (size_t i = 0; i < x.size(); ++i)
        x[i] = amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / rate);

    return x;
}

static std::vector<float> run (shrednam::Model& m, const std::vector<float>& in, int block)
{
    std::vector<float> out (in.size());
    m.restart();

    for (size_t at = 0; at < in.size(); at += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, in.size() - at);
        m.process (in.data() + at, out.data() + at, n);
    }

    return out;
}

static double rms (const std::vector<float>& x, size_t from, size_t to)
{
    double s = 0.0;

    for (size_t i = from; i < to; ++i)
        s += (double) x[i] * x[i];

    return std::sqrt (s / (double) (to - from));
}

int main (int argc, char** argv)
{
    if (argc > 1)   // nam_check <file.nam> ... : just try to load each file, run a block, and print what happened
    {
        int bad = 0;
        for (int i = 1; i < argc; ++i)
        {
            shrednam::Info info;
            auto m = shrednam::Model::load (argv[i], std::getenv ("NAM_RATE") ? std::atof (std::getenv ("NAM_RATE")) : 48000.0, 512, info);
            if (m == nullptr) { std::printf ("FAIL %s\n     %s\n", argv[i], info.error.c_str()); ++bad; continue; }
            std::vector<float> in (512, 0.1f), out (512, 0.0f);
            m->process (in.data(), out.data(), 512);
            std::printf ("ok   %s (rate %.0f, gear \"%s\", loudness %s%.1f)\n", argv[i], info.modelRate, info.gearType.c_str(), info.hasLoudness ? "" : "none ", info.loudnessDb);
        }
        return bad ? 1 : 0;
    }

    const std::string dir = NAM_EXAMPLES;
    const char* models[] = { "wavenet.nam", "A2.nam", "lstm.nam", "wavenet_a1_standard.nam" };

    for (const char* file : models)
    {
        std::printf ("%s\n", file);
        shrednam::Info info;
        auto m = shrednam::Model::load (dir + "/" + file, 48000.0, 1024, info);
        check (m != nullptr && info.error.empty(), "loads " + info.error);

        if (m == nullptr)
            continue;

        check (info.name.size() > 0 && info.modelRate > 0.0, "name and rate are filled in (" + std::to_string ((int) info.modelRate) + " Hz)");
        check (m->latencySamples() == (info.resampled ? m->latencySamples() : 0), "no latency without resampling");

        const auto in = tone (48000.0, 220.0, 1.0, 0.3f);
        const auto a = run (*m, in, 64), b = run (*m, in, 997), c = run (*m, in, 1), d = run (*m, in, 480);
        bool finite = true, same = true;

        for (size_t i = 0; i < a.size(); ++i)
        {
            finite = finite && std::isfinite (a[i]);
            same = same && std::abs (a[i] - b[i]) < 1.0e-4f && std::abs (a[i] - c[i]) < 1.0e-4f && std::abs (a[i] - d[i]) < 1.0e-4f;
        }

        check (finite && rms (a, 24000, 48000) > 1.0e-4, "makes a finite, non-silent signal");
        double worst = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
            worst = std::max ({ worst, (double) std::abs (a[i] - b[i]), (double) std::abs (a[i] - c[i]), (double) std::abs (a[i] - d[i]) });
        check (same, "blocks of 64, 997, 1 and 480 give the same output (largest difference " + std::to_string (worst) + ")");

        // Other host rates: the profile is resampled; the level of a mid tone must stay put.
        for (double rate : { 44100.0, 96000.0, 88200.0 })
        {
            shrednam::Info other;
            auto r = shrednam::Model::load (dir + "/" + file, rate, 1024, other);
            check (r != nullptr && other.resampled == (std::abs (other.modelRate - rate) > 0.5), "loads at " + std::to_string ((int) rate) + " Hz");

            if (r == nullptr)
                continue;

            const auto x = tone (rate, 440.0, 1.0, 0.3f), x48 = tone (48000.0, 440.0, 1.0, 0.3f);
            const auto y = run (*r, x, 128), y48 = run (*m, x48, 128);
            const double dbDiff = 20.0 * std::log10 (rms (y, (size_t) rate / 2, (size_t) rate) / rms (y48, 24000, 48000));
            check (std::abs (dbDiff) < 0.7, "a 440 Hz tone keeps its level at " + std::to_string ((int) rate) + " Hz (" + std::to_string (dbDiff) + " dB off)");
            const auto y2 = run (*r, x, 977);
            bool close = true;

            for (size_t i = 0; i < y.size(); ++i)
                close = close && std::abs (y[i] - y2[i]) < 1.0e-4f;

            double w2 = 0.0;
            for (size_t i = 0; i < y.size(); ++i)
                w2 = std::max (w2, (double) std::abs (y[i] - y2[i]));
            check (close, "and the block size does not change the output at " + std::to_string ((int) rate) + " Hz (largest difference " + std::to_string (w2) + ")");
        }

        std::printf ("   gear %s, loudness %s%.1f dB, level-match gain %.3f\n", info.gearType.empty() ? "(none)" : info.gearType.c_str(),
                     info.hasLoudness ? "" : "(none) ", info.loudnessDb, m->levelMatchGain());
    }

    // Speed, A1 and A2 generation models: two seconds of 48 kHz audio in 64-sample blocks, as a share of one core.
    for (const char* file : { "wavenet_a1_standard.nam", "A2.nam", "wavenet_a2_feature_test.nam", "lstm.nam" })
    {
        shrednam::Info info;
        auto m = shrednam::Model::load (dir + "/" + file, 48000.0, 64, info);

        if (m == nullptr)
            continue;

        const auto in = tone (48000.0, 220.0, 2.0, 0.3f);
        run (*m, in, 64);   // warm the caches
        const auto t0 = std::chrono::steady_clock::now();
        run (*m, in, 64);
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("   speed  %-28s %7.1f ms for 2 s of audio = %4.1f %% of one core\n", file, ms, ms / 20.0);
        check (ms < 1000.0, std::string (file) + " runs in under half real time");
    }

    // Bad files do not crash and say why.
    {
        const std::string bad = std::string (NAM_EXAMPLES) + "/../README.md";
        shrednam::Info info;
        check (shrednam::Model::load (bad, 48000.0, 64, info) == nullptr && ! info.error.empty(), "a text file is refused with a message");
        check (shrednam::Model::load (dir + "/does-not-exist.nam", 48000.0, 64, info) == nullptr && ! info.error.empty(), "a missing file is refused with a message");
        {
            std::ofstream f ("broken.nam");
            f << "{ \"version\": \"0.5.4\", \"architecture\": \"WaveNet\", \"config\": { \"layers\": [";
        }
        check (shrednam::Model::load ("broken.nam", 48000.0, 64, info) == nullptr && ! info.error.empty(), "a cut-off file is refused with a message");
        {
            std::ofstream f ("empty.nam");
        }
        check (shrednam::Model::load ("empty.nam", 48000.0, 64, info) == nullptr && ! info.error.empty(), "an empty file is refused with a message");
        {
            std::ofstream f ("noweights.nam");
            f << "{ \"version\": \"0.5.4\", \"architecture\": \"WaveNet\", \"config\": {}, \"weights\": [] }";
        }
        check (shrednam::Model::load ("noweights.nam", 48000.0, 64, info) == nullptr && ! info.error.empty(), "a model with no weights is refused with a message");
    }

    std::printf (failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}

