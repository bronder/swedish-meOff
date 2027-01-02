/*
    AmpDSP.h -- the amp model in plain C++.

    Deliberately free of framework dependencies so it can be built and
    unit-tested with whatever compiler is lying around. The JUCE layer in
    Source/ is a thin wrapper around this.
*/
#pragma once

#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>

namespace amp
{
constexpr float  pi    = 3.14159265358979f;
constexpr double twoPi = 6.283185307179586;

inline float decibelsToGain (float dB) { return std::pow (10.0f, dB * 0.05f); }


/** Normalised control values. Everything is in 0..1; the tone controls are flat at 0.5. */
struct Params
{
    float channel  = 0.0f;   // 0 = channel 1 (clean), 1 = channel 2 (gain)
    float gain1    = 0.3f;
    float volume1  = 0.75f;
    float gain2    = 0.6f;
    float volume2  = 0.75f;
    float bass     = 0.5f;
    float mid      = 0.5f;
    float treble   = 0.5f;
    float presence = 0.5f;

    // A channel can run a captured profile (Neural Amp Modeler) instead of the built-in preamp. namIn is the linear gain in front of the profile.
    bool  nam1 = false, nam2 = false;
    float namIn1 = 1.0f, namIn2 = 1.0f;
    float namOut1 = 1.0f, namOut2 = 1.0f;   // linear gain after the profile: the level match, so profiles come out about equally loud without changing how hard they are driven
};

/** Something outside the amp that replaces a channel's preamp (a captured profile): mono in, mono out, same rate as the host. */
struct ExternalStage
{
    virtual ~ExternalStage() = default;
    virtual void process (const float* in, float* out, int numSamples) = 0;
    virtual int latencySamples() const = 0;
};

namespace detail
{
/** Linear ramp: moves a bounded distance toward the target every sample. */
class Ramp
{
public:
    void setup (double sampleRate, double seconds)
    {
        step = (float) (1.0 / std::max (1.0, sampleRate * seconds));
    }

    void setTarget (float newTarget) { target = newTarget; }
    void snap()                     { current = target; }
    float value() const             { return current; }
    float targetValue() const       { return target; }

    float next()
    {
        if (current < target)  current = std::min (target, current + step);
        else                   current = std::max (target, current - step);
        return current;
    }

private:
    float current = 0.0f, target = 0.0f, step = 1.0f;
};

/** Topology-preserving state-variable filter. Coefficients are cheap to
    update, so a smoothed control can retune it every sample. */
class SVF
{
public:
    enum Shape { Lowpass, Highpass, LowShelf, Bell, HighShelf };

    SVF() = default;
    SVF (Shape shapeToUse, double sampleRate, float frequency, float q = 0.7071f)
    {
        setup (shapeToUse, sampleRate, frequency, q);
    }

    void setup (Shape shapeToUse, double sampleRate, float frequency, float q = 0.7071f, float gainDb = 0.0f)
    {
        shape = shapeToUse;
        rate  = (float) sampleRate;
        set (frequency, q, gainDb);
    }

    void set (float frequency, float q = 0.7071f, float gainDb = 0.0f)
    {
        const float cutoff = std::min (frequency, rate * 0.45f);
        g    = std::tan (pi * cutoff / rate);
        k    = 1.0f / q;
        h    = 1.0f / (1.0f + k * g + g * g);
        gain = decibelsToGain (gainDb);
    }

    void reset() { s1 = s2 = 0.0f; }

    inline float process (float x)
    {
        const float high = h * (x - s1 * (g + k) - s2);   // summer output
        const float band = high * g + s1;                 // first integrator: peaks at Q, in phase at cutoff
        s1 = high * g + band;
        const float low  = band * g + s2;                 // second integrator
        s2 = band * g + low;

        switch (shape)
        {
            case Lowpass:   return low;
            case Highpass:  return high;
            case LowShelf:  return x + (gain - 1.0f) * low;
            case Bell:      return x + (gain - 1.0f) * k * band;
            case HighShelf: return x + (gain - 1.0f) * high;
            default:        return x;
        }
    }

private:
    Shape shape = Lowpass;
    float rate = 44100.0f, g = 0.0f, k = 1.0f, h = 1.0f, gain = 1.0f;
    float s1 = 0.0f, s2 = 0.0f;
};

/** A coupling capacitor: the first-order highpass (6 dB/oct) that sits between
    stages in a real amp. Trapezoidal form, so it stays well behaved at the
    oversampled rate where the cutoff is only a few Hz. */
class CouplingCap
{
public:
    void setup (double sampleRate, float frequency)
    {
        g = std::tan (pi * frequency / (float) sampleRate);
        a = 1.0f / (1.0f + g);
    }

    void reset() { s = 0.0f; }

    inline float process (float x)
    {
        const float lowpass = a * (g * x + s);
        s = 2.0f * lowpass - s;
        return x - lowpass;
    }

private:
    float g = 0.0f, a = 0.5f, s = 0.0f;
};

constexpr int roundUp8 (int n) { return (n + 7) & ~7; }

/** Polyphase FIR oversampler.

    One 257-tap Kaiser-windowed sinc lowpass is used in both directions, so
    the pair delays by 256 high-rate samples. That is a whole number of host
    samples at both factors, which lets the latency be reported exactly.

    Speed: the history is kept newest-first in a mirrored buffer, so every filter is one dot product over two contiguous
    arrays (no index masking in the loop), done with eight independent running sums instead of one chain of dependent adds.
    The sums come out in a different order than a single running sum would, so the result differs from the plain loop by
    rounding (about 1e-7 of full scale); nothing else changed. */
class Oversampler
{
public:
    static constexpr int maxChannels = 2;
    static constexpr int maxFactor   = 8;
    static constexpr int numTaps     = 257;
    static constexpr int delay       = 128;   // high-rate samples per direction

