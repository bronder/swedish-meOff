#pragma once
#include <vector>
#include <cstddef>

// Tab engine: plain C++17, no JUCE, so it builds into the app and into the stand-alone checks.
namespace tab
{
// Band-limited rational resampler (Kaiser-windowed sinc, polyphase). Used to bring a take's guitar track to 22.05 kHz.
std::vector<float> resample (const float* x, size_t n, int rateIn, int rateOut);
}
