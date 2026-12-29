#pragma once
#include "Geometry.h"
#include "Hands.h"
#include <vector>
#include <optional>
#include <array>

namespace tab
{
// How the picture of one frame sits on the marked reference picture: x' = a0 x + a1 y + a2, y' = a3 x + a4 y + a5 (pixels).
struct Affine { std::array<double, 6> a; };

struct HeardNote { double start, end; int midi; bool hidden = false; bool bend = false; };
struct PlacedNote
{
    int string = 0, fret = 0;                  // string 0 = low E .. 5 = high e
    bool decided = false;                      // the camera (or the pitch alone) settles it
    int finger = -1; bool fingerSure = false;  // 0 open, 1 index .. 4 pinky, -1 unknown
    double score = 0, margin = 0, fingerDist = -1;
};

// Chooses, for every heard note, the string and fret the camera supports (vt/fusion.py, ported). The sound alone gives pitch and time.
class Fuser
{
public:
    Fuser (const Calib& calib, const std::vector<std::vector<HandPoints>>& hands, const std::vector<std::optional<Affine>>& reg,
           double fps, int width, int height, double lag = 0.05);
    std::vector<PlacedNote> run (const std::vector<HeardNote>& notes) const;
    // How many frets the fretting hand travelled along the neck between two times; empty when it was not seen at one of them.
    std::optional<double> handMoved (double t0, double t1) const;
private:
    struct Tip { double fret, str; };
    std::optional<std::array<Tip, 4>> fingertips (int frame) const;
    std::optional<std::array<Tip, 4>> state (double t) const;
    PlacedNote finger (int i, int k, double t0, double t1, bool bend) const;
    Calib c; const std::vector<std::vector<HandPoints>>& hands; const std::vector<std::optional<Affine>>& reg; double fps, lag; int W, H;
};
}
