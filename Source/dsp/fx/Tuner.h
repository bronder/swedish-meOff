/* Tuner -- finds the pitch of the guitar string.

   The processor feeds it the mono guitar straight from the input (before the input level knob and before any block),
   whenever the tuner is open on screen. While it is open the UI mutes the output (the processor does that, not this
   class).

   Rules: push() on the audio thread (no allocation, no locks); read() on the message thread, safe while push() runs.
   Guitar range: low B (about 61 Hz, a 5-string/7-string bass note even lower is fine to ignore) up to about 1.3 kHz.
   Stay steady: report a note only once it has held for a moment, and let go of it a little after the sound dies.

   How: the input is low-passed and decimated to about 12 kHz; every 512 decimated samples (about 43 ms) the last 2048
   (about 170 ms) go through the McLeod normalised square difference function with parabolic interpolation, taking the
   first strong peak, so a low string whose second harmonic is louder than its fundamental still reads the right octave.
   Works from 40 Hz to 1.4 kHz. A note is reported after three agreeing readings in a row (about 130 ms) and the
   reported pitch is the middle of the last three; it is held for 0.3 s after the pitch is lost, then released. */
#pragma once
#include "FxUtil.h"
#include <atomic>
#include <cmath>

namespace amp::fx
{
struct TunerReading
{
    bool  valid = false;      // false: no clear note (silence, noise)
    float frequencyHz = 0.0f; // the measured pitch
    int   midiNote = 0;       // nearest equal-tempered note (69 = A4)
    float cents = 0.0f;       // how far from that note, -50..+50 (negative = flat)
    float level = 0.0f;       // input peak, linear, so the UI can show it is listening
};

class Tuner
{
public:
    static constexpr float minHz = 40.0f, maxHz = 1400.0f;

    void prepare (double sampleRate, int maxBlock)
    {
        (void) maxBlock;
        rate = sampleRate;
        decim = std::max (1, (int) std::lround (rate / 12000.0));
        dRate = rate / (double) decim;
        tauMin = std::max (2, (int) std::floor (dRate / (double) maxHz));
        tauMax = std::min (window / 3, (int) std::ceil (dRate / (double) minHz) + 2);

        const float cut = (float) (0.3 * dRate);
        lowpass[0].setup (detail::SVF::Lowpass, rate, cut, 0.5176f);   // sixth-order Butterworth
        lowpass[1].setup (detail::SVF::Lowpass, rate, cut, 0.7071f);
        lowpass[2].setup (detail::SVF::Lowpass, rate, cut, 1.9319f);

        ring.assign ((size_t) window, 0.0f);
        frame.assign ((size_t) window, 0.0f);
        nsdf.assign ((size_t) tauMax + 3, 0.0f);
        squares.assign ((size_t) window + 1, 0.0);
        holdHops = (int) std::ceil (0.3 * dRate / hop);
        reset();
    }

    void reset()
    {
        for (auto& f : lowpass) f.reset();
        std::fill (ring.begin(), ring.end(), 0.0f);
        writePos = 0; decimPhase = 0; sinceHop = 0;
        agree = 0; lost = 0; recentCount = 0; peakAcc = 0.0f; reported = false;
        valid.store (false);
        level.store (0.0f);
    }

    /** Audio thread: the mono input, `numSamples` of it. */
    void push (const float* mono, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float x = mono[i];
            peakAcc = std::max (peakAcc, std::abs (x));

            for (auto& f : lowpass) x = f.process (x);

            if (++decimPhase < decim) continue;
            decimPhase = 0;

            ring[(size_t) writePos] = x;
            writePos = (writePos + 1) % window;

            if (++sinceHop >= hop)
            {
                sinceHop = 0;
                analyse();
            }
        }
    }

    /** The concert pitch of A4, 415..466 Hz; the UI sets it (440 by default). Any thread. */
    void setReferenceHz (float hz) { referenceHz.store (std::min (466.0f, std::max (415.0f, hz))); }

    /** Message thread. */
    TunerReading read() const
    {
        TunerReading r;
        r.valid = valid.load();
        r.frequencyHz = frequency.load();
        r.midiNote = note.load();
        r.cents = cents.load();
        r.level = level.load();
        return r;
    }

    static const char* noteName (int midiNote)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names[((midiNote % 12) + 12) % 12];
    }

    /** Scientific octave number: 60 is C4, 40 is E2. */
    static int noteOctave (int midiNote) { return (int) std::floor ((double) midiNote / 12.0) - 1; }

