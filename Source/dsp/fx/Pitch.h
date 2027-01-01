/* Pitch.h -- two pitch pedals.

   Octave:      an octave pedal. A bank of narrow filters splits the sound into slowly varying pieces; halving (down) or doubling (up) the phase
                of each piece plays every partial an octave lower or higher, with no pitch tracking, so chords work and nothing locks onto the
                wrong note. About 2 ms of delay, which the dry signal shares so that blending stays in step.
   Harmonizer:  a harmony voice for single-note leads. A pitch tracker listens to the note (about 15 to 25 ms to lock on, less on high notes),
                works out which note of the chosen key and scale it is, and a pitch-synchronous grain shifter plays a second voice at the chosen
                interval (a third, a fourth, a fifth ... above or below, in the key, so the thirds are major or minor as the scale needs).
                The voice is built from the note's own periods (a grain is two periods long and follows the input a few milliseconds behind),
                so it is in tune with the played note to a few cents and follows bends and vibrato; nothing is stored or stretched.

   Both follow the rules in Fx.h. The Harmonizer never delays or touches the dry signal; the Octave holds it back by its own 2 ms and reports that. */
#pragma once
#include "Pedals.h"

#include <array>
#include <vector>

namespace amp::fx
{
//==============================================================================================================================
//   Octave
//==============================================================================================================================
struct OctaveParams { float down = 0.6f, up = 0.3f, dry = 0.7f, tone = 0.6f; };

/*  Octave. Knobs: Down and Up are the level of each octave voice, Dry the level of the note you play, Tone the top end of the two octave voices
    (a lowpass from 500 Hz to 6 kHz).
    How it works: a bank of about forty narrow filters (six to the octave, 65 Hz to 3.3 kHz, each two one-pole resonators in a row) splits what you
    play into slowly varying pieces, each with an amplitude and a phase. The phase of a piece that is a steady partial advances at exactly that
    partial's frequency. Halving the phase advance of each piece (and summing the pieces times their amplitudes) plays every partial at exactly half
    its frequency; doubling it plays every partial at exactly twice its frequency. Nothing is tracked, so nothing can lock onto the wrong note:
    a chord comes out as the chord an octave lower (or higher), a bend is followed at once, and a note that fades just fades.
    Two details make the sum even from note to note. A partial that lies between two filters is seen by both, each through its own phase shift, so the
    shift of the filter at the partial's measured frequency (from the smoothed phase step of the piece itself) is taken out before the phase is
    halved or doubled; every filter that carries the partial then agrees. And each piece is weighted by its filter's gain at that frequency, so the
    sum does not depend on where the partial falls between filters.
    The down voice's phase is halved one sample at a time (the step of the unit phasor, square-rooted by (1+d)/|1+d|, which needs no trig); the up
    voice is the unit phasor squared. The bank's delay is about 2 ms for the notes that matter, and the dry signal is delayed by the same amount so that
    Dry and the octaves stay in step (the pedal reports that delay as its latency). The frequency correction is refreshed every fourth sample.
    Cost: about 40 bands times a few dozen operations per sample; skipped while both octaves are off. */
class Octave
{
public:
    int getLatencySamples() const { return dryDelay; }

    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        dryGain.setup (rate);  downGain.setup (rate);  upGain.setup (rate);  toneAmount.setup (rate);
        setParams (params);
        bands.clear();

        for (double f = 65.0; f < 3300.0; f *= std::pow (2.0, 1.0 / 6.0))
        {
            Band b;
            const double w = 2.0 * 3.14159265358979 * f / rate;
            b.rotRe = std::cos (w);  b.rotIm = std::sin (w);
            const double bw = f * (std::pow (2.0, 0.5 / 6.0) - std::pow (2.0, -0.5 / 6.0)) * 1.5;
            b.r = std::exp (-3.14159265358979 * bw / rate);
            b.k = 1.0 - b.r;
            b.dSRe = b.rotRe;  b.dSIm = b.rotIm;
            bands.push_back (b);
        }

        // the sum of the squared band gains at a partial's frequency, averaged over 300 to 900 Hz: what the weighted sum is divided by
        double acc = 0.0;  int cnt = 0;

