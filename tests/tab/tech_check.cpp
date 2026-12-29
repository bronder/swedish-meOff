// Technique check: the C++ port of the prototype's bend / vibrato / slide / hammer-on / pull-off step against the prototype's answer for a take.
//   tech_check <folder written by dump_fusion_ref.py and dump_tech_ref.py> <clean guitar.wav> [more pairs of folder and wav ...]
#include "../../Source/Tab/Technique.h"
#include "../../Source/Tab/Fusion.h"
#include "wav_read.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <cmath>
#include <string>

int main (int argc, char** argv)
{
    bool all = true; int tot = 0, totSame = 0;
    for (int a = 1; a + 1 < argc; a += 2)
    {
        const std::string d = std::string (argv[a]) + "/";
        std::ifstream mf (d + "meta.txt"); double fps, lag, refTime; int w, h, nh, np, fan; mf >> fps >> w >> h >> lag >> nh >> np;
        std::vector<std::array<double, 2>> pts (np); for (auto& p : pts) mf >> p[0] >> p[1]; mf >> refTime >> fan;
        tab::Calib calib (pts, refTime, fan);
        std::vector<std::optional<tab::Affine>> reg; { std::ifstream f (d + "reg.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); int ok; s >> ok; if (! ok) { reg.push_back (std::nullopt); continue; } tab::Affine A; for (auto& v : A.a) s >> v; reg.push_back (A); } }
        std::vector<std::vector<tab::HandPoints>> hands; { std::ifstream f (d + "hands.txt"); std::string line; while (std::getline (f, line)) { const int cnt = std::stoi (line); hands.emplace_back(); for (int i = 0; i < cnt; ++i) { std::getline (f, line); std::istringstream s (line); tab::HandPoints hp; for (int k = 0; k < 21; ++k) { double x, y; s >> x >> y; hp.x[(size_t) k] = (float) x; hp.y[(size_t) k] = (float) y; } hands.back().push_back (hp); } } }
        std::vector<tab::Note> notes;
        { std::ifstream f (d + "techin.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); tab::Note n; int leg, rep; s >> n.start >> n.end >> n.midi >> leg >> rep >> n.strength; n.legato = leg; n.repeat = rep; notes.push_back (n); } }
        struct Mark { int type; double semis; int release; double rise; int depth; double rate; }; struct Exp { int hidden, picked, midi, heard, conf; std::vector<Mark> marks; }; std::vector<Exp> exp;
        { std::ifstream f (d + "techref.txt"); std::string line; while (std::getline (f, line)) { std::istringstream s (line); Exp e; size_t nm; s >> e.hidden >> e.picked >> e.midi >> e.heard >> e.conf >> nm;
              for (size_t k = 0; k < nm; ++k) { std::getline (f, line); std::istringstream q (line); Mark m; q >> m.type >> m.semis >> m.release >> m.rise >> m.depth >> m.rate; e.marks.push_back (m); } exp.push_back (e); } }
        std::vector<float> mono; int sr = 0; if (! readWav (argv[a + 1], mono, sr)) { std::printf ("cannot read %s\n", argv[a + 1]); return 2; }
        const auto curves = tab::computeCurves (mono.data(), mono.size(), sr, 0.0);
        tab::Fuser fz (calib, hands, reg, fps, w, h, lag);
        const auto got = tab::analyseTechnique (curves, notes, [&] (double t0, double t1) { return fz.handMoved (t0, t1); });
        int confOnly = 0, same = 0, markWrong = 0, flagWrong = 0, pitchWrong = 0;
        for (size_t i = 0; i < exp.size() && i < got.size(); ++i)
        {
            const auto& g = got[i]; const auto& e = exp[i]; bool ok = (int) g.hidden == e.hidden && (int) g.picked == e.picked && g.note.midi == e.midi && g.midiHeard == e.heard && g.tech.size() == e.marks.size();
            bool needsConf = false; for (auto& m : g.tech) needsConf = needsConf || m.type == tab::TechType::Bend || m.type == tab::TechType::Slide; if (needsConf && (int) g.conf != e.conf) ok = false;   // the confidence only means something on a bend or slide
            if (! needsConf && (int) g.conf != e.conf) ++confOnly;
            const bool flags = (int) g.hidden == e.hidden && (int) g.picked == e.picked, pitch = g.note.midi == e.midi && g.midiHeard == e.heard; bool marks = g.tech.size() == e.marks.size();
            for (size_t k = 0; marks && k < e.marks.size(); ++k) { const auto& m = g.tech[k]; const auto& x = e.marks[k];
                const bool mm = (int) m.type == x.type && std::fabs (m.semis - x.semis) < 1e-9 && (int) m.release == x.release && std::fabs (m.riseSeconds - x.rise) < 0.0051 && m.depthCents == x.depth && std::fabs (m.rateHz - x.rate) < 0.11; /* the rate is shown to 0.1 Hz: a 0.1 step is the pitch curve's last digit */ marks = marks && mm; }
            ok = ok && marks; same += ok; flagWrong += ! flags; pitchWrong += ! pitch; markWrong += ! marks;
            if (! ok) std::printf ("    note %zu at %.3f: C++ hidden %d picked %d midi %d heard %d conf %d marks %zu | prototype %d %d %d %d %d %zu\n", i, notes[i].start, (int) g.hidden, (int) g.picked, g.note.midi, g.midiHeard, (int) g.conf, g.tech.size(), e.hidden, e.picked, e.midi, e.heard, e.conf, e.marks.size());
            if (! ok) for (size_t k = 0; k < std::max (g.tech.size(), e.marks.size()); ++k) std::printf ("        mark %zu: C++ %s | prototype %s\n", k, k < g.tech.size() ? (std::to_string ((int) g.tech[k].type) + " semis " + std::to_string (g.tech[k].semis) + " rel " + std::to_string ((int) g.tech[k].release) + " rise " + std::to_string (g.tech[k].riseSeconds) + " depth " + std::to_string (g.tech[k].depthCents) + " rate " + std::to_string (g.tech[k].rateHz)).c_str() : "-", k < e.marks.size() ? (std::to_string (e.marks[k].type) + " semis " + std::to_string (e.marks[k].semis) + " rel " + std::to_string (e.marks[k].release) + " rise " + std::to_string (e.marks[k].rise) + " depth " + std::to_string (e.marks[k].depth) + " rate " + std::to_string (e.marks[k].rate)).c_str() : "-");
        }
        std::printf ("%s: %d of %zu notes identical (hidden, picked, pitch, confidence, marks); wrong flags %d, pitch %d, marks %d; confidence flag differs on %d notes without a bend or slide (not shown anywhere)\n", argv[a], same, exp.size(), flagWrong, pitchWrong, markWrong, confOnly);
        tot += (int) exp.size(); totSame += same; all = all && same == (int) exp.size() && got.size() == exp.size();
    }
    std::printf ("total: %d of %d notes identical\n%s\n", totSame, tot, all ? "ALL MATCH" : "DIFFERENCES FOUND"); return all ? 0 : 1;
}
