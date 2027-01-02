/* Color -- the amount of "character" the sound gets after the amp and the cabinet.

   One control (0 to 10) and three flavours. At 0 the block is not in the sound at all: the samples pass through untouched (bit for bit), so a rig
   that never heard of Color sounds exactly as it did. Turning it up adds a little saturation that is built from the sound itself:

     Tape     the upper mids are lifted, pushed through a slightly lopsided soft clipper, and put back down again, so the highs of the new overtones are
              softened; with more colour the top gets a touch darker and the low end a touch fuller. Warm, thick, a little compressed.
     Tube     the lows are kept out of the clipper (no mud); the clipper is lopsided, and a little less so when you play hard (the bias sags), which gives
              even overtones that breathe with your picking; a soft bump around 550 Hz adds body.
     Exciter  only the top (from about 3.8 kHz, falling towards 2.6 kHz as it is turned up) is clipped; what comes out is just the new overtones, softened
              above 11 kHz, and added to the untouched sound. Air and bite, no change below.

   How it is built (ordinary techniques, written for this program):
     - the clipper is  y = (tanh(d*x + b) - tanh(b)) / (d * (1 - tanh(b)^2))   so that small signals pass at exactly the same level (the slope at 0 is 1)
       and the clipper only adds what it does to bigger ones; what is added is (y - x), the "residual";
     - the clipper runs at twice the sample rate (a 39-tap Kaiser half-band filter up and down) so its overtones do not fold back as harsh aliasing;
       that filter delays the sound by 19 samples (0.4 ms), so the untouched sound is delayed by the same amount before the residual is added;
     - at 0 the block is bypassed with no delay; on the way in and out there is a 30 ms crossfade, so there is no click;
     - each flavour is level-matched against the untouched sound (measured, see tests/color_check.cpp), so turning it up changes the character and
       not the loudness;
     - a change of flavour is a 20 ms crossfade (all three run the whole time the block is in, so the one faded in is already settled).

   Rules: process() on the audio thread, no allocation, no locks. One or two channels, each with its own state. */
#pragma once
#include "FxUtil.h"

#include <array>
#include <cmath>

namespace amp::fx
{
struct ColorParams
{
    int   mode = 0;        // 0 Tape, 1 Tube, 2 Exciter
    float amount = 0.0f;   // 0 (off, exact) to 1 (10 on the knob)
};

namespace colordetail
{
constexpr double kPi = 3.14159265358979323846;

/** A biquad in transposed direct form II; coefficients from the well-known Audio EQ Cookbook formulas. */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    void setRaw (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = nb0 / na0;  b1 = nb1 / na0;  b2 = nb2 / na0;  a1 = na1 / na0;  a2 = na2 / na0;
    }

    float process (float xf)
    {
        const double x = xf;
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }

    // Shelves with slope 1, peaking bell, and the two 2nd-order passes. `rate` is the host rate.
    void highShelf (double rate, double f, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2 * kPi * f / rate, c = std::cos (w), s = std::sin (w);
        const double alpha = s / 2.0 * std::sqrt (2.0), r = 2.0 * std::sqrt (A) * alpha;
        setRaw (A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r),
                (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r);
    }

    void lowShelf (double rate, double f, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2 * kPi * f / rate, c = std::cos (w), s = std::sin (w);
        const double alpha = s / 2.0 * std::sqrt (2.0), r = 2.0 * std::sqrt (A) * alpha;
        setRaw (A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r),
                (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r);
    }

    void peak (double rate, double f, double q, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2 * kPi * f / rate, c = std::cos (w), alpha = std::sin (w) / (2 * q);
        setRaw (1 + alpha * A, -2 * c, 1 - alpha * A, 1 + alpha / A, -2 * c, 1 - alpha / A);
    }