        for (double f = 300.0; f < 900.0; f *= 1.01)
        {
            double sum = 0.0;
            const double w = 2.0 * 3.14159265358979 * f / rate;

            for (auto& b : bands)
            {
                const double dl = w - std::atan2 (b.rotIm, b.rotRe);
                const double qRe = 1.0 - b.r * std::cos (dl), qIm = b.r * std::sin (dl);
                const double g = b.k * b.k / (qRe * qRe + qIm * qIm);
                sum += g * g;
            }

            acc += sum;  ++cnt;
        }

        wNorm = acc / (double) cnt;
        dryDelay = (int) std::lround (0.002 * rate);
        dryRing.assign ((size_t) dryDelay + 1, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& b : bands)
        {
            b.y1Re = b.y1Im = b.y2Re = b.y2Im = 0.0;
            b.zRe = 1.0;  b.zIm = 0.0;  b.hRe = 1.0;  b.hIm = 0.0;  b.pRe = 1.0;  b.pIm = 0.0;
            b.cRe = 1.0;  b.cIm = 0.0;  b.hmag = b.k * b.k;  b.dSRe = b.rotRe;  b.dSIm = b.rotIm;  b.init = false;
        }

        toneLp.reset();  toneLp2.reset();
        std::fill (dryRing.begin(), dryRing.end(), 0.0f);
        ringPos = 0;  counter = 0;  wasActive = false;
        dryGain.snap (dryGain.getTarget());  downGain.snap (downGain.getTarget());  upGain.snap (upGain.getTarget());  toneAmount.snap (toneAmount.getTarget());
    }

    void setParams (const OctaveParams& p)
    {
        params = p;
        downGain.setTarget (clamp01 (p.down) * 1.6f * downTrim);
        upGain.setTarget (clamp01 (p.up) * 1.6f * upTrim);
        dryGain.setTarget (clamp01 (p.dry) / 0.7f);
        toneAmount.setTarget (clamp01 (p.tone));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);

