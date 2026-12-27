// Stage 1 check: the C++ note finder against the Python prototype on saved reference dumps.
// usage: basicpitch_check <model.onnx> <ref dir with one folder per take> take1 take2 ...
#include "../../Source/Tab/BasicPitch.h"
#include "../../Source/Tab/Resample.h"
#include "npy.h"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <fstream>
#include <sstream>
#include <algorithm>

static std::vector<tab::NoteEvent> loadEvents (const std::string& p)
{
    std::vector<tab::NoteEvent> v; std::ifstream f (p); std::string line;
    while (std::getline (f, line)) { std::istringstream s (line); tab::NoteEvent e; if (s >> e.start >> e.end >> e.midi >> e.strength) v.push_back (e); }
    return v;
}
// Greedy matching of two note lists: same pitch, start within tolerance.
static void compare (const char* what, const std::vector<tab::NoteEvent>& ref, const std::vector<tab::NoteEvent>& got, double tol, bool& ok)
{
    std::vector<bool> used (got.size(), false); int matched = 0; double maxDs = 0, maxDe = 0;
    for (auto& r : ref)
    {
        int best = -1; double bd = 1e9;
        for (size_t i = 0; i < got.size(); ++i) if (!used[i] && got[i].midi == r.midi && std::fabs (got[i].start - r.start) < bd) { bd = std::fabs (got[i].start - r.start); best = (int) i; }
        if (best >= 0 && bd <= tol) { used[(size_t) best] = true; ++matched; maxDs = std::max (maxDs, bd); maxDe = std::max (maxDe, std::fabs (got[(size_t) best].end - r.end)); }
        else std::printf ("    %s: no match for %.3f-%.3f midi %d\n", what, r.start, r.end, r.midi);
    }
    const int extra = (int) got.size() - matched;
    for (size_t i = 0; i < got.size(); ++i) if (!used[i]) std::printf ("    %s: extra %.3f-%.3f midi %d\n", what, got[i].start, got[i].end, got[i].midi);
    std::printf ("  %s: ref %zu, C++ %zu, matched %d, extra %d, max start diff %.4f s, max end diff %.4f s\n", what, ref.size(), got.size(), matched, extra, maxDs, maxDe);
    if (matched != (int) ref.size() || extra != 0) ok = false;
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::printf ("usage\n"); return 2; }
    tab::BasicPitch bp (argv[1]); const std::string dir = argv[2]; bool ok = true;
    for (int a = 3; a < argc; ++a)
    {
        const std::string d = dir + "/" + argv[a] + "/"; std::printf ("take %s\n", argv[a]);
        auto raw = loadNpy (d + "in_raw.npy"); int sr = 48000; { std::ifstream f (d + "in_rate.txt"); f >> sr; }
        std::vector<float> x (raw.data.begin(), raw.data.end());
        // 1. resampling: compare with librosa's 22.05 kHz signal (normalised the same way)
        float peak = 1e-9f; for (float v : x) peak = std::max (peak, std::fabs (v));
        std::vector<float> xn (x.size()); for (size_t i = 0; i < x.size(); ++i) xn[i] = x[i] / peak * 0.7f;
        auto t0 = std::chrono::steady_clock::now();
        auto r22 = tab::resample (xn.data(), xn.size(), sr, 22050);
        auto ref22 = loadNpy (d + "bp_audio22k.npy");
        const size_t n = std::min (r22.size(), ref22.data.size()); double e2 = 0, s2 = 0;
        for (size_t i = 0; i < n; ++i) { const double df = r22[i] - ref22.data[i]; e2 += df * df; s2 += ref22.data[i] * ref22.data[i]; }
        std::printf ("  resample: %zu vs %zu samples, error %.1f dB below signal\n", r22.size(), ref22.data.size(), -10 * std::log10 (e2 / s2 + 1e-30));
        // 2. model on the reference 22 kHz audio: activations must match the Python run
        std::vector<float> a22 (ref22.data.begin(), ref22.data.end());
        auto m1 = bp.runOnAudio22k (a22);
        auto rn = loadNpy (d + "bp_note.npy"), ro = loadNpy (d + "bp_onset.npy");
        double dn = 0, dov = 0; const size_t cnt = std::min ((size_t) m1.frames * 88, rn.data.size());
        for (size_t i = 0; i < cnt; ++i) { dn = std::max (dn, std::fabs (m1.note[i] - rn.data[i])); dov = std::max (dov, std::fabs (m1.onset[i] - ro.data[i])); }
        std::printf ("  model: frames %d vs %zu, max difference note %.2e onset %.2e\n", m1.frames, rn.shape[0], dn, dov);
        // 3. decoding on the reference activations
        tab::ModelOutput ref; ref.frames = (int) rn.shape[0]; ref.note.assign (rn.data.begin(), rn.data.end()); ref.onset.assign (ro.data.begin(), ro.data.end());
        auto ev = tab::decodeNotes (ref); auto pyEv = loadEvents (d + "bp_events.txt");
        std::sort (ev.begin(), ev.end(), [] (auto& p, auto& q) { return p.start < q.start; });
        compare ("decode", pyEv, ev, 1e-3, ok);
        auto td = tab::tidyNotes (ev); compare ("tidy  ", loadEvents (d + "bp_tidy.txt"), td, 1e-3, ok);
        // 4. everything from the raw track
        auto m2 = bp.run (x.data(), x.size(), sr); auto tdAll = tab::tidyNotes (tab::decodeNotes (m2));
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        compare ("whole ", loadEvents (d + "bp_tidy.txt"), tdAll, 0.012, ok);
        std::printf ("  time for the whole chain (resample, model, decode): %.2f s for %.1f s of sound\n", secs, (double) x.size() / sr);
    }
    std::printf (ok ? "ALL MATCH\n" : "DIFFERENCES FOUND\n"); return ok ? 0 : 1;
}
