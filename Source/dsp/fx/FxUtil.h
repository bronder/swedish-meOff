/* FxUtil.h -- small helpers shared by the effect blocks. Plain C++17. */
#pragma once
#include "Fx.h"
#include "../AmpDSP.h"

namespace amp::fx
{
/** One-pole parameter smoother, a few tens of milliseconds. Snaps to the target when close, so a settled
    control is exactly the target and the "neutral" paths can be bit-exact. */
class Smoothed
{
public:
    void setup (double sampleRate, double seconds = 0.02) { coeff = (float) (1.0 - std::exp (-1.0 / (sampleRate * seconds))); }
    void setTarget (float v) { target = v; }
    void snap (float v)      { target = current = v; }
    float getTarget() const  { return target; }
    bool  settled()   const  { return current == target; }
    float peek()      const  { return current; }

    float next()
    {
        current += coeff * (target - current);

        if (std::abs (target - current) < 1.0e-6f * (1.0f + std::abs (target)))
            current = target;

        return current;
    }

private:
    float current = 0.0f, target = 0.0f, coeff = 1.0f;
};

inline float clamp01 (float v) { return std::min (1.0f, std::max (0.0f, v)); }
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
}