        for (int i = 0; i < numSamples; ++i)
        {
            float x = ch[0][i];

            for (int c = 1; c < n; ++c)
                x += ch[c][i];

            x /= (float) n;

            const float dg = dryGain.next(), dn = downGain.next(), up = upGain.next(), tn = toneAmount.next();
            const unsigned tick = counter++;

            if ((tick & 7) == 0)
            {
                const float ft = 500.0f * std::pow (12.0f, tn);   // 500 Hz .. 6 kHz
                toneLp.set (ft, 0.7071f);  toneLp2.set (ft, 0.7071f);
            }

            const bool wantDown = dn > 1.0e-4f || downGain.getTarget() > 1.0e-4f, wantUp = up > 1.0e-4f || upGain.getTarget() > 1.0e-4f;
            double sumDown = 0.0, sumUp = 0.0;

            if (wantDown || wantUp)
            {
                if (! wasActive) { for (auto& b : bands) b.init = false; }   // (a voice switched on mid-note starts from the note's phase as it is)
                wasActive = true;
                const bool refresh = (tick & 3) == 0;
                const double in = (double) x;

                for (auto& b : bands)
                {
                    // two resonators in a row: y = k * x + r * rot * y
                    const double r1Re = b.rotRe * b.y1Re - b.rotIm * b.y1Im, r1Im = b.rotRe * b.y1Im + b.rotIm * b.y1Re;
                    b.y1Re = b.k * in + b.r * r1Re;  b.y1Im = b.r * r1Im;
                    const double r2Re = b.rotRe * b.y2Re - b.rotIm * b.y2Im, r2Im = b.rotRe * b.y2Im + b.rotIm * b.y2Re;
                    b.y2Re = b.k * b.y1Re + b.r * r2Re;  b.y2Im = b.k * b.y1Im + b.r * r2Im;

                    const double mag2 = b.y2Re * b.y2Re + b.y2Im * b.y2Im;

                    if (mag2 < 1.0e-24)
                    {
                        b.y1Re *= 0.99;  b.y1Im *= 0.99;   // (keeps a silent band out of the denormals)
                        b.y2Re *= 0.99;  b.y2Im *= 0.99;
                        b.init = false;
                        continue;
                    }

                    const double a = std::sqrt (mag2), inv = 1.0 / a;
                    const double uRe = b.y2Re * inv, uIm = b.y2Im * inv;   // the unit phasor now

                    // the phase step of this band, smoothed over about the band's own response time
                    const double dRe = uRe * b.zRe + uIm * b.zIm, dIm = uIm * b.zRe - uRe * b.zIm;
                    const double sm = 2.0 * b.k;
                    b.dSRe += sm * (dRe - b.dSRe);  b.dSIm += sm * (dIm - b.dSIm);

                    if (refresh)
                    {
                        // the filter's phase and gain at the frequency the band is actually carrying: q = 1 - r e^{-j(w - w0)}
                        const double dm2 = b.dSRe * b.dSRe + b.dSIm * b.dSIm;
                        const double id = dm2 > 1.0e-18 ? 1.0 / std::sqrt (dm2) : 0.0;
                        const double eRe = dm2 > 1.0e-18 ? b.dSRe * id : b.rotRe, eIm = dm2 > 1.0e-18 ? -b.dSIm * id : -b.rotIm;   // conj(dHat)
                        const double mRe = eRe * b.rotRe - eIm * b.rotIm, mIm = eRe * b.rotIm + eIm * b.rotRe;                       // conj(dHat) * rot
                        const double qRe = 1.0 - b.r * mRe, qIm = -b.r * mIm;
                        const double q2 = qRe * qRe + qIm * qIm;
                        const double iq2 = 1.0 / q2;
                        b.cRe = (qRe * qRe - qIm * qIm) * iq2;  b.cIm = 2.0 * qRe * qIm * iq2;   // q^2 / |q|^2
                        b.hmag = b.k * b.k * iq2;
                    }

                    // the partial's own phasor, with the filter's phase taken out
                    const double pRe = uRe * b.cRe - uIm * b.cIm, pIm = uRe * b.cIm + uIm * b.cRe;
                    const double w = b.hmag * a;

                    if (wantDown)
                    {
                        if (! b.init)
                        {
                            const double m = std::sqrt (std::max (1.0e-30, 2.0 + 2.0 * pRe));   // the principal square root of the phasor
                            b.hRe = (1.0 + pRe) / m;  b.hIm = pIm / m;
                            b.init = true;
                        }
                        else
                        {
                            // the step of p between samples, d = p * conj(pPrev); its square root is (1+d)/|1+d|
                            const double sRe = 1.0 + (pRe * b.pRe + pIm * b.pIm), sIm = pIm * b.pRe - pRe * b.pIm;
                            const double ms2 = sRe * sRe + sIm * sIm;
                            double hsRe = 0.0, hsIm = 1.0;

                            if (ms2 > 1.0e-18) { const double ims = 1.0 / std::sqrt (ms2); hsRe = sRe * ims;  hsIm = sIm * ims; }

                            const double nRe = b.hRe * hsRe - b.hIm * hsIm, nIm = b.hRe * hsIm + b.hIm * hsRe;
                            const double g = 1.5 - 0.5 * (nRe * nRe + nIm * nIm);   // one Newton step keeps it at unit length
                            b.hRe = nRe * g;  b.hIm = nIm * g;
                        }

                        sumDown += w * b.hRe;
                    }

                    if (wantUp)
                        sumUp += w * (pRe * pRe - pIm * pIm);

                    b.pRe = pRe;  b.pIm = pIm;
                    b.zRe = uRe;  b.zIm = uIm;
                }
            }
            else
                wasActive = false;

            const double norm = 1.0 / wNorm;
            const float wet = toneLp2.process (toneLp.process (dn * (float) (sumDown * norm) + up * (float) (sumUp * norm)));

            // the note you play, delayed to line up with the octaves
            dryRing[(size_t) ringPos] = x;
            ringPos = (ringPos + 1) % (int) dryRing.size();
            const float xd = dryRing[(size_t) ringPos];
            const float out = dg * xd + wet;

            for (int c = 0; c < n; ++c)
                ch[c][i] = out;   // the same on both sides
        }
    }

private:
    struct Band
    {
        double rotRe = 1.0, rotIm = 0.0, r = 0.99, k = 0.01;
        double y1Re = 0.0, y1Im = 0.0, y2Re = 0.0, y2Im = 0.0, zRe = 1.0, zIm = 0.0, hRe = 1.0, hIm = 0.0, pRe = 1.0, pIm = 0.0;
        double dSRe = 1.0, dSIm = 0.0, cRe = 1.0, cIm = 0.0, hmag = 1.0;
        bool init = false;
    };

    static constexpr float downTrim = 2.65f, upTrim = 2.35f;   // the bank's level against the note, brought to where the earlier Octave sat (tests/pitch_check.cpp prints both)

    double rate = 48000.0, wNorm = 1.0;
    int channels = 1, dryDelay = 96, ringPos = 0;
    unsigned counter = 0;
    bool wasActive = false;
    OctaveParams params;
    Smoothed dryGain, downGain, upGain, toneAmount;
    std::vector<Band> bands;
    std::vector<float> dryRing;
    detail::SVF toneLp { detail::SVF::Lowpass, 48000.0, 3000.0f }, toneLp2 { detail::SVF::Lowpass, 48000.0, 3000.0f };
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

