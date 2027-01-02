/*  color_check.cpp -- measures the Color block (Source/dsp/fx/Color.h) and prints what it finds.

        g++ -std=c++17 -O2 -I Source -I tools tests/color_check.cpp Source/dsp/AmpDSP.cpp -o color_check
        color_check [recordings folder or dry.wav]      (real guitar is used if there is a take; otherwise a synthetic pluck)
        color_check --table                              prints the loudness correction (dB) per flavour and amount, to paste into Color.h

    Checks (each prints PASS or FAIL; the exit code is the number of failures):
      1  amount 0 leaves every sample untouched (bit for bit), for all three flavours
      2  the untouched sound inside the block is delayed by exactly Color::latencySamples (an impulse through a tiny amount)
      3  turning the amount up from 0 and back, and changing flavour while it plays, never makes a click (largest step between samples)
      4  level: at every amount the loudness of a real guitar through the amp stays within 1 dB of the untouched sound
      5  a sine at 220 Hz: what the flavour adds (distortion) grows with the amount, and there is no DC
      6  a sine at 5 kHz at full colour: nothing folds back below the fundamental as aliasing above -55 dB
      7  two channels are treated alike, and the same result comes from any block size */
#include "clips_common.h"
#include "dsp/fx/Color.h"

#include <cstdio>

namespace
{
int failures = 0;
void check (bool ok, const std::string& what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (! ok) ++failures;
}

std::vector<float> run (const std::vector<float>& in, int mode, float amount, int blockSize = 128)
{
    amp::fx::Color c;
    c.prepare (clips::rate, blockSize);
    c.setParams ({ mode, amount });
    c.reset();
    std::vector<float> out = in;
    for (size_t i = 0; i < out.size(); i += (size_t) blockSize)
    {
        float* ch[1] = { out.data() + i };
        c.process (ch, 1, (int) std::min ((size_t) blockSize, out.size() - i));
    }
    return out;
}

std::vector<float> sine (double hz, double db, double seconds)
{
    std::vector<float> v ((size_t) (seconds * clips::rate));
    const double a = std::pow (10.0, db / 20.0);
    for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (a * std::sin (2.0 * 3.14159265358979 * hz * (double) i / clips::rate));
    return v;
}

// Level of one frequency in a steady signal (Goertzel over whole cycles, after skipping the start), as dB.
double binDb (const std::vector<float>& x, double hz, size_t skip)
{
    double re = 0.0, im = 0.0;
    const size_t n = x.size() - skip;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 2.0 * 3.14159265358979 * hz * (double) i / clips::rate;
        re += x[skip + i] * std::cos (w);
        im += x[skip + i] * std::sin (w);
    }
    return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / (double) n + 1e-12);
}

const char* modeNames[3] = { "Tape", "Tube", "Exciter" };

