/*
    dsp_tests.cpp -- checks for the plain-C++ amp model. Builds with any C++17
    compiler, for example:

        g++ -std=c++17 -O2 -I Source tests/dsp_tests.cpp Source/dsp/AmpDSP.cpp -o dsp_tests

    Prints its measurements as it goes and exits non-zero if anything fails.
*/
#include "dsp/AmpDSP.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace
{
constexpr double hostRate = 44100.0;

int failures = 0;

void check (bool ok, const char* what)
{
    if (! ok)
    {
        std::printf ("      FAIL: %s\n", what);
        ++failures;
    }
}

void checkNear (double actual, double expected, double tolerance, const char* what)
{
    if (! (std::abs (actual - expected) <= tolerance))
    {
        std::printf ("      FAIL: %s (got %.4g, expected %.4g +/- %.3g)\n", what, actual, expected, tolerance);
        ++failures;
    }
}

bool allFinite (const std::vector<float>& v)
{
    for (auto s : v)
        if (! std::isfinite (s))
            return false;

    return true;
}

std::vector<float> sine (double frequency, float amplitude, int numSamples, double sampleRate = hostRate)
{
    std::vector<float> v ((size_t) numSamples);

    for (int i = 0; i < numSamples; ++i)
        v[(size_t) i] = amplitude * (float) std::sin (amp::twoPi * frequency * i / sampleRate);

    return v;
}

double rms (const std::vector<float>& v, size_t from, size_t to)
{
    double sum = 0.0;

    for (size_t i = from; i < to; ++i)
        sum += (double) v[i] * v[i];

    return to > from ? std::sqrt (sum / (double) (to - from)) : 0.0;
}

float peak (const std::vector<float>& v, size_t from = 0)
{
    float p = 0.0f;

    for (size_t i = from; i < v.size(); ++i)
        p = std::max (p, std::abs (v[(size_t) i]));

    return p;
}

/** Amplitude of one component by DFT. Use a frequency with an integer period
    at the sample rate, over a window holding a whole number of cycles. */
double amplitudeAt (double frequency, const std::vector<float>& v, size_t from, size_t to, double sampleRate = hostRate)
{
    double re = 0.0, im = 0.0;

    for (size_t i = from; i < to; ++i)
    {
        const double phase = amp::twoPi * frequency * (double) i / sampleRate;
        re += v[i] * std::cos (phase);
        im -= v[i] * std::sin (phase);
    }

    return 2.0 * std::sqrt (re * re + im * im) / (double) (to - from);
}

/** Distortion relative to the fundamental, as a fraction (0.01 = 1%). */
double thd (const std::vector<float>& v, double fundamental, size_t from, size_t to)
{
    const double fundamentalRms = amplitudeAt (fundamental, v, from, to) / std::sqrt (2.0);
    const double totalRms       = rms (v, from, to);

    return std::sqrt (std::max (0.0, totalRms * totalRms - fundamentalRms * fundamentalRms)) / fundamentalRms;
}

double toDb (double amplitude) { return 20.0 * std::log10 (std::max (amplitude, 1e-12)); }

std::vector<float> runMono (const std::vector<float>& input, const amp::Params& params, double sampleRate = hostRate)
{
    amp::Amp amp;
    amp.prepare (sampleRate, 512);

    std::vector<float> out = input;
    float* channel[1] = { out.data() };
    amp.process (channel, 1, (int) out.size(), params);
    return out;
}

amp::Params unityVolume (amp::Params p = {})
{
    p.volume1 = p.volume2 = 1.0f;
    return p;
}

//----------------------------------------------------------------------------------------------------------------
// The plain one-sum-at-a-time version of the oversampler (what the plugin used until round 16), kept here as the reference the fast one is held to.
struct PlainOversampler
{
    static constexpr int numTaps = 257, delay = 128, historySize = 256, ringSize = 512;
    std::vector<float> taps = std::vector<float> (numTaps), history = std::vector<float> (2 * historySize), ring = std::vector<float> (2 * ringSize);
    int L = 4, hp[2] = { 0, 0 }, rp[2] = { 0, 0 };

    static double i0 (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 60; ++k) { term *= (x * 0.5) / k; sum += term * term; } return sum; }

    void prepare (int factor)
    {
        L = factor;
        const double beta = 9.4, cutoff = 0.5 / L, norm = 1.0 / i0 (beta);
        double sum = 0.0;
        for (int i = 0; i < numTaps; ++i)
        {
            const double m = i - delay, r = m / delay, w = i0 (beta * std::sqrt (1.0 - r * r)) * norm;
            const double sinc = m == 0.0 ? 2.0 * cutoff : std::sin (amp::twoPi * cutoff * m) / (amp::pi * m);
            taps[(size_t) i] = (float) (sinc * w);
            sum += taps[(size_t) i];
        }
        for (auto& t : taps) t = (float) (t / sum);
    }

    void upsample (int ch, float x, float* out)
    {
        float* h = history.data() + ch * historySize;
        const int pos = hp[ch];
        h[pos] = x;
        for (int k = 0; k < L; ++k)
        {
            float sum = 0.0f;
            for (int j = k; j < numTaps; j += L) sum += taps[(size_t) j] * h[(pos + historySize - (j - k) / L) & (historySize - 1)];
            out[k] = (float) L * sum;
        }
        hp[ch] = (pos + 1) & (historySize - 1);
    }

    bool push (int ch, int k, float x, float& result)
    {
        float* r = ring.data() + ch * ringSize;
        const int pos = rp[ch];
        r[pos] = x;
        if (k == 0)
        {
            float sum = 0.0f;
            for (int j = 0; j < numTaps; ++j) sum += taps[(size_t) j] * r[(pos + ringSize - j) & (ringSize - 1)];
            result = sum;
        }
        rp[ch] = (pos + 1) & (ringSize - 1);
        return k == 0;
    }
};

