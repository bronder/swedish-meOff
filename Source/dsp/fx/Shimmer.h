/* Shimmer.h -- the reverb's shimmer: an octave up, fed back into the reverb's input. Plain C++17. */
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace amp::fx
{
/** An octave-up shifter for the reverb tail: two overlapping taps read the delay line at double speed, cross-faded so the
    jump from one tap to the other is hidden; then a high-pass (no low rumble to build up), a low-pass (no harsh top end,
    and the loop dies away upwards) and a soft clip (no runaway). One channel. */
class OctaveUp
{
public:
    void prepare (double rate)
    {
        window = std::max (256, (int) (rate * 0.05));
        int length = 1;

        while (length < window * 2 + 8)
            length <<= 1;

        buffer.assign ((size_t) length, 0.0f);
        mask = length - 1;
        hpCoeff = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * 240.0 / rate));
        lpCoeff = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * 4800.0 / rate));
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        write = 0;
        phase[0] = 0.0f;
        phase[1] = 0.5f;
        hp = lp1 = lp2 = 0.0f;
    }

    float process (float x)
    {
        buffer[(size_t) (write & mask)] = x;
        float out = 0.0f;

        for (float& p : phase)
        {
            const float delay = p * (float) window + 1.0f;
            const float at = (float) write - delay;
            const int i0 = (int) std::floor (at);
            const float f = at - (float) i0;
            const float s = buffer[(size_t) (i0 & mask)] * (1.0f - f) + buffer[(size_t) ((i0 + 1) & mask)] * f;
            const float w = std::sin (3.14159265f * p);
            out += s * w * w;
            p -= 1.0f / (float) window;

            if (p < 0.0f)
                p += 1.0f;
        }

        ++write;
        hp += hpCoeff * (out - hp);
        const float high = out - hp;
        lp1 += lpCoeff * (high - lp1);
        lp2 += lpCoeff * (lp1 - lp2);
        return std::tanh (lp2 * 1.4f) / 1.4f;
    }

private:
    std::vector<float> buffer;
    int window = 2400, mask = 0, write = 0;
    float phase[2] { 0.0f, 0.5f };
    float hpCoeff = 0.0f, lpCoeff = 0.0f, hp = 0.0f, lp1 = 0.0f, lp2 = 0.0f;
};

//==============================================================================
// The redesigned shimmer. Three ideas make the difference from OctaveUp above: the pitch shifter does not warble (a phase
// vocoder, or grains that are overlapped four deep and jittered so they smear instead of fluttering), the shifted sound goes
// back into the reverb every 64 samples whatever the host's buffer is, and what is heard of it grows after the note
// instead of being a pitched copy of the pick.

/** A phase-vocoder pitch shifter (2048-point frames, four-fold overlap): shifts every partial by `ratio` and keeps its own
    phase, so a held note stays a smooth held note. Latency about 43 ms at 48 kHz. One channel. */
class PhaseVocoderShift
{
public:
    static constexpr int N = 2048, OS = 4, H = N / OS, Half = N / 2;

    PhaseVocoderShift() { reset(); }

    void reset()
    {
        std::fill (std::begin (inFifo), std::end (inFifo), 0.0f);
        std::fill (std::begin (outFifo), std::end (outFifo), 0.0f);
        std::fill (std::begin (accum), std::end (accum), 0.0f);
        std::fill (std::begin (lastPhase), std::end (lastPhase), 0.0f);
        std::fill (std::begin (sumPhase), std::end (sumPhase), 0.0f);
        rover = N - H;

        for (int i = 0; i < N; ++i)
            window[i] = (float) (-0.5 * std::cos (2.0 * 3.14159265358979 * i / N) + 0.5);
    }

    float process (float x, float ratio)
    {
        inFifo[rover] = x;
        const float out = outFifo[rover - (N - H)];
        ++rover;

        if (rover >= N)
        {
            rover = N - H;
            frame (ratio);
        }

        return out;
    }

private:
    using cf = std::complex<float>;

    static void fft (cf* a, bool inverse)
    {
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;

            for (; j & bit; bit >>= 1)
                j ^= bit;

            j ^= bit;

            if (i < j)
                std::swap (a[i], a[j]);
        }

