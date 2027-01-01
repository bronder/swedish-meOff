/* Pitch.h -- two pitch pedals.

   Octave:      an analog-style octave pedal. Octave down is a flip-flop that divides the note's own zero crossings by two (so it is a square wave
                an octave below, shaped by the note's loudness and then filtered), octave up is a full-wave rectifier (which doubles every
                frequency in the signal). Neither has any delay worth measuring, both are unfussy about the pick, and both are played the way
                those pedals are played: single notes, low on the neck for the down voice.
   Harmonizer:  a harmony voice for single-note leads. A pitch tracker listens to the note (about 15 to 25 ms to lock on, less on high notes),
                works out which note of the chosen key and scale it is, and a pitch-synchronous grain shifter plays a second voice at the chosen
                interval (a third, a fourth, a fifth ... above or below, in the key, so the thirds are major or minor as the scale needs).
                The voice is built from the note's own periods (a grain is two periods long and follows the input a few milliseconds behind),
                so it is in tune with the played note to a few cents and follows bends and vibrato; nothing is stored or stretched.

   Both follow the rules in Fx.h. The dry signal is never delayed or touched, so neither pedal reports a latency. */
#pragma once
#include "Pedals.h"

#include <array>

namespace amp::fx
{
//==============================================================================================================================
//   Octave
//==============================================================================================================================
struct OctaveParams { float down = 0.6f, up = 0.3f, dry = 0.7f, tone = 0.6f; };

/*  Octave. Knobs: Down and Up are the level of each octave voice, Dry the level of the note you play, Tone the top end of the two octave voices
    (a lowpass from 500 Hz to 6 kHz; the down voice is also rounded by the note's own tracking filter).
    How it works: one tracking lowpass (corner at 2.2 times the last measured pitch, 140 Hz to 1.3 kHz) strips the harmonics so that the note has
    one clean crossing per period. A trigger with hysteresis (a fifth of the level either side of zero) turns that into clock edges, and every rising
    edge flips a flip-flop: a square wave at half the frequency. It is multiplied by the note's level (a peak follower) and lowpassed at the
    note's pitch, which gives the soft, rounded sub that those pedals make. The up voice is |x| of the input lowpassed at 3 kHz, with its DC
    taken out: the absolute value of a sine is a steady level plus a cosine at twice the frequency, and a guitar note gives that plus a grainy
    mix of the harmonics, which is where an octave-up gets its fuzzy bite.
    Behaviour: both voices want ONE note. On a chord the down voice loses track (each rising edge of a mix of notes is a different moment) and
    warbles; the up voice stays put but turns to mush, as an octave-up rectifier does. A bend is followed by the down voice almost at once (it counts
    the note's own cycles); a very quiet note, or the tail of a long one, drops below the trigger's floor (-55 dB) and the down voice stops
    instead of following noise. */
class Octave
{
public:
    int getLatencySamples() const { return 0; }

    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        dryGain.setup (rate);  downGain.setup (rate);  upGain.setup (rate);  toneAmount.setup (rate);
        setParams (params);
        attack = 1.0f - std::exp (-1.0f / (float) (rate * 0.0008));
        release = 1.0f - std::exp (-1.0f / (float) (rate * 0.090));
        trackHp.set (rate, 35.0f);
        dcHp.set (rate, 60.0f);
        dcHp2.set (rate, 60.0f);

        for (auto* f : { &trackA, &trackB, &subA, &subB })
            f->setup (detail::SVF::Lowpass, rate, 400.0f, 0.7071f);

        for (auto* f : { &upLp1, &upLp2 })
            f->setup (detail::SVF::Lowpass, rate, 3000.0f, 0.7071f);

        for (auto* f : { &toneLp, &toneLp2 })
            f->setup (detail::SVF::Lowpass, rate, 3000.0f, 0.7071f);

        reset();
    }