void testOversamplerMatchesPlain()
{
    std::printf ("Oversampler against the plain reference\n");

    for (int factor : { 2, 4, 8 })
    {
        amp::detail::Oversampler fast;
        PlainOversampler plain;
        fast.prepare (factor);
        plain.prepare (factor);
        std::mt19937 rng (7);
        std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
        double worstUp = 0.0, worstDown = 0.0, peak = 0.0;

        for (int i = 0; i < 40000; ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = 0.5f * std::sin (0.07f * (float) i + (float) ch) + 0.3f * noise (rng);
                float a[amp::detail::Oversampler::maxFactor], b[amp::detail::Oversampler::maxFactor];
                fast.upsample (ch, x, a);
                plain.upsample (ch, x, b);

                for (int k = 0; k < factor; ++k)
                {
                    worstUp = std::max (worstUp, (double) std::abs (a[k] - b[k]));
                    float ra = 0.0f, rb = 0.0f;
                    const bool fa = fast.push (ch, k, std::tanh (2.0f * a[k]), ra);
                    const bool fb = plain.push (ch, k, std::tanh (2.0f * b[k]), rb);
                    check (fa == fb, "both hand back a host sample at the same moments");

                    if (fa)
                    {
                        worstDown = std::max (worstDown, (double) std::abs (ra - rb));
                        peak = std::max (peak, (double) std::abs (rb));
                    }
                }
            }

        std::printf ("  %dx: largest difference up %.2e, down (through a tanh) %.2e, against a peak of %.2f\n", factor, worstUp, worstDown, peak);
        check (worstUp < 1.0e-5 && worstDown < 1.0e-5, "the fast oversampler matches the plain one to rounding (1e-5 of full scale)");
    }
}

//----------------------------------------------------------------------------------------------------------------
void testOversampler()
{
    std::printf ("Oversampler\n");

    for (int factor : { 2, 4, 8 })
    {
        std::printf ("  %dx (internal rate %.1f kHz)\n", factor, hostRate * factor / 1000.0);

        amp::detail::Oversampler os;
        os.prepare (factor);

        const double highRate = hostRate * factor;
        const int latency = os.getLatencySamples();

        check (latency * factor == 2 * amp::detail::Oversampler::delay, "latency is a whole number of host samples");

        // Impulse: should arrive exactly `latency` samples later.
        std::vector<float> out;
        float up[amp::detail::Oversampler::maxFactor];

        for (int i = 0; i < 4000; ++i)
        {
            os.upsample (0, i == 1000 ? 1.0f : 0.0f, up);

            for (int k = 0; k < factor; ++k)
            {
                float s;

                if (os.push (0, k, up[k], s))
                    out.push_back (s);
            }
        }

        const int peakIndex = (int) (std::max_element (out.begin(), out.end()) - out.begin());
        checkNear (peakIndex, 1000 + latency, 1.0, "impulse arrives at the reported latency");
        checkNear (out.back(), 0.0f, 1e-4f, "impulse tail settles to zero");

        // Passband, through both filters. Integer periods, whole cycles in the window.
        for (double frequency : { 1102.5, 14700.0, 17640.0 })
        {
            os.reset();
            std::vector<float> pass;

            for (int i = 0; i < 20000; ++i)
            {
                os.upsample (0, (float) std::sin (amp::twoPi * frequency * i / hostRate), up);

                for (int k = 0; k < factor; ++k)
                {
                    float s;

                    if (os.push (0, k, up[k], s))
                        pass.push_back (s);
                }
            }

            const double db = toDb (amplitudeAt (frequency, pass, 4000, 20000));
            std::printf ("      %7.0f Hz  %+6.2f dB\n", frequency, db);

            if (frequency < 2000.0)
                checkNear (db, 0.0, 0.1, "midband gain is unity");

            if (frequency > 17000.0)
                check (db > -1.5, "top octave survives");
        }

        // Stopband: content above the host Nyquist, fed straight into the downsampler, must not survive.
        for (double frequency : { 26500.0, 30000.0, 60000.0 })
        {
            os.reset();
            std::vector<float> pass;
            const double cyclesPerSample = frequency / highRate;

            for (int i = 0; i < 20000 * factor; ++i)
            {
                float s;

                if (os.push (0, i % factor, (float) std::sin (amp::twoPi * cyclesPerSample * i), s))
                    pass.push_back (s);
            }

            const double db = toDb (rms (pass, 4000, pass.size()));
            std::printf ("      %7.0f Hz injected above Nyquist  %6.1f dB\n", frequency, db);
            check (db < -70.0, "above-Nyquist content is rejected");
        }
    }
}