        for (int len = 2; len <= N; len <<= 1)
        {
            const double ang = 2.0 * 3.14159265358979 / len * (inverse ? 1.0 : -1.0);
            const cf wl ((float) std::cos (ang), (float) std::sin (ang));

            for (int i = 0; i < N; i += len)
            {
                cf w (1.0f, 0.0f);

                for (int k = 0; k < len / 2; ++k)
                {
                    const cf u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                    w *= wl;
                }
            }
        }
    }

    void frame (float ratio)
    {
        const float pi = 3.14159265f, expct = 2.0f * pi * (float) H / (float) N;

        for (int i = 0; i < N; ++i)
            work[i] = cf (inFifo[i] * window[i], 0.0f);

        fft (work, false);
        std::fill (std::begin (synMagn), std::end (synMagn), 0.0f);
        std::fill (std::begin (synFreq), std::end (synFreq), 0.0f);

        for (int k = 0; k <= Half; ++k)
        {
            const float mag = 2.0f * std::abs (work[k]);
            const float phase = std::atan2 (work[k].imag(), work[k].real());
            float d = phase - lastPhase[k];
            lastPhase[k] = phase;
            d -= (float) k * expct;
            int q = (int) std::lrintf (d / pi);
            d -= pi * (float) q;
            const float bin = (float) k + (float) OS * d / (2.0f * pi);
            const int target = (int) std::lrintf ((float) k * ratio);

            if (target >= 0 && target <= Half)
            {
                synMagn[target] += mag;
                synFreq[target] = bin * ratio;
            }
        }

        for (int k = 0; k <= Half; ++k)
        {
            float d = synFreq[k] - (float) k;
            d = 2.0f * pi * d / (float) OS + (float) k * expct;
            sumPhase[k] += d;
            sumPhase[k] = std::fmod (sumPhase[k], 2.0f * pi);
            work[k] = cf (synMagn[k] * std::cos (sumPhase[k]), synMagn[k] * std::sin (sumPhase[k]));
        }

        for (int k = Half + 1; k < N; ++k)
            work[k] = cf (0.0f, 0.0f);

        fft (work, true);

        for (int i = 0; i < N; ++i)
            accum[i] += 2.0f * window[i] * work[i].real() / ((float) Half * (float) OS);

        for (int i = 0; i < H; ++i)
            outFifo[i] = accum[i];

        std::copy (accum + H, accum + N, accum);
        std::fill (accum + N - H, accum + N, 0.0f);
        std::copy (inFifo + H, inFifo + N, inFifo);
    }

    float inFifo[N], outFifo[N], accum[N], window[N], lastPhase[Half + 1], sumPhase[Half + 1], synMagn[Half + 1], synFreq[Half + 1];
    cf work[N];
    int rover = N - H;
};

/** Overlapped grains: `count` grains of `ms` read the delay line at `ratio`, each restarting at a slightly different
    place every time round (a few ms of jitter), so the sound is smeared rather than fluttering at the grain rate. */
class GrainShift
{
public:
    void prepare (double rate, float ms, int grains, unsigned seed)
    {
        count = std::min (grains, 6);
        window = std::max (256, (int) (rate * ms * 0.001));
        int length = 1;

        while (length < window * 3)
            length <<= 1;

        buffer.assign ((size_t) length, 0.0f);
        mask = length - 1;
        jitterRange = (float) (rate * 0.004);
        rng = seed * 2654435761u + 12345u;
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        write = 0;

        for (int g = 0; g < count; ++g)
        {
            phase[g] = (float) g / (float) count;
            jitter[g] = 0.0f;
        }
    }

    float process (float x, float ratio)
    {
        buffer[(size_t) (write & mask)] = x;
        float out = 0.0f;
        const float step = (ratio - 1.0f) / (float) window;

        for (int g = 0; g < count; ++g)
        {
            float delay = phase[g] * (float) window + 1.0f + jitter[g];
            delay = std::max (1.0f, std::min (delay, (float) window * 2.0f));
            const float at = (float) write - delay;
            const int i0 = (int) std::floor (at);
            const float f = at - (float) i0;
            const float s = buffer[(size_t) (i0 & mask)] * (1.0f - f) + buffer[(size_t) ((i0 + 1) & mask)] * f;
            const float w = 0.5f - 0.5f * std::cos (6.28318531f * phase[g]);
            out += s * w;
            phase[g] -= step;

            if (phase[g] < 0.0f || phase[g] >= 1.0f)
            {
                phase[g] -= std::floor (phase[g]);
                rng = rng * 1664525u + 1013904223u;
                jitter[g] = ((float) (rng >> 8) / 16777216.0f - 0.5f) * 2.0f * jitterRange;
            }
        }

        ++write;
        return out * (2.0f / (float) count);
    }

private:
    std::vector<float> buffer;
    int window = 4800, mask = 0, write = 0, count = 4;
    float phase[6] {}, jitter[6] {}, jitterRange = 0.0f;
    unsigned rng = 1;
};

/** A Schroeder all-pass, for smearing the shifted sound before it goes back into the reverb. */
class AllpassSmear
{
public:
    void prepare (double rate, float ms, float g)
    {
        buffer.assign ((size_t) std::max (8, (int) (rate * ms * 0.001)), 0.0f);
        pos = 0;
        gain = g;
    }

