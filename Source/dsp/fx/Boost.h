/* Boost -- pre-amp clean boost with a tilt tone. Never clips by itself; it pushes the amp. */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
struct BoostParams
{
    float level = 0.25f;   // 0 = 0 dB, 1 = +20 dB (linear in dB)
    float tone  = 0.5f;    // 0.5 = flat; below = darker, above = brighter (a tilt, keeps level about even)
};

/*  Tone is a tilt around 950 Hz (low shelf at 500 Hz, high shelf at 1.8 kHz): a low shelf one way and a high shelf the other, up to +-6 dB each at the
    extremes. At level 0 and tone 0.5 the output is the input, bit for bit. */
class Boost
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        gain.setup (rate);  tilt.setup (rate);
        setParams (params);
        gain.snap (gain.getTarget());  tilt.snap (tilt.getTarget());
        for (auto& c : chan)
        {
            c.low.setup  (detail::SVF::LowShelf,  rate, 500.0f, 0.7071f, 0.0f);
            c.high.setup (detail::SVF::HighShelf, rate, 1800.0f, 0.7071f, 0.0f);
        }
        reset();
    }

    void reset()
    {
        for (auto& c : chan) { c.low.reset(); c.high.reset(); }
        gain.snap (gain.getTarget());  tilt.snap (tilt.getTarget());
        counter = 0;
    }

    void setParams (const BoostParams& p)
    {
        params = p;
        gain.setTarget (clamp01 (p.level) * 20.0f);
        tilt.setTarget ((clamp01 (p.tone) - 0.5f) * 2.0f);
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const float g = gain.next(), t = tilt.next();

            if (g == 0.0f && t == 0.0f)
                continue;   // flat: leave the signal untouched

            if ((counter++ & 7) == 0)
                for (auto& c : chan)
                {
                    c.low.set  (500.0f, 0.7071f, -6.0f * t);
                    c.high.set (1800.0f, 0.7071f,  6.0f * t);
                }

            const float lin = dbToGain (g);

            for (int c = 0; c < n; ++c)
                ch[c][i] = chan[(size_t) c].high.process (chan[(size_t) c].low.process (ch[c][i])) * lin;
        }
    }

    int getLatencySamples() const { return 0; }

private:
    struct Chan { detail::SVF low, high; };

    double rate = 44100.0;
    int channels = 1;
    unsigned counter = 0;
    BoostParams params;
    Smoothed gain, tilt;
    std::array<Chan, maxChannels> chan;
};
}
