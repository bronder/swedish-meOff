/*
    SpringReverb.h -- the Spring type of the Reverb pedal: a spring tank (four coupled springs with the dispersive "drip" and a little chaos).

    The DSP is the spring of AELAPSE by smiarx / S-audio (GPL-3.0; https://github.com/smiarx/aelapse), as extracted and adapted by ToneGrid
    (AGPL-3.0; https://github.com/gbenselum/tonegrid-source), kept in vendor/aelapse-spring with every licence and notice it came with.
    This class is the adapter (modelled on ToneGrid's SpringReverbProcessor): it gives the spring the Reverb pedal's knobs, runs it on the
    wet signal in place, and levels it to sit where the convolution reverb it replaced did. Wet only; the pedal mixes it in.

      Decay  the tank's decay time (0.3 s up to several seconds; the old Spring's 0.8 s at the middle)
      Size   the length of the springs, 5 ms to 200 ms (50 ms at the middle)
      Tone   the brightness, 0 to 80 of the tank's 0..100 colour (40 at the middle)

    Audio thread: nothing here allocates after prepare(). The tank works in frames of 32 samples, so the wet is 32 samples (0.7 ms at 48 kHz) late.
*/
#pragma once

#include <memory>

namespace amp::fx
{
class SpringReverb
{
public:
    static constexpr int frame = 32;

    SpringReverb();
    ~SpringReverb();

    void prepare (double sampleRate);
    void reset();

    /** Decay, Size and Tone as the Reverb pedal's knobs give them (0..1). Cheap; may be called every block. */
    void setControls (float decay01, float size01, float tone01);

    /** Wet only, in place. right may be the same pointer as left for a mono wet (both then get the same sound). */
    void process (float* left, float* right, int numSamples);

    /** The decay time (seconds) a Decay knob position (0..1) gives: what the old Spring reached at the same knob. */
    static float decaySeconds (float decay01);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
