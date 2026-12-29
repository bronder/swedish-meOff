#pragma once
#include <vector>
#include <array>

namespace tab
{
// Fretboard geometry from a few marked points (the prototype's vt/geometry.py, ported). Plane coordinates: u along the neck as a
// fraction of the scale length (nut 0, 12th fret 0.5), v across it (0 bass side, 1 treble side); a homography maps plane to picture.
class Calib
{
public:
    // pts in picture pixels: nut bass edge, nut treble edge, 12th-fret bass edge, 12th-fret treble edge, then optionally the low E and
    // high e strings at the 12th fret wire, then (for a fanned-fret neck) one more wire, bass and treble end, numbered fanFret (0 = none).
    Calib (const std::vector<std::array<double, 2>>& pts, double refTime = 0.0, int fanFret = 0);
    std::array<double, 2> toPlane (double x, double y) const;
    std::array<double, 2> toImage (double u, double v) const;
    double fretOf (double u, double v) const;              // continuous fret number of a plane point
    double stringCoord (double v) const { return (v - vE) / (ve - vE) * 5.0; }
    double refTime;
private:
    double uEdge (double fret, int side) const;
    double H[9], Hi[9], vE = 0.10, ve = 0.90, cb = 0, ct = 0;
};
}