    void reset()
    {
        for (auto* f : { &trackA, &trackB, &subA, &subB, &upLp1, &upLp2, &toneLp, &toneLp2 }) f->reset();

        trackHp.reset();  dcHp.reset();  dcHp2.reset();
        env = 0.0f;  high = false;  flip = 1.0f;  sinceEdge = 0;  periodEst = (float) (rate / 150.0);  sub = 0.0f;  counter = 0;
        dryGain.snap (dryGain.getTarget());  downGain.snap (downGain.getTarget());  upGain.snap (upGain.getTarget());  toneAmount.snap (toneAmount.getTarget());
    }

    void setParams (const OctaveParams& p)
    {
        params = p;
        downGain.setTarget (clamp01 (p.down) * 1.6f);
        upGain.setTarget (clamp01 (p.up) * 1.6f);
        dryGain.setTarget (clamp01 (p.dry) / 0.7f);
        toneAmount.setTarget (clamp01 (p.tone));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        const int maxSince = (int) (rate / 45.0);

        for (int i = 0; i < numSamples; ++i)
        {
            float x = ch[0][i];

            for (int c = 1; c < n; ++c)
                x += ch[c][i];

            x /= (float) n;

            const float dg = dryGain.next(), dn = downGain.next(), up = upGain.next(), tn = toneAmount.next();
            const float f0 = (float) rate / periodEst;

            if ((counter++ & 7) == 0)
            {
                const float ft = 500.0f * std::pow (12.0f, tn);   // 500 Hz .. 6 kHz
                toneLp.set (ft, 0.7071f);  toneLp2.set (ft, 0.7071f);
                const float fTrack = std::min (1300.0f, std::max (140.0f, 2.2f * f0));
                trackA.set (fTrack, 0.7071f);  trackB.set (fTrack, 0.7071f);
                const float fSub = std::min (900.0f, std::max (60.0f, f0));
                subA.set (fSub, 0.7071f);  subB.set (fSub, 0.7071f);
            }

            // --- the tracking lowpass and the level of the note (fast up, slow down)
            const float t = trackB.process (trackA.process (trackHp.hp (x)));
            const float a = std::abs (t);
            env += (a > env ? attack : release) * (a - env);

            if (env > floorLevel)
            {
                const float th = 0.2f * env;

                if (! high && t > th)
                {
                    high = true;
                    flip = -flip;   // the flip-flop toggles on every rising edge: half the frequency

                    if (sinceEdge > (int) (rate / 1500.0) && sinceEdge < (int) (rate / 60.0))
                    {
                        const float p = (float) sinceEdge;
                        periodEst += (std::abs (p - periodEst) > 0.25f * periodEst ? 0.6f : 0.25f) * (p - periodEst);
                    }

                    sinceEdge = 0;
                }
                else if (high && t < -th)
                    high = false;
            }

            sinceEdge = std::min (sinceEdge + 1, maxSince);

            // --- the down voice: the square, shaped by the level, lowpassed near its own pitch
            const float target = env > floorLevel ? flip * std::min (1.0f, env) * 1.15f : 0.0f;
            sub += 0.5f * (target - sub);   // a short slew, so a restart does not click
            const float down = subB.process (subA.process (sub));

            // --- the up voice: the absolute value of the lowpassed input, its DC taken out
            const float lp = upLp2.process (upLp1.process (x));
            const float upv = dcHp2.hp (dcHp.hp (std::abs (lp))) * 2.4f;

            const float wet = toneLp2.process (toneLp.process (dn * down + up * upv));
            const float out = dg * x + wet;

            for (int c = 0; c < n; ++c)
                ch[c][i] = out;   // the same on both sides
        }
    }

private:
    static constexpr float floorLevel = 0.0018f;   // -55 dB

    double rate = 48000.0;
    int channels = 1, sinceEdge = 0;
    unsigned counter = 0;
    float attack = 0.01f, release = 0.001f, env = 0.0f, flip = 1.0f, periodEst = 320.0f, sub = 0.0f;
    bool high = false;
    OctaveParams params;
    Smoothed dryGain, downGain, upGain, toneAmount;
    pedal::Pole trackHp, dcHp, dcHp2;
    detail::SVF trackA, trackB, subA, subB, upLp1, upLp2, toneLp, toneLp2;
};

