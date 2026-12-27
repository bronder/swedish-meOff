// Bends, vibrato, slides, hammer-ons and pull-offs, from the pitch curve and the pick attacks of the clean guitar sound: a port of the prototype's
// technique.py (method v7). Plain C++17.
#pragma once
#include "Notes.h"
#include <functional>
#include <optional>
#include <vector>

namespace tab
{
enum class TechType { Bend, Vibrato, Slide, Hammer, Pull };
struct TechMark
{
    TechType type = TechType::Bend;
    double semis = 0;          // Bend: 0.5, 1, 1.5 ... (whole and half steps); Slide, Hammer, Pull: whole semitones, negative = down
    bool release = false;      // Bend: the string is let back down afterwards
    double riseSeconds = 0;    // Bend: how long the rise took
    int depthCents = 0; double rateHz = 0;     // Vibrato
};
enum class Confidence { None, SoundOnly, Video };       // Video: the picture agreed on what the hand did

struct TechNote
{
    Note note;                    // as heard; note.midi is the pitch the note STARTS from after a bend has been worked out (see midiHeard)
    std::vector<TechMark> tech;
    bool hidden = false;          // a re-found piece of a gesture (not shown as a note of its own)
    bool picked = false;          // the right hand picked it (false: hammered, pulled or slid into)
    int midiHeard = -1;           // for a bent note: the pitch the sound model locked on to, part-way up
    Confidence conf = Confidence::None;
};

// handMoved(t0, t1): frets the fretting hand moved along the neck in that time, empty when unseen (Fuser::handMoved). May be empty (sound only).
using HandMovedFn = std::function<std::optional<double> (double t0, double t1)>;
std::vector<TechNote> analyseTechnique (const Curves& curves, const std::vector<Note>& notes, const HandMovedFn& handMoved);

// Drops marks that cannot be played where the note ended up: a bend or hammer-on on an open string, a slide of nothing or from below the nut,
// a half-step bend that comes straight back (a wobble). Call after the place is known.
std::vector<TechMark> plausibleMarks (const std::vector<TechMark>& marks, int fret);
}
