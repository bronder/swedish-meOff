#include "TabEngine.h"
#include "Notes.h"
#include "Tracker.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>

namespace tab
{
std::optional<TabResult> analyse (const EngineModels& m, const float* mono, size_t n, int sr, FrameSource& video, const NeckMarks& neck, const ProgressFn& progress, const std::atomic<bool>* cancel)
{
    auto report = [&] (const char* s, double f) { if (progress) progress (s, std::min (1.0, std::max (0.0, f))); };
    auto stop = [&] { return cancel && cancel->load(); };
    if (neck.pts.size() < 4) throw std::runtime_error ("The neck needs its four corners marked first.");
    const int w = video.width(), h = video.height(); const double fps = video.fps() > 1 ? video.fps() : 30.0;
    if (w <= 0 || h <= 0) throw std::runtime_error ("The video could not be opened.");

    // 1. the notes, from the sound alone (about 5 per cent of the work)
    report ("notes", 0.0);
    std::vector<Note> heard; Curves curves;
    try { BasicPitch model (m.basicPitchOnnx); heard = findNotes (model, mono, n, sr, &curves); }
    catch (const std::exception& e) { throw std::runtime_error (std::string ("The note model could not be run: ") + e.what()); }
    if (stop()) return std::nullopt;
    report ("notes", 0.05);

    Calib calib (neck.pts, neck.refTime, neck.fanFret);
    const int refI = std::max (0, (int) std::nearbyint (neck.refTime * fps));
    const double total = std::max (1, video.frameCountEstimate()), workAll = total + 0.2 * (refI + 1);      // finding hands costs about a fifth of following the neck
    HandFinder finder (m.handDetectorOnnx, m.handLandmarksOnnx); finder.setFrameRate (fps);
    Tracker tracker (calib, w, h);
    std::vector<std::vector<HandPoints>> hands; std::vector<std::optional<Affine>> reg;

    // 2. hands up to the picture the person tapped on; that picture is what the neck is followed against
    if (! video.rewind()) throw std::runtime_error ("The video could not be read.");
    {
        std::vector<uint8_t> refRgb; const uint8_t* rgb = nullptr;
        for (int i = 0; i <= refI; ++i)
        {
            if (stop()) return std::nullopt;
            if (! video.next (rgb)) throw std::runtime_error ("The picture you marked the neck on is past the end of the video.");
            hands.push_back (finder.next (rgb, w, h, w * 3));
            if (i == refI) refRgb.assign (rgb, rgb + (size_t) w * h * 3);
            report ("hands", 0.05 + 0.9 * 0.2 * (i + 1) / workAll);
        }
        tracker.setReference (refRgb.data(), hands[(size_t) refI]);
    }

    // 3. every frame again: reuse the hands already found, find the rest, and follow the neck
    if (! video.rewind()) throw std::runtime_error ("The video could not be read.");
    {
        const uint8_t* rgb = nullptr; int i = 0;
        while (video.next (rgb))
        {
            if (stop()) return std::nullopt;
            if (i > refI) hands.push_back (finder.next (rgb, w, h, w * 3));
            reg.push_back (tracker.next (rgb, hands[(size_t) i]));
            ++i; report ("track", 0.05 + 0.9 * (0.2 * (refI + 1) + i) / workAll);
        }
    }
    if (stop()) return std::nullopt;

    // 4. strings, frets and fingers from where the fingertips were when each note began
    report ("fuse", 0.96);
    Fuser fuser (calib, hands, reg, fps, w, h);
    const auto tn = analyseTechnique (curves, heard, [&] (double t0, double t1) { return fuser.handMoved (t0, t1); });     // bends, vibrato, slides, hammer-ons, pull-offs
    std::vector<HeardNote> hn;
    for (auto& k : tn) { HeardNote x; x.start = k.note.start; x.end = k.note.end; x.midi = k.note.midi; x.hidden = k.hidden; for (auto& t : k.tech) x.bend = x.bend || t.type == TechType::Bend; hn.push_back (x); }
    const auto placed = fuser.run (hn);

    TabResult r; r.fps = fps; r.width = w; r.height = h; r.frames = (int) reg.size();
    for (auto& a : reg) r.framesTracked += a.has_value();
    for (size_t k = 0; k < tn.size(); ++k)
    {
        TabNote t; t.start = tn[k].note.start; t.end = tn[k].note.end; t.midi = tn[k].note.midi; t.strength = tn[k].note.strength;
        const auto& p = placed[k]; t.string = p.string; t.fret = p.fret; t.decided = p.decided; t.finger = p.finger; t.fingerSure = p.fingerSure; t.score = p.score; t.margin = p.margin;
        t.fromCamera = p.score != 0 || p.margin != 0; t.hidden = tn[k].hidden; t.picked = tn[k].picked; t.midiHeard = tn[k].midiHeard; t.tech = plausibleMarks (tn[k].tech, p.fret);
        r.notes.push_back (t);
    }
    report ("done", 1.0);
    return r;
}

std::string toJson (const TabResult& r)
{
    std::ostringstream o; o.precision (6);
    o << "{\"format\":" << r.format << ",\"fps\":" << r.fps << ",\"width\":" << r.width << ",\"height\":" << r.height << ",\"frames\":" << r.frames << ",\"framesTracked\":" << r.framesTracked << ",\"notes\":[";
    for (size_t i = 0; i < r.notes.size(); ++i)
    {
        const auto& t = r.notes[i];
        o << (i ? "," : "") << "{\"start\":" << t.start << ",\"end\":" << t.end << ",\"midi\":" << t.midi << ",\"string\":" << t.string << ",\"fret\":" << t.fret
          << ",\"decided\":" << (t.decided ? "true" : "false") << ",\"finger\":" << t.finger << ",\"fingerSure\":" << (t.fingerSure ? "true" : "false")
          << ",\"strength\":" << t.strength << ",\"score\":" << t.score << ",\"margin\":" << t.margin << ",\"fromCamera\":" << (t.fromCamera ? "true" : "false") << ",\"hidden\":" << (t.hidden ? "true" : "false") << ",\"picked\":" << (t.picked ? "true" : "false") << ",\"midiHeard\":" << t.midiHeard << ",\"tech\":[";
        for (size_t q = 0; q < t.tech.size(); ++q)
        {
            const auto& m = t.tech[q]; static const char* names[] = { "bend", "vibrato", "slide", "hammer", "pull" };
            o << (q ? "," : "") << "{\"type\":\"" << names[(int) m.type] << "\"";
            if (m.type == TechType::Vibrato) o << ",\"depthCents\":" << m.depthCents << ",\"rateHz\":" << m.rateHz;
            else { o << ",\"semis\":" << m.semis; if (m.type == TechType::Bend) o << ",\"release\":" << (m.release ? "true" : "false") << ",\"riseSeconds\":" << m.riseSeconds; }
            o << "}";
        }
        o << "]}";
    }
    o << "]}"; return o.str();
}
}
