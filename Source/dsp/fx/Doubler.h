/* Doubler -- a second, slightly late and slightly wandering copy of the finished stereo output on the right, so one guitar is heard as two.

   Adapted from the Spread stereo doubler of TONE3000's plugin (https://github.com/tone-3000/tone3000-plugin, MIT licence, Copyright (c) 2026 TONE3000),
   as ToneGrid (https://github.com/gbenselum/tonegrid-source) adapted it; the licence and notice are in vendor/tone3000. What is taken: the Linkwitz-Riley crossover,
   the four-point Lagrange fractional delay, the slow random-walk wobble, the six-stage allpass diffusion, the +1.5 dB precedence trim, the centre blend and
   the smoothed, faded engage. What is changed: it works on the finished output of both sides (the right side's own sound is the one delayed, so a reverb or
   a delay keeps its stereo image), the delay is 3 to 40 ms, and the wobble, the 130 Hz crossover and the diffusion are fixed at ToneGrid's defaults.

   The left side plays as it is (through the crossover, whose two bands add back to the same level). The right side is its own high band (above 130 Hz) delayed by
   the time (plus about 1.5 ms the diffusion adds), wandering +-0.3 ms slowly, with its low band (the lows stay in step, so the bass does not double) on time.
   Switching on waits until the late copy has something to play (the time plus a few ms), then fades in over 25 ms; switching off fades out over 25 ms; while it is off nothing is touched. A change of the time glides over about a tenth of a second.

   Rules: process() on the audio thread, no allocation, no locks. Needs two channels; with one it does nothing. */
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace amp::fx
{
struct DoublerParams
{
    bool  on = false;
    float timeMs = 20.0f;   // 3..40
};

class Doubler
{
public:
    static constexpr float minMs = 3.0f, maxMs = 40.0f;

    void prepare (double sampleRate, int maxBlock)
    {
        rate = sampleRate > 2000.0 ? sampleRate : 48000.0;
        const juce::dsp::ProcessSpec spec { rate, (juce::uint32) std::max (1, maxBlock), 1 };

        for (int c = 0; c < 2; ++c)
        {
            crossover[(size_t) c].setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
            crossover[(size_t) c].setCutoffFrequency (crossoverHz);
            crossover[(size_t) c].prepare (spec);
        }

        delayLine.setMaximumDelayInSamples ((int) std::ceil ((maxMs + wobbleMaxMs) * 0.001 * rate) + 8);
        delayLine.prepare ({ rate, (juce::uint32) std::max (1, maxBlock), 2 });

        for (auto& d : diffuser)
            d.prepare (rate);

        const double k = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * wobbleRateHz / rate);
        wobbleCoeff = (float) k;
        const double a = 1.0 - k;
        const double gainSq = k * k * k * k * (1.0 + a * a) / ((1.0 - a * a) * (1.0 - a * a) * (1.0 - a * a));
        wobbleNorm = (float) (1.0 / (3.0 * std::sqrt (gainSq / 3.0)));
        offsetCoeff = 1.0 - std::exp (-1.0 / (0.1 * rate));
        wet.reset (rate, 0.025);
        wet.setCurrentAndTargetValue (0.0f);
        lagGain = juce::Decibels::decibelsToGain (1.5f);
        reset();
    }

    void reset()
    {
        for (auto& c : crossover) c.reset();
        delayLine.reset();
        for (auto& d : diffuser) d.reset();
        wobble1 = wobble2 = 0.0f;
        offsetMs = params.timeMs;
        wet.setCurrentAndTargetValue (0.0f);
        running = false;
    }

    void setParams (const DoublerParams& p)
    {
        params.on = p.on;
        params.timeMs = std::min (maxMs, std::max (minMs, p.timeMs));
    }

    /** The delay the right side has now, in samples, not counting the diffusion's own (for tests). */
    double currentDelaySamples() const { return offsetMs * 0.001 * rate; }

    /** Doubles the right channel; the left keeps its sound. */
    void process (float* const* channels, int numChannels, int numSamples)
    {
        if (numChannels < 2)
            return;

        if (! running)
        {
            if (! params.on)
                return;   // idle and staying idle: the output is not touched at all

            reset();
            offsetMs = params.timeMs;   // no glide up from a stale value
            waitSamples = (int) std::ceil ((params.timeMs + 4.0f) * 0.001 * rate);   // the late copy has nothing to play until the line has filled: the fade-in waits for it
            running = true;
        }

        if (! params.on)
            wet.setTargetValue (0.0f);
        else if (waitSamples > 0)
            waitSamples -= numSamples;
        else
            wet.setTargetValue (1.0f);

        float* l = channels[0];
        float* r = channels[1];

        for (int i = 0; i < numSamples; ++i)
        {
            const float xl = l[i], xr = r[i];
            float lowL = 0.0f, highL = 0.0f, lowR = 0.0f, highR = 0.0f;
            crossover[0].processSample (0, xl, lowL, highL);
            crossover[1].processSample (0, xr, lowR, highR);

            wobble1 += wobbleCoeff * (random.nextFloat() * 2.0f - 1.0f - wobble1);
            wobble2 += wobbleCoeff * (wobble1 - wobble2);
            const float wobbleMs = wobbleMaxMs * wobbleDepth * std::max (-1.0f, std::min (1.0f, wobble2 * wobbleNorm));

            offsetMs += offsetCoeff * ((double) params.timeMs - offsetMs);
            const float delayMs = std::min (maxMs + wobbleMaxMs, std::max (0.0f, (float) offsetMs + wobbleMs));

            delayLine.pushSample (1, highR);
            float lag = delayLine.popSample (1, delayMs * (float) (rate * 0.001));
            lag = diffuser[0].process (lag);   // the diffusion keeps the lag side's level; it only smears its phase
            lag *= lagGain;

            const float blend = std::min ((float) offsetMs * (1.0f / centreBlendMs), 1.0f);
            lag = highR + (lag - highR) * blend;

            const float w = wet.getNextValue();
            l[i] = xl + ((lowL + highL) - xl) * w;
            r[i] = xr + ((lowR + lag) - xr) * w;
        }

        if (! params.on && ! wet.isSmoothing() && wet.getCurrentValue() <= 0.0f)
            running = false;
    }

private:
    struct Allpass
    {
        float a = 0.0f, z = 0.0f;
        float process (float x) noexcept { const float v = x - a * z; const float y = a * v + z; z = v; return y; }
    };

    /** Six allpass stages with corners spread over 300 Hz to 6 kHz: the phase is smeared, the level is not. */
    struct Diffuser
    {
        static constexpr int stages = 6;

        void prepare (double rate)
        {
            for (int i = 0; i < stages; ++i)
            {
                const double fc = std::min (300.0 * std::pow (6000.0 / 300.0, (double) i / (stages - 1)), rate * 0.49);
                const double t = std::tan (juce::MathConstants<double>::pi * fc / rate);
                ap[(size_t) i].a = (float) ((t - 1.0) / (t + 1.0));
            }
        }

        void reset() { for (auto& s : ap) s.z = 0.0f; }
        float process (float x) noexcept { for (auto& s : ap) x = s.process (x); return x; }

        std::array<Allpass, stages> ap;
    };

    static constexpr float crossoverHz = 130.0f, wobbleMaxMs = 1.2f, wobbleDepth = 0.25f, centreBlendMs = 1.0f;
    static constexpr double wobbleRateHz = 0.3;

    DoublerParams params;
    std::array<juce::dsp::LinkwitzRileyFilter<float>, 2> crossover;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> delayLine { 4096 };
    std::array<Diffuser, 1> diffuser;
    juce::LinearSmoothedValue<float> wet;
    juce::Random random { 0x534750 };
    double rate = 48000.0;
    float wobble1 = 0.0f, wobble2 = 0.0f, wobbleCoeff = 0.0f, wobbleNorm = 1.0f, lagGain = 1.0f;
    double offsetMs = 5.0, offsetCoeff = 0.0;   // doubles: a float stops short of its target by about a sample near 40 ms
    int waitSamples = 0;
    bool running = false;
};
}