namespace pitch
{
/** A pitch shifter for whatever comes in, single notes or chords: a phase vocoder. Every quarter of a 2048-sample frame (at 44.1 or 48 kHz; 4096 at
    96 kHz) it takes the Fourier transform of the last frame under a Hann window, works out the true frequency of every bin from how its phase moved since
    the last hop, moves each bin's energy to the bin `ratio` times higher with its frequency multiplied by `ratio`, lets the phases run on from there, and
    overlap-adds the inverse transform. It does not listen for a note, so a chord keeps its shape, moved by the same ratio. The price: the output is
    three quarters of a frame behind the input (32 ms at 48 kHz), and the sound is a little soft and "phasey" on the attack of a note. */
class SpectralShifter
{
public:
    void prepare (double sampleRate)
    {
        N = 2048;

        while ((double) N < 0.042 * sampleRate)
            N *= 2;

        step = N / oversample;
        latencyFrames = N - step;
        freqPerBin = (float) (sampleRate / (double) N);
        expected = 2.0f * pi32 * (float) step / (float) N;
        const int half = N / 2;
        window.resize ((size_t) N);
        cosTable.resize ((size_t) half);
        sinTable.resize ((size_t) half);

        for (int k = 0; k < N; ++k)
            window[(size_t) k] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * k / N));

        for (int k = 0; k < half; ++k)
        {
            cosTable[(size_t) k] = (float) std::cos (2.0 * 3.14159265358979 * k / N);
            sinTable[(size_t) k] = (float) std::sin (2.0 * 3.14159265358979 * k / N);
        }

        inFifo.assign ((size_t) N, 0.0f);
        outFifo.assign ((size_t) N, 0.0f);
        re.assign ((size_t) N, 0.0f);
        im.assign ((size_t) N, 0.0f);
        accum.assign ((size_t) (2 * N), 0.0f);
        lastPhase.assign ((size_t) (half + 1), 0.0f);
        sumPhase.assign ((size_t) (half + 1), 0.0f);
        anaMagn.assign ((size_t) (half + 1), 0.0f);
        anaFreq.assign ((size_t) (half + 1), 0.0f);
        synMagn.assign ((size_t) (half + 1), 0.0f);
        synFreq.assign ((size_t) (half + 1), 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (inFifo.begin(), inFifo.end(), 0.0f);
        std::fill (outFifo.begin(), outFifo.end(), 0.0f);
        std::fill (accum.begin(), accum.end(), 0.0f);
        std::fill (lastPhase.begin(), lastPhase.end(), 0.0f);
        std::fill (sumPhase.begin(), sumPhase.end(), 0.0f);
        rover = latencyFrames;
    }

    /** One sample in, one sample out (delayed by getLatencySamples()); `ratio` is the pitch ratio, read at each hop. */
    float process (float x, float ratio)
    {
        inFifo[(size_t) rover] = x;
        const float out = outFifo[(size_t) (rover - latencyFrames)];
        ++rover;

        if (rover >= N)
        {
            rover = latencyFrames;
            transform (ratio);
        }

        return out;
    }

    int getLatencySamples() const { return latencyFrames; }

private:
    static constexpr float pi32 = 3.14159265f;
    static constexpr int oversample = 4;

    void fft (bool inverse)
    {
        // Iterative radix-2, in place, on re and im (size N).
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;

            for (; j & bit; bit >>= 1)
                j ^= bit;

            j ^= bit;

            if (i < j)
            {
                std::swap (re[(size_t) i], re[(size_t) j]);
                std::swap (im[(size_t) i], im[(size_t) j]);
            }
        }