    void highpass (double rate, double f, double q)
    {
        const double w = 2 * kPi * f / rate, c = std::cos (w), alpha = std::sin (w) / (2 * q);
        setRaw ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    void lowpass (double rate, double f, double q)
    {
        const double w = 2 * kPi * f / rate, c = std::cos (w), alpha = std::sin (w) / (2 * q);
        setRaw ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    /** The exact opposite of `other`: what it does is undone. (Numerator and denominator swapped.) */
    void inverseOf (const Biquad& other)
    {
        setRaw (1.0, other.a1, other.a2, other.b0, other.b1, other.b2);
    }
};

/** A plain one-pole low pass (for splitting off the bass and for the DC blocker). */
struct OnePole
{
    float a = 0.0f, z = 0.0f;
    void set (double rate, double f) { a = (float) (1.0 - std::exp (-2.0 * kPi * f / rate)); }
    float low (float x) { z += a * (x - z); return z; }
    void reset() { z = 0.0f; }
};

/** A fixed delay of `taps` samples (up to 32). */
struct Delay
{
    std::array<float, 32> buf {};
    int pos = 0;

    void reset() { buf.fill (0.0f); pos = 0; }

    float push (float x, int taps)
    {
        const float out = buf[(size_t) ((pos - taps) & 31)];
        buf[(size_t) (pos & 31)] = x;
        ++pos;
        return out;
    }
};

/** The lopsided soft clipper: the same level as the input for small signals, (tanh(d*x + b) - tanh(b)) / (d * sech^2(b)). */
inline float clip (float x, float drive, float bias, float zero, float norm)
{
    return (std::tanh (x * drive + bias) - zero) * norm;
}

/** Twice the sample rate, with a Kaiser half-band filter each way. The delay of the whole round trip is `latency` host samples. */
class Oversampler2x
{
public:
    static constexpr int taps = 39, centre = 19, latency = 19;

    Oversampler2x()
    {
        const double beta = 7.5;
        double total = 0.0;
        std::array<double, taps> h {};
        for (int i = 0; i < taps; ++i)
        {
            const double m = (double) (i - centre), r = m / (double) centre;
            const double win = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
            const double sinc = m == 0.0 ? 0.5 : std::sin (kPi * m * 0.5) / (kPi * m);
            h[(size_t) i] = sinc * win;
            total += h[(size_t) i];
        }
        for (int i = 0; i < taps; ++i)
            kernel[(size_t) i] = (float) (h[(size_t) i] / total);
    }

    void reset() { up.fill (0.0f); down.fill (0.0f); upPos = downPos = 0; }

    /** Puts in one sample and gives the two samples at twice the rate. */
    void upsample (float x, float* out)
    {
        upPos = (upPos + 1) & 63;
        up[(size_t) upPos] = x;
        float e = 0.0f, o = 0.0f;
        for (int k = 0; 2 * k < taps; ++k)
            e += kernel[(size_t) (2 * k)] * up[(size_t) ((upPos - k) & 63)];
        for (int k = 0; 2 * k + 1 < taps; ++k)
            o += kernel[(size_t) (2 * k + 1)] * up[(size_t) ((upPos - k) & 63)];
        out[0] = 2.0f * e;
        out[1] = 2.0f * o;
    }

    /** Takes the two samples (in time order) and gives the one sample at the host rate. */
    float decimate (float first, float second)
    {
        downPos = (downPos + 1) & 63;
        down[(size_t) downPos] = first;
        float y = 0.0f;
        for (int i = 0; i < taps; ++i)
            y += kernel[(size_t) i] * down[(size_t) ((downPos - i) & 63)];
        downPos = (downPos + 1) & 63;
        down[(size_t) downPos] = second;
        return y;
    }

private:
    static double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 60; ++k)
        {
            term *= (x * 0.5) / (double) k;
            sum += term * term;
        }
        return sum;
    }

    std::array<float, taps> kernel {};
    std::array<float, 64> up {}, down {};
    int upPos = 0, downPos = 0;
};
}   // namespace colordetail