// A plucked-string sound made of a few decaying partials, in case there is no real take: it is only a stand-in.
std::vector<float> syntheticGuitar()
{
    std::vector<float> v ((size_t) (8.0 * clips::rate), 0.0f);
    const double notes[] = { 110.0, 146.83, 196.0, 164.81, 220.0, 130.81, 98.0, 123.47 };
    for (int n = 0; n < 8; ++n)
        for (size_t i = 0; i < (size_t) clips::rate && (size_t) n * (size_t) clips::rate + i < v.size(); ++i)
        {
            const double t = (double) i / clips::rate, env = std::exp (-t * 3.0);
            double s = 0.0;
            for (int h = 1; h <= 8; ++h) s += std::sin (2.0 * 3.14159265358979 * notes[n] * h * t) / h * std::exp (-t * 0.8 * h);
            v[(size_t) n * (size_t) clips::rate + i] += (float) (s * env * 0.3);
        }
    return v;
}
}

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::string (argv[1]) == "--table";
    std::vector<float> guitar;
    {
        int ac = table ? 1 : argc;
        if (! clips::loadDry (ac, argv, guitar, 0.0, 10.0))
        {
            std::printf ("(no real take found: using a synthetic pluck)\n");
            guitar = syntheticGuitar();
        }
    }
    std::vector<float> clean = guitar, gain = guitar;
    clips::throughRig (clean, 0.0f, 0.35f);   // the rig the clips have always used, clean channel
    clips::throughRig (gain, 1.0f, 0.60f);    // and the gain channel

    if (table)
    {
        std::printf ("// loudness correction in dB for amount 0..10 (average over clean and gain channel)\n");
        for (int m = 0; m < 3; ++m)
        {
            std::printf ("{ ");
            for (int k = 0; k <= 10; ++k)
            {
                double sum = 0.0;
                for (const auto* src : { &clean, &gain })
                {
                    const auto y = run (*src, m, (float) k * 0.1f);
                    const size_t skip = (size_t) (0.5 * clips::rate);
                    sum += clips::rmsDb (*src, skip) - clips::rmsDb (y, skip);
                }
                std::printf ("%.2ff%s", sum / 2.0, k < 10 ? ", " : " },   // ");
            }
            std::printf ("%s\n", modeNames[m]);
        }
        std::printf ("// what is added (RMS of output minus the delayed untouched sound, in dB re the sound) at amount 0..10, guitar through the gain channel\n");
        for (int m = 0; m < 3; ++m)
        {
            std::printf ("// %-8s", modeNames[m]);
            for (int k = 0; k <= 10; ++k)
            {
                const auto y = run (gain, m, (float) k * 0.1f);
                const size_t skip = (size_t) (0.5 * clips::rate), d = (size_t) amp::fx::Color::latencySamples;
                double e = 0.0, r = 0.0;
                for (size_t i = skip; i < y.size(); ++i) { const double dd = (double) y[i] - (double) gain[i - d]; e += dd * dd; r += (double) gain[i - d] * gain[i - d]; }
                std::printf ("%7.1f", 10.0 * std::log10 (e / r + 1e-12));
            }
            std::printf ("\n");
        }
        return 0;
    }

    // 1: neutral is exact.
    for (int m = 0; m < 3; ++m)
    {
        const auto y = run (gain, m, 0.0f);
        check (y == gain, std::string ("neutral: ") + modeNames[m] + " at 0 leaves every sample untouched");
    }

    // 2: the delay of the untouched sound.
    for (int m = 0; m < 3; ++m)
    {
        std::vector<float> imp (4096, 0.0f);
        imp[1000] = 1.0f;
        amp::fx::Color c;
        c.prepare (clips::rate, 128);
        c.setParams ({ m, 0.01f });
        c.reset();
        std::vector<float> out = imp;
        for (size_t i = 0; i < out.size(); i += 128) { float* ch[1] = { out.data() + i }; c.process (ch, 1, 128); }
        size_t at = 0; float best = 0.0f;
        for (size_t i = 1001; i < out.size(); ++i) if (std::abs (out[i]) > best) { best = std::abs (out[i]); at = i; }
        std::printf ("     %s: the untouched impulse comes out %d samples late (the block says %d)\n", modeNames[m], (int) at - 1000, amp::fx::Color::latencySamples);
        check ((int) at - 1000 == amp::fx::Color::latencySamples, std::string ("latency: ") + modeNames[m] + " delay is exactly what it reports");
    }

    // 3: no clicks while the amount and the flavour move (compared with the largest step the same sine makes at full colour in each flavour).
    {
        const auto x = sine (330.0, -20.0, 3.0);
        float reference = 0.0f;
        for (int m = 0; m < 3; ++m)
        {
            const auto y = run (x, m, 1.0f);
            for (size_t i = 1 + (size_t) clips::rate / 2; i < y.size(); ++i) reference = std::max (reference, std::abs (y[i] - y[i - 1]));
        }
        for (int m = 0; m < 3; ++m)
        {
            amp::fx::Color c;
            c.prepare (clips::rate, 128);
            c.setParams ({ m, 0.0f });
            c.reset();
            std::vector<float> out = x;
            float worst = 0.0f;
            for (size_t i = 0; i < out.size(); i += 128)
            {
                const double t = (double) i / clips::rate;
                const float a = t < 0.5 ? 0.0f : t < 1.5 ? 1.0f : t < 2.0 ? 0.0f : 0.7f;
                c.setParams ({ t > 1.0 ? (m + 1) % 3 : m, a });
                float* ch[1] = { out.data() + i };
                c.process (ch, 1, 128);
            }
            for (size_t i = 1; i < out.size(); ++i) worst = std::max (worst, std::abs (out[i] - out[i - 1]));
            std::printf ("     %s: largest step between samples %.4f (the steepest the sine makes at full colour: %.4f)\n", modeNames[m], worst, reference);
            check (worst < reference * 1.25f, std::string ("no click: ") + modeNames[m] + " while the amount and the flavour change");
        }
    }

    // 4: level.
    for (int m = 0; m < 3; ++m)
    {
        double worstDb = 0.0;
        for (const auto* src : { &clean, &gain })
            for (int k = 1; k <= 10; ++k)
            {
                const auto y = run (*src, m, (float) k * 0.1f);
                const size_t skip = (size_t) (0.5 * clips::rate);
                worstDb = std::max (worstDb, std::abs (clips::rmsDb (y, skip) - clips::rmsDb (*src, skip)));
            }
        std::printf ("     %s: the loudest change against the untouched sound is %.2f dB\n", modeNames[m], worstDb);
        check (worstDb < 1.0, std::string ("level: ") + modeNames[m] + " stays within 1 dB of the untouched sound at every amount");
    }

    // 5: distortion grows with the amount, no DC.
    for (int m = 0; m < 3; ++m)
    {
        const double fundamental = m == 2 ? 4200.0 : 220.0;
        const auto x = sine (fundamental, m == 2 ? -24.0 : -16.0, 1.0);
        double last = -200.0;
        bool grows = true, dcFree = true;
        std::printf ("     %s, a %.0f Hz sine: second and third overtone (dB re the fundamental) and DC at amount 2, 5, 8, 10:\n", modeNames[m], fundamental);
        for (float amount : { 0.2f, 0.5f, 0.8f, 1.0f })
        {
            const auto y = run (x, m, amount);
            const size_t skip = (size_t) (0.4 * clips::rate);
            const double f1 = binDb (y, fundamental, skip), h2 = binDb (y, fundamental * 2, skip) - f1, h3 = binDb (y, fundamental * 3, skip) - f1;
            double dc = 0.0;
            for (size_t i = skip; i < y.size(); ++i) dc += y[i];
            dc /= (double) (y.size() - skip);
            std::printf ("       %.1f: %+.1f dB  %+.1f dB   DC %.5f\n", amount * 10.0, h2, h3, dc);
            const double added = std::max (h2, h3);
            if (added < last - 0.5) grows = false;
            last = added;
            if (std::abs (dc) > 0.0005) dcFree = false;
        }
        check (grows, std::string ("overtones: ") + modeNames[m] + " adds more as the amount goes up");
        check (dcFree, std::string ("no DC: ") + modeNames[m] + " leaves no DC offset");
    }

    // 6: aliasing.
    for (int m = 0; m < 3; ++m)
    {
        const double fundamental = 3137.0;   // not a neat fraction of the rate, so foldings land on their own frequencies; loud for the top of a guitar after the cabinet
        const auto x = sine (fundamental, -18.0, 1.0);
        const auto y = run (x, m, 1.0f);
        const size_t skip = (size_t) (0.4 * clips::rate);
        const double f1 = binDb (y, fundamental, skip);
        // the overtones of 3137 Hz that fold: 9th = 28233 -> 19767, 11th = 34507 -> 13493, 13th = 40781 -> 7219, 15th = 47055 -> 945
        double worst = -200.0;
        for (double f : { 19767.0, 13493.0, 7219.0, 945.0 }) worst = std::max (worst, binDb (y, f, skip) - f1);
        std::printf ("     %s: the strongest folded overtone is %.1f dB below the fundamental\n", modeNames[m], -worst);
        check (worst < -55.0, std::string ("aliasing: ") + modeNames[m] + " keeps folded overtones under -55 dB at full colour (3.1 kHz sine, -18 dBFS)");
    }

    // 7: the same whatever the block size, and both channels alike.
    for (int m = 0; m < 3; ++m)
    {
        const auto a = run (gain, m, 0.6f, 64), b = run (gain, m, 0.6f, 480);
        double worst = 0.0;
        for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, (double) std::abs (a[i] - b[i]));
        check (worst < 1e-5, std::string ("block size: ") + modeNames[m] + " gives the same sound in blocks of 64 and 480");

        amp::fx::Color c;
        c.prepare (clips::rate, 128);
        c.setParams ({ m, 0.6f });
        c.reset();
        std::vector<float> l = gain, r = gain;
        for (size_t i = 0; i < l.size(); i += 128)
        {
            float* ch[2] = { l.data() + i, r.data() + i };
            c.process (ch, 2, (int) std::min ((size_t) 128, l.size() - i));
        }
        check (l == r && l == run (gain, m, 0.6f, 128), std::string ("channels: ") + modeNames[m] + " treats both channels alike");
    }

    std::printf ("\n%d failure(s)\n", failures);
    return failures;
}
