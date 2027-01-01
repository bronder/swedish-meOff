/* Pedals.h -- five drive pedals, each modelled on how a well-known kind of circuit works (filters, gain ranges, clipping), not copied from
   a recording:  Jade (a green mid-hump overdrive), Lemon (a bare-bones op-amp overdrive), Gilt (a transparent overdrive that mixes the clean
   signal back in) and Gnaw (a hard-clipping distortion with an op-amp that runs out of speed).

   Every pedal follows the rules in Fx.h: normalised 0..1 parameters, works in place, no allocation in process(), runs the nonlinear part
   8x oversampled (4x at 96 kHz and above, like Drive), fixed latency = the oversampler's, which the processor dry-aligns.
   The Level knob of every pedal is matched: at 0.5 a guitar-level signal (a 0.1 peak sine) comes out about as loud at every setting of the
   main knob; the Level knob then runs -12 dB..+12 dB. The match tables below were measured by tests/pedal_match.cpp.

   What each model is built from is written above each class, with where the numbers come from. */
#pragma once
#include "FxUtil.h"

namespace amp::fx
{
namespace pedal
{
/** First-order filter in the trapezoidal form, so a corner of a few Hz at the oversampled rate stays exact. */
struct Pole
{
    float G = 0.0f, s = 0.0f;
    void set (double rate, float fc) { const float g = std::tan (pi * std::min (fc, (float) rate * 0.45f) / (float) rate);  G = g / (1.0f + g); }
    void reset() { s = 0.0f; }
    float lp (float x) { const float v = (x - s) * G;  const float y = v + s;  s = y + v;  return y; }
    float hp (float x) { return x - lp (x); }
};

/** A diode pair's soft limit: follows v, then bends to +-vc. A larger n is a sharper knee. */
inline float softLimit (float v, float vc, float n)
{
    const float a = std::abs (v) / vc;
    return v / std::pow (1.0f + std::pow (a, n), 1.0f / n);
}

inline float levelDbOf (float lv) { return (clamp01 (lv) - 0.5f) * 24.0f; }
inline float levelGainOf (float lv) { return std::min (1.0f, clamp01 (lv) / 0.03f) * dbToGain (levelDbOf (lv)); }

/** The shared part: the oversampler, smoothed controls and the match table. */
class Core
{
public:
    int getLatencySamples() const { return latency; }

protected:
    void prepareCore (double sampleRate, int numChannels)
    {
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        oversampler.prepare (rate < 96000.0 ? 8 : 4);
        latency = oversampler.getLatencySamples();
        hiRate = rate * oversampler.getFactor();
    }

    /** dB of make-up gain for a main-knob setting d (0..1), interpolating the 11 measured points. */
    static float matchGain (const float* tableDb, float d)
    {
        const float x = clamp01 (d) * 10.0f;
        const int i = std::min (9, (int) x);
        const float f = x - (float) i;
        return dbToGain (tableDb[i] * (1.0f - f) + tableDb[i + 1] * f);
    }

    double rate = 44100.0, hiRate = 352800.0;
    int channels = 1, latency = 0;
    detail::Oversampler oversampler;
};
}

// ------------------------------------------------------------------------------------------------------------------------------
struct JadeParams { float drive = 0.4f, tone = 0.5f, level = 0.5f; };

/*  Jade: a mid-hump overdrive. A non-inverting op-amp stage whose feedback is a 51k resistor plus the drive pot (0..500k, audio taper), and
    whose gain leg is 4.7k with 0.047 uF in series: that cap makes the stage's gain rise from 1 above 720 Hz (1/(2*pi*4.7k*0.047uF); the
    720 Hz figure is in published analyses). The gain is 1 + Rf/4.7k: about 12x (21 dB) at the bottom of the knob and 118x (41 dB) at the top.
    A 51 pF cap across the feedback rolls the stage off above 61 kHz at the bottom of the knob and 5.7 kHz at the top. Two silicon diodes sit
    across the feedback, so the part of the signal the stage adds is limited to about 0.6 V and the straight signal rides on top of it
    (a soft clip that keeps the note's attack). After the stage a 1k / 0.22 uF lowpass at 723 Hz (published) cuts the top, and the tone
    control is a treble shelf from a cut to a boost.
    Not from a source read here: the tone shelf's corner (1 kHz) and range (about -8 to +8 dB, plus 4 dB), which were set by ear and measurement. */
class Jade : public pedal::Core
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        prepareCore (sampleRate, numChannels);
        driveAmount.setup (rate);  toneAmount.setup (rate);  levelGain.setup (rate);
        setParams (params);
        driveAmount.snap (driveAmount.getTarget());  toneAmount.snap (toneAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan)
        {
            c.gainHp.set (hiRate, 720.0f);
            c.outLp.set (hiRate, 723.0f);
            c.tone.setup (detail::SVF::HighShelf, rate, 1000.0f, 0.7071f, 4.0f);
        }

