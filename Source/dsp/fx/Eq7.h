/* Eq7 -- a seven-band guitar equaliser pedal (the "Contour"): one slider per octave from 100 Hz to 6.4 kHz and a Level slider, each +-15 dB.

   The centres and the range are those of the familiar seven-band guitar EQ pedal: 100, 200, 400, 800 Hz, 1.6, 3.2 kHz as bells, and 6.4 kHz as a
   high shelf (the top slider lifts or cuts everything above it rather than a narrow band; at 6.4 kHz itself it does half its move). Q is 1.2 for the bells (set by ear, not measured from any real pedal), so neighbours overlap, as
   they do on the real thing. Slider 0.5 is exactly 0 dB; a band at 0 dB is skipped, so an all-flat pedal at level 0.5 is the input, bit for bit.
   Moves are smoothed (20 ms) and the coefficients are refreshed every 8 samples while a slider is moving. Works before or after the amp. */
#pragma once
#include "FxUtil.h"

#include <complex>

namespace amp::fx
{
inline constexpr int eq7Bands = 7;
inline constexpr float eq7CentreHz[eq7Bands] = { 100.0f, 200.0f, 400.0f, 800.0f, 1600.0f, 3200.0f, 6400.0f };
inline constexpr float eq7RangeDb = 15.0f;   // a slider at 0 is -15 dB, at 1 is +15 dB
inline constexpr float eq7BellQ = 1.2f;

struct Eq7Params
{
    float band[eq7Bands] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };   // 0.5 = 0 dB (flat)
    float level = 0.5f;                                                      // output trim; 0.5 = 0 dB
};

namespace eq7detail
{
/** One biquad section, RBJ cookbook: a peaking bell or a high shelf (Q 0.7071), exact at any gain. (The shared SVF's bell and shelf are built differently and do not match
    the curve the page draws; its shelf in particular dips badly at a large boost.) */
struct Section
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0.0f; }

    void set (double rate, double hz, double q, double db, bool shelf)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * 3.14159265358979323846 * hz / rate, cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        double nb0, nb1, nb2, na0, na1, na2;

        if (shelf)
        {
            const double sA = 2.0 * std::sqrt (A) * alpha;
            nb0 = A * ((A + 1) + (A - 1) * cw + sA); nb1 = -2 * A * ((A - 1) + (A + 1) * cw); nb2 = A * ((A + 1) + (A - 1) * cw - sA);
            na0 = (A + 1) - (A - 1) * cw + sA;       na1 = 2 * ((A - 1) - (A + 1) * cw);      na2 = (A + 1) - (A - 1) * cw - sA;
        }
        else
        {
            nb0 = 1 + alpha * A; nb1 = -2 * cw; nb2 = 1 - alpha * A;
            na0 = 1 + alpha / A; na1 = -2 * cw; na2 = 1 - alpha / A;
        }

        b0 = (float) (nb0 / na0); b1 = (float) (nb1 / na0); b2 = (float) (nb2 / na0); a1 = (float) (na1 / na0); a2 = (float) (na2 / na0);
    }

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};
}

/** The pedal's gain in dB at one frequency for the seven slider positions in dB (for drawing; it sums the bells' and the shelf's exact responses at a 48 kHz rate). */
inline double eq7ResponseDb (const float* bandDb, double hz, double rate = 48000.0)
{
    const double w = 2.0 * 3.14159265358979323846 * hz / rate;
    const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
    double total = 0.0;

    for (int b = 0; b < eq7Bands; ++b)
    {
        if (bandDb[b] == 0.0f)
            continue;

        const double A = std::pow (10.0, (double) bandDb[b] / 40.0), w0 = 2.0 * 3.14159265358979323846 * (double) eq7CentreHz[b] / rate, cw = std::cos (w0);
        double b0, b1, b2, a0, a1, a2;

        if (b == eq7Bands - 1)
        {
            const double alpha = std::sin (w0) / (2.0 * 0.7071), sA = 2.0 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + sA); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sA);
            a0 = (A + 1) - (A - 1) * cw + sA;       a1 = 2 * ((A - 1) - (A + 1) * cw);      a2 = (A + 1) - (A - 1) * cw - sA;
        }
        else
        {
            const double alpha = std::sin (w0) / (2.0 * (double) eq7BellQ);
            b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
            a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
        }

        total += 20.0 * std::log10 (std::abs ((b0 + b1 * z1 + b2 * z2) / (a0 + a1 * z1 + a2 * z2)));
    }

    return total;
}

class Eq7
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        levelGain.setup (rate);
        for (auto& b : bandDb) b.setup (rate);

        setParams (params);
        reset();
    }

    void reset()
    {
        for (auto& c : chan) for (auto& f : c) f.reset();
        for (int b = 0; b < eq7Bands; ++b)
        {
            bandDb[(size_t) b].snap (bandDb[(size_t) b].getTarget());
            refresh (b);
        }
        levelGain.snap (levelGain.getTarget());
        counter = 0;
    }

    void setParams (const Eq7Params& p)
    {
        params = p;
        for (int b = 0; b < eq7Bands; ++b)
            bandDb[(size_t) b].setTarget ((clamp01 (p.band[b]) - 0.5f) * 2.0f * eq7RangeDb);
        levelGain.setTarget (dbToGain ((clamp01 (p.level) - 0.5f) * 2.0f * eq7RangeDb));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const bool update = (counter++ & 7) == 0;

            for (int b = 0; b < eq7Bands; ++b)
            {
                auto& s = bandDb[(size_t) b];
                const bool wasSettled = s.settled();
                s.next();

                if (update && (! wasSettled || ! s.settled()))
                    refresh (b);
            }

            const float g = levelGain.next();

            for (int c = 0; c < n; ++c)
            {
                float x = ch[c][i];

                for (int b = 0; b < eq7Bands; ++b)
                    if (active[(size_t) b])
                        x = chan[(size_t) c][(size_t) b].process (x);

                ch[c][i] = g == 1.0f ? x : x * g;
            }
        }
    }

    int getLatencySamples() const { return 0; }

private:
    void refresh (int b)
    {
        const float db = bandDb[(size_t) b].peek();
        const bool wasActive = active[(size_t) b];
        active[(size_t) b] = db != 0.0f;

        for (auto& c : chan)
        {
            if (active[(size_t) b] && ! wasActive)
                c[(size_t) b].reset();

            c[(size_t) b].set (rate, eq7CentreHz[b], b == eq7Bands - 1 ? 0.7071 : (double) eq7BellQ, db, b == eq7Bands - 1);
        }
    }

    double rate = 44100.0;
    int channels = 1;
    unsigned counter = 0;
    Eq7Params params;
    std::array<Smoothed, eq7Bands> bandDb;
    Smoothed levelGain;
    std::array<bool, eq7Bands> active {};
    std::array<std::array<eq7detail::Section, eq7Bands>, maxChannels> chan;
};
}