//==============================================================================================================================
//   Harmonizer
//==============================================================================================================================
namespace pitch
{
struct ScaleDef { const char* name; const char* shortName; int semis[7]; };

inline constexpr int numKeys = 12, numScales = 6, numIntervals = 8;
inline constexpr ScaleDef scales[numScales] =
{
    { "Major",          "Major", { 0, 2, 4, 5, 7, 9, 11 } },
    { "Minor",          "Minor", { 0, 2, 3, 5, 7, 8, 10 } },
    { "Dorian",         "Dorian", { 0, 2, 3, 5, 7, 9, 10 } },
    { "Mixolydian",     "Mixo",  { 0, 2, 4, 5, 7, 9, 10 } },
    { "Phrygian",       "Phryg", { 0, 1, 3, 5, 7, 8, 10 } },
    { "Harmonic minor", "Harm m", { 0, 2, 3, 5, 7, 8, 11 } },
};
inline constexpr const char* keyNames[numKeys] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
/** The interval, in scale steps (a third is two steps, a fifth four, an octave seven). */
inline constexpr int intervalSteps[numIntervals] = { -4, -3, -2, 2, 3, 4, 5, 7 };
inline constexpr const char* intervalNames[numIntervals] = { "5th down", "4th down", "3rd down", "3rd up", "4th up", "5th up", "6th up", "Octave up" };

inline int floorDiv (int a, int b) { int q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) --q; return q; }

/** How many semitones the harmony note lies from `note` (a MIDI note number): the note's place in the scale (or, for a note between two scale notes,
    the scale note just below it) moved `steps` scale steps, so a third up is a major or minor third as the key and scale make it. An octave is 12 exactly. */
inline int harmonyInterval (int note, int key, int scale, int steps)
{
    if (steps == 7 || steps == -7)
        return steps > 0 ? 12 : -12;

    const auto& s = scales[std::min (std::max (scale, 0), numScales - 1)].semis;
    const int rel = note - key, oct = floorDiv (rel, 12), pc = rel - oct * 12;
    int degree = 0;

    for (int j = 0; j < 7; ++j)
        if (s[j] <= pc)
            degree = j;

    const int pos = oct * 7 + degree + steps, targetOct = floorDiv (pos, 7);
    return (targetOct * 12 + s[pos - targetOct * 7]) - (oct * 12 + s[degree]);
}

inline int keyIndexOf (float normalised)      { return std::min (numKeys - 1, std::max (0, (int) std::lround (normalised * (numKeys - 1)))); }
inline int scaleIndexOf (float normalised)    { return std::min (numScales - 1, std::max (0, (int) std::lround (normalised * (numScales - 1)))); }
inline int intervalIndexOf (float normalised) { return std::min (numIntervals - 1, std::max (0, (int) std::lround (normalised * (numIntervals - 1)))); }

/** Listens to one note. Every hop (2 ms) it measures the period of what it heard: a coarse normalised autocorrelation at about 6 kHz to find the
    period and its clarity (McLeod's method: the first strong peak, so an octave error is not chosen), then a fine one at the host rate around that
    peak, interpolated, for a period good to a fraction of a sample (a few cents). The newest samples count most, so a new note is heard in about
    two periods of its own (10 to 25 ms, longer for the lowest strings). Chords and noise have no clear period, and are reported as unvoiced. */
