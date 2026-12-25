/* Compressor -- pre-amp. A guitar "sustain" compressor. STUB: passes audio through; replace the bodies. */
#pragma once
#include "Fx.h"

namespace amp::fx
{
struct CompressorParams
{
    float sustain = 0.5f;   // 0 = barely compressing, 1 = heavy squash (sets threshold/ratio together)
    float level   = 0.5f;   // output makeup; 0.5 = about unity at the default sustain, 0 = -inf..., 1 = +12 dB
    float attack  = 0.5f;   // 0 = fast (~1 ms) ... 1 = slow (~30 ms) so the pick transient comes through
    float blend   = 1.0f;   // dry/wet: 1 = fully compressed, 0 = dry (parallel compression in between)
};

class Compressor
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels) { (void) sampleRate; (void) maxBlock; (void) numChannels; }
    void reset() {}
    void setParams (const CompressorParams& p) { params = p; }
    void process (float* const* channels, int numChannels, int numSamples) { (void) channels; (void) numChannels; (void) numSamples; }
    int getLatencySamples() const { return 0; }

private:
    CompressorParams params;
};
}