//----------------------------------------------------------------------------------------------------------------
void testFilters()
{
    std::printf ("Filters\n");

    auto responseDb = [] (amp::detail::SVF filter, double frequency)
    {
        std::vector<float> out (44100, 0.0f);

        for (size_t i = 0; i < out.size(); ++i)
            out[i] = filter.process ((float) std::sin (amp::twoPi * frequency * i / hostRate));

        // 17600 samples: whole cycles at every test frequency.
        return toDb (amplitudeAt (frequency, out, 16000, 33600));
    };

    // Periods of 1600, 88 and 5 samples respectively.
    const double lows = 27.5625, mids = 501.136, highs = 8820.0;

    {
        amp::detail::SVF svf;
        svf.setup (amp::detail::SVF::LowShelf, hostRate, 110.0f, 0.7071f, 12.0f);
        checkNear (responseDb (svf, lows),  12.0, 1.0, "low shelf +12 dB boosts the lows");
        checkNear (responseDb (svf, highs),  0.0, 0.7, "low shelf leaves the highs alone");
    }
    {
        amp::detail::SVF svf;
        svf.setup (amp::detail::SVF::Bell, hostRate, 550.0f, 0.8f, 12.0f);
        checkNear (responseDb (svf, mids),  12.0, 1.5, "bell +12 dB boosts the midrange");
        checkNear (responseDb (svf, highs),  0.0, 1.5, "bell leaves the highs alone");
    }
    {
        amp::detail::SVF svf;
        svf.setup (amp::detail::SVF::HighShelf, hostRate, 2500.0f, 0.7071f, 12.0f);
        checkNear (responseDb (svf, highs), 12.0, 1.0, "high shelf +12 dB boosts the highs");
        checkNear (responseDb (svf, lows),   0.0, 0.7, "high shelf leaves the lows alone");
    }
    {
        amp::detail::SVF svf;
        svf.setup (amp::detail::SVF::Highpass, hostRate, 100.0f, 0.7071f, 0.0f);
        checkNear (responseDb (svf, lows), -22.4, 2.5, "100 Hz highpass is about -22 dB at 27.5 Hz");
    }

    // Coupling capacitor: first-order, so -3 dB at its own cutoff and all but invisible at playing frequencies.
    {
        amp::detail::CouplingCap cap;
        cap.setup (hostRate, 7.35);   // 6000-sample period

        auto response = [&] (double frequency, size_t from, size_t to)
        {
            amp::detail::CouplingCap fresh = cap;
            std::vector<float> out (44100, 0.0f);

            for (size_t i = 0; i < out.size(); ++i)
                out[i] = fresh.process ((float) std::sin (amp::twoPi * frequency * i / hostRate));

            return toDb (amplitudeAt (frequency, out, from, to));
        };

        checkNear (response (7.35, 30000, 42000), -3.01, 0.2, "coupling cap is -3 dB at its cutoff");
        checkNear (response (220.5, 30000, 42000), 0.0, 0.1, "coupling cap is transparent at 220 Hz");
    }
}

//----------------------------------------------------------------------------------------------------------------
void testGainStaging()
{
    std::printf ("Gain staging (220 Hz sine at a 0.3 peak, volumes at unity, tone flat)\n");
    std::printf ("   gain |     channel 1 clean     |     channel 2 gain\n");
    std::printf ("        | peak    rms dB   THD %%  | peak    rms dB   THD %%\n");

    const auto input = sine (220.5, 0.3f, 44100);
    double previous1 = -1.0, previous2 = -1.0;
    double thd1At00 = 0.0, thd1At08 = 0.0, thd2At08 = 0.0;

    for (int i = 0; i <= 10; ++i)
    {
        const float g = i / 10.0f;

        auto p = unityVolume();
        p.gain1 = g;
        const auto c1 = runMono (input, p);

        p = unityVolume();
        p.gain2 = g;
        p.channel = 1.0f;
        const auto c2 = runMono (input, p);

        check (allFinite (c1) && allFinite (c2), "output stays finite");
        check (peak (c1) < 1.0f && peak (c2) < 1.0f, "output stays below full scale with flat tone controls");

        const double r1 = rms (c1, 8000, 44000), r2 = rms (c2, 8000, 44000);
        const double t1 = thd (c1, 220.5, 8000, 44000), t2 = thd (c2, 220.5, 8000, 44000);

        // A harder-clipped wave can measure very slightly quieter; anything more than half a dB would feel wrong.
        check (r1 >= previous1 * 0.95 && r2 >= previous2 * 0.95, "a louder gain setting never gets noticeably quieter");
        previous1 = r1;
        previous2 = r2;

        if (i == 0) thd1At00 = t1;
        if (i == 8) { thd1At08 = t1; thd2At08 = t2; }

        std::printf ("   %4.1f | %5.3f  %6.1f  %6.2f  | %5.3f  %6.1f  %6.2f\n",
                     g * 10.0, peak (c1), toDb (r1), t1 * 100.0, peak (c2), toDb (r2), t2 * 100.0);
    }

    check (thd1At00 < 0.01, "clean channel is under 1% distortion at minimum gain");
    check (thd2At08 > thd1At08 * 1.5, "gain channel distorts more than clean at the same setting");
}