    void prepare (int factor)
    {
        L = factor;

        const double beta     = 9.4;               // about 94 dB of stopband rejection
        const double cutoff   = 0.5 / (double) L; // host-rate Nyquist, in high-rate cycles per sample
        const double normalise = 1.0 / besselI0 (beta);
        double sum = 0.0;
        std::array<float, numTaps> taps {};

        for (int i = 0; i < numTaps; ++i)
        {
            const double m      = (double) (i - delay);
            const double r      = m / (double) delay;
            const double window = besselI0 (beta * std::sqrt (1.0 - r * r)) * normalise;
            const double sinc   = (m == 0.0) ? 2.0 * cutoff : std::sin (twoPi * cutoff * m) / (pi * m);
            taps[(size_t) i]    = (float) (sinc * window);
            sum                += taps[(size_t) i];
        }

        for (auto& t : taps)
            t = (float) (t / sum);   // unity DC gain

        // The whole filter (for the way down) and its L phases (for the way up), each padded with zeros to a multiple of eight.
        tapsDown.fill (0.0f);
        tapsUp.fill (0.0f);

        for (int i = 0; i < numTaps; ++i)
            tapsDown[(size_t) i] = taps[(size_t) i];

        upLength = roundUp8 ((numTaps + L - 1) / L);

        for (int k = 0; k < L; ++k)
            for (int m = 0; m < upLength; ++m)
            {
                const int j = k + m * L;
                tapsUp[(size_t) (k * maxUpLength + m)] = j < numTaps ? taps[(size_t) j] : 0.0f;
            }

        reset();
    }

    void reset()
    {
        for (auto& h : history)  h.fill (0.0f);
        for (auto& r : ring)     r.fill (0.0f);
        historyPos = { 0, 0 };
        ringPos    = { 0, 0 };
    }

    /** Forgets what the downsampling filter was holding (the upsampling history is kept: it is only the guitar going in). */
    void resetDown()
    {
        for (auto& r : ring)  r.fill (0.0f);
        ringPos = { 0, 0 };
    }

    int getFactor()          const { return L; }
    int getLatencySamples()  const { return (2 * delay) / L; }

    /** Feeds one host-rate sample and writes getFactor() high-rate samples into out. */
    inline void upsample (int channel, float x, float* out)
    {
        auto& h = history[(size_t) channel];
        const int pos = (historyPos[(size_t) channel] - 1) & historyMask;   // the newest sample sits at pos, older ones after it
        h[(size_t) pos] = x;
        h[(size_t) (pos + historySize)] = x;
        historyPos[(size_t) channel] = pos;

        for (int k = 0; k < L; ++k)
            out[k] = (float) L * dot (tapsUp.data() + k * maxUpLength, h.data() + pos, upLength);
    }

    /** Feeds high-rate sample k (0..getFactor()-1) of the frame started by the
        last upsample() call. Returns true, and writes the decoded host-rate
        sample, when k == 0. */
    inline bool push (int channel, int k, float x, float& result)
    {
        auto& r = ring[(size_t) channel];
        const int pos = (ringPos[(size_t) channel] - 1) & ringMask;
        r[(size_t) pos] = x;
        r[(size_t) (pos + ringSize)] = x;
        ringPos[(size_t) channel] = pos;

        const bool ready = (k == 0);

        if (ready)
            result = dot (tapsDown.data(), r.data() + pos, paddedTaps);

        return ready;
    }

private:
    static inline float dot (const float* a, const float* b, int n)
    {
        float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f, s5 = 0.0f, s6 = 0.0f, s7 = 0.0f;

        for (int i = 0; i < n; i += 8)
        {
            s0 += a[i]     * b[i];
            s1 += a[i + 1] * b[i + 1];
            s2 += a[i + 2] * b[i + 2];
            s3 += a[i + 3] * b[i + 3];
            s4 += a[i + 4] * b[i + 4];
            s5 += a[i + 5] * b[i + 5];
            s6 += a[i + 6] * b[i + 6];
            s7 += a[i + 7] * b[i + 7];
        }

        return ((s0 + s4) + (s1 + s5)) + ((s2 + s6) + (s3 + s7));
    }

    static double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;

        for (int k = 1; k < 60; ++k)
        {
            term *= (x * 0.5) / (double) k;
            sum  += term * term;
        }

        return sum;
    }

    static constexpr int historySize  = 256;
    static constexpr int historyMask  = historySize - 1;
    static constexpr int ringSize     = 512;
    static constexpr int ringMask     = ringSize - 1;
    static constexpr int paddedTaps   = roundUp8 (numTaps);
    static constexpr int maxUpLength  = roundUp8 ((numTaps + 1) / 2);   // the longest phase (factor 2)

    std::array<float, paddedTaps> tapsDown {};
    std::array<float, maxFactor * maxUpLength> tapsUp {};
    std::array<std::array<float, 2 * historySize>, maxChannels> history {};
    std::array<std::array<float, 2 * ringSize>,    maxChannels> ring {};
    std::array<int, maxChannels> historyPos {}, ringPos {};
    int L = 4;
    int upLength = 0;
};

struct StageDesign
{
    float shape;       // scale into the clipper: higher means earlier breakup
    float bias;        // asymmetry; the sign picks which half-wave clips first
    float couplingHz;  // coupling-capacitor highpass after the stage
    float rolloffHz;   // high-frequency rolloff after the stage
    float trim;        // output attenuator
};

/** A single triode-ish gain stage: drive into an asymmetric soft clipper,
    followed by the coupling-capacitor highpass and the high-end rolloff of the
    real thing. */
class GainStage
{
public:
    void prepare (StageDesign designToUse, double sampleRate)
    {
        design     = designToUse;
        biasOffset = std::tanh (design.shape * design.bias);
        normalise  = 1.0f / (1.0f - biasOffset * biasOffset);
        coupling.setup (sampleRate, design.couplingHz);
        rolloff.setup (SVF::Lowpass,  sampleRate, design.rolloffHz);
    }

    void reset() { coupling.reset(); rolloff.reset(); }
    void setDrive (float newDrive) { drive = newDrive; }