        reset();
    }

    void reset()
    {
        oversampler.reset();
        driveAmount.snap (driveAmount.getTarget());  toneAmount.snap (toneAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan) { c.gainHp.reset();  c.fbLp.reset();  c.outLp.reset();  c.tone.reset(); }

        counter = 0;
    }

    void setParams (const JadeParams& p)
    {
        params = p;
        driveAmount.setTarget (clamp01 (p.drive));
        toneAmount.setTarget (clamp01 (p.tone));
        levelGain.setTarget (pedal::levelGainOf (p.level));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        const int factor = oversampler.getFactor();

        for (int i = 0; i < numSamples; ++i)
        {
            const float d = driveAmount.next(), tn = toneAmount.next(), lv = levelGain.next();
            const float rf = 51000.0f + 500000.0f * d * d;
            const float stageGain = rf / 4700.0f;
            const float scale = lv * matchGain (matchDb, d);

            if ((counter++ & 7) == 0)
                for (auto& c : chan)
                {
                    c.fbLp.set (hiRate, 1.0f / (twoPi * rf * 51.0e-12f));
                    c.tone.set (1000.0f, 0.7071f, 4.0f + (tn - 0.5f) * 16.0f);
                }

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                float up[detail::Oversampler::maxFactor];
                oversampler.upsample (c, ch[c][i], up);
                float decoded = 0.0f;

                for (int k = 0; k < factor; ++k)
                {
                    const float x = up[k];
                    const float added = s.fbLp.lp (stageGain * s.gainHp.hp (x));
                    const float y = s.outLp.lp (x + pedal::softLimit (added, 0.62f, 2.2f));
                    oversampler.push (c, k, y, decoded);
                }

                ch[c][i] = s.tone.process (decoded) * scale;
            }
        }
    }

private:
    // Gain in dB that holds the loudness of a 0.1 sine at 1 kHz, for drive = 0, 0.1, ... 1 (measured by tests/pedal_match.cpp).
    static constexpr float matchDb[11] = { -12.6f, -12.8f, -13.5f, -14.0f, -14.4f, -14.7f, -14.8f, -14.9f, -15.0f, -15.0f, -15.0f };

    struct Chan { pedal::Pole gainHp, fbLp, outLp; detail::SVF tone; };

    JadeParams params;
    unsigned counter = 0;
    Smoothed driveAmount, toneAmount, levelGain;
    std::array<Chan, maxChannels> chan;
};

// ------------------------------------------------------------------------------------------------------------------------------
struct LemonParams { float gain = 0.4f, level = 0.5f; };

/*  Lemon: a bare op-amp overdrive with only Gain and Level. A 741-type op-amp in a non-inverting stage: feedback about 470k, gain leg 4.7k plus
    the gain pot (0..500k) in series with 0.047 uF, so the gain is 1 + 470k/(4.7k + pot): about 2x with the pot all in and about 101x (40 dB)
    with it out, and below the leg's corner (1/(2*pi*(4.7k + pot)*0.047uF): 720 Hz at full gain, much lower as the gain comes down) the stage
    gain falls toward 1, which trims the bass at high gain. The 741 runs out of speed (about 1 MHz gain-bandwidth), so the top end falls as the
    gain goes up. Then a 10k resistor with 1 nF to ground (a 15.9 kHz lowpass) and two silicon diodes to ground that clip from about 0.6 V.
    Sources: the Distortion+ (the circuit the 250 grew from) analysis on ElectroSmash (741, 1M/4.7k/47 nF, 10k + 1 nF + diodes to ground,
    720 Hz corner at full gain), and a parts list and notes for the 250 (500k gain pot with the gain going up as it is turned out, 1N914 diodes,
    0.047 uF). Not confirmed against a 250 schematic: the 470k feedback resistor and the 4.7k leg (the original grey 250 is said to use 47k). */