    void reset() { std::fill (buffer.begin(), buffer.end(), 0.0f); pos = 0; }

    float process (float x)
    {
        const float d = buffer[(size_t) pos];
        const float v = x - gain * d;
        buffer[(size_t) pos] = v;
        pos = (pos + 1) % (int) buffer.size();
        return d + gain * v;
    }

private:
    std::vector<float> buffer;
    int pos = 0;
    float gain = 0.5f;
};

/** One channel of the new shimmer: the shifter(s), the filters, the smear, a soft ceiling, and the swell that the heard
    copy grows through. `voicing` 1 Glass, 2 Pad, 3 Dream. */
class ShimmerVoice
{
public:
    void prepare (double rate, int voicingIn, int channel)
    {
        voicing = voicingIn;
        const double pi = 3.14159265358979;
        sampleRate = rate;
        const float hpHz = voicing == 1 ? 350.0f : voicing == 2 ? 260.0f : 200.0f;
        hpCoeff = (float) (1.0 - std::exp (-2.0 * pi * hpHz / rate));
        baseLpHz = voicing == 1 ? 6500.0f : voicing == 2 ? 3200.0f : 2500.0f;
        baseSwell = voicing == 1 ? 0.15f : voicing == 2 ? 0.5f : 0.4f;
        fast = (float) (1.0 - std::exp (-1.0 / (rate * 0.004)));
        setShape (1.0f, 1.0f, 0.45f);
        pv.reset();
        grainUp.prepare (rate, voicing == 2 ? 130.0f : 110.0f, 4, (unsigned) (channel + 1) * 7u + (unsigned) voicing);
        grainDown.prepare (rate, 150.0f, 4, (unsigned) (channel + 1) * 13u + 5u);
        const float spread = channel == 0 ? 1.0f : 1.17f;
        smear[0].prepare (rate, 5.3f * spread, 0.62f);
        smear[1].prepare (rate, 8.9f * spread, 0.6f);
        smear[2].prepare (rate, 13.7f * spread, 0.55f);
        smearCount = voicing == 1 ? 2 : 3;
        reset();
    }

    /** The player's controls on the voice. `swellScale` stretches how long the copy you hear takes to bloom, `toneScale` moves the top of
        the shimmer's range up or down, and `downMix` is how much octave-down goes with the octave-up (Dream only). 1, 1 and 0.45 are the voicing as designed. */
    void setShape (float swellScale, float toneScale, float downMixIn)
    {
        const double pi = 3.14159265358979;
        const float lpHz = std::min (baseLpHz * toneScale, (float) (sampleRate * 0.45));
        lpCoeff = (float) (1.0 - std::exp (-2.0 * pi * lpHz / sampleRate));
        slow = (float) (1.0 - std::exp (-1.0 / (sampleRate * (double) (baseSwell * swellScale))));
        downMix = downMixIn;
    }

    void reset()
    {
        pv.reset();
        grainUp.reset();
        grainDown.reset();

        for (auto& a : smear)
            a.reset();

        hp = lp1 = lp2 = envFast = envSlow = 0.0f;
    }

    /** The shifted, filtered, smeared sound for the reverb's input. `heard` gets the same sound with the swell on it. */
    float process (float x, float& heard)
    {
        float shifted;

        if (voicing == 1)
            shifted = pv.process (x, 2.0f);
        else if (voicing == 2)
            shifted = grainUp.process (x, 2.0f);
        else
            shifted = grainUp.process (x, 2.0f) + downMix * grainDown.process (x, 0.5f);

        hp += hpCoeff * (shifted - hp);
        float y = shifted - hp;
        lp1 += lpCoeff * (y - lp1);
        lp2 += lpCoeff * (lp1 - lp2);
        y = lp2;

        for (int i = 0; i < smearCount; ++i)
            y = smear[i].process (y);

        y = std::tanh (y * 1.3f) / 1.3f;

        // Fast against slow level: at a pick the fast one is far ahead, so the heard copy is held back and then grows.
        const float a = std::fabs (y);
        envFast += fast * (a - envFast);
        envSlow += slow * (a - envSlow);
        heard = y * std::min (1.0f, envSlow / (envFast + 1.0e-5f));
        return y;
    }

private:
    PhaseVocoderShift pv;
    GrainShift grainUp, grainDown;
    AllpassSmear smear[3];
    int voicing = 1, smearCount = 2;
    double sampleRate = 48000.0;
    float baseLpHz = 2500.0f, baseSwell = 0.4f, downMix = 0.45f;
    float hpCoeff = 0.0f, lpCoeff = 0.0f, fast = 0.0f, slow = 0.0f;
    float hp = 0.0f, lp1 = 0.0f, lp2 = 0.0f, envFast = 0.0f, envSlow = 0.0f;
};
}
