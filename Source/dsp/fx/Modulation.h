/* Modulation -- chorus, flanger and phaser in one block, picked by a Mode switch. Sits after the EQ and the tremolo by default
   (and can be dragged anywhere).

   One low-frequency oscillator (an LFO, a sine) sweeps the effect. The right channel's sweep runs behind the
   left's, so a stereo signal gets width; a mono signal just uses the left sweep.

   Chorus:  a copy of the sound, delayed 8 to 20 ms (the sweep moves it by up to 6 ms either way) and mixed under the dry. The moving
            delay detunes the copy a little, which thickens the note. No feedback.
   Flanger: the same, but delayed only 0.5 to 5 ms and fed back on itself (a fixed 50 percent), which gives the sweeping, jet-like comb.
   Phaser:  four all-pass stages sweeping from 300 Hz upward (up to 4.5 octaves), a fixed 40 percent fed back, mixed with the dry
            to give two moving notches.

   Rate is 0.1 Hz to 8 Hz (0.1 * 80^rate). Depth is how far the sweep goes (0 holds it still). Mix is how much of the effect is added: at
   0 nothing, at 1 the dry and the effect are half and half, so the level at low pitches stays the same and only the comb
   or notches change it. At Mix 0 the output is bit-exactly the input.

   Changing the Mode crossfades the old and new effect over 30 ms; the new one starts from silence, so there is no click. Rate, depth and
   mix are smoothed (20 ms). No latency, no allocation on the audio thread (the delay lines are sized in prepare). */
#pragma once
#include "LowCut.h"
#include "ChorusTypes.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>
#include "FxUtil.h"

