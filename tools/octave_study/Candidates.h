// Candidates.h -- the octave methods under study, each a mono in / mono out voice (one octave, down or up), at the host rate.
#pragma once
#include "dsp/fx/Pitch.h"

#include <complex>
#include <memory>
#include <vector>

struct Candidate
{
    virtual ~Candidate() = default;
    virtual void prepare (double rate) = 0;
    virtual float tick (float x) = 0;
    virtual int latency() const { return 0; }
};

/** The Octave that is in the app (the study began when this was the analog flip-flop): its down voice (or up voice) alone, at a fixed level. */
struct CurrentOctave : Candidate
{
    bool down;
    amp::fx::Octave o;
    explicit CurrentOctave (bool d) : down (d) {}

    void prepare (double rate) override
    {
        o.prepare (rate, 64, 1);
        amp::fx::OctaveParams p;
        p.down = down ? 0.625f : 0.0f;  p.up = down ? 0.0f : 0.625f;  p.dry = 0.0f;  p.tone = 0.6f;
        o.setParams (p);
        o.reset();
    }

    float tick (float x) override
    {
        float v = x; float* c[1] = { &v };
        o.process (c, 1, 1);
        return v;
    }
};

inline std::unique_ptr<Candidate> makeCurrent (bool down) { return std::make_unique<CurrentOctave> (down); }

//==============================================================================================================================
// B. The analog method, but the tracker says when an edge is real.
//==============================================================================================================================
/** The shipped down voice (tracking lowpass, flip-flop on its rising edges, lowpassed square) with the robust pitch tracker in charge of the period:
    an edge closer than 0.6 periods to the last is ignored, and when the tracker and the edge counter disagree by about an octave the tracker wins.
    Up voice: the same rectifier as shipped. */
struct LockedAnalog : Candidate
{
    bool down;
    explicit LockedAnalog (bool d) : down (d) {}
    double rate = 48000.0;
    amp::fx::pitch::PitchTracker trk;
    amp::fx::pedal::Pole trackHp, dcHp, dcHp2;
    amp::detail::SVF trackA, trackB, subA, subB, upLp1, upLp2, toneLp1, toneLp2;
    float env = 0, attack = 0, release = 0, flip = 1, periodEst = 320, sub = 0, trkPeriod = 0;
    bool high = false, trkVoiced = false;
    int sinceEdge = 0; unsigned counter = 0;

    void prepare (double r) override
    {
        using namespace amp::fx; namespace detail = amp::detail;
        rate = r;
        trk.prepare (rate);
        attack = 1.0f - std::exp (-1.0f / (float) (rate * 0.0008));
        release = 1.0f - std::exp (-1.0f / (float) (rate * 0.090));
        trackHp.set (rate, 35.0f); dcHp.set (rate, 60.0f); dcHp2.set (rate, 60.0f);
        for (auto* f : { &trackA, &trackB, &subA, &subB }) f->setup (amp::detail::SVF::Lowpass, rate, 400.0f, 0.7071f);
        for (auto* f : { &upLp1, &upLp2 }) f->setup (amp::detail::SVF::Lowpass, rate, 3000.0f, 0.7071f);
        for (auto* f : { &toneLp1, &toneLp2 }) f->setup (amp::detail::SVF::Lowpass, rate, 3000.0f, 0.7071f);
        periodEst = (float) (rate / 150.0);
    }

