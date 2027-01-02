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
#include "RoomConvolver.h"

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

    Convolution. Each slot is a stereo-capable impulse response: the first 256 taps run directly and the rest through
    RoomConvolver.h's time-sliced partitioned FFT (pieces of 256, then of 2048 for the long tail), so the cabinet adds
    NO latency of its own beyond the IR's, and every block costs about the same. IRs are cut at 1 second (more than any
    guitar cabinet needs); a longer one is truncated. A mono IR drives both sides. Nothing is allocated in process():
    setImpulse() builds the new IR's spectra on the calling thread and hands them over atomically, and the audio
    thread first runs the last 2048 input samples through the new one (so it starts with its past input, as the
    old one did) and then crossfades to it over about 43 ms (2048 samples at 48 kHz), so swapping IRs while playing
    does not click.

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

    ~CabSim()
    {
        for (auto& slot : slots)
            delete slot.pending.exchange (nullptr);
    }

    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        rate = sampleRate;
        channels = std::min (numChannels, maxChannels);
        maxBlockSize = std::max (1, maxBlock);
        fadeLength = 2048;

        for (auto& slot : slots)
        {
            delete slot.pending.exchange (nullptr);
            slot.convolver.setNow (roomconv::makeEmptyEngine());   // nothing loaded yet: a new one fades in from silence, as it always did
            slot.convolver.prepare (maxBlockSize, fadeLength);

            for (auto& b : slot.out)
                b.assign ((size_t) maxBlockSize, 0.0f);
        }

        for (auto& h : history) h.assign ((size_t) historyLength, 0.0f);
        for (auto& h : historyLinear) h.assign ((size_t) historyLength, 0.0f);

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
            for (auto& d : c.delay) std::fill (d.begin(), d.end(), 0.0f);
            for (auto& f : c.filters) f.reset();
        }
        for (auto& slot : slots) slot.convolver.reset();
        for (auto& h : history) std::fill (h.begin(), h.end(), 0.0f);
        historyPos = 0;  delayPos = 0;
        for (auto* sm : { &levelGain, &blendA, &blendB, &alignMs, &positionAmt, &distanceAmt, &lowCutHz, &highCutHz })
            sm->snap (sm->getTarget());
        counter = 0;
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
        const int length = std::min (numSamples, (int) (rate * maxIrSeconds));
        std::unique_ptr<roomconv::Engine> engine;

        if (length <= 0 || numChannels <= 0)
            engine = roomconv::makeEmptyEngine();
        else
            engine = roomconv::makeZeroLatencyEngine (channelData[0], channelData[std::min (1, numChannels - 1)], (size_t) length);

        delete slot.pending.exchange (engine.release());   // an unconsumed earlier request is simply superseded

        while (auto old = slot.convolver.takeRetired())    // responses the audio thread has finished with are freed here
            old.reset();
    }

    void process (float* const* ch, int numChannels, int numSamples)
    {
        if (! prepared)
            return;

        const int n = std::min (numChannels, channels);

        // Hand-overs from setImpulse(): warm the new one with the recent input, then fade to it.
        for (auto& slot : slots)
            if (auto* e = slot.pending.exchange (nullptr))
            {
                std::unique_ptr<roomconv::Engine> engine (e);

                if (slot.convolver.hasEngine() && ! e->isEmpty())
                {
                    const float* past[2] = { nullptr, nullptr };

                    for (int c = 0; c < n; ++c)
                        past[c] = linearHistory (c);

                    if (n > 0)
                        engine->prime (past, n, historyLength);
                }

                slot.convolver.swapIn (std::move (engine));
            }

        int done = 0;

        while (done < numSamples)
        {
            const int take = std::min (numSamples - done, maxBlockSize);
            float* in[maxChannels] = {};

            for (int c = 0; c < n; ++c)
            {
                in[c] = ch[c] + done;
                auto& h = history[(size_t) c];

                for (int i = 0; i < take; ++i)
                    h[(size_t) ((historyPos + i) % historyLength)] = in[c][i];
            }

            historyPos = (historyPos + take) % historyLength;

            for (auto& slot : slots)
            {
                float* b[maxChannels] = {};

                for (int c = 0; c < n; ++c)
                {
                    b[c] = slot.out[(size_t) c].data();
                    std::copy (in[c], in[c] + take, b[c]);
                }

                if (slot.convolver.hasEngine())
                    slot.convolver.process (b, n, take);
                else
                    for (int c = 0; c < n; ++c)
                        std::fill (b[c], b[c] + take, 0.0f);
            }

            const bool nothingLoaded = slots[0].convolver.silent() && slots[1].convolver.silent();

            for (int i = 0; i < take; ++i)
            {
                const float gA = blendA.next(), gB = blendB.next(), lv = levelGain.next();
                const float al = alignMs.next(), pos = positionAmt.next(), dist = distanceAmt.next();
                const float lc = lowCutHz.next(), hc = highCutHz.next();

                if ((counter++ & 7) == 0)
                    updateFilters (pos, dist, lc, hc);

                const float delayA = al < 0.0f ? -al * (float) rate * 0.001f : 0.0f;   // IR 2 earlier = delay IR 1
                const float delayB = al > 0.0f ?  al * (float) rate * 0.001f : 0.0f;

                for (int c = 0; c < n; ++c)
                {
                    auto& cs = chan[(size_t) c];
                    const float dry = in[c][i];

                    float y0 = slots[0].out[(size_t) c][(size_t) i];
                    float y1 = slots[1].out[(size_t) c][(size_t) i];

                    if (nothingLoaded)
                        { y0 = dry; y1 = 0.0f; }

                    y0 = alignedRead (cs.delay[0], y0, delayA);
                    y1 = alignedRead (cs.delay[1], y1, delayB);

                    float y = nothingLoaded ? y0 : y0 * gA + y1 * gB;

                    for (auto& f : cs.filters)
                        if (f.on) y = f.filter.process (y);

                    in[c][i] = lv == 1.0f ? y : y * lv;
                }

                delayPos = (delayPos + 1) % (int) alignDelay.size();
            }

            done += take;
        }
    }

    int getLatencySamples() const { return 0; }

