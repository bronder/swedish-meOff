/* Eq10 -- ten-band graphic equaliser, post-amp by default (the user may drag it anywhere in the chain).
   STUB: passes audio through; replace the bodies. */
#pragma once
#include "Fx.h"

namespace amp::fx
{
inline constexpr int eqBands = 10;
inline constexpr float eqCentreHz[eqBands] = { 31.25f, 62.5f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f };
inline constexpr float eqRangeDb = 12.0f;   // a slider at 0 is -12 dB, at 1 is +12 dB

struct Eq10Params
{
    float band[eqBands] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };   // 0.5 = 0 dB (flat)
    float level = 0.5f;                                                                       // output trim; 0.5 = 0 dB, 0 = -12 dB, 1 = +12 dB
};

class Eq10
{
public:
    /** Works on 1 or 2 channels (it may sit before the amp if the user drags it there). Keep the all-flat setting
        bit-transparent or very nearly so (no audible colouration, no added latency). */
    void prepare (double sampleRate, int maxBlock, int numChannels) { (void) sampleRate; (void) maxBlock; (void) numChannels; }
    void reset() {}
    void setParams (const Eq10Params& p) { params = p; }
    void process (float* const* channels, int numChannels, int numSamples) { (void) channels; (void) numChannels; (void) numSamples; }
    int getLatencySamples() const { return 0; }

private:
    Eq10Params params;
};
}
