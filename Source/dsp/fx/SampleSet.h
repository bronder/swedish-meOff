/* SampleSet -- recorded notes or hits for the recorder's drums and keys, plus the playback of one of them. Plain C++ (no JUCE).

   A set is a list of zones. A pitched zone is one recording with the key it was played at (rootKey) and the keys it covers; a drum
   zone ignores the key. Zones also carry a velocity layer (0 is the softest) and a round-robin number, so the same hit played twice is
   not the same recording twice. The audio is decoded once, off the audio thread, and only read afterwards.

   SamplePlayer reads one zone with cubic interpolation at any pitch ratio and rate, with an optional release fade. */
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace amp::fx
{
struct SampleZone
{
    int loKey = 0, hiKey = 127;       // the keys this zone covers (pitched sets)
    float rootKey = 60.0f;            // the key it was recorded at
    float tuneCents = 0.0f;           // added to the pitch on playback (the recording was a little out)
    float gain = 1.0f;                // linear
    int layer = 0;                    // velocity layer, 0 is the softest
    int roundRobin = 0;
    double rate = 44100.0;
    std::vector<float> left, right;   // the same length; a mono recording is copied to both
    int frames() const { return (int) left.size(); }
};

struct SampleSet
{
    std::vector<SampleZone> zones;
    int layers = 1;                   // how many velocity layers the zones use
    int roundRobins = 1;
    float releaseSeconds = 0.3f;      // how long a note takes to die away after its key is let go (pitched sets)

    bool empty() const { return zones.empty(); }

    /** A drum hit: the zone of the layer that velocity 0..1 falls in, and of round robin `count` (the caller counts hits). */
    const SampleZone* hit (float velocity, int count) const
    {
        if (zones.empty()) return nullptr;
        const int layer = std::clamp ((int) (std::clamp (velocity, 0.0f, 1.0f) * (float) layers), 0, layers - 1);
        const int rr = roundRobins > 0 ? count % roundRobins : 0;
        const SampleZone* best = nullptr;

        for (const auto& z : zones)
        {
            if (z.layer != layer) continue;
            if (best == nullptr || (z.roundRobin == rr && best->roundRobin != rr)) best = &z;
        }

        return best != nullptr ? best : &zones[0];
    }

    /** A note: the zone that covers the key (the nearest root when none does), in the layer velocity falls in. */
    const SampleZone* note (int key, float velocity, int count) const
    {
        if (zones.empty()) return nullptr;
        const int layer = std::clamp ((int) (std::clamp (velocity, 0.0f, 1.0f) * (float) layers), 0, layers - 1);
        const int rr = roundRobins > 0 ? count % roundRobins : 0;
        const SampleZone* best = nullptr;
        float bestDistance = 1.0e9f;

        for (const auto& z : zones)
        {
            if (z.layer != layer) continue;
            const float d = std::fabs ((float) key - z.rootKey) + ((key >= z.loKey && key <= z.hiKey) ? 0.0f : 100.0f) + (z.roundRobin == rr ? 0.0f : 0.25f);
            if (d < bestDistance) { bestDistance = d; best = &z; }
        }

        return best != nullptr ? best : &zones[0];
    }
};

/** Reads one zone at a pitch ratio. */
struct SamplePlayer
{
    const SampleZone* zone = nullptr;
    double pos = 0.0, step = 1.0;
    float gain = 1.0f, pan = 0.0f;
    float fade = 1.0f, fadeMul = 1.0f;        // a release or a choke multiplies fade by fadeMul every sample
    bool releasing = false;
    int64_t age = 0;

    bool active() const { return zone != nullptr; }

    /** `ratio` is the pitch ratio (1 plays as recorded); `outRate` the rate of the audio it is mixed into. */
    void start (const SampleZone* z, double ratio, double outRate, float g, float p)
    {
        zone = z;
        pos = 0.0;
        step = ratio * z->rate / outRate;
        gain = g * z->gain;
        pan = p;
        fade = 1.0f;
        fadeMul = 1.0f;
        releasing = false;
        age = 0;
    }

    /** Fades out over about `seconds` (the note is let go, or the hit is choked). */
    void release (double seconds, double outRate)
    {
        if (zone == nullptr || releasing) return;
        releasing = true;
        fadeMul = (float) std::exp (-6.9 / std::max (1.0, seconds * outRate));
    }

    void stop() { zone = nullptr; }

    /** The next sample, into l and r (added); stops itself at the end of the recording or when the fade is gone. */
    void add (float& l, float& r)
    {
        const int n = zone->frames();
        const int i = (int) pos;

        if (i >= n - 2 || fade < 1.0e-4f)
        {
            zone = nullptr;
            return;
        }

        const float f = (float) (pos - (double) i);
        const float* a = zone->left.data();
        const float* b = zone->right.data();
        const int i0 = std::max (0, i - 1), i2 = i + 1, i3 = std::min (n - 1, i + 2);
        const auto cubic = [f] (float y0, float y1, float y2, float y3)
        {
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        };
        const float s = gain * fade;
        const float outL = cubic (a[i0], a[i], a[i2], a[i3]) * s;
        const float outR = cubic (b[i0], b[i], b[i2], b[i3]) * s;
        l += outL * (1.0f - std::max (0.0f, pan));
        r += outR * (1.0f + std::min (0.0f, pan));
        pos += step;
        fade *= fadeMul;
        ++age;
    }
};
}
