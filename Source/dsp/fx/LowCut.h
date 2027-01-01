/* LowCut -- a highpass with a knob (round 34, in front of the reverb so the tail stays clear of mud; round 37, on the chorus's effect). 0 is exactly no filter. */
#pragma once
#include "../AmpDSP.h"
#include <algorithm>
#include <cmath>

namespace amp::fx
{
/** Low cut knob (0..10) to Hz: 0 is off; 1 is 64 Hz and each step up is 1.27 times the last, 564 Hz at 10. */
inline float reverbLowCutHz (float knob)
{
    const float k = std::max (0.0f, std::min (10.0f, knob));
    return k < 0.05f ? 0.0f : 50.0f * std::pow (2.0f, 0.35f * k);
}

class ReverbLowCut
{
public:
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        filter.setup (detail::SVF::Highpass, rate, 20.0f, 0.7071f);
        reset();
    }

    void reset()
    {
        filter.reset();
        hz = 20.0f;
        filter.set (hz, 0.7071f);
        primed = false;
    }

    /** Call once a block. The cutoff glides (in pitch) so turning the knob does not click; at 0 it glides down to 20 Hz and then steps out of the signal path. */
    void setKnob (float knob)
    {
        target = reverbLowCutHz (knob);
        const float aim = target > 0.0f ? target : 20.0f;

        if (! primed)   // the first block after a reset starts where the knob is, it does not glide up from 20 Hz
        {
            primed = true;
            hz = aim;
            filter.set (hz, 0.7071f);
        }
        else if (aim != hz)
        {
            hz = std::exp (std::log (hz) + 0.25f * (std::log (aim) - std::log (hz)));

            if (std::fabs (std::log (hz / aim)) < 0.01f)
                hz = aim;

            filter.set (hz, 0.7071f);
        }
    }

    /** True while the filter is in the signal path (so the caller can skip the pass when the knob is at 0). */
    bool active() const { return target > 0.0f || hz > 20.5f; }

    /** One sample (for a caller that works a sample at a time). Only call it while active(). */
    float processSample (float x) { return filter.process (x); }

    /** In place. When not active() nothing touches the samples. */
    void process (float* x, int n)
    {
        for (int i = 0; i < n; ++i)
            x[i] = filter.process (x[i]);
    }

private:
    detail::SVF filter;
    double rate = 48000.0;
    float hz = 20.0f, target = 0.0f;
    bool primed = false;
};
}
