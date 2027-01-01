/* Delay -- post-amp echo. */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
struct DelayParams
{
    float time     = 0.35f;   // 0 = 40 ms ... 1 = 1000 ms, exponential (so 0.35 is about 123 ms)
    float feedback = 0.3f;    // 0 = one repeat; 1 = just short of runaway (cap the gain below 1)
    float mix      = 0.3f;    // wet level beside the dry sound; 0 = no repeats at all
    float tone     = 0.6f;    // darkness of the repeats: 0 = very dark (~1.5 kHz lowpass) ... 1 = bright (~12 kHz)
    float timeMs   = 0.0f;    // if above 0, the delay time in ms (tempo mode), and `time` is ignored; held to 20 ms .. 2000 ms
    bool  pingPong = true;    // true: repeats alternate left and right; false: each side repeats itself (with a mono input, both sides the same)
    bool  analog   = false;   // true (and not ping-pong): a tape-style delay: centred, darker, the repeats soften and wobble a little
    float duckReturn = 0.5f;  // 0..1: how long the repeats take to swell back after you stop (0.11 s, 0.45 s at 0.5, 1.8 s); only matters with duck above 0
    float wobble   = 0.5f;    // 0..1: how far the Analog type's echo time drifts (0 steady, 0.5 = 0.7 ms at 0.55 Hz as it always was, 1 four times as far); Analog only
    float lowCut   = 0.0f;    // 0..1: the loop's highpass, 60 Hz at 0 (as it always was) up to 600 Hz at 1 (each repeat loses more of its low end than the last)
    float duck     = 0.0f;    // 0 = off (the repeats are untouched, bit for bit) ... 1 = the repeats dip by 30 dB while you play and swell back in the gaps
};

/** Note divisions for the tempo mode: name, and length in beats (a beat is a quarter note). */
inline constexpr int delayDivisionCount = 6;
inline constexpr const char* delayDivisionNames[delayDivisionCount] = { "1/4", "Dotted 1/8", "1/8", "1/8 triplet", "1/16", "Dotted 1/4" };
inline constexpr double delayDivisionBeats[delayDivisionCount] = { 1.0, 0.75, 0.5, 1.0 / 3.0, 0.25, 1.5 };
inline constexpr double delayMinMs = 20.0, delayMaxMs = 2000.0;

/** The delay time in ms for a tempo and a division, held to what the delay can do (so 40 BPM at dotted 1/4, 2250 ms, plays as 2000 ms). */
inline double delaySyncMs (double bpm, int division)
{
    const double beats = delayDivisionBeats[std::max (0, std::min (delayDivisionCount - 1, division))];
    const double ms = 60000.0 / std::max (1.0, bpm) * beats;
    return std::max (delayMinMs, std::min (delayMaxMs, ms));
}

/*  Mapping (documented for the UI):
      time      40 ms * 25^time  (so 0 = 40 ms, 0.5 = 200 ms, 1 = 1000 ms; the default 0.35 is 123 ms)
      feedback  loop gain = 0.95 * feedback; at 0 there is exactly one repeat, at 1 each repeat is only
                0.45 dB quieter than the last, a long slowly fading wash (and never a runaway)
      mix       dry stays at full level; the repeats are added at mix * 1.0. mix 0 is the input, bit for bit
      tone      a lowpass in the loop, 1.5 kHz * 8^tone (0 = 1.5 kHz, 1 = 12 kHz): every repeat after the
                first gets darker than the last, as with a tape or analogue delay. A highpass keeps the loop free of rumble: 60 Hz, or with lowCut 60 Hz * 10^lowCut (600 Hz at 1), so each repeat thins out.
    Ducking (duck above 0): the repeats you hear (not the ones inside the loop, which keep going) dip while you play and come back
    when you stop. A peak follower on the input (2 ms attack, 40 ms release) opens from -55 dBFS to -35 dBFS; the dip is duck * 30 dB
    at full level; the dip takes about 6 ms to arrive, then after a 150 ms hold the repeats swell back over about 0.45 s (duckReturn: 0.11 s at 0, 0.45 s at 0.5, 1.8 s at 1, the same time constant curve 0.45 s * 4^((r - 0.5) * 2)). At 0 the repeats are untouched.
    Wobble (Analog type only): the echo time drifts by 0.7 ms at 0.55 Hz times a factor; 0 holds it steady, 5 is the 0.7 ms the type always had, and each 1 of the
    knob is 1.32 times the last up to 2.8 ms at 10.
    Time can also come from a tempo (timeMs, see delaySyncMs). The longest delay is 2 s.
    Ping-pong off: the repeats are centred, one line feeding itself, the same on both sides.
    Stereo with ping-pong on: the repeats ping-pong. The input is summed to mono, the first repeat comes out of the left, the
    second out of the right, and so on (each pass through the loop scales by the feedback), so each side repeats at twice the delay time. The dry sound is not
    touched. With one channel it is a plain mono delay. Changing the time glides the delay line (about 150 ms),
    so you hear a tape-style pitch bend rather than a click. */