class PitchTracker
{
public:
    struct Result { bool voiced = false; float period = 0.0f, clarity = 0.0f, level = 0.0f; };

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        dc = std::max (1, (int) std::lround (rate / 6000.0));
        rateC = rate / dc;
        tauMinC = std::max (3, (int) (rateC / 1500.0));
        tauMaxC = (int) std::ceil (rateC / 70.0) + 1;
        winC = 2 * tauMaxC;
        hop = std::max (16, (int) std::lround (rate * 0.002));
        coarse.assign (1024, 0.0f);
        raw.assign (8192, 0.0f);
        seg.assign (4096, 0.0f);
        nsdf.assign ((size_t) (tauMaxC + 4) * (size_t) dc + 64, 0.0f);
        levelCoef = 1.0f - std::exp (-1.0f / (float) (rate * 0.02));
        hp.set (rate, 50.0f);
        lp1.setup (detail::SVF::Lowpass, rate, 1800.0f, 0.7071f);
        lp2.setup (detail::SVF::Lowpass, rate, 1800.0f, 0.7071f);
        reset();
    }

    void reset()
    {
        std::fill (coarse.begin(), coarse.end(), 0.0f);
        std::fill (raw.begin(), raw.end(), 0.0f);
        hp.reset();  lp1.reset();  lp2.reset();
        wr = wc = 0;  decCount = hopCount = 0;  ms = 0.0f;
        result = {};  hist = { 0.0f, 0.0f, 0.0f };  histCount = 0;  filtered = 0.0f;  hopped_ = false;
    }

    /** Feed one sample. Returns true when a new result is ready (every hop). */
    bool push (float x)
    {
        x = hp.hp (x);
        raw[(size_t) (wr & rawMask)] = x;
        ++wr;
        ms += levelCoef * (x * x - ms);
        const float c = lp2.process (lp1.process (x));

        if (++decCount >= dc)
        {
            decCount = 0;
            coarse[(size_t) (wc & coarseMask)] = c;
            ++wc;
        }

        if (++hopCount >= hop)
        {
            hopCount = 0;
            analyse();
            return true;
        }

        return false;
    }

    const Result& get() const { return result; }