    inline float process (float x)
    {
        const float y = (std::tanh (design.shape * (x * drive + design.bias)) - biasOffset) * normalise;
        return rolloff.process (coupling.process (y)) * design.trim;
    }

private:
    StageDesign design {};
    float drive = 1.0f, biasOffset = 0.0f, normalise = 1.0f;
    CouplingCap coupling;
    SVF rolloff;
};

/** Channel 1: two stages, the second only just nudged, so it stays clean
    until the top third of the gain knob. */
class CleanChannel
{
public:
    void prepare (double sampleRate)
    {
        stage1.prepare ({ 1.0f,  0.07f, 8.0f, 9000.0f,  0.8f }, sampleRate);
        stage2.prepare ({ 0.8f, -0.03f, 8.0f, 10000.0f, 0.75f }, sampleRate);
    }

    void reset() { stage1.reset(); stage2.reset(); }

    // -6 dB to +14 dB: under 1% distortion on the lowest setting, a crunch
    // tone on the highest, with the breakup arriving across the top half.
    void setGain (float amount)
    {
        stage1.setDrive (decibelsToGain (-6.0f + 20.0f * amount));
        stage2.setDrive (2.1f);
    }

    inline float process (float x) { return stage2.process (stage1.process (x)); }

private:
    GainStage stage1, stage2;
};

/** Channel 2: a boosted Super Lead. The low end is tightened ahead of a first
    clipper that works off centre, which is where the even harmonics come from.
    A low shelf and a mid peak after it stand in for the tone stack, a second
    clipper is driven hard and symmetrical, and a presence peak lifts the top
    of the mids into a last stage that rounds the wave off and carries the
    amp's own top-end rolloff. The coupling capacitors after the clippers stop
    a clipped waveform from settling off centre. At full gain this is a
    saturated lead tone: a hard-picked F#3 comes out with its second to
    sixteenth harmonics within a few dB of its fundamental, even and odd
    alike, falling away above 3 kHz. */
class DriveChannel
{
public:
    void prepare (double sampleRate)
    {
        inputHighpass.setup (SVF::Highpass, sampleRate, lowCutCleanHz);
        stage1.prepare ({ stage1Shape, stage1Bias, 20.0f, interstageRolloffHz, 1.0f }, sampleRate);
        lowShelf.setup (SVF::LowShelf, sampleRate, shelfHz);
        midEmphasis.setup (SVF::Bell, sampleRate, midHz, midQ);
        stage2.prepare ({ stage2Shape, stage2Bias, 40.0f, interstageRolloffHz, 1.0f }, sampleRate);
        presenceEmphasis.setup (SVF::Bell, sampleRate, presenceHz, presenceQ);
        stage3.prepare ({ stage3Shape, stage3Bias, 10.0f, rolloffHz, 1.0f }, sampleRate);
        pedalHighpass.setup (SVF::Highpass, sampleRate, pedalLowHz);
        pedalMid.setup (SVF::Bell, sampleRate, pedalMidHz, pedalMidQ);
        pedalLowpass.setup (SVF::Lowpass, sampleRate, pedalHighHz);
        fastAttack  = 1.0f - std::exp (-1.0f / ((float) sampleRate * 0.0005f));
        fastRelease = 1.0f - std::exp (-1.0f / ((float) sampleRate * 0.004f));
        slowAttack  = 1.0f - std::exp (-1.0f / ((float) sampleRate * 0.005f));
        slowRelease = 1.0f - std::exp (-1.0f / ((float) sampleRate * 0.060f));
        fastEnvelope = slowEnvelope = 0.0f;
        postLow.setup (SVF::LowShelf, sampleRate, postLowHz);
        postMid.setup (SVF::Bell, sampleRate, postMidHz, postMidQ);
        postHigh.setup (SVF::Bell, sampleRate, postHighHz, postHighQ);
        followAttack  = 1.0f - std::exp (-1.0f / ((float) sampleRate * 0.003f));
        followRelease = 1.0f - std::exp (-1.0f / ((float) sampleRate * 1.0f));
        follower = 0.0f;
        setGain (0.0f);
    }

    void reset()
    {
        follower = 0.0f;
        inputHighpass.reset();
        lowShelf.reset();
        midEmphasis.reset();
        presenceEmphasis.reset();
        postLow.reset(); postMid.reset(); postHigh.reset();
        pedalHighpass.reset(); pedalMid.reset(); pedalLowpass.reset();
        fastEnvelope = slowEnvelope = 0.0f;
        stage1.reset(); stage2.reset(); stage3.reset();
    }

    // Where the knob sits on the way from nearly clean to saturated. The clippers
    // lose their drive in dB, straight along the knob, which left the breakup
    // dropping away fast just below full. This holds the top of the knob nearer
    // saturation and spreads the change over the lower half instead: 0.8 lands
    // about where 0.9 used to, 0.6 about where 0.7 did. 0 and 1 stay put.
    static float gainCurve (float knob)
    {
        constexpr float amount[] = { 0.00f, 0.10f, 0.20f, 0.30f, 0.40f, 0.50f, 0.60f, 0.70f, 0.80f, 0.90f, 1.00f };
        constexpr float depth[]  = { 0.00f, 0.10f, 0.20f, 0.31f, 0.44f, 0.58f, 0.70f, 0.80f, 0.89f, 0.95f, 1.00f };
        constexpr int points = 11;

        const float position = std::clamp (knob, 0.0f, 1.0f) * (float) (points - 1);
        const int i = std::min (points - 2, (int) position);
        (void) amount;
        return depth[i] + (depth[i + 1] - depth[i]) * (position - (float) i);
    }

