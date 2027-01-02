/* Compressor -- pre-amp. A guitar "sustain" compressor: feed-forward, peak detector in dB, 6 dB soft knee,
   attack and release on the gain reduction, linked across channels. blend 1 = fully compressed; lower values
   keep some of the dry sound (parallel compression keeps the pick attack). */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
struct CompressorParams
{
    float sustain = 0.5f;   // 0 = barely compressing, 1 = heavy squash (sets threshold/ratio together)
    float level   = 0.5f;   // output makeup; 0.5 = about unity at the default sustain, 0 = -inf..., 1 = +12 dB
    float attack  = 0.5f;   // 0 = fast (~1 ms) ... 1 = slow (~30 ms) so the pick transient comes through
    float blend   = 1.0f;   // dry/wet: 1 = fully compressed, 0 = dry (parallel compression in between)
};

/*  Mapping (documented for the UI): threshold = -12 - 30 * sustain dB, ratio = 2 + 10 * sustain,
    release = 120 + 300 * sustain ms (longer when squashing hard, so notes bloom instead of pumping),
    attack = 1 ms * 30^attack. Make-up is automatic (it returns a -12 dBFS peak, a firm strum, to its own level; quieter
    playing comes up, which is the sustain) plus the level knob: (level - 0.5) * 24 dB, fading to silence below level 0.03.
    Auto make-up applies to the compressed part only, so blend 0 is the dry signal times the level gain. */
class Compressor
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        blend.setup (rate);  gain.setup (rate);  autoDb.setup (rate);
        setParams (params);
        blend.snap (blend.getTarget());  gain.snap (gain.getTarget());  autoDb.snap (autoDb.getTarget());
        reset();
    }

    void reset()
    {
        reductionDb = 0.0f;
        peakReductionDb = 0.0f;
        blend.snap (blend.getTarget());  gain.snap (gain.getTarget());  autoDb.snap (autoDb.getTarget());
    }

    void setParams (const CompressorParams& p)
    {
        params = p;
        const float s = clamp01 (p.sustain);
        thresholdDb = -12.0f - 30.0f * s;
        ratio = 2.0f + 10.0f * s;
        attackCoeff  = (float) std::exp (-1.0 / (rate * 0.001 * std::pow (30.0, (double) clamp01 (p.attack))));
        releaseCoeff = (float) std::exp (-1.0 / (rate * 0.001 * (120.0 + 300.0 * s)));
        autoDb.setTarget (autoMakeup (s));
        const float manual = (clamp01 (p.level) - 0.5f) * 24.0f;
        const float taper = std::min (1.0f, clamp01 (p.level) / 0.03f);
        gain.setTarget (taper * dbToGain (manual));
        blend.setTarget (clamp01 (p.blend));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const float b = blend.next(), g = gain.next();
            float level = 0.0f;

            for (int c = 0; c < n; ++c)
                level = std::max (level, std::abs (ch[c][i]));

            const float levelDb = level > 1.0e-6f ? 20.0f * std::log10 (level) : -120.0f;
            const float wanted = curve (levelDb, thresholdDb, ratio);

            const float coeff = wanted > reductionDb ? attackCoeff : releaseCoeff;
            reductionDb = wanted + coeff * (reductionDb - wanted);
            peakReductionDb = std::max (peakReductionDb, reductionDb);   // (for the page's meter only; the sound does not read it)
            const float wet = dbToGain (autoDb.next() - reductionDb);

            for (int c = 0; c < n; ++c)
            {
                const float x = ch[c][i];
                ch[c][i] = (x + b * (x * wet - x)) * g;
            }
        }
    }

    int getLatencySamples() const { return 0; }
    float getGainReductionDb() const { return reductionDb; }

    /** The most gain reduction used since the last call (dB, 0 or more), for a meter. Audio thread. */
    float takePeakReductionDb()
    {
        const float peak = peakReductionDb;
        peakReductionDb = reductionDb;
        return peak;
    }

private:
    /** Gain reduction in dB for a level in dB: 6 dB soft knee. */
    static float curve (float levelDb, float threshold, float r)
    {
        const float over = levelDb - threshold, knee = 6.0f;

        if (over <= -knee * 0.5f)  return 0.0f;
        if (over >= knee * 0.5f)   return over * (1.0f - 1.0f / r);

        return (1.0f - 1.0f / r) * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
    }

    /** Make-up that returns a -12 dBFS peak (a firm strum) to its own level. */
    float autoMakeup (float) const { return curve (-12.0f, thresholdDb, ratio); }

    double rate = 44100.0;
    int channels = 1;
    CompressorParams params;
    Smoothed blend, gain, autoDb;
    float thresholdDb = -27.0f, ratio = 7.0f, attackCoeff = 0.0f, releaseCoeff = 0.0f, reductionDb = 0.0f, peakReductionDb = 0.0f;
};
}