private:
    static constexpr double maxIrSeconds = 1.0;
    static constexpr int historyLength = 2048;

    struct OptFilter { detail::SVF filter; bool on = false; void reset() { filter.reset(); } };

    struct ChanState
    {
        std::array<std::vector<float>, 2> delay;
        // 0 low shelf (distance), 1 bell (position), 2 high shelf (position/distance air), 3-4 low cut, 5-6 high cut
        std::array<OptFilter, 7> filters;
    };

    struct Slot
    {
        RoomConvolver convolver;
        std::atomic<roomconv::Engine*> pending { nullptr };
        std::array<std::vector<float>, maxChannels> out;
    };

    /** The last historyLength input samples of channel c, oldest first (in a scratch copy: audio thread, no allocation). */
    const float* linearHistory (int c)
    {
        auto& scratch = historyLinear[(size_t) c];
        const auto& h = history[(size_t) c];

        for (int i = 0; i < historyLength; ++i)
            scratch[(size_t) i] = h[(size_t) ((historyPos + i) % historyLength)];

        return scratch.data();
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
    int channels = 2, maxBlockSize = 64, fadeLength = 2048;
    bool prepared = false;
    unsigned counter = 0;
    int delayPos = 0, historyPos = 0;
    CabSimParams params;
    std::array<Slot, 2> slots;
    std::array<ChanState, maxChannels> chan;
    std::array<std::vector<float>, maxChannels> history { std::vector<float> (historyLength, 0.0f), std::vector<float> (historyLength, 0.0f) }, historyLinear { std::vector<float> (historyLength, 0.0f), std::vector<float> (historyLength, 0.0f) };
    std::vector<float> alignDelay;
    Smoothed levelGain, blendA, blendB, alignMs, positionAmt, distanceAmt, lowCutHz, highCutHz;
    std::mutex writerMutex;
};
}