    // Nearly clean at 0, saturated at 1. The clippers lose 34, 30 and 30 dB of
    // drive over the bottom of the knob, so the first one lets go first and
    // the breakup arrives across the middle. The voicing opens up with them:
    // an amp that is pushed harder puts more of its output into harmonics.
    // At the top the second stage is pushed a little harder again (the first
    // keeps its touch response, and the last one and the tone after it are left
    // alone, so no extra fizz comes with it); that part only starts above the
    // middle of the range.
    void setGain (float knob)
    {
        const float amount = gainCurve (knob);
        const float extra  = decibelsToGain (topBoostDb * amount * amount);

        stage1.setDrive (stage1Drive * decibelsToGain (34.0f * (amount - 1.0f)));
        stage2.setDrive (stage2Drive * extra * decibelsToGain (30.0f * (amount - 1.0f)));
        stage3.setDrive (stage3Drive * decibelsToGain (30.0f * (amount - 1.0f)));

        inputHighpass.set (lowCutCleanHz * std::pow (lowCutFullHz / lowCutCleanHz, amount));
        lowShelf.set (shelfHz, 0.7071f, shelfFullDb * amount);
        midEmphasis.set (midHz, midQ, midFullDb * amount);
        presenceEmphasis.set (presenceHz, presenceQ, presenceFullDb * amount);
        // The shaper in front of the first stage, like an overdrive pedal: less
        // low end and treble going in and the mids lifted, so the clippers make
        // their harmonics out of the mids. It comes in with the gain knob.
        pedalHighpass.set (pedalLowCleanHz * std::pow (pedalLowHz / pedalLowCleanHz, amount));
        pedalMid.set (pedalMidHz, pedalMidQ, pedalMidDb * amount);
        pedalLowpass.set (pedalHighCleanHz * std::pow (pedalHighHz / pedalHighCleanHz, amount));
        pedalTrim = decibelsToGain (pedalTrimDb * amount);
        attackStrength = amount * amount * amount * amount;
        postLow.set (postLowHz, 0.7071f, postLowDb * amount);
        postMid.set (postMidHz, postMidQ, postMidDb * amount);
        postHigh.set (postHighHz, postHighQ, postHighDb * amount);
        level = fullGain * decibelsToGain (makeup (amount));

        followStrength = amount * amount * amount * amount;   // only bites near the top of the knob
        stage1Scale    = stage1Drive * decibelsToGain (34.0f * (amount - 1.0f));
    }

    inline float process (float x)
    {
        x = inputHighpass.process (x);
        x = pedalLowpass.process (pedalMid.process (pedalHighpass.process (x))) * pedalTrim;

        // Touch: a saturated stage turns any pick into the same loud note, so
        // the first stage's drive follows how hard the string is played.
        // At or above followReference nothing changes; softer playing gets
        // less drive, and so comes out cleaner and quieter. The follower
        // takes the pick quickly and lets go over about a second, so a note's
        // drive is set by its attack and holds through the decay: the tail
        // rings on as it would with no touch control, rather than being
        // pulled down as it fades.
        const float magnitude = std::abs (x);
        follower += (magnitude > follower ? followAttack : followRelease) * (magnitude - follower);
        const float ratio = std::clamp (follower / followReference, followFloor, 1.0f);
        stage1.setDrive (stage1Scale * (1.0f + followStrength * (std::sqrt (ratio) - 1.0f)));
        x = midEmphasis.process (lowShelf.process (stage1.process (x)));
        x = presenceEmphasis.process (stage2.process (x));
        const float y = postHigh.process (postMid.process (postLow.process (stage3.process (x)))) * level;

        // Attack: a pick's first few milliseconds are lifted over the sustained
        // level that follows, which is what lets a note speak before the
        // clippers flatten it. Only where a fast envelope runs ahead of a slow
        // one, and only above a floor, so steady hum and the hiss between notes
        // pass through untouched.
        const float pickMagnitude = std::abs (y);
        fastEnvelope += (pickMagnitude > fastEnvelope ? fastAttack : fastRelease) * (pickMagnitude - fastEnvelope);
        slowEnvelope += (pickMagnitude > slowEnvelope ? slowAttack : slowRelease) * (pickMagnitude - slowEnvelope);
        const float ahead  = std::clamp (fastEnvelope / (slowEnvelope + attackFloor * 0.1f) - 1.0f, 0.0f, 1.0f);
        const float active = std::clamp ((slowEnvelope - attackFloor) / attackFloor, 0.0f, 1.0f);
        return y * (1.0f + attackStrength * active * ahead * (attackLift - 1.0f));
    }

private:
    // The design at full gain, fitted to the reference recording's held note.
    static constexpr float lowCutCleanHz  = 80.0f;
    static constexpr float lowCutFullHz   = 100.0f;
    static constexpr float stage1Shape    = 2.95f,  stage1Bias  = -0.37f, stage1Drive = 2.88f;
    static constexpr float shelfHz         = 500.0f, shelfFullDb = -5.77f;
    static constexpr float midHz           = 1200.0f, midQ = 0.93f, midFullDb = 6.9f;
    static constexpr float stage2Shape    = 3.92f,  stage2Bias  = 0.0f,  stage2Drive = 4.37f;
    static constexpr float presenceHz      = 2830.0f, presenceQ = 0.9f, presenceFullDb = 12.0f;
    static constexpr float stage3Shape    = 2.85f,  stage3Bias  = 0.3f,  stage3Drive = 0.5f;
    static constexpr float rolloffHz       = 8000.0f;
    static constexpr float pedalLowCleanHz = 20.0f,  pedalLowHz  = 180.0f;
    static constexpr float pedalHighCleanHz = 20000.0f, pedalHighHz = 4500.0f;
    static constexpr float pedalMidHz = 850.0f, pedalMidQ = 0.9f, pedalMidDb = 6.0f, pedalTrimDb = -3.0f;
    static constexpr float attackLift = 1.778f;   // +5 dB on the pick
    static constexpr float attackFloor = 0.01f;   // slow envelope level (about -40 dBFS) below which nothing is lifted
    // Tone after the last clipper, so it shapes what comes out without changing
    // how hard the stages saturate: weight back into the lows and take the
    // buzz out of the upper mids, as heard against a reference demo.
    static constexpr float postLowHz = 250.0f, postLowDb = 1.5f;
    static constexpr float postMidHz = 1800.0f, postMidQ = 0.6f, postMidDb = -5.0f;
    static constexpr float postHighHz = 3600.0f, postHighQ = 0.8f, postHighDb = -3.0f;
    static constexpr float interstageRolloffHz = 4500.0f;   // keeps stage 1 and 2 harmonics out of the next clipper, where they would alias
    static constexpr float followReference = 0.07f, followFloor = 0.1f;
    static constexpr float topBoostDb     = 2.0f;    // extra drive into the second stage at full gain
    static constexpr float fullGain       = 0.138f;  // keeps a hard-picked note at the same loudness at full gain as before the pedal and pick lift were added

