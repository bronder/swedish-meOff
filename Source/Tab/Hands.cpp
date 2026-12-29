#include "Hands.h"
#include <onnxruntime_cxx_api.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace tab
{
namespace
{
constexpr int kDet = 192, kLm = 224;
constexpr double kPi = 3.14159265358979323846;

struct Rect { double cx, cy, w, h, rot; };                         // pixels, rotation in radians
struct Palm { float score; double cx, cy, w, h; double kx[7], ky[7]; };   // fractions of the picture

inline float sigmoid (float x) { return 1.0f / (1.0f + std::exp (-x)); }
inline double normAngle (double a) { return a - 2.0 * kPi * std::floor ((a + kPi) / (2.0 * kPi)); }

std::vector<std::pair<float, float>> makeAnchors()
{
    const int strides[4] = { 8, 16, 16, 16 }; std::vector<std::pair<float, float>> out; int layer = 0;
    while (layer < 4)
    {
        int last = layer, repeats = 0;
        while (last < 4 && strides[last] == strides[layer]) { repeats += 2; ++last; }
        const int fm = (int) std::ceil (kDet / (double) strides[layer]);
        for (int y = 0; y < fm; ++y) for (int x = 0; x < fm; ++x) for (int r = 0; r < repeats; ++r) out.push_back ({ (x + 0.5f) / fm, (y + 0.5f) / fm });
        layer = last;
    }
    return out;
}

// Bilinear read of an RGB8 picture; outside the picture reads as black (what a constant border does).
inline void sampleRGB (const uint8_t* img, int w, int h, int stride, double x, double y, float* out)
{
    const int x0 = (int) std::floor (x), y0 = (int) std::floor (y); const float fx = (float) (x - x0), fy = (float) (y - y0);
    float acc[3] = { 0, 0, 0 };
    for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i)
    {
        const int xx = x0 + i, yy = y0 + j; if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
        const float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy); const uint8_t* p = img + (size_t) yy * stride + (size_t) xx * 3;
        acc[0] += wgt * p[0]; acc[1] += wgt * p[1]; acc[2] += wgt * p[2];
    }
    out[0] = acc[0] / 255.0f; out[1] = acc[1] / 255.0f; out[2] = acc[2] / 255.0f;
}
inline void sampleClamped (const uint8_t* img, int w, int h, int stride, double x, double y, float* out)   // resize: edges repeat
{
    x = std::min (std::max (x, 0.0), (double) w - 1); y = std::min (std::max (y, 0.0), (double) h - 1);
    const int x0 = (int) std::floor (x), y0 = (int) std::floor (y), x1 = std::min (x0 + 1, w - 1), y1 = std::min (y0 + 1, h - 1);
    const float fx = (float) (x - x0), fy = (float) (y - y0);
    for (int c = 0; c < 3; ++c)
    {
        const float a = img[(size_t) y0 * stride + (size_t) x0 * 3 + c], b = img[(size_t) y0 * stride + (size_t) x1 * 3 + c];
        const float d = img[(size_t) y1 * stride + (size_t) x0 * 3 + c], e = img[(size_t) y1 * stride + (size_t) x1 * 3 + c];
        out[c] = ((a * (1 - fx) + b * fx) * (1 - fy) + (d * (1 - fx) + e * fx) * fy) / 255.0f;
    }
}

double iou (const Palm& a, const Palm& b)
{
    const double ax0 = a.cx - a.w / 2, ay0 = a.cy - a.h / 2, ax1 = a.cx + a.w / 2, ay1 = a.cy + a.h / 2;
    const double bx0 = b.cx - b.w / 2, by0 = b.cy - b.h / 2, bx1 = b.cx + b.w / 2, by1 = b.cy + b.h / 2;
    const double iw = std::max (0.0, std::min (ax1, bx1) - std::max (ax0, bx0)), ih = std::max (0.0, std::min (ay1, by1) - std::max (ay0, by0));
    const double i = iw * ih, u = a.w * a.h + b.w * b.h - i; return u > 0 ? i / u : 0;
}
double rectIou (const Rect& a, const Rect& b)           // upright squares: close enough to tell two hands from one
{
    const double iw = std::max (0.0, std::min (a.cx + a.w / 2, b.cx + b.w / 2) - std::max (a.cx - a.w / 2, b.cx - b.w / 2));
    const double ih = std::max (0.0, std::min (a.cy + a.h / 2, b.cy + b.h / 2) - std::max (a.cy - a.h / 2, b.cy - b.h / 2));
    const double i = iw * ih, u = a.w * a.h + b.w * b.h - i; return u > 0 ? i / u : 0;
}
}