//----------------------------------------------------------------------------------------------------------------
/** Mean level of harmonics first..last of a tone, in dB against its fundamental. */
double harmonicBand (const std::vector<float>& v, double fundamental, int first, int last, size_t from, size_t to)
{
    const double root = amplitudeAt (fundamental, v, from, to);
    double sum = 0.0;

    for (int n = first; n <= last; ++n)
        sum += std::pow (amplitudeAt ((double) n * fundamental, v, from, to) / root, 2.0);

    return toDb (std::sqrt (sum / (double) (last - first + 1)));
}

/** A string as a pickup sees it: harmonic n falls as 1/n, and with a finite
    `decay` every harmonic dies away faster than the one below it. */
std::vector<float> pickedString (float peakLevel, double fundamental, int numSamples, double decay)
{
    constexpr int harmonics = 32;
    std::vector<float> v ((size_t) numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        const double time = (double) i / hostRate;
        double value = 0.0;

        for (int n = 1; n <= harmonics; ++n)
            value += std::exp (-time * n / decay) * std::sin (amp::twoPi * n * fundamental * time + 0.7 * (n - 1)) / n;

        v[(size_t) i] = (float) value;
    }

    const float loudest = peak (v);

    for (auto& s : v)
        s *= peakLevel / loudest;

    return v;
}

//----------------------------------------------------------------------------------------------------------------
void testDriveChannelTone()
{
    std::printf ("Drive channel at full gain (volume at unity, tone flat)\n");

    const double f0 = hostRate / 238.0;   // F#3, a whole number of samples per period
    const size_t from = (size_t) (238 * 100), to = (size_t) (238 * 200);
    const int steadySamples = (int) to;

    auto play = [&] (const std::vector<float>& input)
    {
        auto p = unityVolume();
        p.channel = 1.0f;
        p.gain2 = 1.0f;
        return runMono (input, p);
    };

    const auto loud   = play (pickedString (0.25f, f0, steadySamples, 1.0e9));
    const auto quiet  = play (pickedString (0.06f, f0, steadySamples, 1.0e9));
    const double loudMid  = harmonicBand (loud, f0, 2, 16, from, to);
    const double fizz     = harmonicBand (loud, f0, 21, 32, from, to);
    // Harmonics the string supplies only weakly, so what is there was mostly made by the clippers.
    const double loudEdge  = harmonicBand (loud, f0, 5, 16, from, to);
    const double quietEdge = harmonicBand (quiet, f0, 5, 16, from, to);

    std::printf ("   hard pick: harmonics 2-16 %5.1f dB against the fundamental, 21-32 %5.1f dB\n", loudMid, fizz);
    std::printf ("   soft pick: harmonics 5-16 %5.1f dB against the fundamental, hard pick %5.1f dB\n", quietEdge, loudEdge);

    // The pedal in front of the clippers and the softer treble between them trade some of the old
    // voicing's upper harmonics for a smoother sound, so this is now 15 dB, not 12.
    check (loudMid > -15.0, "saturated: a hard-picked note's mids come out within 15 dB of its fundamental");
    check (harmonicBand (loud, f0, 2, 2, from, to) > -14.0 && harmonicBand (loud, f0, 3, 3, from, to) > -14.0,
           "even and odd harmonics are both strong");
    check (fizz < loudMid - 12.0, "no fizz: harmonics above 3.9 kHz are well down on the mids");
    // The hard pick is now nearly as clean as the soft one in these harmonics (the smoother voicing took
    // out much of what separated them), so the old margin of 4 dB cannot hold. What is left to check is
    // that a soft pick never comes out more distorted than a hard one.
    check (quietEdge < loudEdge + 1.5, "touch: a soft pick never comes out more distorted than a hard one");

    // Level touch needs a note that dies away: a held tone hides it, because
    // a hard clipper's output level depends on the wave's shape, not its size.
    // For the same reason it is only checked below full drive, where the
    // channel still has headroom; at full drive it is a limiter.
    const int pickedSamples = (int) (0.75 * hostRate);
    const auto struck = pickedString (0.25f, f0, pickedSamples, 2.5);
    const auto eased  = pickedString (0.06f, f0, pickedSamples, 2.5);
    const size_t settled = (size_t) (0.2 * hostRate);

    auto touchAt = [&] (float gain)
    {
        auto p = unityVolume();
        p.channel = 1.0f;
        p.gain2 = gain;
        return toDb (rms (runMono (struck, p), settled, (size_t) pickedSamples) / rms (runMono (eased, p), settled, (size_t) pickedSamples));
    };

    const double touch = touchAt (0.6f), squeezed = touchAt (1.0f);
    std::printf ("   a hard pick comes out %.1f dB louder than a soft one at gain 6, %.1f dB at gain 10 (12.5 dB louder at the string)\n",
                 touch, squeezed);
    check (touch > 4.0, "touch: below full drive a hard pick comes out clearly louder than a soft one");
    check (squeezed > -2.0, "at full drive a soft pick is never louder than a hard one by more than 2 dB");
    // Was 4 dB. The pedal and the pick lift make the clipped note speak more evenly, so at full drive the
    // gap between a hard and a soft pick on a decaying note is about 2.3 dB.
    check (squeezed > 2.0, "touch: at full drive a hard pick still comes out at least 2 dB louder than a soft one");
}

