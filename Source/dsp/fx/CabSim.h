/* CabSim -- the cabinet section: two impulse-response slots, blend, time alignment, mic position and distance,
   low and high cuts. STUB: passes audio through; replace the bodies.

   Ownership: the processing is the DSP thread's. The UI thread owns the cab page, loading IR files from disk and
   the wiring. Until this lands, the app keeps using its existing single-IR convolution for the cabinet, so the
   sound approved so far does not move. When it lands, the UI thread switches over and checks that the NEUTRAL
   settings below sound the same as today.

   NEUTRAL settings (the defaults) must give: IR 1 alone at unity level, nothing else changed, no extra latency
   beyond the IR's own. */
#pragma once
#include "FxUtil.h"

#include <atomic>
#include <mutex>

namespace amp::fx
{
struct CabSimParams
{
    float blend     = 0.0f;   // 0 = IR 1 only, 0.5 = both equally, 1 = IR 2 only. Use an equal-power law.
    float level     = 0.5f;   // output trim: 0.5 = 0 dB, 0 = -12 dB, 1 = +12 dB
    float align     = 0.5f;   // time alignment of IR 2 against IR 1: 0 = IR 2 earlier by 1 ms, 0.5 = none, 1 = later by 1 ms
    float position  = 0.5f;   // mic across the speaker: 0 = cone centre (bright) ... 0.5 = as the IR was captured ... 1 = edge (dark)
    float distance  = 0.5f;   // 0 = close (more low-end proximity) ... 0.5 = as captured ... 1 = far (thinner, more room)
    float lowCut    = 0.0f;   // 0 = off (20 Hz), 1 = 500 Hz, exponential
    float highCut   = 1.0f;   // 1 = off (20 kHz), 0 = 1 kHz, exponential
};

/*  HOW IT WORKS

    Convolution. Each slot is a stereo-capable impulse response convolved in 64-sample blocks: the first 64 taps
    run directly and the rest by partitioned FFT (128-point), so the cabinet adds NO latency of its own beyond
    the IR's. IRs are cut at 1 second (more than any guitar cabinet needs); a longer one is truncated. A mono IR
    drives both sides. Nothing is allocated in process(): setImpulse() builds the new IR's spectra on the calling
    thread into a spare bank and hands it over atomically, and the audio thread crossfades to it over about
    43 ms (2048 samples at 48 kHz), so swapping IRs while playing does not click.

    Chain after the convolution:   slot 1 and slot 2 -> time alignment -> blend (equal power) -> position ->
    distance -> low cut -> high cut -> level.

    If neither slot holds an IR the cab passes the signal through, so a missing IR never means silence. If only
    slot 2 holds an IR, slot 1 contributes nothing (blend still applies).

    WHAT IS REAL AND WHAT IS AN APPROXIMATION (please read)

    * blend, level, align, low cut and high cut do exactly what they say. Align moves IR 2 against IR 1 by up to
      +-1 ms (a fractional delay), which changes the comb filtering where the two IRs overlap, just like moving a
      second mic.
    * position and distance are APPROXIMATIONS. A recorded IR has its mic position baked in, and the real
      effect of moving a mic cannot be undone or redone from the recording. These two controls only shape the
      tone the way moving a mic usually does:
        position  0 (cone centre) adds up to +5 dB around 3.5 kHz and +2 dB of air above 6 kHz;
                  1 (edge) takes up to 8 dB out around 3.5 kHz and 3 dB above 6 kHz. 0.5 is the IR as captured.
        distance  0 (close) adds up to +4 dB of low-end proximity below about 250 Hz and keeps the highs;
                  1 (far) takes out up to 4 dB below 250 Hz and 3 dB of highs above 8 kHz (air absorption).
                  It does NOT add room sound: there is none to add. Use the Reverb for that.
      Both are plain filters, so they are only as convincing as a tone control is. Say so in the UI, or drop them
      if they do not sound right in use.
    * Neutral (all defaults): slot 1 only, unity level, every filter skipped. The output is IR 1 convolved with
      the input, in 32-bit float, with no other processing.

    Parameter mapping: level (x - 0.5) * 24 dB. align (x - 0.5) * 2 ms. lowCut 20 Hz * 25^x (20 Hz .. 500 Hz),
    off exactly at 0. highCut 20 kHz * 0.05^(1-x) (1 kHz .. 20 kHz), off exactly at 1. Cuts are 24 dB/octave. */
class CabSim
{
public:
    CabSim() = default;

    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock;
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        maxPartitions = (int) std::ceil (rate * maxIrSeconds / (double) B);
        fadeLength = 2048;

