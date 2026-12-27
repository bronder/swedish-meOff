#include "BasicPitch.h"
#include "Resample.h"
#include <onnxruntime_cxx_api.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <tuple>

namespace tab
{
namespace
{
constexpr int kRate = 22050, kHop = 256, kWindow = 2 * kRate - kHop;          // 43844 samples per model window
constexpr int kOverlapFrames = 30, kOverlap = kOverlapFrames * kHop, kStride = kWindow - kOverlap;
constexpr int kFps = kRate / kHop, kKeys = 88, kMidiOffset = 21, kAnnotFrames = kFps * 2;
}

struct BasicPitch::Impl
{
    Ort::Env env { ORT_LOGGING_LEVEL_ERROR, "tab" };
    Ort::SessionOptions opts;
    std::unique_ptr<Ort::Session> session;
};

BasicPitch::BasicPitch (const std::string& path) : impl (new Impl)
{
    impl->opts.SetIntraOpNumThreads (2);
    impl->opts.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
    std::wstring w (path.begin(), path.end());
    impl->session.reset (new Ort::Session (impl->env, w.c_str(), impl->opts));
}
BasicPitch::~BasicPitch() = default;

ModelOutput BasicPitch::run (const float* mono, size_t n, int sampleRate) const
{
    float peak = 1e-9f; for (size_t i = 0; i < n; ++i) peak = std::max (peak, std::fabs (mono[i]));
    std::vector<float> x (n); for (size_t i = 0; i < n; ++i) x[i] = mono[i] / peak * 0.7f;
    return runOnAudio22k (resample (x.data(), n, sampleRate, kRate));
}

ModelOutput BasicPitch::runOnAudio22k (const std::vector<float>& a) const
{
    const size_t origLen = a.size();
    std::vector<float> padded ((size_t) kOverlap / 2 + origLen, 0.0f);
    std::copy (a.begin(), a.end(), padded.begin() + kOverlap / 2);

    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
    const char* inNames[]  = { "serving_default_input_2:0" };
    const char* outNames[] = { "StatefulPartitionedCall:1", "StatefulPartitionedCall:2" };   // note, onset
    const int keep = kAnnotFrames - kOverlapFrames;                                            // 142 frames kept per window
    ModelOutput out; std::vector<float> note, onset;
    for (size_t i = 0; i < padded.size(); i += (size_t) kStride)
    {
        std::vector<float> win ((size_t) kWindow, 0.0f);
        const size_t cnt = std::min ((size_t) kWindow, padded.size() - i);
        std::copy (padded.begin() + (long) i, padded.begin() + (long) (i + cnt), win.begin());
        const int64_t shape[3] = { 1, kWindow, 1 };
        Ort::Value in = Ort::Value::CreateTensor<float> (mem, win.data(), win.size(), shape, 3);
        auto res = impl->session->Run (Ort::RunOptions { nullptr }, inNames, &in, 1, outNames, 2);
        const int fr = (int) res[0].GetTensorTypeAndShapeInfo().GetShape()[1];                  // 172
        const int lo = kOverlapFrames / 2, hi = fr - kOverlapFrames / 2;
        const float* pn = res[0].GetTensorData<float>(); const float* po = res[1].GetTensorData<float>();
        note.insert (note.end(), pn + (size_t) lo * kKeys, pn + (size_t) hi * kKeys);
        onset.insert (onset.end(), po + (size_t) lo * kKeys, po + (size_t) hi * kKeys);
        (void) keep;
    }
    const int want = (int) std::floor ((double) origLen * kFps / kRate);
    out.frames = std::min (want, (int) (note.size() / kKeys));
    out.note.assign (note.begin(), note.begin() + (size_t) out.frames * kKeys);
    out.onset.assign (onset.begin(), onset.begin() + (size_t) out.frames * kKeys);
    return out;
}

static double frameTime (int f)
{
    const double orig = (double) f * kHop / kRate;
    const double offset = ((double) kHop / kRate) * (kAnnotFrames - (double) kWindow / kHop) + 0.0018;
    return orig - offset * std::floor ((double) f / kAnnotFrames);
}

std::vector<NoteEvent> decodeNotes (const ModelOutput& m, const DecodeOptions& o)
{
    const int n = m.frames, K = kKeys; if (n < 3) return {};
    std::vector<double> frames (m.note.begin(), m.note.end()), onsets (m.onset.begin(), m.onset.end());
    auto at = [K] (std::vector<double>& v, int t, int k) -> double& { return v[(size_t) t * K + (size_t) k]; };
    const int maxIdx = (int) std::lround (12.0 * std::log2 (o.maxHz / 440.0) + 69.0) - kMidiOffset;
    const int minIdx = (int) std::lround (12.0 * std::log2 (o.minHz / 440.0) + 69.0) - kMidiOffset;
    for (int t = 0; t < n; ++t) for (int k = 0; k < K; ++k) if (k >= maxIdx || k < minIdx) { at (frames, t, k) = 0; at (onsets, t, k) = 0; }
    // onsets inferred from jumps in the frame activations (n_diff = 2)
    {
        std::vector<double> fd ((size_t) n * K, 0.0);
        for (int t = 0; t < n; ++t) for (int k = 0; k < K; ++k)
        {
            double mn = 1e300;
            for (int d = 1; d <= 2; ++d) { const double prev = t - d >= 0 ? at (frames, t - d, k) : 0.0; mn = std::min (mn, at (frames, t, k) - prev); }
            if (mn < 0) mn = 0;
            if (t < 2) mn = 0;
            at (fd, t, k) = mn;
        }
        double maxO = -1e300, maxD = -1e300; for (double v : onsets) maxO = std::max (maxO, v); for (double v : fd) maxD = std::max (maxD, v);
        for (size_t i = 0; i < fd.size(); ++i) { const double r = maxD > 0 ? maxO * fd[i] / maxD : 0.0; onsets[i] = std::max (onsets[i], r); }
    }
    // onset peaks: strictly greater than both time neighbours (edges never count), at or above the threshold; walk backwards in time
    std::vector<std::pair<int,int>> peaks;
    for (int t = 1; t < n - 1; ++t) for (int k = 0; k < K; ++k)
    {
        const double v = at (onsets, t, k);
        if (v > at (onsets, t - 1, k) && v > at (onsets, t + 1, k) && v >= o.onsetThresh) peaks.push_back ({ t, k });
    }
    std::reverse (peaks.begin(), peaks.end());
    std::vector<double> rem = frames;
    struct Ev { int s, e, idx; double amp; };
    std::vector<Ev> evs;
    auto mean = [&] (int a, int b, int k) { double s = 0; for (int t = a; t < b; ++t) s += at (frames, t, k); return s / std::max (1, b - a); };
    auto zeroAround = [&] (int a, int b, int k) { for (int t = a; t < b; ++t) { at (rem, t, k) = 0; if (k < K - 1) at (rem, t, k + 1) = 0; if (k > 0) at (rem, t, k - 1) = 0; } };
    for (auto [t0, k] : peaks)
    {
        if (t0 >= n - 1) continue;
        int i = t0 + 1, kk = 0;
        while (i < n - 1 && kk < o.energyTol) { if (at (rem, i, k) < o.frameThresh) ++kk; else kk = 0; ++i; }
        i -= kk;
        if (i - t0 <= o.minNoteFrames) continue;
        zeroAround (t0, i, k);
        evs.push_back ({ t0, i, k, mean (t0, i, k) });
    }
    // melodia pass: strongest remaining energy, grown forwards and backwards
    for (;;)
    {
        size_t best = 0; double bv = -1e300;
        for (size_t i = 0; i < rem.size(); ++i) if (rem[i] > bv) { bv = rem[i]; best = i; }
        if (!(bv > o.frameThresh)) break;
        const int mid = (int) (best / K), k = (int) (best % K);
        at (rem, mid, k) = 0;
        int i = mid + 1, kk = 0;
        while (i < n - 1 && kk < o.energyTol)
        {
            if (at (rem, i, k) < o.frameThresh) ++kk; else kk = 0;
            at (rem, i, k) = 0; if (k < K - 1) at (rem, i, k + 1) = 0; if (k > 0) at (rem, i, k - 1) = 0; ++i;
        }
        const int iEnd = i - 1 - kk;
        i = mid - 1; kk = 0;
        while (i > 0 && kk < o.energyTol)
        {
            if (at (rem, i, k) < o.frameThresh) ++kk; else kk = 0;
            at (rem, i, k) = 0; if (k < K - 1) at (rem, i, k + 1) = 0; if (k > 0) at (rem, i, k - 1) = 0; --i;
        }
        const int iStart = i + 1 + kk;
        if (iEnd - iStart <= o.minNoteFrames) continue;
        evs.push_back ({ iStart, iEnd, k, mean (iStart, iEnd, k) });
    }
    std::vector<NoteEvent> out;
    for (auto& e : evs) out.push_back ({ frameTime (e.s), frameTime (e.e), e.idx + kMidiOffset, e.amp });
    return out;
}

std::vector<NoteEvent> tidyNotes (std::vector<NoteEvent> ev)
{
    ev.erase (std::remove_if (ev.begin(), ev.end(), [] (const NoteEvent& e) { return e.midi < 40 || e.midi > 88; }), ev.end());
    std::vector<NoteEvent> byStrength = ev, keep;
    std::stable_sort (byStrength.begin(), byStrength.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.strength > b.strength; });
    for (auto& e : byStrength)
    {
        bool drop = false;
        for (auto& k : keep) if (std::fabs (e.start - k.start) < 0.07) { drop = true; break; }
        if (drop) continue;
        for (auto& k : keep)
        {
            const int d = e.midi - k.midi;
            if (k.start < e.start && e.start < k.end && (d == 12 || d == 19 || d == 24) && e.strength < k.strength) { drop = true; break; }
        }
        if (!drop) keep.push_back (e);
    }
    std::sort (keep.begin(), keep.end(), [] (const NoteEvent& a, const NoteEvent& b) { return std::tie (a.start, a.end, a.midi, a.strength) < std::tie (b.start, b.end, b.midi, b.strength); });
    std::vector<NoteEvent> out;
    for (size_t i = 0; i < keep.size(); ++i)
        out.push_back ({ keep[i].start, i + 1 < keep.size() ? std::min (keep[i].end, keep[i + 1].start) : keep[i].end, keep[i].midi, keep[i].strength });
    return out;
}
}