namespace amp::fx
{
enum class ModMode : int { Chorus = 0, Flanger = 1, Phaser = 2 };
inline constexpr int modModeCount = 3;
inline constexpr const char* modModeNames[modModeCount] = { "Chorus", "Flanger", "Phaser" };

struct ModulationParams
{
    float rate  = 0.40f;   // 0..1: 0.1 Hz * 80^rate (0.4 = 0.6 Hz, 1 = 8 Hz)
    float depth = 0.50f;   // 0..1: how far the sweep goes, 0 = holds still
    float mix   = 0.60f;   // 0..1: 0 = nothing added, 1 = half dry, half effect
    int   mode  = 0;       // ModMode
    float feedback = -1.0f; // 0..1: how much of the effect is fed back (flanger, phaser); below 0 = the fixed amount the block always had
    float manual = 0.0f;    // 0..1: the flanger's starting delay, 0.5 ms (0, as it always was) up to 3.5 ms
    float width = 0.5f;     // 0..1: how far the right channel's sweep runs behind the left's, 0 = together (no width) through 0.5 = a quarter of a cycle (as it always was) to 1 = half a cycle (opposite)
    float hz = 0.0f;        // above 0: cycles a second, in place of rate (tempo mode)
    float lowCut = 0.0f;    // 0..1: a highpass on the effect only (the dry is not touched): off at 0, 64 Hz at 0.1, 566 Hz at 1 (the reverb's Low cut map); keeps the swirl off the low strings
    int   chorusType = 0;   // the Chorus pedal's type (chorusTypeNames): 0 Classic is the chorus it always was, the rest are the voicings in ChorusTypes.h
    float tone = 10.0f;     // the Chorus's Tone knob (0..10): a lowpass on the effect only, out of the path at 10 (chorusToneHz)
};

inline float modulationRateHz (float rate01) { return 0.1f * std::pow (80.0f, clamp01 (rate01)); }

/** Tempo mode: one sweep lasts this many beats (quarter notes, so a bar is 4). Longer than the tremolo's notes, because a sweep reads as a sweep at a bar or two. */
inline constexpr int modDivisionCount = 6;
inline constexpr const char* modDivisionNames[modDivisionCount] = { "2 bars", "1 bar", "1/2", "1/4", "Dotted 1/8", "1/8" };
inline constexpr double modDivisionBeats[modDivisionCount] = { 8.0, 4.0, 2.0, 1.0, 0.75, 0.5 };

/** Cycles a second for a tempo and a length: one sweep is one note. */
inline double modSyncHz (double bpm, int division)
{
    const double beats = modDivisionBeats[std::max (0, std::min (modDivisionCount - 1, division))];
    return std::max (0.0, bpm) / 60.0 / beats;
}

inline constexpr float modFlangerFeedback = 0.5f, modPhaserFeedback = 0.4f;

/** How long the chorus or flanger copy is delayed, in milliseconds, with the sweep at `lfo` (-1..1). */
inline float modDelayMs (int mode, float depth, float lfo, float manual = 0.0f)
{
    return mode == (int) ModMode::Flanger ? 0.5f + 3.0f * clamp01 (manual) + 4.5f * depth * (0.5f + 0.5f * lfo) : 14.0f + 6.0f * depth * lfo;
}

/** The feedback a Feedback knob (0..1) sets, or the block's fixed amount when `feedback` is below 0. Never over 0.9, so it cannot run away. */
inline float modFeedback (int mode, float feedback)
{
    const float fixedAmount = mode == (int) ModMode::Flanger ? modFlangerFeedback : mode == (int) ModMode::Phaser ? modPhaserFeedback : 0.0f;
    return mode == (int) ModMode::Chorus ? 0.0f : feedback < 0.0f ? fixedAmount : 0.9f * clamp01 (feedback);
}

/** Where the phaser's all-pass stages turn over, in Hz. */
inline float modPhaserHz (float depth, float lfo, double sampleRate)
{
    return std::min (300.0f * std::pow (2.0f, 4.5f * depth * (0.5f + 0.5f * lfo)), (float) sampleRate * 0.45f);
}

/** The block's gain at one pitch (linear, dry and effect together) with the sweep held at `lfo`; the same arithmetic the effect runs,
    used by the page's picture and by the tests. */
inline double modulationResponse (int mode, float mix, float depth, float lfo, double hz, double sampleRate, float feedbackKnob = -1.0f, float manual = 0.0f)
{
    using C = std::complex<double>;
    const double w = 2.0 * 3.14159265358979 * hz / sampleRate;
    const auto z = [w] (double k) { return std::polar (1.0, -w * k); };   // z^-k at this pitch
    const double wet = 0.5 * clamp01 (mix);
    C effect;

    if (mode == (int) ModMode::Phaser)
    {
        const double t = std::tan (3.14159265358979 * modPhaserHz (depth, lfo, sampleRate) / sampleRate), a = (t - 1.0) / (t + 1.0);
        const C stage = (C (a) + z (1.0)) / (C (1.0) + a * z (1.0));
        C all (1.0);

        for (int i = 0; i < 4; ++i)
            all *= stage;

        effect = all / (C (1.0) - (double) modFeedback (mode, feedbackKnob) * z (1.0) * all);
    }
    else
    {
        const double d = std::max (1.0, (double) modDelayMs (mode, depth, lfo, manual) * 0.001 * sampleRate);
        effect = mode == (int) ModMode::Flanger ? z (d) / (C (1.0) - (double) modFeedback (mode, feedbackKnob) * z (d + 1.0)) : z (d);
    }

    return std::abs ((1.0 - wet) + wet * effect);
}

class Modulation
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        lineSize = (int) std::ceil (sampleRate * 0.030) + 8;   // 30 ms of delay line

        for (int c = 0; c < maxChannels; ++c)
            for (int m = 0; m < 2; ++m)
                line[m][c].assign ((size_t) lineSize, 0.0f);