        twiddleSetup();

        for (auto& slot : slots)
        {
            for (auto& bank : slot.banks)
            {
                bank.spec = std::vector<float> ((size_t) (maxChannels * maxPartitions * binFloats), 0.0f);
                bank.partitions = 0;  bank.headLength = 0;  bank.empty = true;
                for (auto& h : bank.head) h.assign ((size_t) B, 0.0f);
            }
            slot.active = 0;
            slot.requested.store (-1);
            slot.inUse.store (1 << 0);
            slot.banks[0].empty = true;
            for (auto& c : slot.chan)
            {
                c.tailActive.assign ((size_t) B, 0.0f);
                c.tailIncoming.assign ((size_t) B, 0.0f);
            }
        }

        for (int c = 0; c < maxChannels; ++c)
            fdl[(size_t) c].assign ((size_t) ((maxPartitions + 2) * binFloats), 0.0f);

        alignDelay.assign ((size_t) ((int) (rate * 0.0012) + 8), 0.0f);
        for (auto& c : chan) for (auto& d : c.delay) d.assign (alignDelay.size(), 0.0f);

        for (auto* sm : { &levelGain, &blendA, &blendB, &alignMs, &positionAmt, &distanceAmt, &lowCutHz, &highCutHz })
            sm->setup (rate, 0.02);

        setParams (params);
        reset();
        prepared = true;
    }

    void reset()
    {
        for (auto& c : chan)
        {
            std::fill (c.ring.begin(), c.ring.end(), 0.0f);
            for (auto& d : c.delay) std::fill (d.begin(), d.end(), 0.0f);
            for (auto& f : c.filters) f.reset();
        }
        for (auto& f : fdl) std::fill (f.begin(), f.end(), 0.0f);
        for (auto& slot : slots)
            for (auto& c : slot.chan)
            {
                std::fill (c.tailActive.begin(), c.tailActive.end(), 0.0f);
                std::fill (c.tailIncoming.begin(), c.tailIncoming.end(), 0.0f);
            }
        blockPos = 0;  blockIndex = 0;  delayPos = 0;  blockWrite = 0;
        for (auto* sm : { &levelGain, &blendA, &blendB, &alignMs, &positionAmt, &distanceAmt, &lowCutHz, &highCutHz })
            sm->snap (sm->getTarget());
        counter = 0;
        for (auto& slot : slots) slot.fadePos = -1;
    }

    void setParams (const CabSimParams& p)
    {
        params = p;
        const float b = clamp01 (p.blend);
        blendA.setTarget (std::cos (b * 0.5f * pi));
        blendB.setTarget (std::sin (b * 0.5f * pi));
        levelGain.setTarget (dbToGain ((clamp01 (p.level) - 0.5f) * 24.0f));
        alignMs.setTarget ((clamp01 (p.align) - 0.5f) * 2.0f);
        positionAmt.setTarget ((clamp01 (p.position) - 0.5f) * 2.0f);
        distanceAmt.setTarget ((clamp01 (p.distance) - 0.5f) * 2.0f);
        lowCutHz.setTarget (clamp01 (p.lowCut) <= 0.0f ? 0.0f : 20.0f * std::pow (25.0f, clamp01 (p.lowCut)));
        highCutHz.setTarget (clamp01 (p.highCut) >= 1.0f ? 0.0f : 20000.0f * std::pow (0.05f, 1.0f - clamp01 (p.highCut)));
    }