    float tick (float x) override
    {
        using namespace amp::fx; namespace detail = amp::detail;

        if (trk.push (x))
        {
            const auto& g = trk.get();
            trkVoiced = g.voiced && g.clarity > 0.8f;
            if (trkVoiced) trkPeriod = g.period;
        }

        const float f0 = (float) rate / periodEst;

        if ((counter++ & 7) == 0)
        {
            toneLp1.set (3000.0f, 0.7071f); toneLp2.set (3000.0f, 0.7071f);
            const float fTrack = std::min (1300.0f, std::max (140.0f, 2.2f * f0));
            trackA.set (fTrack, 0.7071f); trackB.set (fTrack, 0.7071f);
            const float fSub = std::min (900.0f, std::max (60.0f, f0));
            subA.set (fSub, 0.7071f); subB.set (fSub, 0.7071f);
        }

        const float t = trackB.process (trackA.process (trackHp.hp (x)));
        const float a = std::abs (t);
        env += (a > env ? attack : release) * (a - env);

        if (trkVoiced)
        {
            const float ratio = periodEst / trkPeriod;
            periodEst += (ratio < 0.7f || ratio > 1.4f ? 0.5f : 0.05f) * (trkPeriod - periodEst);   // the tracker leads; a wrong octave is corrected at once
        }

        const int minGap = (int) (0.6f * periodEst);

        if (env > 0.0018f)
        {
            const float th = 0.2f * env;

            if (! high && t > th)
            {
                high = true;

                if (sinceEdge >= minGap)
                {
                    flip = -flip;

                    if (! trkVoiced && sinceEdge > (int) (rate / 1500.0) && sinceEdge < (int) (rate / 60.0))
                    {
                        const float p = (float) sinceEdge;
                        periodEst += (std::abs (p - periodEst) > 0.25f * periodEst ? 0.6f : 0.25f) * (p - periodEst);
                    }

                    sinceEdge = 0;
                }
            }
            else if (high && t < -th)
                high = false;
        }

        sinceEdge = std::min (sinceEdge + 1, (int) (rate / 45.0));

        float w;

        if (down)
        {
            const float target = env > 0.0018f ? flip * std::min (1.0f, env) * 1.15f : 0.0f;
            sub += 0.5f * (target - sub);
            w = subB.process (subA.process (sub));
        }
        else
        {
            const float lp = upLp2.process (upLp1.process (x));
            w = dcHp2.hp (dcHp.hp (std::abs (lp))) * 2.4f;
        }

        return toneLp2.process (toneLp1.process (w)) * 1.0f;
    }
};

//==============================================================================================================================
// C. Time-domain pitch shift by spliced playback
//==============================================================================================================================
/** The note played back at exactly half (or double) speed from a delay line; whenever the read point has drifted a couple of periods from where it
    should be it jumps a whole number of periods, which lands on the same phase of the wave, so the splice is seamless (and a short crossfade covers the rest).
    The pitch period comes from the tracker; while it is unsure, the voice fades out. Exact ratio, the note's own tone, one voice (chords go quiet). */
struct SpliceShifter : Candidate
{
    double ratio;
    explicit SpliceShifter (double r) : ratio (r) {}
    double rate = 48000.0;
    amp::fx::pitch::PitchTracker trk;
    std::vector<float> ring;
    std::int64_t w = 0;
    double pos = 0.0, pos2 = 0.0;
    int fade = 0, fadeLen = 1;
    float gain = 0.0f, period = 0.0f, attackCoef = 0.0f, releaseCoef = 0.0f;
    bool voiced = false, started = false; int offRun = 0;
    static constexpr std::int64_t mask = 16383;

    void prepare (double r) override
    {
        rate = r;
        trk.prepare (rate);
        ring.assign (16384, 0.0f);
        attackCoef = 1.0f - std::exp (-1.0f / (float) (rate * 0.003));
        releaseCoef = 1.0f - std::exp (-1.0f / (float) (rate * 0.012));
    }

