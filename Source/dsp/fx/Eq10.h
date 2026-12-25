/* Eq10 -- ten-band graphic equaliser, post-amp by default (the user may drag it anywhere in the chain).
   STUB: passes audio through; replace the bodies. */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
inline constexpr int eqBands = 10;
inline constexpr float eqCentreHz[eqBands] = { 31.25f, 62.5f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f };
inline constexpr float eqRangeDb = 12.0f;   // a slider at 0 is -12 dB, at 1 is +12 dB

struct Eq10Params
{
    float band[eqBands] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };   // 0.5 = 0 dB (flat)
    float level = 0.5f;                                                                       // output trim; 0.5 = 0 dB, 0 = -12 dB, 1 = +12 dB
};

/*  Ten peaking bells in series, one per octave, Q 2.2 (a bit under an octave wide, so neighbours add little). Slider 0.5 is exactly 0 dB, and a
    band at 0 dB is skipped, so an all-flat EQ at level 0.5 passes the signal through bit for bit. Because the
    bells overlap, neighbouring sliders add a little: all ten at +6 dB gives +5.5 to +7 dB across the range.
    Moves are smoothed (20 ms) and coefficients are refreshed every 8 samples while a slider is moving. */
class Eq10
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        levelGain.setup (rate);
        for (auto& b : bandDb) b.setup (rate);
        for (auto& c : chan) for (auto& f : c) f.setup (detail::SVF::Bell, rate, 1000.0f, 2.2f, 0.0f);
        setParams (params);
        reset();
    }

    void reset()
    {
        for (auto& c : chan) for (auto& f : c) f.reset();
        for (int b = 0; b < eqBands; ++b)
        {
            bandDb[(size_t) b].snap (bandDb[(size_t) b].getTarget());
            refresh (b);
        }
        levelGain.snap (levelGain.getTarget());
        counter = 0;
    }

    void setParams (const Eq10Params& p)
    {
        params = p;
        for (int b = 0; b < eqBands; ++b)
            bandDb[(size_t) b].setTarget ((clamp01 (p.band[b]) - 0.5f) * 2.0f * eqRangeDb);
        levelGain.setTarget (dbToGain ((clamp01 (p.level) - 0.5f) * 2.0f * eqRangeDb));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const bool update = (counter++ & 7) == 0;

            for (int b = 0; b < eqBands; ++b)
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

                for (int b = 0; b < eqBands; ++b)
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

            c[(size_t) b].set (eqCentreHz[b], 2.2f, db);
        }
    }

    double rate = 44100.0;
    int channels = 1;
    unsigned counter = 0;
    Eq10Params params;
    std::array<Smoothed, eqBands> bandDb;
    Smoothed levelGain;
    std::array<bool, eqBands> active {};
    std::array<std::array<detail::SVF, eqBands>, maxChannels> chan;
};
}