    /** See the contract above: any thread but the audio thread; builds the spectra here, swaps in atomically. */
    void setImpulse (int slotIndex, const float* const* channelData, int numChannels, int numSamples)
    {
        if (slotIndex < 0 || slotIndex > 1 || ! prepared)
            return;

        std::lock_guard<std::mutex> lock (writerMutex);
        auto& slot = slots[(size_t) slotIndex];

        // Pick a bank the audio thread is not using and has not been handed: read `requested` first, then the mask.
        const int pending = slot.requested.load();
        const int used = slot.inUse.load();
        int pick = -1;

        for (int b = 0; b < 3; ++b)
            if (b != pending && ! (used & (1 << b))) { pick = b; break; }

        if (pick < 0)
            return;   // cannot happen with 3 banks: active, fading-to and pending are the most that are held

        auto& bank = slot.banks[(size_t) pick];
        const int length = std::min (numSamples, (int) (rate * maxIrSeconds));

        if (length <= 0 || numChannels <= 0)
        {
            bank.empty = true;  bank.partitions = 0;  bank.headLength = 0;
        }
        else
        {
            bank.empty = false;
            bank.headLength = std::min (length, B);
            bank.partitions = (length > B) ? (length - B + B - 1) / B : 0;
            const int irChannels = std::min (numChannels, 2);

            for (int c = 0; c < maxChannels; ++c)
            {
                const float* src = channelData[std::min (c, irChannels - 1)];
                std::fill (bank.head[(size_t) c].begin(), bank.head[(size_t) c].end(), 0.0f);
                std::copy (src, src + bank.headLength, bank.head[(size_t) c].begin());

                for (int part = 1; part <= bank.partitions; ++part)
                {
                    float re[fftSize] = {}, im[fftSize] = {};
                    const int start = part * B;
                    for (int i = 0; i < B && start + i < length; ++i)
                        re[i] = src[start + i];

                    fft (re, im);
                    float* out = bank.spec.data() + ((size_t) c * (size_t) maxPartitions + (size_t) (part - 1)) * binFloats;
                    for (int k = 0; k < bins; ++k) { out[2 * k] = re[k]; out[2 * k + 1] = im[k]; }
                }
            }
        }

        const int previous = slot.requested.exchange (pick);
        (void) previous;   // an unconsumed earlier request is simply superseded
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        if (! prepared)
            return;

        const int n = std::min (numChannels, channels);

        // Hand-overs from setImpulse(): start a fade when none is running.
        for (int s = 0; s < 2; ++s)
        {
            auto& slot = slots[(size_t) s];

            if (slot.fadePos < 0)
            {
                const int r = slot.requested.load();

                if (r >= 0)
                {
                    slot.inUse.fetch_or (1 << r);              // mark first...
                    int expected = r;
                    slot.requested.compare_exchange_strong (expected, -1);   // ...then take
                    slot.fadeTo = r;
                    slot.fadePos = 0;
                    // The incoming bank's tail for the rest of this block comes from its own partitions: compute now.
                    for (int c = 0; c < n; ++c)
                        computeTail (slot, slot.banks[(size_t) r], c, slot.chan[(size_t) c].tailIncoming);
                }
            }
        }

        for (int i = 0; i < numSamples; ++i)
        {
            const float gA = blendA.next(), gB = blendB.next(), lv = levelGain.next();
            const float al = alignMs.next(), pos = positionAmt.next(), dist = distanceAmt.next();
            const float lc = lowCutHz.next(), hc = highCutHz.next();

            if ((counter++ & 7) == 0)
                updateFilters (pos, dist, lc, hc);

            const float delayA = al < 0.0f ? -al * (float) rate * 0.001f : 0.0f;   // IR 2 earlier = delay IR 1
            const float delayB = al > 0.0f ?  al * (float) rate * 0.001f : 0.0f;

            const bool nothingLoaded = slotEmpty (slots[0]) && slots[0].fadePos < 0 && slotEmpty (slots[1]) && slots[1].fadePos < 0;

            for (int c = 0; c < n; ++c)
            {
                auto& cs = chan[(size_t) c];
                cs.ring[(size_t) (blockWrite & ringMask)] = ch[c][i];   // blockWrite advances after all channels (below)
            }

            for (int c = 0; c < n; ++c)
            {
                auto& cs = chan[(size_t) c];
                const float dry = ch[c][i];

                float y0 = convolveSample (slots[0], c, cs, c == n - 1);
                float y1 = convolveSample (slots[1], c, cs, c == n - 1);

                if (nothingLoaded)
                    { y0 = dry; y1 = 0.0f; }

                y0 = alignedRead (cs.delay[0], y0, delayA);
                y1 = alignedRead (cs.delay[1], y1, delayB);

                float y = nothingLoaded ? y0 : y0 * gA + y1 * gB;

                for (auto& f : cs.filters)
                    if (f.on) y = f.filter.process (y);

                ch[c][i] = lv == 1.0f ? y : y * lv;
            }

            ++blockWrite;
            delayPos = (delayPos + 1) % (int) alignDelay.size();

            if (++blockPos == B)
            {
                blockPos = 0;
                endOfBlock (n);
            }
        }
    }