class Lemon : public pedal::Core
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        prepareCore (sampleRate, numChannels);
        gainAmount.setup (rate);  levelGain.setup (rate);
        setParams (params);
        gainAmount.snap (gainAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan)
        {
            c.gainHp.set (hiRate, 720.0f);
            c.outHp.set (rate, 30.0f);
            c.clipLp.set (hiRate, 15900.0f);
        }

        reset();
    }

    void reset()
    {
        oversampler.reset();
        gainAmount.snap (gainAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan) { c.gainHp.reset();  c.bw.reset();  c.outHp.reset();  c.clipLp.reset(); }

        counter = 0;
    }

    void setParams (const LemonParams& p)
    {
        params = p;
        gainAmount.setTarget (clamp01 (p.gain));
        levelGain.setTarget (pedal::levelGainOf (p.level));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        const int factor = oversampler.getFactor();

        for (int i = 0; i < numSamples; ++i)
        {
            const float g = gainAmount.next(), lv = levelGain.next();
            const float legR = rg + rpotMax * (1.0f - g) * (1.0f - g);   // the pot is all the way in at the bottom of the knob
            const float stageGain = 1.0f + rfb / legR;
            const float scale = lv * matchGain (matchDb, g);

            if ((counter++ & 7) == 0)
                for (auto& c : chan)
                {
                    c.bw.set (hiRate, std::max (800.0f, gbwHz / stageGain));
                    c.gainHp.set (hiRate, 1.0f / (twoPi * legR * 47.0e-9f));
                }

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                float up[detail::Oversampler::maxFactor];
                oversampler.upsample (c, ch[c][i], up);
                float decoded = 0.0f;

                for (int k = 0; k < factor; ++k)
                {
                    const float x = up[k];
                    const float amplified = x + (stageGain - 1.0f) * s.gainHp.hp (x);
                    const float railed = railV * std::tanh (s.bw.lp (amplified) / railV);
                    const float y = pedal::softLimit (s.clipLp.lp (railed), clipV, clipN);
                    oversampler.push (c, k, y, decoded);
                }

                ch[c][i] = s.outHp.hp (decoded) * scale;
            }
        }
    }

private:
    static constexpr float rfb = 470000.0f, rg = 4700.0f, rpotMax = 500000.0f, gbwHz = 1.0e6f, railV = 4.0f, clipV = 0.6f, clipN = 2.6f;
    static constexpr float matchDb[11] = { -5.6f, -6.5f, -7.5f, -8.8f, -10.4f, -12.3f, -14.3f, -16.1f, -17.4f, -18.1f, -18.3f };

    struct Chan { pedal::Pole gainHp, bw, outHp, clipLp; };

    LemonParams params;
    unsigned counter = 0;
    Smoothed gainAmount, levelGain;
    std::array<Chan, maxChannels> chan;
};

// ------------------------------------------------------------------------------------------------------------------------------
struct GiltParams { float gain = 0.4f, treble = 0.5f, level = 0.5f; };

/*  Gilt: a transparent overdrive. The signal splits into a clean path and a gain path, and the two are summed again. One gang of a dual pot
    sets the gain (a published analysis gives the stage about 4.6x at the bottom of the knob and 25.8x at the top, 13 to 28 dB), and the
    other gang takes the clean path down as the gain goes up, but never to nothing: a 1.5k / 15k pair leaves about a tenth of the clean
    signal in at full gain. Germanium diodes (a soft knee, about 0.3 V) clip the gain path after its stage. The same analysis says the
    clipping is as much the op-amp running out as the diodes. A treble control then lifts or cuts the top.
    Not from a source read in full: the clean path's 500 Hz lowpass (one secondary source), the gain path's mid emphasis (a bell at 1.6 kHz and a
    150 Hz highpass, set by ear because the analysis I could read gave no values), and the treble shelf's corner (3 kHz) and range (+-10 dB). */