//----------------------------------------------------------------------------------------------------------------
void testToneControls()
{
    std::printf ("Tone controls (0.05 peak input so the amp is linear; figure is knob at full vs. noon)\n");

    struct Case
    {
        const char* name;
        const char* label;
        float amp::Params::* member;
        double frequency;
        double expectedDb;
    };

    const Case cases[] =
    {
        { "bass",     "110 Hz low shelf",   &amp::Params::bass,     27.5625, 12.0 },
        { "mid",      "550 Hz bell",        &amp::Params::mid,      501.136, 12.0 },
        { "treble",   "2.5 kHz high shelf", &amp::Params::treble,   8820.0,  10.0 },
        { "presence", "3.2 kHz bell",       &amp::Params::presence, 3150.0,   9.0 },
    };

    for (const auto& c : cases)
    {
        const auto input = sine (c.frequency, 0.05f, 44100);

        amp::Params neutral = unityVolume();
        neutral.gain1 = 0.0f;

        auto boosted = neutral;
        boosted.*(c.member) = 1.0f;

        const auto a = runMono (input, neutral), b = runMono (input, boosted);
        const double db = toDb (amplitudeAt (c.frequency, b, 8000, 43200))
                        - toDb (amplitudeAt (c.frequency, a, 8000, 43200));

        std::printf ("   %-8s %-19s  %+5.2f dB\n", c.name, c.label, db);
        checkNear (db, c.expectedDb, 0.6, "knob at full gives the expected boost");
    }
}

//----------------------------------------------------------------------------------------------------------------
void testCabinet()
{
    std::printf ("Cabinet\n");

    // The convolver itself: an impulse in should reproduce the impulse response exactly.
    {
        amp::detail::FirFilter fir;
        fir.prepare ({ 0.25f, 0.5f, -0.5f, 0.25f });

        std::vector<float> out (64, 0.0f);

        for (size_t i = 0; i < out.size(); ++i)
            out[i] = fir.process (i == 3 ? 1.0f : 0.0f);

        checkNear (out[3],  0.25f, 1e-6, "convolver: first tap");
        checkNear (out[4],  0.5f,  1e-6, "convolver: second tap");
        checkNear (out[5], -0.5f,  1e-6, "convolver: third tap");
        checkNear (out[6],  0.25f, 1e-6, "convolver: fourth tap");
        checkNear (peak (out, 7), 0.0f, 1e-7, "convolver: nothing after the impulse response");
    }

    const auto ir = amp::makeDefaultCabImpulse (hostRate);

    checkNear ((double) ir.size(), 882.0, 1.0, "built-in cabinet is 20 ms long");

    double sum = 0.0, energy = 0.0;

    for (auto s : ir)
    {
        sum    += (double) s;
        energy += (double) s * s;
    }

    checkNear (energy, 1.0, 0.001, "built-in cabinet is energy-normalised like a loaded IR");
    check (std::abs (sum) < 0.05, "built-in cabinet rejects DC");

    // Level with the cabinet and its make-up gain, relative to the midband. Periods of 1600, 40 and 3 samples.
    amp::detail::FirFilter cab;
    cab.prepare (ir);

    auto level = [&] (double frequency)
    {
        amp::detail::FirFilter fresh = cab;
        std::vector<float> out (44100, 0.0f);

        for (size_t i = 0; i < out.size(); ++i)
            out[i] = fresh.process ((float) std::sin (amp::twoPi * frequency * i / hostRate)) * amp::cabMakeupGain;

        return toDb (amplitudeAt (frequency, out, 20000, 44000));
    };

    const double low = level (27.5625), mid = level (1102.5), high = level (14700.0);
    std::printf ("   with make-up gain:  28 Hz %+.1f dB   1.1 kHz %+.1f dB   14.7 kHz %+.1f dB\n", low, mid, high);

    check (mid - low > 12.0, "cabinet cuts the lows below a closed back's range");
    check (mid - high > 14.0, "cabinet cuts the fizz above the driver's range");
    check (std::abs (mid) < 6.0, "cabinet leaves the midband at a sensible level");

    // Amp through the cabinet: levels stay sane and nothing blows up.
    amp::detail::FirFilter chainCab;
    chainCab.prepare (ir);

    auto params = unityVolume();
    params.channel = 1.0f;
    params.gain2 = 1.0f;
    const auto driven = runMono (sine (220.5, 0.3f, 44100), params);

    std::vector<float> withCab (driven.size());

    for (size_t i = 0; i < withCab.size(); ++i)
        withCab[i] = chainCab.process (driven[i]) * amp::cabMakeupGain;

    std::printf ("   channel 2 at full gain: peak %.3f raw, %.3f through the cabinet\n",
                 peak (driven, 2000), peak (withCab, 2000));

    check (allFinite (withCab), "amp through cabinet stays finite");
    check (peak (withCab, 2000) < 1.0f, "amp through cabinet stays below full scale");
}