    int getLatencySamples() const { return 0; }

private:
    static constexpr int B = 64;                 // block and head length
    static constexpr int fftSize = 2 * B;
    static constexpr int bins = B + 1;
    static constexpr int binFloats = 2 * bins;
    static constexpr double maxIrSeconds = 1.0;
    static constexpr int ringSize = 256, ringMask = ringSize - 1;

    struct Bank
    {
        std::vector<float> spec;                  // [channel][partition 1..][bin] interleaved re, im
        std::array<std::vector<float>, 2> head;   // first B taps per channel
        int partitions = 0, headLength = 0;
        bool empty = true;
    };

    struct SlotChan { std::vector<float> tailActive, tailIncoming; };

    struct Slot
    {
        std::array<Bank, 3> banks;
        std::atomic<int> requested { -1 };
        std::atomic<int> inUse { 1 };
        int active = 0, fadeTo = -1, fadePos = -1;
        std::array<SlotChan, maxChannels> chan;
    };

    struct OptFilter { detail::SVF filter; bool on = false; void reset() { filter.reset(); } };

    struct ChanState
    {
        std::array<float, ringSize> ring {};
        std::array<std::vector<float>, 2> delay;
        // 0 low shelf (distance), 1 bell (position), 2 high shelf (position/distance air), 3-4 low cut, 5-6 high cut
        std::array<OptFilter, 7> filters;
    };

    //------------------------------------------------------------------ convolution
    static bool slotEmpty (const Slot& s) { return s.banks[(size_t) s.active].empty; }

    float headSum (const Bank& bank, int c, const ChanState& cs) const
    {
        const float* h = bank.head[(size_t) c].data();
        float sum = 0.0f;
        const int newest = blockWrite;   // ring index of the current sample is blockWrite & mask

        for (int k = 0; k < bank.headLength; ++k)
            sum += h[k] * cs.ring[(size_t) ((newest - k) & ringMask)];

        return sum;
    }

    float convolveSample (Slot& slot, int c, ChanState& cs, bool lastChannel)
    {
        auto& tails = slot.chan[(size_t) c];
        const Bank& cur = slot.banks[(size_t) slot.active];
        float y = 0.0f;

        if (! cur.empty)
            y = headSum (cur, c, cs) + tails.tailActive[(size_t) blockPos];

        if (slot.fadePos >= 0)
        {
            const Bank& next = slot.banks[(size_t) slot.fadeTo];
            float yn = 0.0f;

            if (! next.empty)
                yn = headSum (next, c, cs) + tails.tailIncoming[(size_t) blockPos];

            const float f = (float) slot.fadePos / (float) fadeLength;
            y = y + f * (yn - y);

            if (lastChannel && ++slot.fadePos >= fadeLength)
            {
                const int old = slot.active;
                slot.active = slot.fadeTo;
                slot.fadePos = -1;
                for (int cc = 0; cc < maxChannels; ++cc)
                    slot.chan[(size_t) cc].tailActive = slot.chan[(size_t) cc].tailIncoming;   // same size: no allocation
                slot.inUse.store (1 << slot.active);
                (void) old;
            }
        }

        return y;
    }

