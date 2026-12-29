#pragma once
#include "Geometry.h"
#include "Hands.h"
#include "Fusion.h"
#include <vector>
#include <optional>
#include <cstdint>
#include <memory>

namespace tab
{
// Follows the guitar from frame to frame (the prototype's vt/register.py): features near the neck, not on the hands, are matched to the
// marked reference frame and a turn, scale and shift is fitted. Uses OpenCV's ORB, matcher and RANSAC, built small (core, imgproc, features, geometry).
class Tracker
{
public:
    Tracker (const Calib& calib, int width, int height);
    ~Tracker();
    // The reference frame (the frame at the calibration's reference time) and the hands seen in it. rgb is width*height*3.
    void setReference (const uint8_t* rgb, const std::vector<HandPoints>& hands);
    // The next frame in order; hands are the ones found in that frame. Returns the fitted placement, or nothing if the guitar was not found.
    std::optional<Affine> next (const uint8_t* rgb, const std::vector<HandPoints>& hands, int* inliers = nullptr);
private:
    struct Impl; std::unique_ptr<Impl> impl;
};
}