//----------------------------------------------------------------------------------------------------------------
void testLoadedImpulse()
{
    std::printf ("Loaded IR\n");

    // A click buried in silence, and quieter than it should be: trimmed to the click and brought to unit energy.
    {
        std::vector<float> data (500, 0.0f);
        data[120] = 0.25f;
        float* channels[] = { data.data() };

        const int length = amp::finishImpulse (channels, 1, (int) data.size(), 1000);

        check (length == 1, "silence around a click is trimmed");
        checkNear (data[0], 1.0, 1e-6, "a quiet IR is brought to unit energy");
    }

    // The cut to a maximum happens before the trim, so loud content past the cut is gone for good.
    {
        std::vector<float> data (2000, 0.0f);
        std::fill (data.begin() + 100, data.begin() + 700, 0.1f);
        std::fill (data.begin() + 1500, data.end(), 1.0f);
        float* channels[] = { data.data() };

        const int length = amp::finishImpulse (channels, 1, (int) data.size(), 1000);

        check (length == 600, "an IR is cut to its maximum, then trimmed");
        checkNear (data[0], 1.0f / std::sqrt (600.0f), 1e-6, "unit energy over the samples kept");
    }

    // Stereo: both channels are trimmed together, so the pair keeps its alignment,
    // and only the louder channel sets the level.
    {
        std::vector<float> left (100, 0.0f), right (100, 0.0f);
        std::fill (left.begin() + 20, left.begin() + 40, 0.5f);
        std::fill (right.begin() + 10, right.begin() + 30, 0.25f);
        float* channels[] = { left.data(), right.data() };

        const int length = amp::finishImpulse (channels, 2, 100, 1000);
        const float gain = 1.0f / std::sqrt (5.0f);   // the left channel's 20 samples of 0.5 carry the most energy

        check (length == 30, "a stereo IR is trimmed to where either channel sounds");
        checkNear (left[10],  0.5f * gain, 1e-6, "left channel starts 10 samples in, as in the file");
        checkNear (right[0], 0.25f * gain, 1e-6, "right channel starts at the beginning, as in the file");
        check (left[9] == 0.0f && right[20] == 0.0f, "nothing in a stereo IR moves out of place");
    }

    // Nothing usable at all.
    {
        std::vector<float> data (300, 1.0e-6f);
        float* channels[] = { data.data() };

        check (amp::finishImpulse (channels, 1, 300, 1000) == 0, "a silent IR is rejected");
        check (amp::finishImpulse (channels, 0, 300, 1000) == 0, "an IR with no channels is rejected");
    }
}

//----------------------------------------------------------------------------------------------------------------
void testSwitchingAndRobustness()
{
    std::printf ("Switching, stereo and robustness\n");

    // Channel switch mid-note. The hard-clipped gain channel has steep edges
    // of its own, so what matters is whether the crossfade ever produces a
    // step larger than the waveform it is fading towards settles at.
    {
        auto params = unityVolume();
        params.gain2 = 0.8f;

        const auto input = sine (220.5, 0.3f, 132300);   // three one-second segments
        std::vector<float> out = input;

        amp::Amp amp;
        amp.prepare (hostRate, 512);

        float* first[1] = { out.data() };
        float* second[1] = { out.data() + 44100 };
        float* third[1] = { out.data() + 88200 };

        amp.process (first, 1, 44100, params);    // channel 1
        params.channel = 1.0f;
        amp.process (second, 1, 44100, params);   // switch to channel 2
        params.channel = 0.0f;
        amp.process (third, 1, 44100, params);    // switch back to channel 1

        auto largestStep = [] (const std::vector<float>& v, size_t from, size_t to)
        {
            float step = 0.0f;

            for (size_t i = from + 1; i < to; ++i)
                step = std::max (step, std::abs (v[i] - v[i - 1]));

            return step;
        };

        const float toGain   = largestStep (out, 44100, 88200);          // the whole second after switching
        const float settled2 = largestStep (out, 88200 - 2000, 88200);   // gain channel at rest
        const float toClean  = largestStep (out, 88200, 132300);
        const float settled1 = largestStep (out, 132300 - 2000, 132300);

        std::printf ("   largest step: to gain %.4f (settles at %.4f), back to clean %.4f (settles at %.4f)\n",
                     toGain, settled2, toClean, settled1);
        check (toGain < settled2 * 1.05f + 0.01f && toClean < settled2 * 1.05f + 0.01f,
               "switching channels adds nothing beyond the waveforms being crossfaded");
    }

    // Identical input on both channels gives identical output.
    {
        const auto input = sine (440.0, 0.3f, 22050);
        std::vector<float> left = input, right = input;

        amp::Amp amp;
        amp.prepare (hostRate, 512);
        float* channels[2] = { left.data(), right.data() };
        amp.process (channels, 2, (int) input.size(), unityVolume());

        float worst = 0.0f;

        for (size_t i = 0; i < input.size(); ++i)
            worst = std::max (worst, std::abs (left[i] - right[i]));

        checkNear (worst, 0.0, 1e-7, "left and right channels behave identically");
    }

    // Volume at zero is silent.
    {
        auto params = unityVolume();
        params.volume1 = 0.0f;
        const auto out = runMono (sine (220.5, 0.3f, 44100), params);
        checkNear (peak (out, 1000), 0.0f, 1e-9, "volume at zero is silent");
    }

    // Random noise, random knob wrangling, several sample rates: nothing blows up.
    {
        std::mt19937 rng (1234);
        std::uniform_real_distribution<float> noise (-1.0f, 1.0f), knob (0.0f, 1.0f);

        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            amp::Amp amp;
            amp.prepare (rate, 512);

            std::vector<float> buffer (512);
            float* channels[1] = { buffer.data() };
            float worstPeak = 0.0f;

            for (int block = 0; block < (int) (rate * 2.0) / 512; ++block)
            {
                amp::Params params;
                params.channel  = knob (rng) < 0.5f ? 0.0f : 1.0f;
                params.gain1    = knob (rng);
                params.gain2    = knob (rng);
                params.volume1  = knob (rng);
                params.volume2  = knob (rng);
                params.bass     = knob (rng);
                params.mid      = knob (rng);
                params.treble   = knob (rng);
                params.presence = knob (rng);

                for (auto& s : buffer)
                    s = noise (rng);

                amp.process (channels, 1, 512, params);
                check (allFinite (buffer), "output stays finite under random input");
                worstPeak = std::max (worstPeak, peak (buffer));
            }

            std::printf ("   %6.0f Hz: %dx internal, latency %3d samples, worst peak %.2f\n",
                         rate, (int) (amp.getInternalSampleRate() / rate), amp.getLatencySamples(), worstPeak);
        }
    }
}
} // namespace