        for (auto& w : wetCut) w.prepare (rate);
        for (auto& t : toneCut) t.prepare (rate);
        bank.prepare (rate);
        rateSm.setup (rate);
        depthSm.setup (rate);
        mixSm.setup (rate);
        manualSm.setup (rate);
        feedbackSm.setup (rate);
        widthSm.setup (rate, 0.05);
        setParams (params);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < maxChannels; ++c)
        {
            for (int m = 0; m < 2; ++m)
                std::fill (line[m][c].begin(), line[m][c].end(), 0.0f);

            for (float& z : stage[c])
                z = 0.0f;

            feedback[0][c] = feedback[1][c] = phaserFeedback[c] = 0.0f;
        }

        for (auto& w : wetCut) w.reset();
        for (auto& t : toneCut) t.reset();
        bank.reset();
        curType = prevType = params.chorusType;
        typeFade = 1.0f;
        writePos = 0;
        phase = 0.0f;
        mode = current = params.mode;
        fade = 1.0f;
        rateSm.snap (rateSm.getTarget());
        depthSm.snap (depthSm.getTarget());
        mixSm.snap (mixSm.getTarget());
        manualSm.snap (manualSm.getTarget());
        feedbackSm.snap (feedbackSm.getTarget());
        widthSm.snap (widthSm.getTarget());
        meterPhase.store (0.0f, std::memory_order_relaxed);
    }

    void setParams (const ModulationParams& p)
    {
        params = p;
        params.mode = std::max (0, std::min (modModeCount - 1, p.mode));
        params.chorusType = std::max (0, std::min (chorusTypeCount - 1, p.chorusType));
        rateSm.setTarget ((p.hz > 0.0f ? std::min (16.0f, p.hz) : modulationRateHz (p.rate)) / (float) rate);
        depthSm.setTarget (clamp01 (p.depth));
        mixSm.setTarget (clamp01 (p.mix));
        manualSm.setTarget (clamp01 (p.manual));
        feedbackSm.setTarget (p.feedback < 0.0f ? -1.0f : clamp01 (p.feedback));
        widthSm.setTarget (clamp01 (p.width));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        // A change of mode: the new mode starts from nothing and the old one fades out under it.
        if (params.mode != current)
        {
            mode = current;                 // the one fading out
            current = params.mode;          // the one fading in
            fade = 0.0f;
            clearMode (current);
        }

        // A change of the Chorus's type: the new one starts from silence and the old one fades out under it (30 ms).
        if (params.mode == (int) ModMode::Chorus && params.chorusType != curType)
        {
            prevType = curType;
            curType = params.chorusType;
            typeFade = 0.0f;
            bank.start (curType);
        }

        const float fadeStep = 1.0f / (float) std::max (1.0, rate * 0.030);

        for (int c = 0; c < n; ++c)
            wetCut[(size_t) c].setKnob (10.0f * clamp01 (params.lowCut));

        const bool cutting = wetCut[0].active() || (n > 1 && wetCut[1].active());

        // The Chorus's Tone: a lowpass on the effect only, off the path at 10.
        const bool isChorus = current == (int) ModMode::Chorus;

        for (int c = 0; c < n; ++c)
            toneCut[(size_t) c].setKnob (isChorus ? params.tone : 10.0f);

        const bool toning = isChorus && (toneCut[0].active() || (n > 1 && toneCut[1].active()));

        for (int i = 0; i < numSamples; ++i)
        {
            const float inc = rateSm.next();
            phase += inc;

            if (phase >= 1.0f)
                phase -= std::floor (phase);

            const float depth = depthSm.next();
            const float mix = mixSm.next();
            curManual = manualSm.next();
            curFeedback = feedbackSm.next();
            const float rightBehind = 0.5f * widthSm.next();   // in cycles: 0.25 at the default width
            const bool fading = fade < 1.0f;
            const bool typed = isChorus && (curType != 0 || typeFade < 1.0f);   // a chorus type other than Classic is (or was just) running

            if (typed)
            {
                if (curType != 0)
                    bank.advance (curType, inc);

                if (typeFade < 1.0f && prevType != 0)
                    bank.advance (prevType, inc);
            }

            for (int c = 0; c < n; ++c)
            {
                const float lfo = std::sin (6.2831853f * (phase - (c == 1 ? rightBehind : 0.0f)));   // -1..1
                const float x = ch[c][i];
                float wet = typed ? typedWet (c, x, lfo, depth, rightBehind) : renderMode (current, c, x, lfo, depth);

                if (fading)
                    wet = renderMode (mode, c, x, lfo, depth) * (1.0f - fade) + wet * fade;

                if (toning)
                    wet = toneCut[(size_t) c].processSample (wet);

                if (cutting)
                    wet = wetCut[(size_t) c].processSample (wet);

                const float w = 0.5f * mix;
                ch[c][i] = mix <= 0.0f ? x : x * (1.0f - w) + wet * w;
            }

            if (fading)
                fade = std::min (1.0f, fade + fadeStep);

            if (typed && typeFade < 1.0f)
                typeFade = std::min (1.0f, typeFade + fadeStep);

            if (++writePos >= lineSize)
                writePos = 0;
        }

        meterPhase.store (phase, std::memory_order_relaxed);
    }

    int getLatencySamples() const { return 0; }

    /** Where the sweep is in its cycle (0..1), for the page. Written by the audio thread. */
    float getPhase() const { return meterPhase.load (std::memory_order_relaxed); }