    // Make-up gain in dB every 0.05 of the knob, measured on the channel
    // itself. The clippers take most of the drive away over the bottom half, so
    // this is what keeps the channel audible across its range: a hard-picked
    // note rises about 10 dB from 0 to 1. Nowhere does it fall faster than the
    // channel's own level rises, for a picked note or a loud steady one alike,
    // so no input gets quieter as the gain goes up.
    static float makeup (float amount)
    {
        constexpr float dB[] = { 56.3f, 52.2f, 48.1f, 43.9f, 39.8f, 35.6f, 31.5f, 27.4f, 23.3f, 19.5f, 16.0f,
                                 12.7f, 10.0f,  7.7f,  5.9f,  4.2f,  2.9f,  2.0f,  1.3f,  0.6f,  0.0f };
        constexpr int points = 21;

        const float position = std::clamp (amount, 0.0f, 1.0f) * (float) (points - 1);
        const int i = std::min (points - 2, (int) position);
        return dB[i] + (dB[i + 1] - dB[i]) * (position - (float) i);
    }

    SVF pedalHighpass, pedalMid, pedalLowpass;
    float pedalTrim = 1.0f, attackStrength = 0.0f;
    float fastEnvelope = 0.0f, slowEnvelope = 0.0f, fastAttack = 0.01f, fastRelease = 0.001f, slowAttack = 0.01f, slowRelease = 0.001f;
    SVF inputHighpass, lowShelf, midEmphasis, presenceEmphasis, postLow, postMid, postHigh;
    GainStage stage1, stage2, stage3;
    float level = 0.0f;
    float follower = 0.0f, followAttack = 0.01f, followRelease = 0.001f, followStrength = 0.0f, stage1Scale = 1.0f;
};

/** Tone stack, presence and a power stage that is linear until the top of
    its range, where it rounds peaks off symmetrically. */
class OutputStage
{
public:
    void prepare (double sampleRate)
    {
        bass.setup     (SVF::LowShelf,  sampleRate, 110.0f, 0.7071f);
        mid.setup      (SVF::Bell,       sampleRate, 550.0f, 0.8f);
        treble.setup   (SVF::HighShelf, sampleRate, 2500.0f, 0.7071f);
        presence.setup (SVF::Bell,       sampleRate, presenceHz, presenceQ);
    }

    void reset() { bass.reset(); mid.reset(); treble.reset(); presence.reset(); }

    void setTone (float low, float middle, float high, float pres)
    {
        bass.set     (110.0f, 0.7071f, (low    - 0.5f) * 24.0f);
        mid.set      (550.0f, 0.8f,     (middle - 0.5f) * 24.0f);
        treble.set   (2500.0f, 0.7071f, (high   - 0.5f) * 20.0f);
        // Presence is a broad lift (or cut) of the upper mids where the cabinet still passes them, like a real amp's feedback control:
        // flat at noon, about 9 dB either way at the ends, centred at 3.4 kHz so it sings without adding fizz above the cabinet's roll-off.
        presence.set (presenceHz, presenceQ, (pres - 0.5f) * 2.0f * presenceRangeDb);
    }

    inline float process (float x)
    {
        x = bass.process (x);
        x = mid.process (x);
        x = treble.process (x);
        x = presence.process (x);

        // Power stage: exactly linear up to the threshold, then a symmetrical
        // soft knee that rounds peaks off without ever letting them reach 1.
        const float magnitude = std::abs (x);

        if (magnitude <= powerThreshold)
            return x;

        const float knee = 1.0f - powerThreshold;
        return std::copysign (powerThreshold + knee * std::tanh ((magnitude - powerThreshold) / knee), x);
    }

private:
    static constexpr float powerThreshold = 0.4f;
    static constexpr float presenceHz = 3200.0f, presenceQ = 0.9f, presenceRangeDb = 9.0f;
    SVF bass, mid, treble, presence;
};
} // namespace detail

/**
    Two-channel guitar preamp.

        input -> oversample -> [ channel 1 | channel 2 ] -> crossfade
              -> tone stack -> presence -> power stage -> downsample -> volume

    Both channels always run so switching between them is a 30 ms crossfade
    rather than a click. The whole nonlinear chain runs at 8x the host rate
    (4x above 96 kHz), so distortion harmonics fold back far less than they
    would at 1x. That costs a fixed delay; report getLatencySamples() to the
    host so it can be compensated.
*/
class Amp
{
public:
    static constexpr int maxChannels = 2;

    /** Constructs an amp prepared for 44.1 kHz; call prepare() with the real rate before use. */
    Amp();
    ~Amp() = default;

    Amp (const Amp&) = delete;
    Amp& operator= (const Amp&) = delete;

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    /** Processes planar audio in place. numChannels must be 1 or 2. */
    void process (float* const* channels, int numChannels, int numSamples, const Params& params,
                  ExternalStage* stage1 = nullptr, ExternalStage* stage2 = nullptr);

    /** Delay through the oversampling filters, in host samples. */
    int getLatencySamples() const { return oversampler.getLatencySamples(); }

    double getInternalSampleRate() const { return sampleRate * oversampler.getFactor(); }

private:
    void advanceControls();

    double sampleRate = 44100.0;
    detail::Oversampler oversampler;
    std::array<detail::CleanChannel, maxChannels> clean;
    std::array<detail::DriveChannel, maxChannels> drive;
    std::array<detail::OutputStage, maxChannels> tone;
    std::array<detail::OutputStage, maxChannels> toneExternal;   // the same tone stack and power stage at the host rate, for a profile's sound
    std::vector<float> extIn, extOut1, extOut2;
    std::array<std::vector<float>, 2> extDelay;
    std::array<int, 2> extDelayPos {}, extDelayLength {};
    std::array<float, 2> lastExtGain { { 1.0f, 1.0f } };
    std::array<float, 2> lastExtOut { { 1.0f, 1.0f } };
    int maxBlock = 512;

