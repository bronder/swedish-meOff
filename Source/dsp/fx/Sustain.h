/* Sustain.h -- a sustainer pedal (round 14): it keeps a note at one level as it dies away, so it sings, without the gain of a distortion. Plain C++17, follows Fx.h.

   How it is built (a voicing, not a circuit copy):
   - One detector for both channels: a peak follower (3 ms up, 25 ms down) on the louder channel, in dB. The gain follows a fixed curve of that level (sustainGainDb): unity at
     -14 dBFS (about the level of a sustained note from a pickup into an interface), rising by (1 - 1/ratio) dB for every dB the note falls below it, falling by the same for a louder
     one. Ratio is 1 at Sustain 0 (no effect at all) up to 12 at Sustain 10. The rise is held at 6 dB plus 24 dB times Sustain, and below -60 dBFS it turns round and falls (up to 2 dB
     for every dB), so the hiss between notes is not lifted and the tail of a note fades into silence instead of into noise.
   - The gain itself is smoothed in dB: 8 ms when it has to come down (the pick gets through, about the first 8 ms of a note are not squashed) and the Bloom time when it goes
     back up (0.10 s at Bloom 0, 0.39 s at 5, 1.5 s at 10): a long Bloom lets the note swell as it dies, a short one is a plain compressor.
   - Then a gentle saturation, a * tanh (x / a) with a = 1.0 at Sustain 0 (nothing you can hear) falling to 0.3 at Sustain 10 (peaks round off, the body of a note is left alone), a low-pass for
     Tone (2 kHz at 0, 4.2 kHz at 5, 9 kHz at 10) that takes the fizz off the saturation, and Level (-12 dB to +12 dB, 5 = a loudness-matched 0 dB).
   - Swell (round 21): the volume-swell "violining" of a slow-gear pedal. At 0 it does nothing. Above 0, each time the detector hears a new note (its quick level (0.3 ms up, 10 ms down) 4 dB over its own
     slow average (0.1 s, which restarts at the note's own level once a note is found) and louder than -48 dBFS, and at least 80 ms after the last one), the note's start is taken away and it swells in over 50 ms (Swell just above 0) to 0.8 s
     (Swell 10), a raised cosine, so a picked note sounds like a bowed one; notes joined by a hammer-on or a slide, which bring no new onset, are left alone. To catch the pick the audio goes
     through a 3 ms delay ahead of the detector (the detector sees it 3 ms early), always, so the pedal's delay does not change when Swell does.
   - No allocation, no oversampling. Bypass is handled by the processor and is bit-exact; silence in is silence out. Latency 3 ms (the swell's look-ahead). */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
struct SustainParams
{
    float sustain = 0.5f;   // 0..1: ratio 1 (no effect) to 12
    float tone    = 0.5f;   // 0..1: low-pass 2 kHz to 9 kHz after the saturation
    float bloom   = 0.5f;   // 0..1: how long the gain takes to come back up, 0.10 s to 1.5 s
    float level   = 0.5f;   // 0..1: -12 dB .. +12 dB, 0.5 = 0 dB (matched)
    float swell   = 0.0f;   // 0..1: 0 = off, else each new note swells in over 0.05 s to 0.8 s
};

inline constexpr float sustainRefDb = -14.0f, sustainFloorDb = -60.0f;

inline float sustainRatio (float sustain) { return 1.0f + 11.0f * std::pow (clamp01 (sustain), 1.3f); }
inline float sustainReleaseSeconds (float bloom) { return 0.10f * std::pow (15.0f, clamp01 (bloom)); }
inline float sustainSwellSeconds (float swell) { return 0.05f * std::pow (16.0f, clamp01 (swell)); }
inline float sustainToneHz (float tone) { return 2000.0f * std::pow (4.5f, clamp01 (tone)); }
inline float sustainMaxGainDb (float sustain) { return 6.0f + 24.0f * clamp01 (sustain); }

/** The gain in dB for a note whose level is `envelopeDb` (dBFS), at this Sustain 0..1 (the curve the pedal runs, and the page draws). */
inline float sustainGainDb (float envelopeDb, float sustain)
{
    const float slope = 1.0f - 1.0f / sustainRatio (sustain);
    float g = (sustainRefDb - envelopeDb) * slope;
    g = std::min (g, sustainMaxGainDb (sustain));
    g = std::max (g, -18.0f);

    if (envelopeDb < sustainFloorDb)   // below the floor the gain falls again: no hiss lifted, the tail dies into silence (and Sustain 0 is no effect at all)
        g += (envelopeDb - sustainFloorDb) * std::min (2.0f, 2.2f * slope);

    return g;
}