    /** The tail of the output for the block that starts now, from partitions 1.. and the spectra of the past blocks. */
    void computeTail (Slot& slot, const Bank& bank, int c, std::vector<float>& tail)
    {
        (void) slot;

        if (bank.empty || bank.partitions == 0)
        {
            std::fill (tail.begin(), tail.end(), 0.0f);
            return;
        }

        float accRe[bins] = {}, accIm[bins] = {};
        const float* spec = bank.spec.data() + (size_t) c * (size_t) maxPartitions * binFloats;
        const int ringLen = maxPartitions + 2;
        const auto& hist = fdl[(size_t) c];

        // hist slot (blockIndex - 1 - (p - 1)) = X for partition p
        for (int p = 1; p <= bank.partitions; ++p)
        {
            const int idx = ((blockIndex - p) % ringLen + ringLen) % ringLen;
            const float* x = hist.data() + (size_t) idx * binFloats;
            const float* h = spec + (size_t) (p - 1) * binFloats;

            for (int k = 0; k < bins; ++k)
            {
                const float xr = x[2 * k], xi = x[2 * k + 1], hr = h[2 * k], hi = h[2 * k + 1];
                accRe[k] += xr * hr - xi * hi;
                accIm[k] += xr * hi + xi * hr;
            }
        }

        float re[fftSize], im[fftSize];
        for (int k = 0; k < bins; ++k) { re[k] = accRe[k]; im[k] = accIm[k]; }
        for (int k = bins; k < fftSize; ++k) { re[k] = accRe[fftSize - k]; im[k] = -accIm[fftSize - k]; }
        inverse (re, im);

        for (int i = 0; i < B; ++i)
            tail[(size_t) i] = re[B + i];
    }

    void endOfBlock (int numActive)
    {
        // Spectrum of the last 2B input samples (this block and the one before), per channel.
        for (int c = 0; c < numActive; ++c)
        {
            float re[fftSize], im[fftSize] = {};
            const auto& cs = chan[(size_t) c];

            for (int i = 0; i < fftSize; ++i)
                re[i] = cs.ring[(size_t) ((blockWrite - fftSize + i) & ringMask)];

            fft (re, im);
            const int ringLen = maxPartitions + 2;
            float* x = fdl[(size_t) c].data() + (size_t) (blockIndex % ringLen) * binFloats;
            for (int k = 0; k < bins; ++k) { x[2 * k] = re[k]; x[2 * k + 1] = im[k]; }
        }

        ++blockIndex;

        for (auto& slot : slots)
            for (int c = 0; c < numActive; ++c)
            {
                computeTail (slot, slot.banks[(size_t) slot.active], c, slot.chan[(size_t) c].tailActive);

                if (slot.fadePos >= 0)
                    computeTail (slot, slot.banks[(size_t) slot.fadeTo], c, slot.chan[(size_t) c].tailIncoming);
            }
    }

    //------------------------------------------------------------------ FFT (128 point, radix 2)
    void twiddleSetup()
    {
        for (int i = 0; i < fftSize / 2; ++i)
        {
            twRe[(size_t) i] = (float) std::cos (-twoPi * i / fftSize);
            twIm[(size_t) i] = (float) std::sin (-twoPi * i / fftSize);
        }
    }