        for (int len = 2; len <= N; len <<= 1)
        {
            const int halfLen = len / 2, stride = N / len;

            for (int i = 0; i < N; i += len)
                for (int k = 0; k < halfLen; ++k)
                {
                    const float wr = cosTable[(size_t) (k * stride)], wi = (inverse ? 1.0f : -1.0f) * sinTable[(size_t) (k * stride)];
                    const size_t u = (size_t) (i + k), v = (size_t) (i + k + halfLen);
                    const float tr = re[v] * wr - im[v] * wi, ti = re[v] * wi + im[v] * wr;
                    re[v] = re[u] - tr;  im[v] = im[u] - ti;
                    re[u] += tr;         im[u] += ti;
                }
        }
    }

    void transform (float ratio)
    {
        const int half = N / 2;

        for (int k = 0; k < N; ++k)
        {
            re[(size_t) k] = inFifo[(size_t) k] * window[(size_t) k];
            im[(size_t) k] = 0.0f;
        }

        fft (false);

        // Analysis: the true frequency of every bin, from how far its phase has moved since the last hop.
        for (int k = 0; k <= half; ++k)
        {
            const float r = re[(size_t) k], i = im[(size_t) k];
            const float magn = 2.0f * std::sqrt (r * r + i * i);
            const float phase = std::atan2 (i, r);
            float tmp = phase - lastPhase[(size_t) k];
            lastPhase[(size_t) k] = phase;
            tmp -= (float) k * expected;
            long qpd = (long) (tmp / pi32);
            qpd += qpd >= 0 ? (qpd & 1) : -(qpd & 1);
            tmp -= pi32 * (float) qpd;
            tmp = (float) oversample * tmp / (2.0f * pi32);
            anaMagn[(size_t) k] = magn;
            anaFreq[(size_t) k] = (float) k * freqPerBin + tmp * freqPerBin;
        }

        // Shifting: every bin's energy goes to the bin `ratio` times higher, with its frequency times `ratio`.
        std::fill (synMagn.begin(), synMagn.end(), 0.0f);
        std::fill (synFreq.begin(), synFreq.end(), 0.0f);

        for (int k = 0; k <= half; ++k)
        {
            const long index = (long) ((float) k * ratio + 0.5f);

            if (index >= 0 && index <= half)
            {
                synMagn[(size_t) index] += anaMagn[(size_t) k];
                synFreq[(size_t) index] = anaFreq[(size_t) k] * ratio;
            }
        }

        // Moving bins apart (or piling them up) changes how much energy the frame has; put it back, so the shifted sound is as loud as the one that came in.
        float energyIn = 0.0f, energyOut = 0.0f;

        for (int k = 0; k <= half; ++k)
        {
            energyIn += anaMagn[(size_t) k] * anaMagn[(size_t) k];
            energyOut += synMagn[(size_t) k] * synMagn[(size_t) k];
        }

        const float fix = energyOut > 1.0e-12f ? std::min (2.0f, std::sqrt (energyIn / energyOut)) : 1.0f;

        // Synthesis: run every bin's phase on at its new frequency.
        for (int k = 0; k <= half; ++k)
        {
            float tmp = synFreq[(size_t) k] - (float) k * freqPerBin;
            tmp /= freqPerBin;
            tmp = 2.0f * pi32 * tmp / (float) oversample;
            tmp += (float) k * expected;
            sumPhase[(size_t) k] += tmp;
            const float phase = sumPhase[(size_t) k], magn = synMagn[(size_t) k] * fix;
            re[(size_t) k] = magn * std::cos (phase);
            im[(size_t) k] = magn * std::sin (phase);
        }

        for (int k = half + 1; k < N; ++k)   // the negative frequencies are the mirror image of the positive ones
        {
            re[(size_t) k] = re[(size_t) (N - k)];
            im[(size_t) k] = -im[(size_t) (N - k)];
        }

        fft (true);

        for (int k = 0; k < N; ++k)
            accum[(size_t) k] += window[(size_t) k] * re[(size_t) k] / ((float) half * (float) oversample) * (2.0f / 3.0f);

        for (int k = 0; k < step; ++k)
            outFifo[(size_t) k] = accum[(size_t) k];

        std::copy (accum.begin() + step, accum.begin() + step + N, accum.begin());
        std::fill (accum.begin() + N, accum.begin() + N + step, 0.0f);

        for (int k = 0; k < latencyFrames; ++k)
            inFifo[(size_t) k] = inFifo[(size_t) (k + step)];
    }

    int N = 2048, step = 512, latencyFrames = 1536, rover = 1536;
    float freqPerBin = 23.4375f, expected = 0.0f;
    std::vector<float> window, cosTable, sinTable, inFifo, outFifo, re, im, accum, lastPhase, sumPhase, anaMagn, anaFreq, synMagn, synFreq;
};
}