private:
    static constexpr std::int64_t rawMask = 8191, coarseMask = 1023;

    /** Normalised square difference (McLeod), weighted towards the newest samples, for the taus in [lo, hi] over the segment x[0..n-1]. */
    void computeNsdf (const float* x, int n, int lo, int hi)
    {
        for (int tau = lo; tau <= hi; ++tau)
        {
            const int m = n - tau;

            if (m < 8) { nsdf[(size_t) tau] = 0.0f; continue; }

            double acf = 0.0, energy = 0.0;
            const float inv = 1.0f / (float) m;

            for (int j = 0; j < m; ++j)
            {
                const float w = (float) (j + 1) * inv, w2 = w * w, a = x[j], b = x[j + tau];
                acf += w2 * a * b;
                energy += w2 * (a * a + b * b);
            }

            nsdf[(size_t) tau] = energy > 1.0e-12 ? (float) (2.0 * acf / energy) : 0.0f;
        }
    }

    static float parabolic (float a, float b, float c, float& peak)
    {
        const float d = a - 2.0f * b + c;

        if (std::abs (d) < 1.0e-9f) { peak = b; return 0.0f; }

        const float shift = 0.5f * (a - c) / d;
        peak = b - 0.25f * (a - c) * shift;
        return std::max (-1.0f, std::min (1.0f, shift));
    }

    void analyse()
    {
        result.level = std::sqrt (ms);
        result.voiced = false;

        if (result.level < 0.0018f || wc < (std::int64_t) winC + 4)
        {
            histCount = 0;
            return;
        }

        // --- coarse: the first strong peak of the normalised autocorrelation at about 6 kHz
        for (int j = 0; j < winC; ++j)
            seg[(size_t) j] = coarse[(size_t) ((wc - winC + j) & coarseMask)];

        computeNsdf (seg.data(), winC, 1, tauMaxC + 1);

        int tau = 1;

        while (tau <= tauMaxC && nsdf[(size_t) tau] >= 0.0f)   // skip the lobe around tau = 0
            ++tau;

        struct Peak { int tau; float value; };
        Peak peaks[16];
        int numPeaks = 0;
        float bestValue = 0.0f;

        while (tau <= tauMaxC && numPeaks < 16)
        {
            while (tau <= tauMaxC && nsdf[(size_t) tau] <= 0.0f) ++tau;

            int at = tau;
            float best = 0.0f;

            while (tau <= tauMaxC + 1 && nsdf[(size_t) tau] > 0.0f)
            {
                if (nsdf[(size_t) tau] > best) { best = nsdf[(size_t) tau]; at = tau; }
                ++tau;
            }

            if (best > 0.0f && at >= tauMinC && at <= tauMaxC)
            {
                peaks[numPeaks++] = { at, best };
                bestValue = std::max (bestValue, best);
            }
        }

        if (numPeaks == 0 || bestValue < 0.75f)
        {
            histCount = 0;
            return;
        }

        int chosen = 0;

        for (int k = 0; k < numPeaks; ++k)
            if (peaks[k].value >= 0.88f * bestValue) { chosen = k; break; }

        float coarsePeak = 0.0f;
        const float coarseShift = parabolic (nsdf[(size_t) peaks[chosen].tau - 1], nsdf[(size_t) peaks[chosen].tau], nsdf[(size_t) peaks[chosen].tau + 1], coarsePeak);
        const float tauC = (float) peaks[chosen].tau + coarseShift;

        // --- fine: the same at the host rate, a few taus either side, interpolated
        const int tc = (int) std::lround (tauC * (float) dc), lo = std::max (2, tc - dc - 2), hi = tc + dc + 2;
        const int n = std::min (3 * tc + 96, 3500);

        if (wr < (std::int64_t) n + 8)
            return;

        for (int j = 0; j < n; ++j)
            seg[(size_t) j] = raw[(size_t) ((wr - n + j) & rawMask)];

        computeNsdf (seg.data(), n, lo - 1, hi + 1);

        int k = lo;

        for (int t = lo; t <= hi; ++t)
            if (nsdf[(size_t) t] > nsdf[(size_t) k]) k = t;

        if (k <= lo || k >= hi)   // no clear peak inside the range: the coarse choice was a shoulder
        {
            histCount = 0;
            return;
        }

        float finePeak = 0.0f;
        const float fineShift = parabolic (nsdf[(size_t) k - 1], nsdf[(size_t) k], nsdf[(size_t) k + 1], finePeak);
        const float period = (float) k + fineShift;

        if (finePeak < 0.80f)
        {
            histCount = 0;
            return;
        }

        // --- steady the estimate: a median of three, then a gentle glide; a real jump (a new note) restarts it
        if (histCount > 0 && std::abs (period - filtered) > 0.03f * filtered)
            histCount = 0;

        hist[(size_t) (histCount % 3)] = period;
        histCount = std::min (histCount + 1, 3);

        if (histCount == 1)
        {
            hist = { period, period, period };
            filtered = period;
        }
        else
        {
            std::array<float, 3> s = hist;
            std::sort (s.begin(), s.end());
            filtered += 0.35f * (s[1] - filtered);
        }

        result.voiced = true;
        result.period = filtered;
        result.clarity = finePeak;
    }

    double rate = 48000.0, rateC = 6000.0;
    int dc = 8, tauMinC = 4, tauMaxC = 87, winC = 174, hop = 96, decCount = 0, hopCount = 0, histCount = 0;
    std::int64_t wr = 0, wc = 0;
    float ms = 0.0f, levelCoef = 0.001f, filtered = 0.0f;
    std::array<float, 3> hist { { 0.0f, 0.0f, 0.0f } };
    std::vector<float> coarse, raw, seg, nsdf;
    pedal::Pole hp;
    detail::SVF lp1, lp2;
    Result result;
    bool hopped_ = false;
};

/** Plays the note again at another pitch, built from the note's own periods. Grains two periods long (Hann) start one output period apart (the
    input period divided by the ratio) and each reads the input at a fixed small delay behind the present; from one grain to the next the delay
    changes by the difference between the two hops, and when it would grow too large (or too small) the read point jumps by a whole number of
    periods, which lands on the same phase of the wave, so joins are seamless. Output = the grains summed and divided by their own window weights. */
