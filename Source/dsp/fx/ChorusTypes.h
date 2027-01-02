/* ChorusTypes -- the voicings the Chorus pedal can take besides Classic (the chorus it always was).

   Single  One short voice (6.5 ms), dark and smooth: a low cut at 80 Hz and a high cut at 7 kHz on the effect.
   Triple  Three voices (6, 8 and 10 ms) a third of a cycle apart, summed: lusher, and the three combs smear each other so there is less
           of the flanger edge at a high Mix.
   Warm    Two voices (7 ms) half a cycle apart, one mostly left and one mostly right.
   Wide    Three voices (8, 11 and 14 ms) a little different in speed, with a slow random wander on each; one left, one in the middle, one
           right. The middle voice is heard on both sides.

   Each type has its own fixed voicing (a low cut and a high cut on the effect, as a real chorus's delay chips do), and every voice is level
   matched, so changing type does not change the loudness much. The voices share the delay line the Chorus already has (30 ms). Only the
   chosen type runs; a change of type crossfades over 30 ms. Width, tempo sync, Low cut, Tone and Mix work with every type (they live in
   Modulation). No allocation; no latency. */
#pragma once
#include "../AmpDSP.h"
#include "FxUtil.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace amp::fx
{
inline constexpr int chorusTypeCount = 5;   // Classic, Single, Triple, Warm, Wide
inline constexpr const char* chorusTypeNames[chorusTypeCount] = { "Classic", "Single", "Triple", "Warm", "Wide" };

struct ChorusVoicing
{
    int   voices;
    float centreMs[3];
    float sweepMs;        // how far each voice swings either way at full Depth
    float phase[3];       // where in the cycle each voice starts (turns)
    float speed[3];       // each voice's rate against the Rate knob
    float toLeft[3];      // how much of each voice reaches the left and the right output
    float toRight[3];
    float lowCutHz, highCutHz;
    float drift;          // how far a voice's speed wanders, as a fraction (0 = not at all)
    float trimDb;
};

/** Index 0 (Classic) is not used here: Classic is the original single voice, run by Modulation itself. */
inline constexpr ChorusVoicing chorusVoicings[chorusTypeCount] =
{
    { 0, { 0, 0, 0 },      0.0f, { 0, 0, 0 },                  { 1, 1, 1 },              { 0, 0, 0 },          { 0, 0, 0 },            0.0f,   0.0f,     0.0f,  0.0f },
    { 1, { 6.5f, 0, 0 },   3.3f, { 0, 0, 0 },                  { 1, 1, 1 },              { 1, 0, 0 },          { 1, 0, 0 },            80.0f,  7000.0f,  0.0f,  0.0f },
    { 3, { 6, 8, 10 },     3.3f, { 0, 1.0f / 3, 2.0f / 3 },    { 1, 1, 1 },              { 1, 1, 1 },          { 1, 1, 1 },            90.0f,  7000.0f,  0.0f,  0.0f },
    { 2, { 7, 7, 0 },      3.6f, { 0, 0.5f, 0 },               { 1, 1, 1 },              { 1, 0.2f, 0 },       { 0.2f, 1, 0 },         100.0f, 7000.0f,  0.0f,  0.0f },
    { 3, { 8, 11, 14 },    3.3f, { 0, 1.0f / 3, 2.0f / 3 },    { 1, 1.07f, 0.93f },      { 1, 0.7f, 0.25f },   { 0.25f, 0.7f, 1 },     150.0f, 13000.0f, 0.05f, 0.3f },
};

/** The voices that reach an output (a voice with no weight on either side would be skipped, and never heard). */
inline int chorusVoicesHeard (int type)
{
    const auto& v = chorusVoicings[std::max (1, std::min (chorusTypeCount - 1, type))];
    int n = 0;

    for (int i = 0; i < v.voices; ++i)
        if (v.toLeft[i] != 0.0f || v.toRight[i] != 0.0f)
            ++n;

    return n;
}

class ChorusBank
{
public:
    void prepare (double sampleRate)
    {
        rate = sampleRate;

        for (int t = 1; t < chorusTypeCount; ++t)
        {
            const auto& v = chorusVoicings[t];

            for (int o = 0; o < 2; ++o)
            {
                auto& s = state[t][o];
                s.high[0].setup (detail::SVF::Highpass, rate, v.lowCutHz, 0.5412f);    // two stages of a 4th-order Butterworth highpass
                s.high[1].setup (detail::SVF::Highpass, rate, v.lowCutHz, 1.3066f);
                s.low.setup (detail::SVF::Lowpass, rate, v.highCutHz, 0.7071f);
            }

            float power = 0.0f, powerR = 0.0f;

            for (int i = 0; i < v.voices; ++i)
            {
                power += v.toLeft[i] * v.toLeft[i];
                powerR += v.toRight[i] * v.toRight[i];
            }

            gain[t] = dbToGain (v.trimDb) / std::sqrt (std::max (power, powerR));
        }

        reset();
    }

    void reset()
    {
        for (int t = 1; t < chorusTypeCount; ++t)
            start (t);
    }

    /** A type is about to be heard: its voices start at their places in the cycle and its filters from silence. */
    void start (int t)
    {
        if (t < 1 || t >= chorusTypeCount)
            return;

        const auto& v = chorusVoicings[t];

        for (int i = 0; i < 3; ++i)
        {
            auto& vs = voice[t][i];
            vs.phase = v.phase[i];
            vs.seed = 0x9e3779b9u + (std::uint32_t) (t * 977 + i * 31);
            vs.from = vs.to = 0.0f;
            vs.along = 0.0f;
            vs.rate = 0.2f;

            if (v.drift > 0.0f)
            {
                vs.from = random (vs);
                vs.to = random (vs);
            }

            vs.wander = 0.0f;
        }

        for (int o = 0; o < 2; ++o)
        {
            state[t][o].high[0].reset();
            state[t][o].high[1].reset();
            state[t][o].low.reset();
        }
    }

    /** Once a sample, for every type that is being heard: `inc` is the Rate in cycles a sample. */
    void advance (int t, float inc)
    {
        const auto& v = chorusVoicings[t];

        for (int i = 0; i < v.voices; ++i)
        {
            auto& vs = voice[t][i];

            if (v.drift > 0.0f)
            {
                vs.along += vs.rate / (float) rate;

                if (vs.along >= 1.0f)
                {
                    vs.along -= 1.0f;
                    vs.from = vs.to;
                    vs.to = random (vs);
                    vs.rate = 0.2f * (1.0f + 0.25f * random (vs));
                }

                const float s = vs.along * vs.along * (3.0f - 2.0f * vs.along);
                vs.wander = (vs.from + (vs.to - vs.from) * s) * v.drift;
            }

            vs.phase += (double) (inc * v.speed[i] * (1.0f + vs.wander));
            vs.phase -= std::floor (vs.phase);
        }
    }

    /** The effect alone for one output side (o = 0 left, 1 right), reading that side's delay line `buf` (the newest sample is at `writePos`).
        `behind` is how far (in turns) the right side's sweep runs behind the left's; `depth` is 0..1. */
    float wet (int t, int o, const float* buf, int lineSize, int writePos, float behind, float depth)
    {
        const auto& v = chorusVoicings[t];
        float sum = 0.0f;

        for (int i = 0; i < v.voices; ++i)
        {
            const float w = o == 0 ? v.toLeft[i] : v.toRight[i];

            if (w == 0.0f)
                continue;

            const auto& vs = voice[t][i];
            const float turns = (float) vs.phase - (o == 1 ? behind : 0.0f);
            const float lfo = std::sin (6.2831853f * turns) + vs.wander;
            const float ms = v.centreMs[i] + v.sweepMs * depth * lfo;
            const float d = std::max (1.0f, std::min ((float) (lineSize - 4), ms * 0.001f * (float) rate));
            sum += w * read (buf, lineSize, writePos, d);
        }

        auto& s = state[t][o];
        return s.low.process (s.high[1].process (s.high[0].process (sum * gain[t])));
    }

private:
    struct Voice { double phase = 0.0; float from = 0.0f, to = 0.0f, along = 0.0f, rate = 0.2f, wander = 0.0f; std::uint32_t seed = 1; };
    struct Side { detail::SVF high[2], low; };

    static float random (Voice& vs)
    {
        vs.seed ^= vs.seed << 13;
        vs.seed ^= vs.seed >> 17;
        vs.seed ^= vs.seed << 5;
        return (float) (std::int32_t) vs.seed / 2147483648.0f;
    }

    /** `d` samples behind the newest sample, 4-point (Hermite) interpolation. */
    static float read (const float* buf, int size, int writePos, float d)
    {
        const float readPos = (float) writePos - d;
        const int whole = (int) std::floor (readPos);
        const float f = readPos - (float) whole;
        const auto at = [&] (int k) { k %= size; if (k < 0) k += size; return buf[k]; };
        const float y0 = at (whole - 1), y1 = at (whole), y2 = at (whole + 1), y3 = at (whole + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    double rate = 48000.0;
    Voice voice[chorusTypeCount][3];
    Side state[chorusTypeCount][2];
    float gain[chorusTypeCount] {};
};

/** The Chorus pedal's Mix knob (0..1) as an amount of the block's Mix (0..1, where 1 is half dry, half effect). The block's own Mix is linear, so the first
    half of the knob did little: the chorus was a faint thickening until the knob was nearly full. This curve makes it clearly there by 2 or 3 on the knob, a
    full chorus around 5 and the same as before at 10. `chorusMixKnobFor` is its inverse: the knob setting that gives what an older rig's Mix gave. */
inline float chorusMixAmount (float knob01) { return 1.0f - std::pow (1.0f - clamp01 (knob01), 2.4f); }
inline float chorusMixKnobFor (float old01)  { return 1.0f - std::pow (1.0f - clamp01 (old01), 1.0f / 2.4f); }

/** The Chorus's Tone: a lowpass on the effect only. Wide open (10) it is out of the signal path and the effect is untouched. */
inline float chorusToneHz (float knob)
{
    const float k = std::max (0.0f, std::min (10.0f, knob));
    return k >= 9.95f ? 0.0f : 1400.0f * std::pow (2.0f, 0.38f * k);   // 1.4 kHz at 0, 5.1 kHz at 5, 19 kHz at 9.9
}

/** The Chorus's gain at one pitch (the left side, dry and effect together) with the sweep at `phase` (turns): the same arithmetic as the effect, for the
    page's picture. Classic is the single 14 ms voice; the other types add up their voices and pass them through their own low and high cut; Tone, if it is
    in the path, takes the highs off the effect too. */
inline double chorusResponse (int type, float mix, float depth, float phase, double hz, double sampleRate, float toneKnob)
{
    using C = std::complex<double>;
    const double pi = 3.14159265358979, w = 2.0 * pi * hz / sampleRate, wet = 0.5 * clamp01 (mix);
    const auto z = [w] (double k) { return std::polar (1.0, -w * k); };
    const auto lowpass = [&] (double fc, double q)
    {
        const C s (0.0, std::tan (w * 0.5) / std::tan (pi * std::min (fc, sampleRate * 0.45) / sampleRate));
        return C (1.0) / (s * s + s / q + 1.0);
    };
    const auto highpass = [&] (double fc, double q)
    {
        const C s (0.0, std::tan (w * 0.5) / std::tan (pi * std::min (fc, sampleRate * 0.45) / sampleRate));
        return s * s / (s * s + s / q + 1.0);
    };

    C effect;

    if (type <= 0 || type >= chorusTypeCount)
    {
        const double ms = 14.0 + 6.0 * depth * std::sin (2.0 * pi * phase);
        effect = z (std::max (1.0, ms * 0.001 * sampleRate));
    }
    else
    {
        const auto& v = chorusVoicings[type];
        double power = 0.0, powerR = 0.0;
        C sum (0.0);

        for (int i = 0; i < v.voices; ++i)
        {
            power += (double) v.toLeft[i] * v.toLeft[i];
            powerR += (double) v.toRight[i] * v.toRight[i];
            const double ms = v.centreMs[i] + v.sweepMs * depth * std::sin (2.0 * pi * (phase + v.phase[i]));
            sum += (double) v.toLeft[i] * z (std::max (1.0, ms * 0.001 * sampleRate));
        }

        effect = sum * ((double) dbToGain (v.trimDb) / std::sqrt (std::max (power, powerR)))
                     * highpass (v.lowCutHz, 0.5412) * highpass (v.lowCutHz, 1.3066) * lowpass (v.highCutHz, 0.7071);
    }

    const float toneHz = chorusToneHz (toneKnob);

    if (toneHz > 0.0f)
        effect *= lowpass (toneHz, 0.7071);

    return std::abs ((1.0 - wet) + wet * effect);
}

class ChorusTone
{
public:
    void prepare (double sampleRate) { rate = sampleRate; reset(); }

    void reset()
    {
        filter.setup (detail::SVF::Lowpass, rate, 20000.0f, 0.7071f);
        filter.reset();
        hz = 20000.0f;
        target = 0.0f;
        primed = false;
    }

    /** Once a block. The cutoff glides (in pitch); open, it glides up and then steps out of the path. */
    void setKnob (float knob)
    {
        target = chorusToneHz (knob);
        const float aim = target > 0.0f ? target : 20000.0f;

        if (! primed)
        {
            primed = true;
            hz = aim;
            filter.set (hz, 0.7071f);
        }
        else if (aim != hz)
        {
            hz = std::exp (std::log (hz) + 0.25f * (std::log (aim) - std::log (hz)));

            if (std::fabs (std::log (hz / aim)) < 0.01f)
                hz = aim;

            filter.set (hz, 0.7071f);
        }
    }

    bool active() const { return target > 0.0f || hz < 19000.0f; }
    float processSample (float x) { return filter.process (x); }

private:
    detail::SVF filter;
    double rate = 48000.0;
    float hz = 20000.0f, target = 0.0f;
    bool primed = false;
};
}