    detail::Ramp gain1Ramp, gain2Ramp, volume1Ramp, volume2Ramp, channelRamp,
                 bassRamp, midRamp, trebleRamp, presenceRamp;
    float lastGain1 = -1.0f, lastGain2 = -1.0f;
    std::array<float, 4> lastTone { { -1.0f, -1.0f, -1.0f, -1.0f } };
    bool needsSnap = true;

    // A preamp nobody can hear (its channel is faded out, or a profile stands in for it) is not run: its state is set to rest, which is where
    // it sits after a pause in playing (every stage gives exactly 0 for an input of 0). The tone stack and the oversampling filters keep running
    // for about half a second after the last preamp goes quiet, so the tail of what was playing rings out as it did before, then they rest too.
public:
    bool keepAllRunning = false;   // for checks: run every preamp all the time, as the amp did before this saving
private:
    // A preamp that starts running again is first fed the last few milliseconds of what was played (a ring of the oversampled input), with the
    // output thrown away, so it comes in already warm and only the slow part of its memory (the touch follower's one-second release) starts from rest.
    static constexpr int warmHostSamples = 192, osRingSize = 2048;
    void warmUp (bool warmClean, bool warmDrive, bool warmPath, bool use1, bool use2, float cleanGain, float driveGain, int numChannels);

    bool cleanRunning = true, driveRunning = true;
    int pathTail = 0;
    int pathTailLength = 24000;
    std::array<std::array<float, osRingSize>, maxChannels> osRing {};
    std::array<int, maxChannels> osRingPos {}, osRingFill {};
};

namespace detail
{
/** Direct-form FIR. Fine for cabinet-sized impulses of a thousand-odd taps,
    and simple enough to verify exactly. */
class FirFilter
{
public:
    void prepare (const std::vector<float>& impulse)
    {
        ir = impulse;
        history.assign (ir.size(), 0.0f);
        pos = 0;
    }

    void reset()
    {
        std::fill (history.begin(), history.end(), 0.0f);
        pos = 0;
    }

    inline float process (float x)
    {
        const int length = (int) ir.size();

        if (length == 0)
            return x;

        history[(size_t) pos] = x;

        float sum = 0.0f;

        for (int i = 0; i <= pos; ++i)
            sum += ir[(size_t) i] * history[(size_t) (pos - i)];

        for (int i = pos + 1; i < length; ++i)
            sum += ir[(size_t) i] * history[(size_t) (pos + length - i)];

        pos = (pos + 1 == length) ? 0 : pos + 1;
        return sum;
    }

private:
    std::vector<float> ir, history;
    int pos = 0;
};
} // namespace detail

/**
    Energy-normalised IRs come out roughly 10 dB louder than the signal fed
    into them. Applying this to a cabinet's output brings a distorted guitar
    back to about its pre-cabinet level, and holds whether the IR is the
    built-in one or loaded from a file.
*/
constexpr float cabMakeupGain = 1.0f / 3.0f;

/**
    The built-in cabinet: a synthesised "4x12 with a mic on it" response, so
    the amp has a speaker before any IR file is loaded. It rolls off the fizz
    above what the driver puts out and the lows below what a closed back does,
    takes a little boxiness out of the middle, and adds a few early reflections
    for some cabinet character. Unit energy like a loaded IR, 20 ms long.
    Pair it with cabMakeupGain.
*/
inline std::vector<float> makeDefaultCabImpulse (double sampleRate)
{
    const int length = std::max (256, (int) std::lround (sampleRate * 0.020));

    // The driver and cabinet voicing, made by running a click through the amp's own filters.
    detail::SVF highpass, lowpass, body, presence;
    highpass.setup (detail::SVF::Highpass, sampleRate, 95.0f, 0.7071f);
    lowpass.setup  (detail::SVF::Lowpass,  sampleRate, 5200.0f, 0.7071f);
    body.setup     (detail::SVF::Bell,     sampleRate, 700.0f, 1.0f, -3.0f);
    presence.setup (detail::SVF::Bell,     sampleRate, 2600.0f, 1.1f, 4.0f);

    // The direct sound plus reflections off the cabinet itself: when (ms), how loud, which way round.
    struct Tap { double milliseconds; float gain; };
    const Tap taps[] = { { 0.0, 1.0f }, { 0.47, -0.20f }, { 0.93, 0.14f }, { 1.71, 0.09f } };

    std::vector<float> click ((size_t) length, 0.0f);

    for (const auto& tap : taps)
    {
        const int index = (int) std::lround (tap.milliseconds * sampleRate / 1000.0);

        if (index < length)
            click[(size_t) index] += tap.gain;
    }

    // A touch of diffuse air around the speaker: a short burst of noise,
    // high-passed so that it can never carry low end, softened, and left to die away.
    detail::SVF airBand;
    airBand.setup (detail::SVF::Highpass, sampleRate, 1500.0f, 0.7071f);

    const float decay = (float) std::exp (-1.0 / (sampleRate * 0.0025));
    std::uint32_t noise = 0x12345678u;
    float softened = 0.0f;

    std::vector<float> ir ((size_t) length, 0.0f);

    for (int i = 0; i < length; ++i)
    {
        float y = highpass.process (lowpass.process (presence.process (body.process (click[(size_t) i]))));

        noise = noise * 1664525u + 1013904223u;
        const float random = (float) (int) (noise >> 9) / 4194304.0f - 1.0f;   // uniform in [-1, 1), zero mean
        softened = 0.6f * softened + 0.4f * (i < length / 8 ? airBand.process (random) : 0.0f);
        y += 0.03f * softened * (float) std::pow (decay, i);

        // Fade the tail so cutting off the filters' ring doesn't leave a step.
        const double remaining = (double) (length - i) / (0.25 * length);
        ir[(size_t) i] = y * (float) std::min (1.0, remaining);
    }

    // Level: unit energy, the same as finishImpulse gives a loaded file, so the
    // built-in cabinet sits at the same loudness as any the user loads.
    double energy = 0.0;

    for (auto s : ir)
        energy += (double) s * s;

    const float scale = energy > 0.0 ? (float) (1.0 / std::sqrt (energy)) : 0.0f;

    for (auto& s : ir)
        s *= scale;

    return ir;
}