class Delay
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        size = 1;
        while ((double) size < rate * 2.05 + 8.0) size <<= 1;
        mask = size - 1;
        for (auto& l : line) l.assign ((size_t) size, 0.0f);
        timeSamples.setup (rate, 0.15);   mixAmount.setup (rate);   feedbackGain.setup (rate);   toneAmount.setup (rate);
        for (auto& f : loopLow) f.setup (detail::SVF::Lowpass, rate, 5000.0f, 0.7071f);
        for (auto& f : loopHigh) f.setupFor (rate);
        setParams (params);
        reset();
    }

    void reset()
    {
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        writePos = 0;
        for (auto& f : loopLow) f.reset();
        for (auto& f : loopHigh) f.reset();
        timeSamples.snap (timeSamples.getTarget());  mixAmount.snap (mixAmount.getTarget());
        feedbackGain.snap (feedbackGain.getTarget());  toneAmount.snap (toneAmount.getTarget());
        counter = 0;
        wobblePhase = 0.0f;
        softLow = 0.0f;
        duckLevel = 0.0f;  duckGain = 1.0f;  duckHold = 0;
    }

    void setParams (const DelayParams& p)
    {
        params = p;
        const double ms = p.timeMs > 0.0f ? std::max (delayMinMs, std::min (delayMaxMs, (double) p.timeMs))
                                          : 40.0 * std::pow (25.0, (double) clamp01 (p.time));
        timeSamples.setTarget ((float) (rate * 0.001 * ms));
        feedbackGain.setTarget (0.95f * clamp01 (p.feedback));
        mixAmount.setTarget (clamp01 (p.mix));
        toneAmount.setTarget (clamp01 (p.tone));
        duckDepthDb = 30.0f * clamp01 (p.duck);
        duckAttack = 1.0f - std::exp (-1.0f / (0.006f * (float) rate));
        duckRelease = 1.0f - std::exp (-1.0f / (0.45f * std::pow (4.0f, (clamp01 (p.duckReturn) - 0.5f) * 2.0f) * (float) rate));
        duckFollowUp = 1.0f - std::exp (-1.0f / (0.002f * (float) rate));
        duckFollowDown = 1.0f - std::exp (-1.0f / (0.040f * (float) rate));
        duckHoldSamples = (int) (0.15 * rate);
        const float w = clamp01 (p.wobble);
        loopHighHz = 60.0f * std::pow (10.0f, clamp01 (p.lowCut));   // exactly 60 at 0
        wobbleScale = w <= 0.0f ? 0.0f : std::pow (4.0f, (w - 0.5f) * 2.0f) * std::min (1.0f, w * 5.0f);   // exactly 1 at 0.5
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            const float t = timeSamples.next(), m = mixAmount.next(), fb = feedbackGain.next(), tn = toneAmount.next();

            if ((counter++ & 15) == 0)
                for (int c = 0; c < channels; ++c)
                {
                    loopLow[(size_t) c].set (1500.0f * std::pow (8.0f, tn), 0.7071f);
                    loopHigh[(size_t) c].set (loopHighHz, 0.7071f);
                }

            float input = ch[0][i];
            if (n == 2) input = 0.5f * (ch[0][i] + ch[1][i]);
            const float g = duckStep (n == 2 ? std::max (std::fabs (ch[0][i]), std::fabs (ch[1][i])) : std::fabs (ch[0][i]));

            if (n == 2 && ! params.pingPong && ! params.analog)
            {
                // Stereo: each side repeats itself (a mono input gives the same repeats on both sides).
                const float outL = read (0, t), outR = read (1, t);
                write (0, ch[0][i] + fb * condition (0, outL));
                write (1, ch[1][i] + fb * condition (1, outR));
                advance();
                ch[0][i] += g * m * outL;
                ch[1][i] += g * m * outR;
            }
            else if (n == 2 && ! params.pingPong)
            {
                // Analog: one line feeds itself, and both sides hear it. The repeats are softened (a gentle saturation), darker, and the time wobbles a little.
                wobblePhase += 0.55f / (float) rate;
                if (wobblePhase >= 1.0f) wobblePhase -= 1.0f;
                const float wobble = (float) rate * 0.0007f * wobbleScale * std::sin (6.2831853f * wobblePhase);
                const float out = read (0, std::max (1.0f, t + wobble));
                write (0, input + fb * soften (condition (0, out)));
                advance();
                ch[0][i] += g * m * out;
                ch[1][i] += g * m * out;
            }
            else if (n == 2 && params.pingPong)
            {
                // Ping-pong: left holds the input and the right's repeats; right holds the left's repeats.
                const float outL = read (0, t), outR = read (1, t);
                write (0, input + fb * condition (0, outR));
                write (1, fb * condition (1, outL));
                advance();
                ch[0][i] += g * m * outL;
                ch[1][i] += g * m * outR;
            }
            else
            {
                const float out = read (0, t);
                write (0, input + fb * condition (0, out));
                advance();
                ch[0][i] += g * m * out;
            }
        }
    }

    int getLatencySamples() const { return 0; }