struct HarmonizerParams { float key = 9.0f / 11.0f, scale = 1.0f / 5.0f, interval = 3.0f / 7.0f, harmony = 0.5f, tone = 0.6f, chords = 0.0f; };

/*  Harmonizer. Knobs: Key, Scale and Interval (three steps knobs; the defaults are A, minor, a third up), Harmony (the level of the second voice:
    5 is the same level as the note you play, 10 twice as loud, 0 silent) and Tone (a lowpass on the harmony voice, 1.2 kHz to 9.6 kHz).
    Behaviour, honestly:
      * It is for single notes: leads, runs played one note at a time. On a chord the tracker finds no single period, so the harmony voice falls
        silent (a chord that is mostly one loud note may chirp for a moment) -- unless Chords is up: then, once the tracker has heard no single note for
        60 ms and the sound is louder than -50 dBFS, the whole chord is moved by one fixed interval (the one from the key's root: a minor third up in a
        minor key is three semitones, an octave is 12) by a pitch shifter that does not listen for a note, faded in over 15 ms and out over 25 ms when a
        single note comes back. Chords is the level of that voice (10 is as loud as the single-note harmony; 0 is off, and then nothing below changes);
        it is 32 ms behind the chord (three quarters of a 2048-sample frame) and a little soft on the attack.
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
        shifter.prepare (rate);
        harmonyGain.setup (rate);  toneAmount.setup (rate);
        envDecay = std::exp (-1.0f / (0.05f * (float) rate));
        chordUp = 1.0f - std::exp (-1.0f / (0.015f * (float) rate));
        chordDown = 1.0f - std::exp (-1.0f / (0.025f * (float) rate));
        setParams (params);
        reset();
    }

    void reset()
    {
        tracker.reset();  voice.reset();  shifter.reset();  toneA.reset();  toneB.reset();
        inputEnv = 0.0f;  chordAmount = 0.0f;  loudUnvoiced = 0;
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
        chordsLevel = clamp01 (p.chords);
        chordRatio = std::pow (2.0f, (float) pitch::harmonyInterval (keyIndex, keyIndex, scaleIndex, pitch::intervalSteps[intervalIndex]) / 12.0f);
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

            if (chordsLevel > 0.0f)
                inputEnv = std::max (std::abs (x), inputEnv * envDecay);

            if (tracker.push (x))
            {
                onHop (tracker.get());
                loudUnvoiced = (! voicedState && inputEnv > 0.00316f) ? loudUnvoiced + 1 : 0;   // hops (2 ms) of sound above -50 dBFS with no single note in it
            }

            const float hg = harmonyGain.next(), tn = toneAmount.next();

            if ((counter++ & 15) == 0)
            {
                const float f = 1200.0f * std::pow (8.0f, tn);
                toneA.setup (detail::SVF::Lowpass, rate, f, 0.7071f);   // setup keeps the state: only the corner changes
                toneB.setup (detail::SVF::Lowpass, rate, f, 0.7071f);
            }

            float voiceOut = voice.process (x, voicedState, period, ratio);

            if (chordsLevel > 0.0f)
            {
                const float chordSound = shifter.process (x, chordRatio);
                const bool chordNow = loudUnvoiced >= 30;   // 60 ms of sound louder than -50 dBFS with no single note in it
                chordAmount += ((chordNow ? 1.0f : 0.0f) - chordAmount) * (chordNow ? chordUp : chordDown);
                voiceOut += chordSound * chordAmount * chordsLevel;
            }

            const float h = toneB.process (toneA.process (voiceOut)) * hg;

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
    int loudUnvoiced = 0;
    float chordsLevel = 0.0f, chordRatio = 1.2f, inputEnv = 0.0f, chordAmount = 0.0f, envDecay = 0.999f, chordUp = 0.01f, chordDown = 0.01f;
    pitch::SpectralShifter shifter;
    Smoothed harmonyGain, toneAmount;
    pitch::PitchTracker tracker;
    pitch::PsolaVoice voice;
    detail::SVF toneA { detail::SVF::Lowpass, 48000.0, 4000.0f }, toneB { detail::SVF::Lowpass, 48000.0, 4000.0f };
};
}