class Gilt : public pedal::Core
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        prepareCore (sampleRate, numChannels);
        gainAmount.setup (rate);  trebleAmount.setup (rate);  levelGain.setup (rate);
        setParams (params);
        gainAmount.snap (gainAmount.getTarget());  trebleAmount.snap (trebleAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan)
        {
            c.cleanLp.set (rate, 500.0f);
            c.pre.set (hiRate, 150.0f);
            c.mid.setup (detail::SVF::Bell, hiRate, 1600.0f, 0.9f, 9.0f);
            c.treble.setup (detail::SVF::HighShelf, rate, 3000.0f, 0.7071f);
        }

        reset();
    }

    void reset()
    {
        oversampler.reset();
        gainAmount.snap (gainAmount.getTarget());  trebleAmount.snap (trebleAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan) { c.cleanLp.reset();  c.pre.reset();  c.mid.reset();  c.bw.reset();  c.treble.reset(); }

        counter = 0;
    }

    void setParams (const GiltParams& p)
    {
        params = p;
        gainAmount.setTarget (clamp01 (p.gain));
        trebleAmount.setTarget (clamp01 (p.treble));
        levelGain.setTarget (pedal::levelGainOf (p.level));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        const int factor = oversampler.getFactor();

        for (int i = 0; i < numSamples; ++i)
        {
            const float g = gainAmount.next(), tr = trebleAmount.next(), lv = levelGain.next();
            const float stageGain = 4.6f + (25.8f - 4.6f) * g;
            const float cleanWeight = 0.1f + 0.9f * (1.0f - g);
            const float scale = lv * matchGain (matchDb, g);

            if ((counter++ & 7) == 0)
                for (auto& c : chan)
                {
                    c.bw.set (hiRate, 2.0e6f / stageGain);   // the op-amp's speed over the stage's gain
                    c.treble.set (3000.0f, 0.7071f, (tr - 0.5f) * 20.0f);
                }

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                const float x0 = ch[c][i];
                const float clean = s.cleanLp.lp (x0);
                float up[detail::Oversampler::maxFactor];
                oversampler.upsample (c, x0, up);
                float decoded = 0.0f;

                for (int k = 0; k < factor; ++k)
                {
                    const float v = s.bw.lp (stageGain * s.mid.process (s.pre.hp (up[k])));
                    oversampler.push (c, k, pedal::softLimit (v, 0.30f, 1.8f), decoded);
                }

                ch[c][i] = s.treble.process (decoded + cleanWeight * clean) * scale;
            }
        }
    }

private:
    static constexpr float matchDb[11] = { -10.0f, -10.7f, -11.1f, -11.3f, -11.5f, -11.7f, -11.8f, -11.9f, -12.0f, -12.1f, -12.2f };

    struct Chan { pedal::Pole cleanLp, pre, bw; detail::SVF mid, treble; };

    GiltParams params;
    unsigned counter = 0;
    Smoothed gainAmount, trebleAmount, levelGain;
    std::array<Chan, maxChannels> chan;
};

// ------------------------------------------------------------------------------------------------------------------------------
struct GnawParams { float distortion = 0.5f, filter = 0.3f, volume = 0.5f; };

/*  Gnaw: a hard-clipping distortion. A non-inverting op-amp stage with a 100k distortion pot in the feedback and two legs to ground, 560 ohm
    with 4.7 uF and 47 ohm with 2.2 uF, so the gain is 1 + Rd/(the two legs in parallel): 1x with the pot at nothing and about 2300x (67 dB) at
    the top (both numbers are published), with the high leg only working above 1.5 kHz and the low one above 60 Hz. The op-amp (an LM308 with
    a 30 pF cap) is slow: its gain-bandwidth makes the stage's top end fall as the gain goes up, and its slew rate (0.3 V/us) turns a clipped
    wave into a slanted one at high gain. Then a coupling cap and a resistor, and two silicon diodes to ground that clip at about 0.65 V
    (published), a filter control that is a lowpass from 32 kHz (all the way down) to 475 Hz (published: 1.5k and 3.3 nF, with the 100k pot added),
    and the volume.
    Not from a source read here: the LM308's gain-bandwidth (1 MHz with 30 pF) and the 0.3 V/us slew rate, which are the datasheet numbers as I
    know them, and the +-3.5 V swing it has on a 9 V supply. */