class Sustain
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        toneHz.setup (rate);  levelGain.setup (rate);  releaseTime.setup (rate, 0.05);  sustainAmount.setup (rate, 0.03);
        envUp = 1.0f - std::exp (-1.0f / (float) (rate * 0.003));
        envDown = 1.0f - std::exp (-1.0f / (float) (rate * 0.025));
        gainDown = 1.0f - std::exp (-1.0f / (float) (rate * 0.008));
        for (auto& f : lowpass) f.setup (detail::SVF::Lowpass, rate, 4000.0f, 0.7071f);
        lookahead = std::max (1, (int) std::lround (0.003 * rate));
        slowCoef = 1.0f - std::exp (-1.0f / (float) (rate * 0.10));
        holdOff = (int) (0.08 * rate);
        fastUp = 1.0f - std::exp (-1.0f / (float) (rate * 0.0003));
        fastDown = 1.0f - std::exp (-1.0f / (float) (rate * 0.010));

        for (auto& line : delayLine)
            line.assign ((size_t) lookahead, 0.0f);

        setParams (params);
        reset();
    }

    void reset()
    {
        toneHz.snap (toneHz.getTarget());  levelGain.snap (levelGain.getTarget());
        releaseTime.snap (releaseTime.getTarget());  sustainAmount.snap (sustainAmount.getTarget());

        for (auto& f : lowpass) f.reset();

        envelope = 0.0f;
        gainDb = 0.0f;
        lastRelease = -1.0f;
        counter = 0;
        writePos = 0;
        slowDb = -120.0f;
        fastEnv = 0.0f;
        swellPos = 1.0e9f;
        sinceOnset = holdOff;

        for (auto& line : delayLine)
            std::fill (line.begin(), line.end(), 0.0f);
    }

    void setParams (const SustainParams& p)
    {
        params = p;
        sustainAmount.setTarget (clamp01 (p.sustain));
        toneHz.setTarget (sustainToneHz (p.tone));
        releaseTime.setTarget (sustainReleaseSeconds (p.bloom));
        levelGain.setTarget (levelFor (p.level, p.sustain));
        swellSamples = (float) (sustainSwellSeconds (p.swell) * rate);
    }

    /** The gain the pedal is applying now, in dB (for the page's live dot). */
    float currentGainDb() const { return gainDb; }
    float currentLevelDb() const { return 20.0f * std::log10 (std::max (envelope, 1.0e-6f)); }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const float s = sustainAmount.next(), tz = toneHz.next(), lv = levelGain.next(), rel = releaseTime.next();

            float loud = 0.0f;

            for (int c = 0; c < n; ++c)
                loud = std::max (loud, std::abs (ch[c][i]));

            envelope += (loud > envelope ? envUp : envDown) * (loud - envelope);

            if (envelope < 1.0e-9f) envelope = 0.0f;

            const float envDb = 20.0f * std::log10 (envelope + 1.0e-9f);
            const float target = sustainGainDb (envDb, s);

            if (rel != lastRelease)
            {
                lastRelease = rel;
                gainUp = 1.0f - std::exp (-1.0f / (float) (rate * rel));   // the way back: Bloom
            }

            gainDb += (target < gainDb ? gainDown : gainUp) * (target - gainDb);
            const float gLin = dbToGain (gainDb);
            const float a = 1.0f - 0.7f * s;

            if ((counter++ & 7) == 0)
                for (int c = 0; c < channels; ++c)
                    lowpass[(size_t) c].set (tz, 0.7071f);

            // The swell: a new note (heard by the detector, 3 ms ahead of the audio) restarts a raised-cosine fade-in.
            fastEnv += (loud > fastEnv ? fastUp : fastDown) * (loud - fastEnv);
            const float fastDb = 20.0f * std::log10 (fastEnv + 1.0e-9f);
            slowDb += slowCoef * (envDb - slowDb);
            if (sinceOnset < 1000000000) ++sinceOnset;

            if (params.swell > 0.0f && fastDb > -48.0f && fastDb - slowDb > 4.0f && sinceOnset >= holdOff)
            {
                swellPos = 0.0f;
                sinceOnset = 0;
                slowDb = fastDb;
            }

            float swellGain = 1.0f;

            if (params.swell > 0.0f && swellPos < swellSamples)
            {
                swellGain = 0.5f - 0.5f * std::cos (3.14159265f * swellPos / swellSamples);
                swellPos += 1.0f;
            }

            for (int c = 0; c < n; ++c)
            {
                auto& line = delayLine[(size_t) c];
                const float delayed = line[(size_t) writePos];
                line[(size_t) writePos] = ch[c][i];
                const float x = delayed * gLin * swellGain;
                ch[c][i] = lowpass[(size_t) c].process (a * std::tanh (x / a)) * lv;
            }

            if (++writePos >= lookahead)
                writePos = 0;
        }
    }

    int getLatencySamples() const { return lookahead; }

    /** The Level control's gain, with the make-up that keeps Level 5 as loud as off for a played phrase (tests/sustain_check.cpp measures it) whatever Sustain is. */
    static float levelFor (float level, float sustain)
    {
        const float lv = clamp01 (level);
        return std::min (1.0f, lv / 0.03f) * dbToGain ((lv - 0.5f) * 24.0f + matchDb (sustain));
    }

    static float matchDb (float sustain)
    {
        const float x = clamp01 (sustain) * 4.0f;
        const int i = std::min (3, (int) x);
        const float f = x - (float) i;
        return match[i] * (1.0f - f) + match[i + 1] * f;
    }

private:
    // Make-up in dB for Sustain 0, 2.5, 5, 7.5 and 10: what the phrase in tests/sustain_check.cpp (peak 0.35) needs to come out as loud as it went in.
    static constexpr float match[5] = { 0.1f, -0.8f, -1.0f, -0.9f, -0.5f };

    SustainParams params;
    double rate = 44100.0;
    int channels = 1;
    unsigned counter = 0;
    float lastRelease = -1.0f, gainUp = 0.01f;
    float envelope = 0.0f, gainDb = 0.0f, envUp = 0.01f, envDown = 0.001f, gainDown = 0.01f;
    Smoothed toneHz, levelGain, releaseTime, sustainAmount;
    std::array<detail::SVF, maxChannels> lowpass;
    std::array<std::vector<float>, maxChannels> delayLine;
    int lookahead = 132, writePos = 0, holdOff = 3528, sinceOnset = 3528;
    float fastEnv = 0.0f, fastUp = 0.1f, fastDown = 0.002f;
    float slowDb = -120.0f, slowCoef = 0.0002f, swellPos = 1.0e9f, swellSamples = 1.0f;
};
}
