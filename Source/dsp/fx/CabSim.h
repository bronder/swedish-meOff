/* CabSim -- the cabinet section: two impulse-response slots, blend, time alignment, mic position and distance,
   low and high cuts. STUB: passes audio through; replace the bodies.

   Ownership: the processing is the DSP thread's. The UI thread owns the cab page, loading IR files from disk and
   the wiring. Until this lands, the app keeps using its existing single-IR convolution for the cabinet, so the
   sound approved so far does not move. When it lands, the UI thread switches over and checks that the NEUTRAL
   settings below sound the same as today.

   NEUTRAL settings (the defaults) must give: IR 1 alone at unity level, nothing else changed, no extra latency
   beyond the IR's own. */
#pragma once
#include "Fx.h"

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

class CabSim
{
public:
    /** numChannels is 2. Slot 0 and 1 start empty: slot 0 empty means the built-in default cabinet should be
        given by the UI thread through setImpulse; an empty slot 1 contributes nothing. */
    void prepare (double sampleRate, int maxBlock, int numChannels) { (void) sampleRate; (void) maxBlock; (void) numChannels; }
    void reset() {}
    void setParams (const CabSimParams& p) { params = p; }

    /** Called on a NON-audio thread, at any time, to load or replace the impulse response in a slot (0 or 1).
        The data is already resampled to the prepare() rate, trimmed and normalised by the caller; 1 or 2 channels;
        a mono IR is used for both sides. Swap it in without clicks (crossfade). numSamples == 0 clears the slot. */
    void setImpulse (int slot, const float* const* channels, int numChannels, int numSamples)
    { (void) slot; (void) channels; (void) numChannels; (void) numSamples; }

    void process (float* const* channels, int numChannels, int numSamples) { (void) channels; (void) numChannels; (void) numSamples; }
    int getLatencySamples() const { return 0; }

private:
    CabSimParams params;
};
}
