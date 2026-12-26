/* EqMeter -- a level meter for each of the ten EQ bands. STUB: reports silence; replace the bodies, keep the interface.

   The processor feeds it the signal that reaches the EQ (a copy, not in place: it never changes the audio) and the
   EQ page reads ten levels about 30 times a second.

   Rules: push() is called on the audio thread (no allocation, no locks). take() is called on the message thread and
   must be safe to call while push() runs (use atomics). Bands are the Eq10 centres (eqCentreHz); a band's level is
   the peak amplitude (linear, 0..1+) of the signal in a band about an octave wide around that centre since the last
   take(). The UI turns that into dB and does its own smoothing and fall-off, so report honest peaks. */
#pragma once
#include "Eq10.h"
#include <atomic>

namespace amp::fx
{
class EqMeter
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) sampleRate; (void) maxBlock; (void) numChannels;
        reset();
    }

    void reset()
    {
        for (auto& p : peak) p.store (0.0f);
    }

    /** Audio thread. `channels` are read only. */
    void push (const float* const* channels, int numChannels, int numSamples)
    {
        (void) channels; (void) numChannels; (void) numSamples;
    }

    /** Message thread. Writes the ten peaks since the last call and starts them again from zero. */
    void take (float (&out)[eqBands])
    {
        for (int b = 0; b < eqBands; ++b)
            out[b] = peak[(size_t) b].exchange (0.0f);
    }

private:
    std::atomic<float> peak[eqBands] {};
};
}
