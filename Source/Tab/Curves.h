#pragma once
#include <vector>
#include <cmath>
#include <limits>

namespace tab
{
constexpr int kCurveRate = 22050;
constexpr int kCurveHop = kCurveRate / 100;            // a pitch value every 10 ms
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// Pitch as a float MIDI number every 10 ms, NaN where there is no clear pitch. Port of librosa.pyin
// (fmin 70, fmax 1400, frame 2048, hop 220), which is what the prototype uses.
std::vector<double> pitchCurve (const std::vector<float>& x22k);
// Loudness in dB every 5 ms (20 ms RMS window).
std::vector<double> envCurve (const std::vector<float>& x22k);
// Pick-attack strength: positive spectral change in 400..4000 Hz, every 5 ms; times start at the second STFT frame.
struct AttackCurve { std::vector<double> t, flux; };
AttackCurve attackCurve (const std::vector<float>& x22k);
// scipy.signal.find_peaks with distance and prominence (what the prototype asks of it). Indices of peaks.
std::vector<int> findPeaks (const std::vector<double>& x, double prominence, int distance, double height = -1e300);   // height: peaks lower than this are dropped first
double percentile (std::vector<double> v, double q);
}