private:
    static constexpr int window = 2048, hop = 512;
    static constexpr float gateDb = -65.0f, minClarity = 0.85f;

    /** One analysis frame: a pitch in Hz, or 0 when there is none. */
    float detect()
    {
        for (int i = 0; i < window; ++i)
            frame[(size_t) i] = ring[(size_t) ((writePos + i) % window)];

        double energy = 0.0;
        squares[0] = 0.0;
        for (int i = 0; i < window; ++i)
        {
            energy += (double) frame[(size_t) i] * frame[(size_t) i];
            squares[(size_t) i + 1] = energy;
        }
        if (10.0 * std::log10 (std::max (energy / window, 1.0e-12)) < (double) gateDb)
            return 0.0f;

        for (int tau = 0; tau <= tauMax + 2; ++tau)
        {
            double acf = 0.0;
            const int n = window - tau;
            for (int j = 0; j < n; ++j)
                acf += (double) frame[(size_t) j] * (double) frame[(size_t) (j + tau)];

            const double m = squares[(size_t) n] + (squares[(size_t) window] - squares[(size_t) tau]);
            nsdf[(size_t) tau] = m > 1.0e-18 ? (float) (2.0 * acf / m) : 0.0f;
        }

        // key maxima: the highest point between each rise through zero and the next fall
        const int last = tauMax + 1;
        int tau = 1;
        while (tau < last && nsdf[(size_t) tau] > 0.0f) ++tau;            // skip the first lobe
        struct Peak { int pos; float val; } peaks[16];
        int numPeaks = 0;
        float best = 0.0f;

        while (tau < last && numPeaks < 16)
        {
            while (tau < last && nsdf[(size_t) tau] <= 0.0f) ++tau;
            int top = -1; float topVal = 0.0f;
            while (tau < last && nsdf[(size_t) tau] > 0.0f)
            {
                if (nsdf[(size_t) tau] > topVal) { topVal = nsdf[(size_t) tau]; top = tau; }
                ++tau;
            }
            if (top >= tauMin && top < last)
            {
                peaks[numPeaks++] = { top, topVal };
                best = std::max (best, topVal);
            }
        }

        for (int k = 0; k < numPeaks; ++k)
        {
            if (peaks[k].val < 0.93f * best) continue;

            const int p = peaks[k].pos;
            const float a = nsdf[(size_t) p - 1], b = nsdf[(size_t) p], c = nsdf[(size_t) p + 1];
            const float denom = a - 2.0f * b + c;
            const float shift = denom < -1.0e-9f ? 0.5f * (a - c) / denom : 0.0f;
            const float lag = (float) p + std::min (0.5f, std::max (-0.5f, shift));
            const float clean = b - 0.25f * (a - c) * shift;

            if (clean >= minClarity)
            {
                const float hz = (float) (dRate / (double) lag);
                if (hz >= minHz && hz <= maxHz) return hz;
            }
            break;   // only the first strong peak counts
        }
        return 0.0f;
    }

    void analyse()
    {
        level.store (peakAcc);
        peakAcc = 0.0f;

        const float hz = detect();

        if (hz > 0.0f)
        {
            // three readings in a row within 50 cents of each other make a note
            const bool close = recentCount > 0 && std::abs (std::log2 (hz / recent[(recentCount - 1) % 3])) < 50.0f / 1200.0f;
            if (! close) { recentCount = 0; agree = 0; }
            recent[recentCount % 3] = hz;
            ++recentCount;
            agree = std::min (agree + 1, 3);
            lost = 0;

            if (agree >= 3)
            {
                float a = recent[0], b = recent[1], c = recent[2];
                const float mid = std::max (std::min (a, b), std::min (std::max (a, b), c));   // median of three
                const float midiNow = 69.0f + 12.0f * std::log2 (mid / referenceHz.load());
                const int nearest = (int) std::lround (midiNow);
                frequency.store (mid);
                note.store (nearest);
                cents.store (100.0f * (midiNow - (float) nearest));
                valid.store (true);
                reported = true;
            }
        }
        else
        {
            agree = 0; recentCount = 0;
            if (reported && ++lost > holdHops)
            {
                valid.store (false);
                reported = false;
            }
        }
    }

    double rate = 48000.0, dRate = 12000.0;
    int decim = 8, tauMin = 4, tauMax = 150, holdHops = 7;
    detail::SVF lowpass[3];
    std::vector<float> ring, frame, nsdf;
    std::vector<double> squares;
    int writePos = 0, decimPhase = 0, sinceHop = 0;
    int agree = 0, lost = 0, recentCount = 0;
    float recent[3] = { 0, 0, 0 }, peakAcc = 0.0f;
    bool reported = false;

    std::atomic<bool> valid { false };
    std::atomic<float> frequency { 0.0f }, cents { 0.0f }, level { 0.0f }, referenceHz { 440.0f };
    std::atomic<int> note { 0 };
};
}