    void fft (float* re, float* im) const
    {
        for (int i = 1, j = 0; i < fftSize; ++i)
        {
            int bit = fftSize >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }

        for (int len = 2; len <= fftSize; len <<= 1)
        {
            const int half = len >> 1, step = fftSize / len;

            for (int i = 0; i < fftSize; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = twRe[(size_t) (k * step)], wi = twIm[(size_t) (k * step)];
                    const int a = i + k, b = i + k + half;
                    const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr;  im[b] = im[a] - ti;
                    re[a] += tr;         im[a] += ti;
                }
        }
    }

    void inverse (float* re, float* im) const
    {
        for (int i = 0; i < fftSize; ++i) im[i] = -im[i];
        fft (re, im);
        const float scale = 1.0f / (float) fftSize;
        for (int i = 0; i < fftSize; ++i) { re[i] *= scale; im[i] = -im[i] * scale; }
    }

    //------------------------------------------------------------------ tone and alignment
    float alignedRead (std::vector<float>& line, float x, float delaySamples) const
    {
        const int size = (int) line.size();
        line[(size_t) delayPos] = x;

        if (delaySamples < 1.0e-4f)
            return x;

        const float pos = (float) delayPos - delaySamples;
        const float fl = std::floor (pos);
        const float f = pos - fl;
        const int i = (int) fl;
        auto at = [&] (int k) { return line[(size_t) (((k % size) + size) % size)]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    void updateFilters (float pos, float dist, float lowCut, float highCut)
    {
        // pos, dist in -1 .. 1.  pos < 0 is toward the cone centre (brighter), > 0 toward the edge (darker).
        const float bellDb  = pos < 0.0f ? -pos * 5.0f : -pos * 8.0f;
        const float airDb   = pos < 0.0f ? -pos * 2.0f : -pos * 3.0f;
        const float proxDb  = dist < 0.0f ? -dist * 4.0f : -dist * 4.0f;
        const float farDb   = dist > 0.0f ? -dist * 3.0f : 0.0f;

        for (auto& cs : chan)
        {
            setFilter (cs.filters[0], detail::SVF::LowShelf,  250.0f,  0.7071f, proxDb);
            setFilter (cs.filters[1], detail::SVF::Bell,      3500.0f, 0.8f,    bellDb);
            setFilter (cs.filters[2], detail::SVF::HighShelf, 6500.0f, 0.7071f, airDb + farDb);
            setCut (cs.filters[3], detail::SVF::Highpass, lowCut);
            setCut (cs.filters[4], detail::SVF::Highpass, lowCut);
            setCut (cs.filters[5], detail::SVF::Lowpass,  highCut);
            setCut (cs.filters[6], detail::SVF::Lowpass,  highCut);
        }
    }

    void setFilter (OptFilter& f, detail::SVF::Shape shape, float hz, float q, float db)
    {
        const bool needed = std::abs (db) > 1.0e-4f;

        if (needed && ! f.on) { f.filter.setup (shape, rate, hz, q, db); f.filter.reset(); }
        else if (needed)      f.filter.set (hz, q, db);

        f.on = needed;
    }

    void setCut (OptFilter& f, detail::SVF::Shape shape, float hz)
    {
        const bool needed = hz > 0.0f;

        if (needed && ! f.on) { f.filter.setup (shape, rate, hz, 0.7071f); f.filter.reset(); }
        else if (needed)      f.filter.set (hz, 0.7071f);

        f.on = needed;
    }

    //------------------------------------------------------------------ state
    double rate = 44100.0;
    int channels = 2, maxPartitions = 0, fadeLength = 2048;
    bool prepared = false;
    unsigned counter = 0;
    int blockPos = 0, blockIndex = 0, delayPos = 0, blockWrite = 0;
    CabSimParams params;
    std::array<Slot, 2> slots;
    std::array<ChanState, maxChannels> chan;
    std::array<std::vector<float>, maxChannels> fdl;
    std::vector<float> alignDelay;
    std::array<float, fftSize / 2> twRe {}, twIm {};
    Smoothed levelGain, blendA, blendB, alignMs, positionAmt, distanceAmt, lowCutHz, highCutHz;
    std::mutex writerMutex;
};
}