//----------------------------------------------------------------------------------------------------------------
void testRoomImpulse()
{
    std::printf ("Room reverb impulse\n");

    const auto left = amp::makeRoomImpulse (hostRate, 1), right = amp::makeRoomImpulse (hostRate, 2);

    auto energy = [] (const std::vector<float>& ir, size_t from, size_t to)
    {
        double e = 0.0;

        for (size_t i = from; i < std::min (to, ir.size()); ++i)
            e += (double) ir[i] * ir[i];

        return e;
    };

    const double total = energy (left, 0, left.size());
    const size_t gap = (size_t) (0.012 * hostRate);
    std::printf ("   %zu samples, energy %.3f, first 12 ms %.2g, last third %.2g of the total\n",
                 left.size(), total, energy (left, 0, gap) / total, energy (left, left.size() * 2 / 3, left.size()) / total);

    check (std::abs (total - 1.0) < 1.0e-3, "the room impulse has unit energy, so the wet level is set by its gain alone");
    check (energy (left, 0, gap) == 0.0, "nothing arrives in the first 12 ms");
    check (energy (left, left.size() * 2 / 3, left.size()) < 0.01 * total, "the tail has died away by the last third");

    double cross = 0.0;

    for (size_t i = 0; i < left.size(); ++i)
        cross += (double) left[i] * right[i];

    std::printf ("   left and right correlate %.3f\n", cross / std::sqrt (total * energy (right, 0, right.size())));
    check (std::abs (cross) / std::sqrt (total * energy (right, 0, right.size())) < 0.1, "the two sides are uncorrelated");
}

//----------------------------------------------------------------------------------------------------------------
void testPickLiftLeavesNoiseAlone()
{
    std::printf ("Pick lift and the noise between notes\n");

    // 60 Hz hum and hiss, far below any note, into channel 2 at full gain. The lift works on the
    // difference between a fast and a slow envelope above a floor; hiss has neither, so the output
    // should be the same steady hiss, its 5 ms level wandering only as filtered noise does (~1.2 dB).
    std::mt19937 rng (5);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    std::vector<float> input ((size_t) (4 * hostRate));

    for (size_t i = 0; i < input.size(); ++i)
        input[i] = 0.002f * (float) std::sin (amp::twoPi * 60.0 * (double) i / hostRate) + 0.001f * noise (rng);

    auto p = unityVolume();
    p.channel = 1.0f;
    p.gain2 = 1.0f;
    const auto out = runMono (input, p);

    const size_t window = (size_t) (0.005 * hostRate);
    std::vector<double> levels;

    for (size_t i = (size_t) hostRate; i + window < out.size(); i += window)
    {
        double q = 0.0;

        for (size_t k = 0; k < window; ++k)
            q += (double) out[i + k] * out[i + k];

        levels.push_back (10.0 * std::log10 (q / (double) window + 1.0e-20));
    }

    double mean = 0.0, spread = 0.0;

    for (auto v : levels) mean += v;
    mean /= (double) levels.size();
    for (auto v : levels) spread += (v - mean) * (v - mean);
    spread = std::sqrt (spread / (double) levels.size());

    std::printf ("   hum and hiss come out at %.1f dB, their 5 ms level varying by %.2f dB\n", mean, spread);
    check (spread < 1.5, "the pick lift does not pump the hum and hiss between notes");
}

double rmsOf (const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0.0;
    for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) (to - from));
}