class PsolaVoice
{
public:
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        ring.assign (16384, 0.0f);
        attackCoef = 1.0f - std::exp (-1.0f / (float) (rate * 0.002));
        releaseCoef = 1.0f - std::exp (-1.0f / (float) (rate * 0.006));
        reset();
    }

    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f);
        t = 0;  active = false;  gain = 0.0f;

        for (auto& g : grains) g.len = 0;
    }

    float process (float in, bool voiced, float period, float ratio)
    {
        ring[(size_t) (t & mask)] = in;
        const double now = (double) t;

        if (voiced && period > 8.0f)
        {
            if (! active)
            {
                active = true;  first = true;  nextStart = now;
            }

            if (now >= nextStart)
            {
                const double hopNext = (double) period / (double) ratio;

                if (first)
                {
                    delay = dMin;  first = false;
                }
                else
                {
                    const double m = std::min (4.0, std::max (0.0, std::floor ((delay + lastHop - dMin) / (double) period)));
                    delay = delay + lastHop - m * (double) period;
                }

                for (auto& g : grains)
                    if (g.len == 0)
                    {
                        g.q0 = now - delay;
                        g.len = std::max (16, (int) std::lround (2.0f * period));
                        g.age = 0;
                        break;
                    }

                lastHop = hopNext;
                nextStart += hopNext;
            }
        }
        else
            active = false;

        float y = 0.0f, ws = 0.0f;

        for (auto& g : grains)
        {
            if (g.len == 0)
                continue;

            const float w = 0.5f - 0.5f * std::cos (6.2831853f * ((float) g.age + 0.5f) / (float) g.len);
            y += w * hermite (g.q0 + (double) g.age);
            ws += w;

            if (++g.age >= g.len)
                g.len = 0;
        }

        ++t;
        const float out = y / std::max (ws, 0.3f);
        const float target = active ? 1.0f : 0.0f;
        gain += (target > gain ? attackCoef : releaseCoef) * (target - gain);
        return out * gain;
    }

private:
    struct Grain { double q0 = 0.0; int len = 0, age = 0; };

    float hermite (double pos) const
    {
        const std::int64_t i = (std::int64_t) std::floor (pos);
        const float f = (float) (pos - (double) i);
        const float xm1 = ring[(size_t) ((i - 1) & mask)], x0 = ring[(size_t) (i & mask)], x1 = ring[(size_t) ((i + 1) & mask)], x2 = ring[(size_t) ((i + 2) & mask)];
        const float c = (x1 - xm1) * 0.5f, v = x0 - x1, w = c + v, a = w + v + (x2 - x0) * 0.5f, b = w + a;
        return ((a * f - b) * f + c) * f + x0;
    }

    static constexpr std::int64_t mask = 16383;
    static constexpr double dMin = 3.0;

    double rate = 48000.0, nextStart = 0.0, delay = 3.0, lastHop = 100.0;
    std::int64_t t = 0;
    bool active = false, first = true;
    float gain = 0.0f, attackCoef = 0.01f, releaseCoef = 0.01f;
    std::vector<float> ring;
    std::array<Grain, 10> grains;
};
}

struct HarmonizerParams { float key = 9.0f / 11.0f, scale = 1.0f / 5.0f, interval = 3.0f / 7.0f, harmony = 0.5f, tone = 0.6f; };

/*  Harmonizer. Knobs: Key, Scale and Interval (three steps knobs; the defaults are A, minor, a third up), Harmony (the level of the second voice:
    5 is the same level as the note you play, 10 twice as loud, 0 silent) and Tone (a lowpass on the harmony voice, 1.2 kHz to 9.6 kHz).
    Behaviour, honestly:
      * It is for single notes: leads, runs played one note at a time. On a chord the tracker finds no single period, so the harmony voice falls
        silent (a chord that is mostly one loud note may chirp for a moment).
      * The harmony begins when the tracker has locked onto the note: about 10 to 25 ms after the pick for notes above the low E string's
        10th fret, up to about 35 ms on the lowest strings. Once it has started it follows the note with only a few milliseconds of delay, and the
        dry sound is never delayed. Fast runs: each note must sound for about twice that time to get its own harmony, so a run of 16ths at 140
        bpm (107 ms a note) is fine, a run of 32nds at 160 bpm (47 ms a note) gets a harmony that is a little late and clipped on the short notes.
      * A bend or vibrato is followed in tune (the harmony is the same interval above or below whatever you are playing). A bend of more than about
        a tone is taken as a new note part-way through, so the harmony steps once (by a semitone or less) where the interval changes.
      * A note outside the scale takes the interval of the scale note just below it, so the harmony stays in the key.
      * Hammer-ons and pull-offs are followed; a very soft note, or a note that rings out to nothing, drops below the -55 dB floor and stops. */