struct HandFinder::Impl
{
    Ort::Env env { ORT_LOGGING_LEVEL_ERROR, "hands" };
    Ort::SessionOptions opts;
    std::unique_ptr<Ort::Session> det, lm;
    std::vector<std::pair<float, float>> anchors = makeAnchors();
    std::vector<Rect> tracked;
    int maxHands; float minConf, minPres; double fps = 30.0; long frameNo = 0, lastN = -1000000000L; double lastCx = 0, lastCy = 0, lastSpan = 1.0; bool haveLast = false;
    std::vector<float> detIn = std::vector<float> ((size_t) kDet * kDet * 3), lmIn = std::vector<float> ((size_t) kLm * kLm * 3);

    std::vector<Palm> findPalms (const uint8_t* rgb, int W, int H, int stride, float conf)
    {
        // Fit the picture into a 192 x 192 square, centred, black around it.
        const double s = (double) kDet / std::max (W, H); const int nw = (int) std::lround (W * s), nh = (int) std::lround (H * s);
        const int pt = (kDet - nh) / 2, pl = (kDet - nw) / 2;
        std::fill (detIn.begin(), detIn.end(), 0.0f);
        // Point-sampled like MediaPipe's own warp (no smoothing before the shrink): destination pixel x reads source (x - pl) * W / nw.
        for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x)
            sampleRGB (rgb, W, H, stride, (double) x * W / nw, (double) y * H / nh, &detIn[((size_t) (y + pt) * kDet + (size_t) (x + pl)) * 3]);
        Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        const int64_t shape[4] = { 1, kDet, kDet, 3 };
        Ort::Value in = Ort::Value::CreateTensor<float> (mem, detIn.data(), detIn.size(), shape, 4);
        const char* inN[] = { "input_1" };
        Ort::AllocatorWithDefaultOptions al; Ort::AllocatedStringPtr o0 = det->GetOutputNameAllocated (0, al), o1 = det->GetOutputNameAllocated (1, al);
        const char* outN[] = { o0.get(), o1.get() };
        auto res = det->Run (Ort::RunOptions { nullptr }, inN, &in, 1, outN, 2);
        const float* raw = res[0].GetTensorData<float>(); const float* sc = res[1].GetTensorData<float>();
        std::vector<Palm> cand;
        for (size_t i = 0; i < anchors.size(); ++i)
        {
            const float score = sigmoid (sc[i]); if (score < conf) continue;
            const float* r = raw + i * 18; const float ax = anchors[i].first, ay = anchors[i].second;
            Palm p; p.score = score; p.cx = r[0] / kDet + ax; p.cy = r[1] / kDet + ay; p.w = r[2] / kDet; p.h = r[3] / kDet;
            for (int k = 0; k < 7; ++k) { p.kx[k] = r[4 + 2 * k] / kDet + ax; p.ky[k] = r[5 + 2 * k] / kDet + ay; }
            cand.push_back (p);
        }
        std::stable_sort (cand.begin(), cand.end(), [] (const Palm& a, const Palm& b) { return a.score > b.score; });
        // Weighted non-max suppression: boxes overlapping the best one by more than 0.3 are blended into it by score.
        std::vector<Palm> out;
        while (! cand.empty())
        {
            const Palm best = cand.front(); std::vector<Palm> grp { best }, rest;
            for (size_t i = 1; i < cand.size(); ++i) (iou (best, cand[i]) > 0.3 ? grp : rest).push_back (cand[i]);
            double tot = 0; for (auto& g : grp) tot += g.score;
            Palm m = best; m.cx = m.cy = m.w = m.h = 0; for (int k = 0; k < 7; ++k) m.kx[k] = m.ky[k] = 0;
            for (auto& g : grp)
            {
                m.cx += g.score * g.cx; m.cy += g.score * g.cy; m.w += g.score * g.w; m.h += g.score * g.h;
                for (int k = 0; k < 7; ++k) { m.kx[k] += g.score * g.kx[k]; m.ky[k] += g.score * g.ky[k]; }
            }
            m.cx /= tot; m.cy /= tot; m.w /= tot; m.h /= tot; for (int k = 0; k < 7; ++k) { m.kx[k] /= tot; m.ky[k] /= tot; }
            out.push_back (m); cand.swap (rest);
        }
        // Take the grey border out of the numbers again: fractions of the picture, not of the square.
        const double fl = (double) pl / kDet, ft = (double) pt / kDet, fw = (double) nw / kDet, fh = (double) nh / kDet;
        for (auto& p : out)
        {
            p.cx = (p.cx - fl) / fw; p.cy = (p.cy - ft) / fh; p.w /= fw; p.h /= fh;
            for (int k = 0; k < 7; ++k) { p.kx[k] = (p.kx[k] - fl) / fw; p.ky[k] = (p.ky[k] - ft) / fh; }
        }
        return out;
    }

    static Rect rectFromPalm (const Palm& d, int W, int H)
    {
        const double x0 = d.kx[0] * W, y0 = d.ky[0] * H, x1 = d.kx[2] * W, y1 = d.ky[2] * H;     // wrist and middle knuckle
        const double ang = normAngle (kPi / 2 - std::atan2 (-(y1 - y0), x1 - x0));
        const double wp = d.w * W, hp = d.h * H, sh = -0.5;
        const double side = std::max (wp, hp) * 2.6;
        return { d.cx * W + (-hp * sh * std::sin (ang)), d.cy * H + hp * sh * std::cos (ang), side, side, ang };
    }

    static Rect rectFromPoints (const double* px, const double* py)
    {
        const double x0 = px[0], y0 = py[0], x1 = (px[5] + px[13]) / 2, y1 = (py[5] + py[13]) / 2;
        const double rot = normAngle (kPi / 2 - std::atan2 (-(y1 - y0), x1 - x0));
        static const int sub[12] = { 0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18 };
        const double c = std::cos (-rot), s = std::sin (-rot);
        double mnx = 1e18, mxx = -1e18, mny = 1e18, mxy = -1e18;
        for (int i : sub) { const double rx = px[i] * c - py[i] * s, ry = px[i] * s + py[i] * c; mnx = std::min (mnx, rx); mxx = std::max (mxx, rx); mny = std::min (mny, ry); mxy = std::max (mxy, ry); }
        const double acx = (mnx + mxx) / 2, acy = (mny + mxy) / 2;
        const double cx = acx * std::cos (rot) - acy * std::sin (rot), cy = acx * std::sin (rot) + acy * std::cos (rot);
        const double w = mxx - mnx, h = mxy - mny, sh = -0.1, side = std::max (w, h) * 2.0;
        return { cx + (-h * sh * std::sin (rot)), cy + h * sh * std::cos (rot), side, side, rot };
    }

    // Cuts the turned square out of the picture, reads the 21 points, puts them back in picture pixels.
    bool readHand (const uint8_t* rgb, int W, int H, int stride, const Rect& r, double* px, double* py, float conf)
    {
        const double ca = std::cos (r.rot), sa = std::sin (r.rot), sx = r.w / kLm, sy = r.h / kLm;
        const double m00 = ca * sx, m01 = -sa * sy, m10 = sa * sx, m11 = ca * sy;
        const double m02 = r.cx - (m00 * 112 + m01 * 112), m12 = r.cy - (m10 * 112 + m11 * 112);
        for (int y = 0; y < kLm; ++y) for (int x = 0; x < kLm; ++x)
            sampleRGB (rgb, W, H, stride, m00 * x + m01 * y + m02, m10 * x + m11 * y + m12, &lmIn[((size_t) y * kLm + (size_t) x) * 3]);
        Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        const int64_t shape[4] = { 1, kLm, kLm, 3 };
        Ort::Value in = Ort::Value::CreateTensor<float> (mem, lmIn.data(), lmIn.size(), shape, 4);
        const char* inN[] = { "input_1" };
        Ort::AllocatorWithDefaultOptions al; std::vector<Ort::AllocatedStringPtr> names; std::vector<const char*> outN;
        for (size_t i = 0; i < 2; ++i) { names.push_back (lm->GetOutputNameAllocated (i, al)); outN.push_back (names.back().get()); }
        auto res = lm->Run (Ort::RunOptions { nullptr }, inN, &in, 1, outN.data(), outN.size());
        float pres = res[1].GetTensorData<float>()[0]; if (pres < 0.0f || pres > 1.0f) pres = sigmoid (pres);
        if (! (pres > conf)) return false;
        const float* p = res[0].GetTensorData<float>();
        for (int i = 0; i < 21; ++i) { const double x = p[i * 3], y = p[i * 3 + 1]; px[i] = m00 * x + m01 * y + m02; py[i] = m10 * x + m11 * y + m12; }
        return true;
    }
    // When the whole picture shows no hand (a hand seen from the side with curled fingers is often missed), look again in a square
    // around where the hand was last seen, at a few sizes, with a very low bar; accept only a hand that looks like the one we followed.
    bool rescue (const uint8_t* rgb, int W, int H, int stride, HandPoints& out)
    {
        static const int sizes[3] = { 500, 350, 300 }, scales[3] = { 1, 1, 3 };
        for (int k = 0; k < 3; ++k)
        {
            const int size = std::min ({ sizes[k], W, H });
            const int cx = (int) (lastCx), cy = (int) (lastCy);
            const int x0 = std::max (0, std::min (W - size, cx - size / 2)), y0 = std::max (0, std::min (H - size, cy - size / 2));
            const int cw = size * scales[k]; std::vector<uint8_t> crop ((size_t) cw * cw * 3);
            for (int y = 0; y < cw; ++y) for (int x = 0; x < cw; ++x)
            {
                float v[3]; sampleClamped (rgb + (size_t) y0 * stride + (size_t) x0 * 3, size, size, stride, (x + 0.5) / scales[k] - 0.5, (y + 0.5) / scales[k] - 0.5, v);
                uint8_t* d = &crop[((size_t) y * cw + (size_t) x) * 3]; d[0] = (uint8_t) std::lround (v[0] * 255.f); d[1] = (uint8_t) std::lround (v[1] * 255.f); d[2] = (uint8_t) std::lround (v[2] * 255.f);
            }
            auto palms = findPalms (crop.data(), cw, cw, cw * 3, 0.1f); if (palms.empty()) continue;
            const Rect r = rectFromPalm (palms[0], cw, cw); double px[21], py[21];
            if (! readHand (crop.data(), cw, cw, cw * 3, r, px, py, 0.1f)) continue;
            double mx = 0, my = 0, nx = 1e18, xx = -1e18, ny = 1e18, xy = -1e18;
            for (int i = 0; i < 21; ++i) { px[i] = x0 + px[i] / scales[k]; py[i] = y0 + py[i] / scales[k]; mx += px[i] / 21; my += py[i] / 21; nx = std::min (nx, px[i]); xx = std::max (xx, px[i]); ny = std::min (ny, py[i]); xy = std::max (xy, py[i]); }
            const double span = std::hypot (xx - nx, xy - ny) / std::hypot ((double) W, (double) H);
            if (std::hypot (mx - lastCx, my - lastCy) <= 170.0 * W / 1920.0 && span / lastSpan >= 0.6 && span / lastSpan <= 1.6)
            { for (int i = 0; i < 21; ++i) { out.x[(size_t) i] = (float) (px[i] / W); out.y[(size_t) i] = (float) (py[i] / H); } return true; }
        }
        return false;
    }
};

