/* Delay -- post-amp echo. STUB: passes audio through; replace the bodies. */
#pragma once
#include "Fx.h"

namespace amp::fx
{
struct DelayParams
{
    float time     = 0.35f;   // 0 = 40 ms ... 1 = 1000 ms, exponential (so 0.35 is about 190 ms)
    float feedback = 0.3f;    // 0 = one repeat; 1 = just short of runaway (cap the gain below 1)
    float mix      = 0.3f;    // wet level beside the dry sound; 0 = no repeats at all
    float tone     = 0.6f;    // darkness of the repeats: 0 = very dark (~1.5 kHz lowpass) ... 1 = bright (~12 kHz)
};

class Delay
{
public:
    /** numChannels is 2. With two channels the repeats may alternate sides (ping-pong) or stay centred; your call. */
    void prepare (double sampleRate, int maxBlock, int numChannels) { (void) sampleRate; (void) maxBlock; (void) numChannels; }
    void reset() {}
    void setParams (const DelayParams& p) { params = p; }
    void process (float* const* channels, int numChannels, int numSamples) { (void) channels; (void) numChannels; (void) numSamples; }
    int getLatencySamples() const { return 0; }

private:
    DelayParams params;
};
}