private:
    /** The effect alone (no dry) for one sample of one channel. Chorus and flanger have a line each, so they can fade into one another. */
    float renderMode (int m, int c, float x, float lfo, float depth)
    {
        if (m == (int) ModMode::Phaser)
            return phaser (c, x, lfo, depth);

        const int which = m == (int) ModMode::Flanger ? 1 : 0;
        const float delayMs = modDelayMs (m, depth, lfo, curManual);
        const float fb = modFeedback (m, curFeedback);
        auto& buf = line[which][c];
        const float d = std::max (1.0f, std::min ((float) (lineSize - 4), delayMs * 0.001f * (float) rate));

        // Read d samples behind the write position with a 4-point (Hermite) interpolation.
        const float readPos = (float) writePos - d;
        const int whole = (int) std::floor (readPos);
        const float f = readPos - (float) whole;
        const auto at = [&] (int k) { k %= lineSize; if (k < 0) k += lineSize; return buf[(size_t) k]; };
        const float y0 = at (whole - 1), y1 = at (whole), y2 = at (whole + 1), y3 = at (whole + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        const float out = ((c3 * f + c2) * f + c1) * f + y1;

        buf[(size_t) writePos] = x + flush (fb * feedback[which][c]);
        feedback[which][c] = flush (out);
        return out;
    }

    /** The Chorus with a type picked: Classic (the original voice) or one of the banks, crossfaded for 30 ms after a change. The banks read the
        same 30 ms line Classic writes, so the input goes into it here. */
    float typedWet (int c, float x, float lfo, float depth, float behind)
    {
        auto& buf = line[0][c];
        buf[(size_t) writePos] = x;   // the same sample Classic writes (it has no feedback)

        const auto one = [&] (int t)
        {
            return t == 0 ? renderMode ((int) ModMode::Chorus, c, x, lfo, depth) : bank.wet (t, c, buf.data(), lineSize, writePos, behind, depth);
        };

        float wet = one (curType);

        if (typeFade < 1.0f)
            wet = one (prevType) * (1.0f - typeFade) + wet * typeFade;

        return wet;
    }

    float phaser (int c, float x, float lfo, float depth)
    {
        const float hz = modPhaserHz (depth, lfo, rate);
        const float t = std::tan (3.14159265f * hz / (float) rate);
        const float a = (t - 1.0f) / (t + 1.0f);
        float v = x + modFeedback ((int) ModMode::Phaser, curFeedback) * phaserFeedback[c];

        for (float& z : stage[c])
        {
            const float y = a * v + z;      // first-order all-pass, direct form II transposed
            z = flush (v - a * y);
            v = y;
        }

        phaserFeedback[c] = flush (v);
        return v;
    }

    void clearMode (int m)
    {
        for (int c = 0; c < maxChannels; ++c)
        {
            if (m == (int) ModMode::Phaser)
            {
                for (float& z : stage[c])
                    z = 0.0f;

                phaserFeedback[c] = 0.0f;
            }
            else
            {
                const int which = m == (int) ModMode::Flanger ? 1 : 0;
                std::fill (line[which][c].begin(), line[which][c].end(), 0.0f);
                feedback[which][c] = 0.0f;
            }
        }
    }

    static float flush (float v) { return std::abs (v) < 1.0e-20f ? 0.0f : v; }

    double rate = 44100.0;
    int channels = 1;
    int lineSize = 1500, writePos = 0;
    ModulationParams params;
    Smoothed rateSm, depthSm, mixSm, manualSm, feedbackSm, widthSm;
    float curManual = 0.0f, curFeedback = -1.0f;
    std::vector<float> line[2][maxChannels];
    float feedback[2][maxChannels] {};
    float stage[maxChannels][4] {};
    float phaserFeedback[maxChannels] {};
    ReverbLowCut wetCut[maxChannels];
    ChorusTone toneCut[maxChannels];
    ChorusBank bank;
    int curType = 0, prevType = 0;
    float typeFade = 1.0f;
    float phase = 0.0f;
    int mode = 0, current = 0;
    float fade = 1.0f;
    std::atomic<float> meterPhase { 0.0f };
};
}