private:
    /** The ducking gain for this sample, given the size of the input (1 exactly when ducking is off). */
    float duckStep (float in)
    {
        if (duckDepthDb <= 0.0f)
        {
            if (duckGain < 1.0f) duckGain += duckRelease * (1.0f - duckGain);
            if (duckGain > 0.9999f) duckGain = 1.0f;
            duckLevel = 0.0f;
            return duckGain;
        }
        duckLevel += (in > duckLevel ? duckFollowUp : duckFollowDown) * (in - duckLevel);
        const float db = 20.0f * std::log10 (duckLevel + 1e-9f);
        const float open = clamp01 ((db + 55.0f) * (1.0f / 20.0f));
        const float target = std::pow (10.0f, -duckDepthDb * open * 0.05f);
        if (target < duckGain)
        {
            duckGain += duckAttack * (target - duckGain);
            duckHold = duckHoldSamples;
        }
        else if (duckHold > 0)
            --duckHold;
        else
            duckGain += duckRelease * (target - duckGain);
        return duckGain;
    }

    float read (int c, float delay) const
    {
        const float pos = (float) writePos - delay;
        const float fl = std::floor (pos);
        const float f = pos - fl;
        const int i = (int) fl;
        const auto& l = line[(size_t) c];
        const float y0 = l[(size_t) ((i - 1) & mask)], y1 = l[(size_t) (i & mask)],
                    y2 = l[(size_t) ((i + 1) & mask)], y3 = l[(size_t) ((i + 2) & mask)];
        // Cubic Hermite.
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    void write (int c, float v) { line[(size_t) c][(size_t) writePos] = v; }
    void advance() { writePos = (writePos + 1) & mask; }

    /** Tape-style softening of a repeat: gentle saturation, a little darker again. */
    float soften (float v)
    {
        const float y = std::tanh (1.6f * v) * (1.0f / 1.6f) * 1.05f;
        softLow += 0.35f * (y - softLow);
        return softLow;
    }

    /** What the loop does to a repeat on its way back: lowpass and rumble highpass. */
    float condition (int c, float v)
    {
        return loopHigh[(size_t) c].process (loopLow[(size_t) c].process (v));
    }

    // Highpass wrapper: SVF's highpass output.
    struct HP
    {
        void set (float f, float q) { s.set (f, q); }
        void reset() { s.reset(); }
        void setupFor (double r) { s.setup (detail::SVF::Highpass, r, 60.0f, 0.7071f); }
        float process (float x) { return s.process (x); }
        detail::SVF s;
    };

    double rate = 44100.0;
    int channels = 1, size = 1, mask = 0, writePos = 0;
    unsigned counter = 0;
    float wobblePhase = 0.0f, softLow = 0.0f, wobbleScale = 1.0f, loopHighHz = 60.0f;
    float duckLevel = 0.0f, duckGain = 1.0f, duckDepthDb = 0.0f, duckAttack = 0.0f, duckRelease = 0.0f, duckFollowUp = 0.0f, duckFollowDown = 0.0f;
    int duckHold = 0, duckHoldSamples = 0;
    DelayParams params;
    Smoothed timeSamples, mixAmount, feedbackGain, toneAmount;
    std::array<std::vector<float>, maxChannels> line;
    std::array<detail::SVF, maxChannels> loopLow;
    std::array<HP, maxChannels> loopHigh;
};
}