class Gnaw : public pedal::Core
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        prepareCore (sampleRate, numChannels);
        distAmount.setup (rate);  filterAmount.setup (rate);  levelGain.setup (rate);
        setParams (params);
        distAmount.snap (distAmount.getTarget());  filterAmount.snap (filterAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan)
        {
            c.low.set (hiRate, 60.0f);    // 560 ohm, 4.7 uF
            c.high.set (hiRate, 1540.0f); // 47 ohm, 2.2 uF
            c.couple.set (hiRate, 20.0f);
            c.outHp.set (rate, 30.0f);
        }

        slewStep = 0.3e6f / (float) hiRate;
        reset();
    }

    void reset()
    {
        oversampler.reset();
        distAmount.snap (distAmount.getTarget());  filterAmount.snap (filterAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan) { c.low.reset();  c.high.reset();  c.bw.reset();  c.couple.reset();  c.filter.reset();  c.outHp.reset();  c.slewed = 0.0f; }

        counter = 0;
    }

    void setParams (const GnawParams& p)
    {
        params = p;
        distAmount.setTarget (clamp01 (p.distortion));
        filterAmount.setTarget (clamp01 (p.filter));
        levelGain.setTarget (pedal::levelGainOf (p.volume));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        const int factor = oversampler.getFactor();

        for (int i = 0; i < numSamples; ++i)
        {
            const float d = distAmount.next(), f = filterAmount.next(), lv = levelGain.next();
            const float rd = 100000.0f * d * d;
            const float stageGain = 1.0f + rd / 43.4f;
            const float scale = lv * matchGain (matchDb, d);

            if ((counter++ & 7) == 0)
            {
                const float rFilter = 1500.0f + 100000.0f * f * f;

                for (auto& c : chan)
                {
                    c.bw.set (hiRate, gbwHz / stageGain);
                    c.filter.set (hiRate, 1.0f / (twoPi * rFilter * 3.3e-9f));
                }
            }

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                float up[detail::Oversampler::maxFactor];
                oversampler.upsample (c, ch[c][i], up);
                float decoded = 0.0f;

                for (int k = 0; k < factor; ++k)
                {
                    const float x = up[k];
                    const float amplified = x + rd * (s.low.hp (x) / 560.0f + s.high.hp (x) / 47.0f);
                    float v = s.bw.lp (amplified);
                    v = swing * std::tanh (v / swing);                    // runs out of supply
                    const float step = std::max (-slewStep, std::min (slewStep, v - s.slewed));   // runs out of speed
                    s.slewed += step;
                    const float clipped = pedal::softLimit (s.couple.hp (s.slewed), 0.65f, 6.0f);   // two diodes to ground
                    oversampler.push (c, k, s.filter.lp (clipped), decoded);
                }

                ch[c][i] = s.outHp.hp (decoded) * scale;
            }
        }
    }

private:
    static constexpr float gbwHz = 1.0e6f, swing = 3.5f;
    static constexpr float matchDb[11] = { 0.2f, -17.8f, -18.5f, -18.6f, -18.6f, -18.6f, -18.6f, -18.6f, -18.6f, -18.6f, -18.6f };

    struct Chan { pedal::Pole low, high, bw, couple, filter, outHp; float slewed = 0.0f; };

    GnawParams params;
    unsigned counter = 0;
    float slewStep = 0.01f;
    Smoothed distAmount, filterAmount, levelGain;
    std::array<Chan, maxChannels> chan;
};

// ------------------------------------------------------------------------------------------------------------------------------
struct FuzzParams { float fuzz = 0.6f, tone = 0.6f, level = 0.5f; };