class Color
{
public:
    static constexpr int numModes = 3;
    static constexpr int latencySamples = colordetail::Oversampler2x::latency;

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        rate = sampleRate;
        amountSmooth.setup (rate, 0.02);
        reset();
    }

    void reset()
    {
        for (auto& c : chan)
            c.reset();

        amountSmooth.snap (params.amount);
        engaged = params.amount > 0.0f ? 1.0f : 0.0f;

        for (int m = 0; m < numModes; ++m)
            weight[(size_t) m] = m == params.mode ? 1.0f : 0.0f;

        coeffCounter = 0;
    }

    void setParams (const ColorParams& p)
    {
        params.mode = std::max (0, std::min (numModes - 1, p.mode));
        params.amount = clamp01 (p.amount);
        amountSmooth.setTarget (params.amount);
    }

    /** True when the block leaves the samples alone (amount at 0 and faded out). */
    bool isNeutral() const { return params.amount == 0.0f && amountSmooth.settled() && engaged == 0.0f; }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        if (isNeutral())
            return;   // not touched at all

        const int n = std::min (numChannels, (int) chan.size());

        if (engaged == 0.0f && params.amount > 0.0f)
        {
            // Coming in from off: start every voice clean so it never replays an old tail.
            for (auto& c : chan)
                c.reset();

            for (int m = 0; m < numModes; ++m)
                weight[(size_t) m] = m == params.mode ? 1.0f : 0.0f;
        }

        const float engageStep = (float) (1.0 / (rate * 0.030)), modeStep = (float) (1.0 / (rate * 0.020));

        for (int i = 0; i < numSamples; ++i)
        {
            const float a = amountSmooth.next();

            if ((coeffCounter++ & 15) == 0)
                updateCoefficients (a);

            const bool want = params.amount > 0.0f || a > 0.0f;
            engaged = want ? std::min (1.0f, engaged + engageStep) : std::max (0.0f, engaged - engageStep);

            for (int m = 0; m < numModes; ++m)
            {
                const float target = m == params.mode ? 1.0f : 0.0f;
                auto& w = weight[(size_t) m];
                w = w < target ? std::min (target, w + modeStep) : std::max (target, w - modeStep);
            }

            float sum = 0.0f;
            for (float w : weight) sum += w;
            const float norm = sum > 0.0f ? 1.0f / sum : 0.0f;

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                const float x = ch[c][i];
                const float dry = s.dryDelay.push (x, latencySamples);
                float active = 0.0f;

                // All three keep running while the block is in, so a flavour that is faded in has been listening all along (a cold filter would start with a thump).
                const float t = tape (s, x, dry, a), u = tube (s, x, dry, a), e = exciter (s, x, dry, a);
                active = norm * (weight[0] * t + weight[1] * u + weight[2] * e);

                ch[c][i] = x + engaged * (active - x);
            }
        }
    }