    float read (double p) const
    {
        const std::int64_t i = (std::int64_t) std::floor (p);
        const float f = (float) (p - (double) i);
        const float a = ring[(size_t) ((i - 1) & mask)], b = ring[(size_t) (i & mask)], c = ring[(size_t) ((i + 1) & mask)], d = ring[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

    float tick (float x) override
    {
        if (trk.push (x))
        {
            const auto& g = trk.get();

            if (g.voiced) { period = g.period; voiced = true; offRun = 0; }
            else if (++offRun >= 3) voiced = false;
        }

        ring[(size_t) (w & mask)] = x;
        const double lagMin = 96.0;
        float out = 0.0f;

        if (voiced && period > 8.0f)
        {
            const double lagMax = lagMin + 2.0 * (double) period;

            if (! started) { pos = (double) w - lagMin - (double) period; started = true; fade = 0; }

            double lag = (double) w - pos;

            if (ratio < 1.0 && lag > lagMax)
            {
                pos2 = pos;  fade = fadeLen = std::max (24, (int) (0.4 * period));
                pos += 2.0 * (double) period;
            }
            else if (ratio > 1.0 && lag < lagMin)
            {
                pos2 = pos;  fade = fadeLen = std::max (24, (int) (0.4 * period));
                pos -= 2.0 * (double) period;
            }

            out = read (pos);

            if (fade > 0)
            {
                const float m = (float) fade / (float) fadeLen;
                out = (1.0f - m) * out + m * read (pos2);
                pos2 += ratio;
                --fade;
            }

            pos += ratio;
        }
        else
            started = false;

        ++w;
        gain += ((voiced ? 1.0f : 0.0f) > gain ? attackCoef : releaseCoef) * ((voiced ? 1.0f : 0.0f) - gain);
        return out * gain;
    }
};

//==============================================================================================================================
// D. A bank of narrow filters, each one's phase halved (or doubled): no pitch tracking, works on chords
//==============================================================================================================================
/** ~1/6 octave complex resonators from 65 Hz to 3.3 kHz. Each turns the sound near its own frequency into a slowly varying amplitude and a phase; the
    output is the sum of those amplitudes times the cosine of the phase multiplied by the ratio (0.5 or 2). A partial is shifted to exactly half (or double)
    its frequency wherever it lies, so a chord comes out as the octave-shifted chord. Partials that fall between two filters are shared by both. */
struct BankShifter : Candidate
{
    double ratio, spacing, bwScale;
    explicit BankShifter (double r, double sp = 6.0, double bw = 0.75) : ratio (r), spacing (sp), bwScale (bw) {}
    struct Band { double w = 0; std::complex<double> rot, y1, y2; double r = 0, phase = 0, prev = 0; bool init = false; float ampSmooth = 0; };
    std::vector<Band> bands;
    double rate = 48000.0;

    void prepare (double rt) override
    {
        rate = rt;
        bands.clear();

        for (double f = 65.0; f < 3300.0; f *= std::pow (2.0, 1.0 / spacing))
        {
            Band b;
            b.w = 2.0 * 3.14159265358979 * f / rate;
            b.rot = std::polar (1.0, b.w);
            const double bw = f * (std::pow (2.0, 0.5 / spacing) - std::pow (2.0, -0.5 / spacing)) * bwScale;   // the cascade of two one-poles is about 0.64 of one
            b.r = std::exp (-3.14159265358979 * bw / rate);
            bands.push_back (b);
        }
    }

    float tick (float x) override
    {
        double sum = 0.0;
        const double in = (double) x;

        for (auto& b : bands)
        {
            b.y1 = (1.0 - b.r) * in + b.r * b.rot * b.y1;
            b.y2 = (1.0 - b.r) * b.y1 + b.r * b.rot * b.y2;
            const double a = std::abs (b.y2), ph = std::arg (b.y2);

            if (! b.init) { b.phase = ratio * ph; b.prev = ph; b.init = true; }
            else
            {
                double d = ph - b.prev;
                while (d > 3.14159265358979) d -= 2.0 * 3.14159265358979;
                while (d < -3.14159265358979) d += 2.0 * 3.14159265358979;
                b.phase += ratio * d;
                b.prev = ph;
            }

            sum += a * std::cos (b.phase);
        }

        return (float) (sum * 1.6);
    }

    int latency() const override { return 0; }
};

inline std::unique_ptr<Candidate> makeLocked (bool down) { return std::make_unique<LockedAnalog> (down); }
inline std::unique_ptr<Candidate> makeSplice (bool down) { return std::make_unique<SpliceShifter> (down ? 0.5 : 2.0); }
inline std::unique_ptr<Candidate> makeBank (bool down) { return std::make_unique<BankShifter> (down ? 0.5 : 2.0); }

//==============================================================================================================================
// D2. The filter bank with each band's own filter phase taken out, so that bands sharing a partial agree and add up
//==============================================================================================================================
struct BankCoherent : Candidate
{
    double ratio, spacing, bwScale, wNorm = 1.0;
    bool sync = true;
    BankCoherent (double r, double sp = 6.0, double bw = 1.0, bool sy = true) : ratio (r), spacing (sp), bwScale (bw), sync (sy) {}
    struct Band { std::complex<double> rot, y1, y2, z, h, dS, pPrev; double r = 0; bool init = false; };
    std::vector<Band> bands;
    double rate = 48000.0;

    void prepare (double rt) override
    {
        rate = rt;
        bands.clear();

        for (double f = 65.0; f < 3300.0; f *= std::pow (2.0, 1.0 / spacing))
        {
            Band b;
            const double w = 2.0 * 3.14159265358979 * f / rate;
            b.rot = std::polar (1.0, w);
            const double bw = f * (std::pow (2.0, 0.5 / spacing) - std::pow (2.0, -0.5 / spacing)) * bwScale;
            b.r = std::exp (-3.14159265358979 * bw / rate);
            b.z = 1.0; b.h = 1.0; b.dS = b.rot;
            bands.push_back (b);
        }

        // the sum of squared band gains over a partial's frequency, averaged over the range that matters
        double acc = 0; int cnt = 0;

        for (double f = 300.0; f < 900.0; f *= 1.01)
        {
            double s = 0; const double w = 2.0 * 3.14159265358979 * f / rate;

            for (auto& b : bands) { const auto q = 1.0 - b.r * std::polar (1.0, -(w - std::arg (b.rot))); const double g = (1 - b.r) * (1 - b.r) / std::norm (q); s += g * g; }

            acc += s; ++cnt;
        }

        wNorm = acc / cnt;
    }

    float tick (float x) override
    {
        double sum = 0.0;
        const double in = (double) x;
        Band* prev = nullptr; std::complex<double> prevP; double prevW = 0.0;

        for (auto& b : bands)
        {
            b.y1 = (1.0 - b.r) * in + b.r * b.rot * b.y1;
            b.y2 = (1.0 - b.r) * b.y1 + b.r * b.rot * b.y2;
            const double a = std::abs (b.y2);

            if (a < 1e-12) { prev = nullptr; continue; }

            const std::complex<double> u = b.y2 / a;
            const std::complex<double> d = u * std::conj (b.z);
            b.dS += (1.0 - b.r) * 2.0 * (d - b.dS);
            const double dm = std::abs (b.dS);
            const std::complex<double> dHat = dm > 1e-9 ? b.dS / dm : b.rot;
            const std::complex<double> q = 1.0 - b.r * std::conj (dHat) * b.rot;   // 1 - r e^{-j delta}
            const double q2 = std::norm (q);
            const std::complex<double> p = u * (q * q) / q2;                        // the partial's own phasor
            const double hmag = (1 - b.r) * (1 - b.r) / q2;                          // |H| at the partial's frequency

            if (ratio < 1.0)
            {
                if (! b.init) { b.h = std::sqrt (p); b.init = true; }
                else
                {
                    // the step of p between samples: d2 = p * conj(pPrev); take its square root
                    const std::complex<double> d2 = p * std::conj (b.pPrev);
                    const std::complex<double> s = 1.0 + d2;
                    const double ms = std::abs (s);
                    b.h *= ms > 1e-9 ? s / ms : std::complex<double> (0, 1);
                    b.h /= std::abs (b.h);
                }

                b.pPrev = p;
                const double wk = hmag * a;

                if (sync && prev && std::norm (p - prevP) < 0.25 && std::min (wk, prevW) > 0.05 * std::max (wk, prevW) && (b.h * std::conj (prev->h)).real() < 0.0)
                    b.h = -b.h;

                prev = &b; prevP = p; prevW = wk;
                sum += wk * b.h.real();
            }
            else
                sum += hmag * a * (p * p).real();

            b.z = u;
        }

        return (float) (sum / wNorm);
    }
};
inline std::unique_ptr<Candidate> makeCoherent (bool down, double bw = 1.0, double sp = 6.0) { return std::make_unique<BankCoherent> (down ? 0.5 : 2.0, sp, bw); }
