// The tab engine as one call: a take's clean guitar sound plus its video in, a tab out (string, fret and finger for every note).
// Plain C++17. No JUCE in here, so it can run on any thread and is checked on its own (tests/tab). See docs/tab-engine-interface.md.
#pragma once
#include "Fusion.h"
#include "Technique.h"
#include <atomic>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace tab
{
// Where the video comes from. The app gives it a decoder; on Windows VideoReaderMF.h has one.
struct FrameSource
{
    virtual ~FrameSource() = default;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual double fps() const = 0;
    virtual int frameCountEstimate() const = 0;                    // for the progress bar only; any rough number will do, 0 if unknown
    virtual bool rewind() = 0;                                     // back to the first frame
    virtual bool next (const uint8_t*& rgb) = 0;                   // next frame as 8-bit RGB, 3 bytes a pixel, rows packed (width * 3); valid until the next call; false at the end
};

struct EngineModels { std::string basicPitchOnnx, handDetectorOnnx, handLandmarksOnnx; };    // the three files in Source/Tab/models

// What the person tapped on one still of the video. Picture pixels of the video frame (not of the screen), in this order:
//   0 nut, bass edge   1 nut, treble edge   2 12th fret, bass edge   3 12th fret, treble edge        (the four taps; enough for a normal neck)
//   4 low E string where it crosses the 12th fret   5 high e string there                              (optional, makes string positions exact)
//   6 and 7: the bass and treble edge at fret `fanFret`                                                (optional, for a fanned-fret guitar)
struct NeckMarks { std::vector<std::array<double, 2>> pts; double refTime = 0.0; int fanFret = 0; };     // refTime: the time in the video of the still that was tapped

struct TabNote
{
    double start = 0, end = 0; int midi = 0; double strength = 0;
    int string = 0, fret = 0;            // string 0 = low E .. 5 = high e; fret 0 = open
    bool decided = false;                // false: draw it as uncertain (dashed, with a ?)
    int finger = -1; bool fingerSure = false;   // 0 open, 1 index .. 4 little finger, -1 not known
    double score = 0, margin = 0;
    bool hidden = false;                 // a piece of another note's gesture (a bend's higher part, a ringing repeat): keep in the list, do not draw as a note
    bool picked = true;                  // false: sounded by the fretting hand alone (hammer-on, pull-off, slide)
    std::vector<TechMark> tech;          // bends, vibrato, slides, hammer-ons, pull-offs; see Technique.h. Already cleaned of marks that cannot be played at this fret
    int midiHeard = -1;                  // for a bent note: the pitch the sound model first locked on to (midi above is the pitch the bend started from)
    bool fromCamera = false;             // false: the hand was not on the neck, the place is a guess from the pitch alone
};

struct TabResult
{
    int format = 1;
    double fps = 0; int width = 0, height = 0;
    int frames = 0, framesTracked = 0;   // frames read; frames where the neck was found again
    std::vector<TabNote> notes;
};

// Called from the working thread. stage: "notes", "hands", "track", "fuse", "done". fraction 0..1 over the whole job.
using ProgressFn = std::function<void (const char* stage, double fraction)>;

// Blocks until done (a few minutes for a minute of 1080p video; run it on its own thread, one at a time). Returns nothing when `cancel`
// became true (checked every frame). Throws std::runtime_error with a sentence for the person when something is wrong (a model file or the video cannot be opened).
std::optional<TabResult> analyse (const EngineModels& models, const float* mono, size_t numSamples, int sampleRate, FrameSource& video, const NeckMarks& neck,
                                  const ProgressFn& progress = {}, const std::atomic<bool>* cancel = nullptr);

// The result as JSON text (the format is described in docs/tab-engine-interface.md).
std::string toJson (const TabResult& r);
}