/**
    A small room's reverb as an impulse response: noise that dies away, a gap
    before it starts, rolled off above a cutoff and below 150 Hz, at unit
    energy. Two different seeds give two uncorrelated sides, so a mono source
    comes out wide. Built in code, like the cabinet.

    decay, size and tone are normalised 0..1 and 0.5 is the voicing Scott
    approved (clip C): a 0.9 s reverb time, a 12 ms gap, a 5 kHz rolloff. The
    default arguments give exactly that impulse, sample for sample.

        decay   reverb time 0.9 s * 4^(2 (x - 0.5)): 0.225 s at 0, 3.6 s at 1
        size    the room's size: the gap before the reverb starts, 12 ms * 4^(2 (x - 0.5)),
                3 ms at 0 to 48 ms at 1; above 0.5 the reverb also swells in over up to 30 ms,
                as in a bigger, emptier room
        tone    rolloff 5 kHz * 4^(2 (x - 0.5)): 1.25 kHz at 0 (dark), 20 kHz at 1 (bright)

    Unit energy keeps the overall wet loudness about the same whatever the
    settings; a longer decay is spread thinner, so it sounds a little quieter at
    the start and lasts longer. The impulse is 1.2 s long, or 4/3 of the reverb
    time if that is longer (4 s at most).
*/
enum class RoomType : int { Room = 0, Plate = 1, Hall = 2, Cathedral = 3, Spring = 4 };
inline constexpr int roomTypeCount = 5;
inline constexpr const char* roomTypeNames[roomTypeCount] = { "Room", "Plate", "Hall", "Cathedral", "Spring" };

/** How much longer (or shorter) than a room each type rings at the same Decay setting. */
inline double roomTypeDecayScale (int type)
{
    static const double scale[roomTypeCount] = { 1.0, 1.5, 2.2, 3.6, 0.9 };
    return scale[std::min (roomTypeCount - 1, std::max (0, type))];
}

/** The type the reverb is set to, for the knobs' readouts (written by the processor, read by the pages). */
inline std::atomic<int> displayRoomType { 0 };

/** A reverb of another type, as an impulse response, on the same three knobs as the room:
        Plate      a sheet of metal: no gap before it starts, dense and bright from the first instant, the top dying faster than the lows
        Hall       a concert hall: a longer reverb, a gap before it, a slow swell, the top rolled off as it fades
        Cathedral  a huge stone space: very long, a long gap, a long swell, dark at the end
        Spring     a spring tank: short, with the splashy chirps a spring makes repeating every few tens of ms
    Unit energy, like the room, so the loudness stays about the same. */
inline std::vector<float> makeTypedImpulse (double sampleRate, unsigned seed, int type, float decay, float size, float tone)
{
    auto spread = [] (float x) { return std::pow (4.0, 2.0 * ((double) std::min (1.0f, std::max (0.0f, x)) - 0.5)); };

    struct Shape { double gapMs, swellMs, hfRatio, toneScale, highpass; };
    static const Shape shapes[roomTypeCount] = { {}, { 0.6, 0.0, 0.55, 1.8, 220.0 }, { 22.0, 25.0, 0.5, 1.0, 120.0 }, { 40.0, 70.0, 0.32, 0.8, 90.0 }, { 0.0, 0.0, 0.5, 0.55, 180.0 } };
    const auto& sh = shapes[std::min (roomTypeCount - 1, std::max (1, type))];

    const double reverbSeconds = std::min (8.0, 0.9 * spread (decay) * roomTypeDecayScale (type));
    const double lengthSeconds = std::min (8.0, std::max (1.2, reverbSeconds * 4.0 / 3.0));
    const int gap = (int) (sh.gapMs * 0.001 * spread (size) * sampleRate);
    const int length = gap + (int) (lengthSeconds * sampleRate);
    const double swellSeconds = sh.swellMs * 0.001 * (0.5 + (double) size);
    const float rolloffHz = std::min (0.45f * (float) sampleRate, 5000.0f * (float) (spread (tone) * sh.toneScale));

    std::mt19937 rng (seed);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    detail::SVF lowpass (detail::SVF::Lowpass, sampleRate, rolloffHz), lows (detail::SVF::Lowpass, sampleRate, 1200.0f), highpass (detail::SVF::Highpass, sampleRate, (float) sh.highpass);
    std::vector<float> ir ((size_t) length, 0.0f);

    for (int i = gap; i < length; ++i)
    {
        const double time = (double) (i - gap) / sampleRate;
        const float x = lowpass.process (noise (rng));
        const float low = lows.process (x), high = x - low;    // the top decays faster than the lows
        float v = low * (float) std::exp (-6.9 * time / reverbSeconds) + high * (float) std::exp (-6.9 * time / (reverbSeconds * sh.hfRatio));

        if (swellSeconds > 0.0)
            v *= (float) (1.0 - std::exp (-time / (swellSeconds * 0.4)));

        ir[(size_t) i] = highpass.process (v);
    }

    if (type == (int) RoomType::Spring)
    {
        // The drip of a spring: a chirp (a run of all-pass filters smears an impulse into a falling sweep) that comes back every ~35 ms, weaker each time.
        const int chirpLength = (int) (0.040 * sampleRate);
        std::vector<float> chirp ((size_t) chirpLength, 0.0f);
        std::vector<float> state (80, 0.0f);
        const float a = seed == 1 ? 0.62f : 0.66f;

        for (int i = 0; i < chirpLength; ++i)
        {
            float v = i == 0 ? 1.0f : 0.0f;

            for (auto& z : state)
            {
                const float y = a * v + z;
                z = v - a * y;
                v = y;
            }

            chirp[(size_t) i] = v * (float) std::exp (-(double) i / (0.012 * sampleRate));
        }

        const double period = (seed == 1 ? 0.034 : 0.039) * spread (size);
        const double feedback = std::pow (10.0, -3.0 * period / reverbSeconds);   // each return is this much weaker: 60 dB down over the reverb time
        std::vector<float> out (ir.size(), 0.0f);

        for (int k = 0; ; ++k)
        {
            const int at = (int) (period * k * sampleRate);
            const float g = (float) std::pow (feedback, k);

            if (at >= length || g < 1.0e-3f)
                break;

            for (int i = 0; i < chirpLength && at + i < length; ++i)
                out[(size_t) (at + i)] += g * chirp[(size_t) i];
        }

        double eIr = 0.0, eOut = 0.0;

        for (size_t i = 0; i < ir.size(); ++i) { eIr += (double) ir[i] * ir[i]; eOut += (double) out[i] * out[i]; }

        const float mixOut = eOut > 0.0 ? (float) std::sqrt (1.5 * eIr / eOut) : 0.0f;   // the drips lead, the wash sits under them

        for (size_t i = 0; i < ir.size(); ++i)
            ir[i] = 0.7f * ir[i] + out[i] * mixOut;
    }

    double energy = 0.0;

    for (auto s : ir)
        energy += (double) s * s;

    const float scale = energy > 0.0 ? (float) (1.0 / std::sqrt (energy)) : 0.0f;

    for (auto& s : ir)
        s *= scale;

    return ir;
}