private:
    using Biquad = colordetail::Biquad;

    struct Chan
    {
        colordetail::Delay dryDelay, tubeDelay, exciterDelay;
        // Tape
        Biquad emphasis, deemphasis, dull, fuller;
        colordetail::OnePole tapeDc;
        colordetail::Oversampler2x tapeOs;
        // Tube
        colordetail::OnePole bassSplit, tubeDc;
        Biquad body, tubeTop;
        colordetail::Oversampler2x tubeOs;
        float envelope = 0.0f;
        // Exciter
        Biquad top, softTop, air;
        colordetail::OnePole exciterDc;
        colordetail::Oversampler2x exciterOs;

        void reset()
        {
            dryDelay.reset();  tubeDelay.reset();  exciterDelay.reset();
            emphasis.reset();  deemphasis.reset();  dull.reset();  fuller.reset();  tapeDc.reset();  tapeOs.reset();
            bassSplit.reset();  tubeDc.reset();  body.reset();  tubeTop.reset();  tubeOs.reset();  envelope = 0.0f;
            top.reset();  softTop.reset();  air.reset();  exciterDc.reset();  exciterOs.reset();
        }
    };

    // The measured loudness correction, in dB, at amount 0, 1, ... 10 for Tape, Tube and Exciter (filled in by tests/color_check.cpp).
    static constexpr float compDb[3][11] = {
        { 0.00f, 0.03f, 0.05f, 0.07f, 0.10f, 0.13f, 0.20f, 0.33f, 0.60f, 1.13f, 2.06f },
        { 0.00f, -0.87f, -1.58f, -2.26f, -2.93f, -3.58f, -4.23f, -4.87f, -5.48f, -6.01f, -6.30f },
        { 0.00f, -0.11f, -0.22f, -0.33f, -0.45f, -0.59f, -0.74f, -0.91f, -1.11f, -1.36f, -1.73f } };

    static float compensation (int mode, float a)
    {
        const float pos = a * 10.0f;
        const int i = std::min (9, (int) pos);
        const float f = pos - (float) i;
        return dbToGain (compDb[mode][i] * (1.0f - f) + compDb[mode][i + 1] * f);
    }

    void updateCoefficients (float a)
    {
        const double r = rate;
        const double tone = std::pow ((double) a, 0.85);

        for (auto& s : chan)
        {
            s.emphasis.highShelf (r, 2500.0, 6.0);
            s.deemphasis.inverseOf (s.emphasis);
            s.dull.highShelf (r, 4500.0, -12.0 * tone);
            s.fuller.lowShelf (r, 110.0, 7.0 * tone);
            s.tapeDc.set (r, 12.0);
            s.bassSplit.set (r, 120.0);
            s.tubeDc.set (r, 12.0);
            s.body.peak (r, 650.0, 0.8, 9.0 * tone);
            s.tubeTop.highShelf (r, 7000.0, -4.0 * tone);
            s.air.highShelf (r, 3000.0, 11.0 * tone);
            s.top.highpass (r, 3800.0 - 1200.0 * (double) a, 0.7071);
            s.softTop.lowpass (r, 11000.0, 0.7071);
            s.exciterDc.set (r, 12.0);
        }
    }

    float tape (Chan& s, float x, float dry, float a)
    {
        const float drive = dbToGain (-4.0f + 30.0f * std::pow (a, 1.5f));
        const float bias = 0.08f, zero = std::tanh (bias), norm = 1.0f / (drive * (1.0f - zero * zero));
        float up[2];
        s.tapeOs.upsample (s.emphasis.process (x), up);
        const float low = s.tapeOs.decimate (colordetail::clip (up[0], drive, bias, zero, norm), colordetail::clip (up[1], drive, bias, zero, norm));
        const float wet = s.deemphasis.process (low);
        const float residual = wet - dry;   // what the clipper added, on top of the aligned, untouched sound
        const float out = dry + (residual - s.tapeDc.low (residual));
        return s.fuller.process (s.dull.process (out)) * compensation (0, a);
    }

    float tube (Chan& s, float x, float dry, float a)
    {
        const float xh = x - s.bassSplit.low (x);
        const float aligned = s.tubeDelay.push (xh, latencySamples);
        s.envelope += (std::fabs (xh) - s.envelope) * (std::fabs (xh) > s.envelope ? 0.0007f : 0.00016f);
        const float drive = dbToGain (-8.0f + 30.0f * std::pow (a, 1.6f));
        const float bias = (0.15f + 0.2f * a) * (1.0f - 0.4f * std::min (1.0f, s.envelope * drive * 0.5f));
        const float zero = std::tanh (bias), norm = 1.0f / (drive * (1.0f - zero * zero));
        float up[2];
        s.tubeOs.upsample (xh, up);
        const float low = s.tubeOs.decimate (colordetail::clip (up[0], drive, bias, zero, norm), colordetail::clip (up[1], drive, bias, zero, norm));
        const float residual = low - aligned;
        const float blocked = residual - s.tubeDc.low (residual);
        return s.tubeTop.process (s.body.process (dry + blocked)) * compensation (1, a);
    }

    float exciter (Chan& s, float x, float dry, float a)
    {
        const float band = s.top.process (x);
        const float aligned = s.exciterDelay.push (band, latencySamples);
        const float drive = dbToGain (10.0f + 26.0f * std::pow (a, 1.5f));
        const float bias = 0.3f, zero = std::tanh (bias), norm = 1.0f / (drive * (1.0f - zero * zero));
        float up[2];
        s.exciterOs.upsample (band, up);
        const float low = s.exciterOs.decimate (colordetail::clip (up[0], drive, bias, zero, norm), colordetail::clip (up[1], drive, bias, zero, norm));
        const float residual = low - aligned;
        const float harmonics = s.softTop.process (residual - s.exciterDc.low (residual));
        return s.air.process (dry + harmonics * 2.4f * std::pow (a, 1.3f)) * compensation (2, a);
    }

    double rate = 48000.0;
    ColorParams params;
    Smoothed amountSmooth;
    float engaged = 0.0f;
    std::array<float, numModes> weight { 1.0f, 0.0f, 0.0f };
    unsigned coeffCounter = 0;
    std::array<Chan, maxChannels> chan;
};
}