/*  Fuzz: a two-transistor fuzz in the way the old germanium/silicon "face" circuits work, not a copy of one. Two gain stages in a row, each a
    transistor that saturates differently on its two halves (the positive half bends over gently and early, the negative half is pinched off
    much harder: a lopsided clip, so the result has even harmonics as well as odd, which is the thick, woolly part of the sound). The
    Fuzz knob is how hard the pair is driven: the first stage runs from a gain of about 4 to about 70 and the second from 3 to 12 (about
    22 dB to 70 dB in all). A small input capacitor with a low input impedance cuts the lows before the first stage (corner about 90 Hz), and a
    coupling capacitor between the stages (about 55 Hz) keeps the lopsided clip from piling up a DC offset. Tone is a two-pole lowpass after the
    clip, from 450 Hz (dark and woolly) to 9 kHz (open and fizzy). Because the stages clip the signal itself, this pedal also cleans up when
    the guitar's own volume comes down, as the real ones do (try it with a lower-level signal).
    Not from a schematic read here: every number above is a voicing chosen by ear and by measurement, as for the other pedals. Level is matched:
    a 0.1 peak sine comes out as loud at every Fuzz setting when Level is at noon. */
class Fuzz : public pedal::Core
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        prepareCore (sampleRate, numChannels);
        fuzzAmount.setup (rate);  toneAmount.setup (rate);  levelGain.setup (rate);
        setParams (params);
        fuzzAmount.snap (fuzzAmount.getTarget());  toneAmount.snap (toneAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan)
        {
            c.inHp.set (hiRate, 90.0f);
            c.couple.set (hiRate, 55.0f);
            c.outHp.set (rate, 30.0f);
        }

        reset();
    }

    void reset()
    {
        oversampler.reset();
        fuzzAmount.snap (fuzzAmount.getTarget());  toneAmount.snap (toneAmount.getTarget());  levelGain.snap (levelGain.getTarget());

        for (auto& c : chan) { c.inHp.reset();  c.couple.reset();  c.tone1.reset();  c.tone2.reset();  c.outHp.reset(); }

        counter = 0;
    }

    void setParams (const FuzzParams& p)
    {
        params = p;
        fuzzAmount.setTarget (clamp01 (p.fuzz));
        toneAmount.setTarget (clamp01 (p.tone));
        levelGain.setTarget (pedal::levelGainOf (p.level));
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        const int n = std::min (numChannels, channels);
        const int factor = oversampler.getFactor();

        for (int i = 0; i < numSamples; ++i)
        {
            const float f = fuzzAmount.next(), tn = toneAmount.next(), lv = levelGain.next();
            const float g1 = 4.0f * std::pow (17.5f, f), g2 = 3.0f + 9.0f * f;
            const float scale = lv * matchGain (matchDb, f);

            if ((counter++ & 7) == 0)
                for (auto& c : chan)
                {
                    const float fc = 450.0f * std::pow (20.0f, tn);
                    c.tone1.set (hiRate, fc);
                    c.tone2.set (hiRate, fc);
                }

            for (int c = 0; c < n; ++c)
            {
                auto& s = chan[(size_t) c];
                float up[detail::Oversampler::maxFactor];
                oversampler.upsample (c, ch[c][i], up);
                float decoded = 0.0f;

                for (int k = 0; k < factor; ++k)
                {
                    float v = s.inHp.hp (up[k]) * g1;
                    v = v >= 0.0f ? pedal::softLimit (v, 0.9f, 1.6f) : pedal::softLimit (v, 0.35f, 3.0f);   // stage one: lopsided
                    v = s.couple.hp (v) * g2;
                    v = v >= 0.0f ? pedal::softLimit (v, 0.5f, 3.0f) : pedal::softLimit (v, 0.8f, 1.6f);    // stage two: the other way round
                    v = s.tone2.lp (s.tone1.lp (v));
                    oversampler.push (c, k, v, decoded);
                }

                ch[c][i] = s.outHp.hp (decoded) * scale;
            }
        }
    }

private:
    // Gain in dB that holds the loudness of a 0.1 sine at 1 kHz, for fuzz = 0, 0.1, ... 1 (measured by tests/pedal_match.cpp).
    static constexpr float matchDb[11] = { -14.6f, -15.7f, -16.4f, -16.7f, -16.9f, -17.1f, -17.1f, -17.2f, -17.2f, -17.3f, -17.3f };

    struct Chan { pedal::Pole inHp, couple, tone1, tone2, outHp; };

    FuzzParams params;
    unsigned counter = 0;
    Smoothed fuzzAmount, toneAmount, levelGain;
    std::array<Chan, maxChannels> chan;
};
}
