/* Boost -- pre-amp clean boost with bass and treble controls and an output level. Never clips by itself; it pushes the amp. */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
struct BoostParams
{
    float gain   = 0.25f;  // 0 = 0 dB, 1 = +20 dB (linear in dB)
    float treble = 0.5f;   // 0.5 = flat; high shelf at 1.8 kHz, +-6 dB at the extremes
    float bass   = 0.5f;   // 0.5 = flat; low shelf at 500 Hz, +-6 dB at the extremes
    float level  = 0.5f;   // output: 0.5 = unity, 0 = silent (fades below 0.03), 1 = +12 dB (-12 dB at 0.03)
};

/*  Bass and treble are two shelves (low at 500 Hz, high at 1.8 kHz) of up to +-6 dB each. Moving them opposite ways (bass = 1 - treble) is the
    tilt the earlier single Tone knob made. At gain 0, bass, treble and level 0.5 the output is the input, bit for bit. */
class Boost
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        gain.setup (rate);  bassAmt.setup (rate);  trebleAmt.setup (rate);  outGain.setup (rate);
        setParams (params);
        snapAll();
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
        snapAll();
        counter = 0;
    }

    void setParams (const BoostParams& p)
    {
        params = p;
        gain.setTarget (clamp01 (p.gain) * 20.0f);
        bassAmt.setTarget ((clamp01 (p.bass) - 0.5f) * 12.0f);
        trebleAmt.setTarget ((clamp01 (p.treble) - 0.5f) * 12.0f);
        const float lv = clamp01 (p.level);
        outGain.setTarget (std::min (1.0f, lv / 0.03f) * dbToGain ((lv - 0.5f) * 24.0f));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const float g = gain.next(), lo = bassAmt.next(), hi = trebleAmt.next(), out = outGain.next();

            if (g == 0.0f && lo == 0.0f && hi == 0.0f && out == 1.0f)
                continue;   // flat: leave the signal untouched

            if ((counter++ & 7) == 0)
                for (auto& c : chan)
                {
                    c.low.set  (500.0f, 0.7071f, lo);
                    c.high.set (1800.0f, 0.7071f, hi);
                }

            const float lin = dbToGain (g) * out;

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
    void snapAll() { for (auto* x : { &gain, &bassAmt, &trebleAmt, &outGain }) x->snap (x->getTarget()); }

    Smoothed gain, bassAmt, trebleAmt, outGain;
    std::array<Chan, maxChannels> chan;
};
}
