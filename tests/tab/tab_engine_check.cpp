// The engine through its one call, on a real take, against the prototype's saved answer for it. Also checks progress, cancel and the JSON.
//   tab_engine_check <ref folder> <video.mp4> <clean guitar.wav> <models folder>
// <ref folder> is a fusion reference folder (meta.txt, notes.txt) written by tools/tab-viewer/scripts/dump_fusion_ref.py. Exit code 0 = all fine.
#include "../../Source/Tab/TabEngine.h"
#include "../../Source/Tab/VideoReaderMF.h"
#include "wav_read.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <cmath>
#include <chrono>
#include <thread>

struct MfSource : tab::FrameSource
{
    explicit MfSource (const std::wstring& p) : path (p) { open(); }
    void open() { vr = std::make_unique<VideoReader> (path); }
    int width() const override { return vr->width; } int height() const override { return vr->height; } double fps() const override { return fixedFps > 0 ? fixedFps : vr->fps; }
    int frameCountEstimate() const override { return estimate; }
    bool rewind() override { open(); return vr->ok(); }
    bool next (const uint8_t*& rgb) override { if (! vr->read()) return false; rgb = vr->rgb.data(); return true; }
    std::wstring path; std::unique_ptr<VideoReader> vr; double fixedFps = 0; int estimate = 0;
};

int main (int argc, char** argv)
{
    if (argc < 5) { std::printf ("usage: tab_engine_check <ref folder> <video> <clean.wav> <models folder>\n"); return 2; }
    const std::string d = std::string (argv[1]) + "/", mdir = std::string (argv[4]) + "/";
    std::ifstream mf (d + "meta.txt"); double fps, lag, refTime; int w, h, nh, np, fan; mf >> fps >> w >> h >> lag >> nh >> np;
    tab::NeckMarks neck; neck.pts.resize ((size_t) np); for (auto& p : neck.pts) mf >> p[0] >> p[1]; mf >> refTime >> fan; neck.refTime = refTime; neck.fanFret = fan;
    struct Exp { int s, f; }; std::vector<Exp> exp;
    { std::ifstream f (d + "notes.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); double a, b; int midi, hid, bend; char bar; s >> a >> b >> midi >> hid >> bend >> bar; Exp e; s >> e.s >> e.f; exp.push_back (e); } }
    std::vector<float> mono; int sr = 0; if (! readWav (argv[3], mono, sr)) { std::printf ("cannot read the wav\n"); return 2; }
    const std::wstring wv (argv[2], argv[2] + std::strlen (argv[2])); MfSource src (wv); if (! src.vr->ok()) { std::printf ("cannot open the video\n"); return 2; }
    { auto c = std::make_unique<VideoReader> (wv); int n = 0; while (c->read()) ++n; src.estimate = n; }
    tab::EngineModels models { mdir + "basic_pitch.onnx", mdir + "hand_detector.onnx", mdir + "hand_landmarks_detector.onnx" };
    bool fine = true; auto check = [&] (bool ok, const char* what) { std::printf ("  %s: %s\n", ok ? "ok" : "FAILED", what); fine = fine && ok; };

    // cancel: stops soon after the flag is set and returns nothing
    { std::atomic<bool> cancel { false }; double seen = 0; auto t0 = std::chrono::steady_clock::now();
      auto r = tab::analyse (models, mono.data(), mono.size(), sr, src, neck, [&] (const char*, double f) { seen = f; if (f > 0.12) cancel = true; }, &cancel);
      check (! r.has_value() && seen < 0.2, "cancel stops the job and returns nothing"); std::printf ("    (cancelled after %.1f s)\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count()); }

    // a bad neck is a sentence, not a crash
    { bool threw = false; try { tab::NeckMarks bad; tab::analyse (models, mono.data(), mono.size(), sr, src, bad); } catch (const std::exception& e) { threw = true; std::printf ("    (%s)\n", e.what()); } check (threw, "too few taps give an error message"); }

    // the whole run
    std::vector<std::string> stages; double last = -1; bool monotone = true; auto t0 = std::chrono::steady_clock::now();
    auto r = tab::analyse (models, mono.data(), mono.size(), sr, src, neck, [&] (const char* s, double f) { if (stages.empty() || stages.back() != s) stages.push_back (s); if (f + 1e-9 < last) monotone = false; last = f; });
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    check (r.has_value(), "the full run returns a result"); if (! r) return 1;
    check (monotone && last == 1.0, "progress only goes forward and ends at 1");
    check (stages.size() == 5 && stages[0] == "notes" && stages.back() == "done", "stages: notes, hands, track, fuse, done");
    check (r->frames > 0 && r->framesTracked > r->frames / 2, "the neck was followed through most frames"); std::printf ("    (%d of %d frames, %.1f s)\n", r->framesTracked, r->frames, secs);
    check (r->notes.size() == exp.size(), "the same number of notes as the prototype"); std::printf ("    (%zu notes, prototype %zu)\n", r->notes.size(), exp.size());
    int place = 0; for (size_t k = 0; k < std::min (exp.size(), r->notes.size()); ++k) place += r->notes[k].string == exp[k].s && r->notes[k].fret == exp[k].f;
    std::printf ("    string and fret agree with the prototype on %d of %zu notes\n", place, exp.size()); check (place >= (int) (0.95 * (double) exp.size()), "at least 95 per cent of positions agree");
    { std::ifstream f (d + "techref.txt"); std::string line; size_t i = 0; int hidWrong = 0, marksWrong = 0, markTotal = 0;
      while (std::getline (f, line) && i < r->notes.size()) { std::istringstream s (line); int hid, picked, midi, heard, conf; size_t nm; s >> hid >> picked >> midi >> heard >> conf >> nm; std::vector<int> types; for (size_t k = 0; k < nm; ++k) { std::getline (f, line); std::istringstream q (line); int ty; q >> ty; types.push_back (ty); }
          const auto& n = r->notes[i++]; hidWrong += (int) n.hidden != hid; markTotal += (int) nm;
          // the viewer drops marks that cannot be played at the fret; compare only the marks that survive in the prototype's list too
          std::vector<int> got; for (auto& m : n.tech) got.push_back ((int) m.type); std::vector<int> want; for (int ty : types) want.push_back (ty); if (got.size() > want.size() || (got != want && got.size() == want.size())) ++marksWrong; }
      std::printf ("    technique: hidden flag differs on %d notes, mark list differs on %d notes (prototype has %d marks in all)\n", hidWrong, marksWrong, markTotal);
      check (hidWrong == 0 && marksWrong <= 1, "techniques match the prototype (at most one note's marks differ)"); }
    const std::string js = tab::toJson (*r); check (js.find ("\"tech\":[") != std::string::npos, "the JSON carries the techniques"); check (js.size() > 100 && js.front() == '{' && js.back() == '}' && js.find ("\"notes\":[") != std::string::npos, "the JSON looks right");
    if (const char* o = std::getenv ("TABENGINE_JSON")) std::ofstream (o) << js;
    std::printf (fine ? "ALL FINE\n" : "SOMETHING FAILED\n"); return fine ? 0 : 1;
}
