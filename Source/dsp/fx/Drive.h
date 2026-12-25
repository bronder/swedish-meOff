/* Drive -- pre-amp overdrive pedal, meant to push the amp. A mid-focused soft clipper run at 8x oversampling
   (4x above 96 kHz, as the amp does) with a tone control and a level control. */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
struct DriveParams
{
    float drive = 0.3f;    // 0 = nearly clean, 1 = saturated
    float tone  = 0.5f;    // 0.5 = neutral voicing; below darker, above brighter
    float level = 0.5f;    // 0.5 = unity when drive is at its default; 0 = silent, 1 = +12 dB
};

/*  Signal path: 500 Hz highpass and a +6 dB bump at 800 Hz (the hump that lets chords stay clear), an
    asymmetric tanh clipper at the oversampled rate followed by a DC-blocking highpass, the oversampler's
    lowpass, then a tone lowpass from 900 Hz (0) through 2.7 kHz (0.5) to 8.4 kHz (1).
    Level is matched: at level 0.5 a guitar-level signal (a 0.1 peak sine) comes out at about the same loudness
    at every drive setting. Level then runs -12 dB..+12 dB, fading to silence below 0.03.
    Latency: the oversampler's, 32 samples at 44.1/48 kHz and 64 at 88.2 kHz and above. It is fixed, and the
    pedal is dry-aligned by the processor, who must delay its dry path by getLatencySamples() when crossfading. */
class Drive
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        oversampler.prepare (rate < 96000.0 ? 8 : 4);
        latency = oversampler.getLatencySamples();
        driveAmount.setup (rate);  toneAmount.setup (rate);  levelGain.setup (rate);
        setParams (params);
        driveAmount.snap (driveAmount.getTarget());  toneAmount.snap (toneAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        const float hp = std::exp (-2.0f * pi * 30.0f / (float) (rate * oversampler.getFactor()));
        for (auto& c : chan)
        {
            c.focus.setup (detail::SVF::Highpass, rate, 500.0f, 0.7071f);
            c.bump.setup  (detail::SVF::Bell, rate, 800.0f, 0.8f, 6.0f);
            c.tone.setup  (detail::SVF::Lowpass, rate, 2700.0f, 0.7071f);
            c.dcA = hp;
        }
        reset();
    }

    void reset()
    {
        oversampler.reset();
        driveAmount.snap (driveAmount.getTarget());  toneAmount.snap (toneAmount.getTarget());  levelGain.snap (levelGain.getTarget());
        for (auto& c : chan) { c.focus.reset(); c.bump.reset(); c.tone.reset(); c.dcX = c.dcY = 0.0f; }
        counter = 0;
    }

    void setParams (const DriveParams& p)
    {
        params = p;
        driveAmount.setTarget (clamp01 (p.drive) * 10.0f);
        toneAmount.setTarget  (clamp01 (p.tone)  * 10.0f);
        const float lv = clamp01 (p.level);
        levelDbTarget = (lv - 0.5f) * 24.0f;
        levelGain.setTarget (std::min (1.0f, lv / 0.03f) * dbToGain (levelDbTarget));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        const int factor = oversampler.getFactor();

        for (int i = 0; i < numSamples; ++i)
        {
            const float d = driveAmount.next(), tn = toneAmount.next(), lv = levelGain.next();

            if ((counter++ & 7) == 0)
                for (auto& c : chan)
                    c.tone.set (900.0f * std::pow (2.0f, tn * 0.32f), 0.7071f);

            const float amount = std::pow (10.0f, d * 0.12f) * 0.8f * 4.0f;
            const float scale = lv * compensation (d);

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                float up[detail::Oversampler::maxFactor];
                oversampler.upsample (c, s.bump.process (s.focus.process (ch[c][i])), up);
                float decoded = 0.0f;

                for (int k = 0; k < factor; ++k)
                {
                    const float v = std::tanh (amount * up[k] + 0.12f) - 0.1194f;
                    const float y = v - s.dcX + s.dcA * s.dcY;   // block the DC that the asymmetry makes
                    s.dcX = v;  s.dcY = y;
                    oversampler.push (c, k, y, decoded);
                }

                ch[c][i] = s.tone.process (decoded) * scale;
            }
        }
    }

    int getLatencySamples() const { return latency; }

private:
    // Gain in dB that holds the loudness of a 0.1 sine at 1 kHz, for drive = 0, 1, ... 10 (measured).
    static constexpr float compDb[11] = { -14.6f, -16.5f, -18.2f, -19.6f, -20.6f, -21.3f, -21.7f, -21.9f, -22.1f, -22.1f, -22.2f };

    static float compensation (float d)
    {
        const int i = std::min (9, (int) d);
        const float f = d - (float) i;
        return dbToGain (compDb[i] * (1.0f - f) + compDb[i + 1] * f);
    }

    struct Chan
    {
        detail::SVF focus, bump, tone;
        float dcX = 0.0f, dcY = 0.0f, dcA = 0.99f;
    };

    double rate = 44100.0;
    int channels = 1, latency = 0;
    unsigned counter = 0;
    float levelDbTarget = 0.0f;
    DriveParams params;
    Smoothed driveAmount, toneAmount, levelGain;
    detail::Oversampler oversampler;
    std::array<Chan, maxChannels> chan;
};
}
