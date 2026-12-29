#pragma once
#include <vector>
#include <string>
#include <memory>
#include <array>
#include <cstdint>

namespace tab
{
// 21 hand points (MediaPipe order: 0 wrist, 4 thumb tip, 8 index tip, ...) as fractions of the picture width and height.
struct HandPoints { std::array<float, 21> x, y; };

// The two MediaPipe hand models (Apache-2.0, converted to ONNX once) run through ONNX Runtime, plus the box-and-angle steps of
// MediaPipe's hand landmarker, ported: find palms in the picture, cut out a turned square around each hand, read 21 points,
// and follow each hand from its own points on the next frame (looking for a new palm only while fewer than two hands are held).
class HandFinder
{
public:
    HandFinder (const std::string& detectorOnnx, const std::string& landmarksOnnx, int maxHands = 2, float minDetection = 0.3f, float minPresence = 0.3f);
    ~HandFinder();
    // One video frame, 8-bit RGB, rows `stride` bytes apart. Call in order for the frames of one clip; reset() between clips.
    std::vector<HandPoints> next (const uint8_t* rgb, int width, int height, int stride);
    void reset();
    void setFrameRate (double fps);          // the look-again search runs for 3 seconds after a hand was last seen
private:
    struct Impl; std::unique_ptr<Impl> impl;
};
}