class Harmonizer
{
public:
    int getLatencySamples() const { return 0; }

    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        tracker.prepare (rate);
        voice.prepare (rate);
        harmonyGain.setup (rate);  toneAmount.setup (rate);
        setParams (params);
        reset();
    }

    void reset()
    {
        tracker.reset();  voice.reset();  toneA.reset();  toneB.reset();
        harmonyGain.snap (harmonyGain.getTarget());  toneAmount.snap (toneAmount.getTarget());
        voicedState = false;  onRun = offRun = 0;  latched = false;  latchedNote = 0;  lastMidi = 0.0f;  period = 0.0f;  ratio = 1.25f;  counter = 0;
    }

    void setParams (const HarmonizerParams& p)
    {
        params = p;
        keyIndex = pitch::keyIndexOf (p.key);
        scaleIndex = pitch::scaleIndexOf (p.scale);
        intervalIndex = pitch::intervalIndexOf (p.interval);
        harmonyGain.setTarget (std::min (2.0f, clamp01 (p.harmony) * 2.0f));
        toneAmount.setTarget (clamp01 (p.tone));
    }

    /** The interval (in semitones) the voice is playing now, or 0 if it is silent. For the display and the checks. */
    int currentInterval() const { return voicedState ? intervalNow : 0; }
    bool isVoiced() const { return voicedState; }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            float x = ch[0][i];

            for (int c = 1; c < n; ++c)
                x += ch[c][i];

            x /= (float) n;

            if (tracker.push (x))
                onHop (tracker.get());

            const float hg = harmonyGain.next(), tn = toneAmount.next();

            if ((counter++ & 15) == 0)
            {
                const float f = 1200.0f * std::pow (8.0f, tn);
                toneA.setup (detail::SVF::Lowpass, rate, f, 0.7071f);   // setup keeps the state: only the corner changes
                toneB.setup (detail::SVF::Lowpass, rate, f, 0.7071f);
            }

            const float h = toneB.process (toneA.process (voice.process (x, voicedState, period, ratio))) * hg;

            for (int c = 0; c < n; ++c)
                ch[c][i] += h;
        }
    }

private:
    void onHop (const pitch::PitchTracker::Result& r)
    {
        if (r.voiced) { ++onRun; offRun = 0; }
        else          { ++offRun; onRun = 0; }

        if (! voicedState && onRun >= 2)
        {
            voicedState = true;
            latched = false;
        }

        if (voicedState && offRun >= 3)
            voicedState = false;

        if (! (voicedState && r.voiced))
            return;

        period = r.period;
        const float midi = 69.0f + 12.0f * std::log2 ((float) rate / (period * 440.0f));

        if (! latched)
        {
            latchedNote = (int) std::lround (midi);
            latched = true;
        }
        else if (std::abs (midi - lastMidi) > 0.8f || std::abs (midi - (float) latchedNote) > 1.6f)
            latchedNote = (int) std::lround (midi);   // a new note (or a bend past a tone and a half)

        lastMidi = midi;
        intervalNow = pitch::harmonyInterval (latchedNote, keyIndex, scaleIndex, pitch::intervalSteps[intervalIndex]);
        ratio = std::pow (2.0f, (float) intervalNow / 12.0f);
    }

    double rate = 48000.0;
    int channels = 1, keyIndex = 9, scaleIndex = 1, intervalIndex = 3, onRun = 0, offRun = 0, latchedNote = 0, intervalNow = 0;
    unsigned counter = 0;
    bool voicedState = false, latched = false;
    float lastMidi = 0.0f, period = 0.0f, ratio = 1.25f;
    HarmonizerParams params;
    Smoothed harmonyGain, toneAmount;
    pitch::PitchTracker tracker;
    pitch::PsolaVoice voice;
    detail::SVF toneA { detail::SVF::Lowpass, 48000.0, 4000.0f }, toneB { detail::SVF::Lowpass, 48000.0, 4000.0f };
};
}
