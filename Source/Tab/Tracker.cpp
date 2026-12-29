#include "Tracker.h"
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/features.hpp>
#include <opencv2/geometry.hpp>
#include <opencv2/calib.hpp>

namespace tab
{
struct Tracker::Impl
{
    Calib calib; int W, H; cv::Ptr<cv::ORB> orb; cv::Ptr<cv::BFMatcher> bf;
    std::vector<cv::KeyPoint> refKp; cv::Mat refDesc; std::vector<cv::Point2f> refPts;
    Impl (const Calib& c, int w, int h) : calib (c), W (w), H (h), orb (cv::ORB::create (2000, 1.2f, 8, 31, 0, 2, cv::ORB::HARRIS_SCORE, 31, 8)), bf (cv::BFMatcher::create (cv::NORM_HAMMING, true)) {}

    cv::Mat mask (const std::vector<HandPoints>& hands) const      // where to look: the neck plus a margin and the body end, minus the hands
    {
        cv::Mat m = cv::Mat::zeros (H, W, CV_8UC1);
        const double uv[4][2] = { { -0.10, -0.5 }, { 1.35, -0.5 }, { 1.35, 1.5 }, { -0.10, 1.5 } }; std::vector<cv::Point> poly;
        for (auto& p : uv) { auto q = calib.toImage (p[0], p[1]); poly.push_back (cv::Point ((int) q[0], (int) q[1])); }
        cv::fillPoly (m, std::vector<std::vector<cv::Point>> { poly }, cv::Scalar (255));
        for (auto& hp : hands)
        {
            std::vector<cv::Point> pts; double mx = 0, my = 0;
            for (size_t i = 0; i < 21; ++i) { const double x = (double) hp.x[i] * W, y = (double) hp.y[i] * H; pts.push_back (cv::Point ((int) x, (int) y)); mx += x; my += y; }
            std::vector<cv::Point> hull; cv::convexHull (pts, hull);
            cv::fillPoly (m, std::vector<std::vector<cv::Point>> { hull }, cv::Scalar (0));
            cv::circle (m, cv::Point ((int) (mx / 21.0), (int) (my / 21.0)), 60, cv::Scalar (0), -1);
        }
        return m;
    }
    void features (const uint8_t* rgb, const std::vector<HandPoints>& hands, std::vector<cv::KeyPoint>& kp, cv::Mat& d) const
    {
        cv::Mat img (H, W, CV_8UC3, const_cast<uint8_t*> (rgb)), gray; cv::cvtColor (img, gray, cv::COLOR_RGB2GRAY);
        orb->detectAndCompute (gray, mask (hands), kp, d);
    }
};

Tracker::Tracker (const Calib& c, int w, int h) : impl (new Impl (c, w, h)) {}
Tracker::~Tracker() = default;

void Tracker::setReference (const uint8_t* rgb, const std::vector<HandPoints>& hands)
{
    impl->features (rgb, hands, impl->refKp, impl->refDesc); impl->refPts.clear(); for (auto& k : impl->refKp) impl->refPts.push_back (k.pt);
}

std::optional<Affine> Tracker::next (const uint8_t* rgb, const std::vector<HandPoints>& hands, int* inliers)
{
    if (inliers) *inliers = 0;
    std::vector<cv::KeyPoint> k; cv::Mat d; impl->features (rgb, hands, k, d);
    if (d.empty() || impl->refDesc.empty() || k.size() <= 10) return std::nullopt;
    std::vector<cv::DMatch> m; impl->bf->match (d, impl->refDesc, m);
    if (m.size() <= 10) return std::nullopt;
    std::vector<cv::Point2f> s, t; for (auto& x : m) { s.push_back (k[(size_t) x.queryIdx].pt); t.push_back (impl->refPts[(size_t) x.trainIdx]); }
    cv::Mat mask; cv::Mat A = cv::estimateAffinePartial2D (s, t, mask, cv::RANSAC, 2.5);
    if (A.empty()) return std::nullopt;
    if (inliers) *inliers = cv::countNonZero (mask);
    Affine r; for (int i = 0; i < 6; ++i) r.a[(size_t) i] = A.at<double> (i / 3, i % 3); return r;
}
}