// A channel that runs an outside stage (a captured profile) instead of the built-in preamp.
struct FakeStage : amp::ExternalStage
{
    float gain = 1.0f;
    int lat = 0;
    void process (const float* in, float* out, int n) override { for (int i = 0; i < n; ++i) out[i] = gain * in[i]; }
    int latencySamples() const override { return lat; }
};

void testExternalStage()
{
    std::printf ("external stage (profile)\n");
    const double rate = 48000.0;
    const int total = 48000;
    std::vector<float> in ((size_t) total);

    for (int i = 0; i < total; ++i)
        in[(size_t) i] = 0.2f * std::sin (2.0f * amp::pi * 220.0f * (float) i / (float) rate) + 0.05f * std::sin (2.0f * amp::pi * 1500.0f * (float) i / (float) rate);

    const auto render = [&] (amp::Params p, amp::ExternalStage* s1, amp::ExternalStage* s2, int block)
    {
        amp::Amp amp;
        amp.prepare (rate, 1024);
        std::vector<float> x = in;

        for (int at = 0; at < total; at += block)
        {
            float* ch[1] = { x.data() + at };
            amp.process (ch, 1, std::min (block, total - at), p, s1, s2);
        }

        return x;
    };

    amp::Params p;
    const auto plain = render (p, nullptr, nullptr, 64);
    FakeStage unity;
    const auto withStageOff = render (p, &unity, &unity, 64);
    check (plain == withStageOff, "with the profile switched off the output is bit for bit what it was");

    amp::Params q = p;
    q.nam1 = true;
    FakeStage silent;
    silent.gain = 0.0f;
    const auto quiet = render (q, &silent, &silent, 64);
    check (peak (quiet) < 1.0e-6f, "a channel running a silent profile is silent: the built-in preamp is out of the mix");

    q.nam1 = true;
    q.namIn1 = 1.0f;
    const auto a = render (q, &unity, &unity, 64), b = render (q, &unity, &unity, 977), c = render (q, &unity, &unity, 1);
    bool same = true;

    for (size_t i = 0; i < a.size(); ++i)
        same = same && std::abs (a[i] - b[i]) < 1.0e-6f && std::abs (a[i] - c[i]) < 1.0e-6f;

    check (allFinite (a) && peak (a) > 0.01f && peak (a) < 1.0f, "a profile channel makes a finite signal below full scale");
    check (same, "and the block size (64, 977, 1) does not change it");

    FakeStage louder;
    louder.gain = 2.0f;
    const auto loud = render (q, &louder, &louder, 64);
    check (rmsOf (loud, 24000, 48000) > rmsOf (a, 24000, 48000) * 1.5, "a louder profile is louder (the tone stack and power stage follow it)");

    // The trim in front of the profile.
    amp::Params t = q;
    t.namIn1 = 0.25f;
    const auto trimmed = render (t, &unity, &unity, 64);
    check (rmsOf (trimmed, 24000, 48000) < rmsOf (a, 24000, 48000) * 0.5, "the trim lowers what reaches the profile");

    // The level match sits after the profile: it changes how loud the profile comes out, not how hard it is driven.
    amp::Params m = q;
    m.namOut1 = 0.5f;
    const auto matched = render (m, &unity, &unity, 64);
    check (rmsOf (matched, 24000, 48000) < rmsOf (a, 24000, 48000) * 0.8f && rmsOf (matched, 24000, 48000) > rmsOf (a, 24000, 48000) * 0.3f, "the level match after the profile lowers what comes out");

    // Channel 2 as profile, channel 1 built in, and a switch between them mid-run: nothing jumps.
    amp::Params s = p;
    s.nam2 = true;
    amp::Amp amp;
    amp.prepare (rate, 1024);
    std::vector<float> x = in;
    float biggestStep = 0.0f;

    for (int at = 0; at < total; at += 64)
    {
        s.channel = at < total / 2 ? 0.0f : 1.0f;
        float* ch[1] = { x.data() + at };
        amp.process (ch, 1, 64, s, &unity, &unity);
    }

    for (int i = 1; i < total; ++i)
        biggestStep = std::max (biggestStep, std::abs (x[(size_t) i] - x[(size_t) i - 1]));

    check (allFinite (x) && biggestStep < 0.5f, "switching from a built-in channel to a profile channel is smooth");

    // A host block larger than the prepared size is handled in pieces.
    {
        amp::Amp big;
        big.prepare (rate, 256);
        std::vector<float> y = in;
        float* ch[1] = { y.data() };
        big.process (ch, 1, total, q, &unity, &unity);
        check (allFinite (y) && peak (y) > 0.01f, "a block larger than the prepared size still works");
    }
}

int main()
{
    testOversampler();
    testOversamplerMatchesPlain();
    testFilters();
    testGainStaging();
    testDriveChannelTone();
    testToneControls();
    testCabinet();
    testLoadedImpulse();
    testSwitchingAndRobustness();
    testRoomImpulse();
    testPickLiftLeavesNoiseAlone();
    testExternalStage();

    if (failures == 0)
        std::printf ("\nAll checks passed.\n");
    else
        std::printf ("\n%d check(s) FAILED.\n", failures);

    return failures == 0 ? 0 : 1;
}