/** The reverb's convolution runs with a head block of this many samples: the partitioned convolver is then about 2.6 times cheaper (7% to 2.8% of a core at 48 kHz on 64-sample blocks),
    at the price of delaying its output by the same number of samples. The impulse's leading silence is cut by that much to pay it back (see roomLeadingSilence). */
inline constexpr int roomConvolutionLatency = 256;

/** How many samples at the start of the stereo impulse are silent in both channels (below -140 dB of its unit-energy scale). */
inline int roomLeadingSilence (const std::vector<float>& left, const std::vector<float>& right)
{
    const size_t n = std::min (left.size(), right.size());
    size_t i = 0;

    while (i < n && std::abs (left[i]) < 1.0e-7f && std::abs (right[i]) < 1.0e-7f)
        ++i;

    return (int) i;
}

inline std::vector<float> makeRoomImpulse (double sampleRate, unsigned seed,
                                           float decay = 0.5f, float size = 0.5f, float tone = 0.5f, int type = 0)
{
    if (type > 0)
        return makeTypedImpulse (sampleRate, seed, type, decay, size, tone);

    auto spread = [] (float x) { return std::pow (4.0, 2.0 * ((double) std::min (1.0f, std::max (0.0f, x)) - 0.5)); };

    const double reverbSeconds = 0.9 * spread (decay);
    const double lengthSeconds = (reverbSeconds <= 0.9 ? 1.2 : std::min (4.0, reverbSeconds * 4.0 / 3.0));
    const double gapSeconds    = 0.012 * spread (size);
    const double swellSeconds  = std::max (0.0, (double) size - 0.5) * 2.0 * 0.030;
    const float  rolloffHz     = 5000.0f * (float) spread (tone);
    const int gap = (int) (gapSeconds * sampleRate);
    const int length = gap + (int) (lengthSeconds * sampleRate);

    std::mt19937 rng (seed);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    detail::SVF lowpass (detail::SVF::Lowpass, sampleRate, rolloffHz), highpass (detail::SVF::Highpass, sampleRate, 150.0f);

    std::vector<float> ir ((size_t) length, 0.0f);

    for (int i = gap; i < length; ++i)
    {
        const double time = (double) (i - gap) / sampleRate;
        float envelope = (float) std::exp (-6.9 * time / reverbSeconds);
        if (swellSeconds > 0.0) envelope *= (float) (1.0 - std::exp (-time / (swellSeconds * 0.4)));
        const float x = noise (rng) * envelope;
        ir[(size_t) i] = highpass.process (lowpass.process (x));
    }

    double energy = 0.0;

    for (auto s : ir)
        energy += (double) s * s;

    const float scale = energy > 0.0 ? (float) (1.0 / std::sqrt (energy)) : 0.0f;

    for (auto& s : ir)
        s *= scale;

    return ir;
}

/**
    Gets a decoded IR file ready to be the cabinet: cut to maxSamples, silence
    trimmed from both ends, and scaled to unit energy, so it lands at the same
    loudness as the built-in cabinet. Channels are trimmed together, which
    keeps a stereo pair aligned. The data is moved in place. Returns the new
    length, or 0 if the IR is silent and unusable.
*/
inline int finishImpulse (float* const* channels, int numChannels, int numSamples, int maxSamples)
{
    if (numChannels <= 0 || numSamples <= 0)
        return 0;

    numSamples = std::min (numSamples, maxSamples);

    // Quiet enough that an IR's response is long over: 80 dB down.
    constexpr float threshold = 1.0e-4f;

    auto loud = [&] (int i)
    {
        for (int channel = 0; channel < numChannels; ++channel)
            if (std::abs (channels[channel][i]) > threshold)
                return true;

        return false;
    };

    int begin = 0;
    int end   = numSamples;

    while (begin < end && ! loud (begin))
        ++begin;

    while (end > begin && ! loud (end - 1))
        --end;

    const int length = end - begin;

    float energy = 0.0f;

    for (int channel = 0; channel < numChannels; ++channel)
    {
        float* data = channels[channel];

        if (begin > 0)
            std::memmove (data, data + begin, (size_t) length * sizeof (float));

        float channelEnergy = 0.0f;

        for (int i = 0; i < length; ++i)
            channelEnergy += data[i] * data[i];

        energy = std::max (energy, channelEnergy);
    }

    if (length == 0 || energy <= 0.0f)
        return 0;

    const float gain = 1.0f / std::sqrt (energy);

    for (int channel = 0; channel < numChannels; ++channel)
        for (int i = 0; i < length; ++i)
            channels[channel][i] *= gain;

    return length;
}

} // namespace amp
