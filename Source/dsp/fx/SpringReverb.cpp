#include "SpringReverb.h"

#include "../../../vendor/aelapse-spring/processors/springs/Springs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <new>

namespace amp::fx
{
namespace
{
/** What the tank's output is scaled by so that a guitar through it is as loud as it was through the convolution Spring (measured in tests/pedal_check: the wet of a plucked-note signal through the old impulse against the tank). */
constexpr float wetGain = 1.96f;   // +5.8 dB: the tank on its own is that much quieter than the impulse it replaced

float spread (float x) { return (float) std::pow (4.0, 2.0 * (double) (std::min (1.0f, std::max (0.0f, x)) - 0.5f)); }
}

struct SpringReverb::Impl
{
    struct Release { void operator() (processors::Springs* core) const noexcept { if (core != nullptr) { core->free(); delete core; } } };

    std::unique_ptr<processors::Springs, Release> core;
    std::array<std::array<float, frame>, 2> input {}, output {};
    int position = 0;
    double rate = 48000.0;
    float seconds = 0.8f, color = 40.0f, td = 0.05f;

    void apply() noexcept
    {
        if (core)
            core->update (0.62f, (float) std::min (4500.0, rate * 0.35), td, std::max (0.3f, seconds), 0.30f + 0.45f * color * 0.01f, 0.10f, 0.50f, 0.35f, 1.0f, frame);
    }
};

SpringReverb::SpringReverb() : impl (std::make_unique<Impl>()) {}
SpringReverb::~SpringReverb() = default;

float SpringReverb::decaySeconds (float decay01) { return std::min (10.0f, 0.9f * spread (decay01) * 0.9f); }

void SpringReverb::prepare (double sampleRate)
{
    auto& s = *impl;
    s.core.reset();
    s.rate = sampleRate >= 8000.0 && sampleRate <= 192000.0 ? sampleRate : 48000.0;
    s.core.reset (new processors::Springs());
    s.core->prepare ((float) s.rate, frame, [] (void* previous, size_t bytes) -> void*
    {
        auto* p = std::realloc (previous, bytes);

        if (p == nullptr)
            throw std::bad_alloc();

        return p;
    });
    s.apply();
    reset();
}

void SpringReverb::reset()
{
    auto& s = *impl;

    if (s.core)
        s.core->reset();

    s.input = {};
    s.output = {};
    s.position = 0;
}

void SpringReverb::setControls (float decay01, float size01, float tone01)
{
    auto& s = *impl;
    s.seconds = decaySeconds (decay01);
    s.td = 0.05f * spread (size01);                                   // 12.5 ms to 200 ms
    s.color = 80.0f * std::min (1.0f, std::max (0.0f, tone01));
    s.apply();
}

void SpringReverb::process (float* left, float* right, int numSamples)
{
    auto& s = *impl;

    if (! s.core)
        return;

    for (int n = 0; n < numSamples; ++n)
    {
        const auto i = (size_t) s.position;
        const float outL = s.output[0][i] * 0.7f * wetGain, outR = s.output[1][i] * 0.7f * wetGain;
        s.input[0][i] = left[n];
        s.input[1][i] = right[n];
        left[n] = outL;
        right[n] = outR;

        if (++s.position == frame)
        {
            const float* in[] { s.input[0].data(), s.input[1].data() };
            float* out[] { s.output[0].data(), s.output[1].data() };
            s.core->process (in, out, frame);
            s.position = 0;
        }
    }
}
}
