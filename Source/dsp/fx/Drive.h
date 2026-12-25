/* Drive -- pre-amp overdrive pedal, meant to push the amp. STUB: passes audio through; replace the bodies. */
#pragma once
#include "Fx.h"

namespace amp::fx
{
struct DriveParams
{
    float drive = 0.3f;    // 0 = nearly clean, 1 = saturated
    float tone  = 0.5f;    // 0.5 = neutral voicing; below darker, above brighter
    float level = 0.5f;    // 0.5 = unity when drive is at its default; 0 = silent, 1 = +12 dB
};

class Drive
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels) { (void) sampleRate; (void) maxBlock; (void) numChannels; }
    void reset() {}
    void setParams (const DriveParams& p) { params = p; }
    void process (float* const* channels, int numChannels, int numSamples) { (void) channels; (void) numChannels; (void) numSamples; }
    int getLatencySamples() const { return 0; }   // report the oversampler's delay here if you add one

private:
    DriveParams params;
};
}
