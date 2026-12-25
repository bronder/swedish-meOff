/* Boost -- pre-amp clean boost with a tilt tone. STUB: passes audio through; replace the bodies. */
#pragma once
#include "Fx.h"

namespace amp::fx
{
struct BoostParams
{
    float level = 0.25f;   // 0 = 0 dB, 1 = +20 dB (linear in dB)
    float tone  = 0.5f;    // 0.5 = flat; below = darker, above = brighter (a tilt, keeps level about even)
};

class Boost
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels) { (void) sampleRate; (void) maxBlock; (void) numChannels; }
    void reset() {}
    void setParams (const BoostParams& p) { params = p; }
    void process (float* const* channels, int numChannels, int numSamples) { (void) channels; (void) numChannels; (void) numSamples; }
    int getLatencySamples() const { return 0; }

private:
    BoostParams params;
};
}