HandFinder::HandFinder (const std::string& detectorOnnx, const std::string& landmarksOnnx, int maxHands, float minDetection, float minPresence) : impl (new Impl)
{
    impl->maxHands = maxHands; impl->minConf = minDetection; impl->minPres = minPresence;
    impl->opts.SetIntraOpNumThreads (2); impl->opts.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
    impl->det.reset (new Ort::Session (impl->env, std::wstring (detectorOnnx.begin(), detectorOnnx.end()).c_str(), impl->opts));
    impl->lm.reset (new Ort::Session (impl->env, std::wstring (landmarksOnnx.begin(), landmarksOnnx.end()).c_str(), impl->opts));
}
HandFinder::~HandFinder() = default;
void HandFinder::reset() { impl->tracked.clear(); impl->haveLast = false; impl->frameNo = 0; impl->lastN = -1000000000L; }
void HandFinder::setFrameRate (double fps) { impl->fps = fps; }

std::vector<HandPoints> HandFinder::next (const uint8_t* rgb, int W, int H, int stride)
{
    std::vector<Rect> rects = impl->tracked;
    if ((int) rects.size() < impl->maxHands)
        for (auto& palm : impl->findPalms (rgb, W, H, stride, impl->minConf))
        {
            const Rect r = Impl::rectFromPalm (palm, W, H); bool fresh = true;
            for (auto& q : rects) if (rectIou (r, q) >= 0.5 || std::hypot (r.cx - q.cx, r.cy - q.cy) <= 0.5 * q.w) fresh = false;
            if (fresh) rects.push_back (r);
        }
    if ((int) rects.size() > impl->maxHands) rects.resize ((size_t) impl->maxHands);
    std::vector<HandPoints> out; std::vector<Rect> keep;
    for (auto& r : rects)
    {
        double px[21], py[21]; if (! impl->readHand (rgb, W, H, stride, r, px, py, impl->minPres)) continue;
        // A new palm box can land on a hand we already follow and read the very same hand: keep the first reading only.
        bool twin = false;
        { double a0 = 1e18, a1 = -1e18, b0 = 1e18, b1 = -1e18; for (int i = 0; i < 21; ++i) { a0 = std::min (a0, px[i]); a1 = std::max (a1, px[i]); b0 = std::min (b0, py[i]); b1 = std::max (b1, py[i]); }
          for (auto& o : out)
          {
              double c0 = 1e18, c1 = -1e18, d0 = 1e18, d1 = -1e18; for (int i = 0; i < 21; ++i) { const double x = o.x[(size_t) i] * W, y = o.y[(size_t) i] * H; c0 = std::min (c0, x); c1 = std::max (c1, x); d0 = std::min (d0, y); d1 = std::max (d1, y); }
              const double iw = std::max (0.0, std::min (a1, c1) - std::max (a0, c0)), ih = std::max (0.0, std::min (b1, d1) - std::max (b0, d0)), in = iw * ih;
              const double un = (a1 - a0) * (b1 - b0) + (c1 - c0) * (d1 - d0) - in; if (un > 0 && in / un > 0.4) twin = true;
          } }
        if (twin) continue;
        HandPoints hp; for (int i = 0; i < 21; ++i) { hp.x[(size_t) i] = (float) (px[i] / W); hp.y[(size_t) i] = (float) (py[i] / H); }
        out.push_back (hp); keep.push_back (Impl::rectFromPoints (px, py));
    }
    impl->tracked = keep;
    if (out.empty() && impl->haveLast && impl->frameNo - impl->lastN <= (long) (3 * impl->fps))
    { HandPoints hp; if (impl->rescue (rgb, W, H, stride, hp)) out.push_back (hp); }
    if (! out.empty())
    {
        double mx = 0, my = 0, nx = 1e18, xx = -1e18, ny = 1e18, xy = -1e18;
        for (int i = 0; i < 21; ++i) { const double x = out[0].x[(size_t) i] * W, y = out[0].y[(size_t) i] * H; mx += x / 21; my += y / 21; nx = std::min (nx, x); xx = std::max (xx, x); ny = std::min (ny, y); xy = std::max (xy, y); }
        impl->lastCx = mx; impl->lastCy = my; impl->lastSpan = std::hypot (xx - nx, xy - ny) / std::hypot ((double) W, (double) H); impl->haveLast = true; impl->lastN = impl->frameNo;
    }
    ++impl->frameNo;
    return out;
}
}
