/* PlayAlong.h -- a play-along player (round 29): a song or a backing track you practise with, that can be slowed down without changing its pitch and
   looped over a passage. Plain C++17, no JUCE, so the checks can run it.

   How it is built:
   - The track is held as two float vectors at the processor's sample rate (the caller loads and resamples it).
   - Slow-down is WSOLA (waveform-similarity overlap-add): frames of 2048 samples (scaled to the rate, a power of two), Hann-windowed, overlapped by half. Each frame
     is cut from the track `speed` times as far on as the last one, so the music takes 1/speed times as long, then moved by up to a quarter of a frame (about 12 ms
     at 44.1 kHz) to the place whose waveform best continues the previous frame (normalised cross-correlation on a mono mix, searched every 4th sample and then
     refined), which keeps notes from beating against each other and keeps the pitch. Speed 1 switches the search off, and then the frames are cut one hop apart
     from the same track, so the windows add up to exactly 1 and the output is the track itself (to float rounding).
   - Loop: when the position reaches the end of the loop it goes back to the start, through the same overlap and search, so the join is a crossfade half a frame
     long with the waveform matched where it can be.
   - The output is ADDED to the buffers it is given (it is a backing track, not an effect: it sits after the rig, so the amp never hears it). `level` scales it.
   - Control values are atomics, read once a block. The track is handed over with setTrack (message thread); the audio thread picks it up at the start of the
     next block and leaves the old one for releaseRetired (message thread), so nothing is freed on the audio thread.
   - No allocation after prepare. The position it reports is where the track is now, give or take a frame. */
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace amp::fx
{
struct PlayTrack
{
    std::vector<float> left, right;   // at the processor's sample rate
    size_t length() const { return std::min (left.size(), right.size()); }
};

class PlayAlong
{
public:
    void prepare (double rate)
    {
        fs = rate;
        frame = 2048;

        while ((double) frame * 1.5 < 2048.0 * rate / 44100.0 && frame < 16384)
            frame *= 2;

        hop = frame / 2;
        searchRange = frame / 4;
        window.resize ((size_t) frame);

        for (int i = 0; i < frame; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * 3.14159265358979f * (float) i / (float) frame);   // periodic Hann: hops of frame/2 add up to 1

        accL.assign ((size_t) frame, 0.0f);
        accR.assign ((size_t) frame, 0.0f);
        outL.assign ((size_t) hop, 0.0f);
        outR.assign ((size_t) hop, 0.0f);
        template_.assign ((size_t) hop / 4 + 4, 0.0f);
        reset();
    }

    /** Message thread: hands over a new track (or nothing). The position goes to the start. */
    void setTrack (std::shared_ptr<const PlayTrack> track)
    {
        lengthSeconds.store (track != nullptr ? (double) track->length() / fs : 0.0);   // known at once, for the page
        std::atomic_store (&pending, std::move (track));
    }

    /** Message thread: lets go of a track the audio thread has finished with. */
    void releaseRetired() { std::atomic_store (&retired, std::shared_ptr<const PlayTrack> {}); }

    // Controls (any thread).
    void setPlaying (bool on) { playing.store (on); }
    bool isPlaying() const { return playing.load(); }
    void setSpeed (float s) { speed.store (std::max (0.25f, std::min (1.0f, s))); }
    float getSpeed() const { return speed.load(); }
    void setLevel (float gain) { level.store (std::max (0.0f, std::min (4.0f, gain))); }
    float getLevel() const { return level.load(); }
    void setLoop (bool on, double startSeconds, double endSeconds) { loopStart.store (startSeconds); loopEnd.store (endSeconds); loopOn.store (on); }
    bool isLooping() const { return loopOn.load(); }
    double getLoopStart() const { return loopStart.load(); }
    double getLoopEnd() const { return loopEnd.load(); }
    void seek (double seconds) { seekTo.store (seconds); }

    /** Where a skip of `delta` seconds from `position` lands: inside the track; and while a loop is on, inside the loop (past its end it goes round to the start, before its start it stays on the start). */
    static double skipTarget (double position, double delta, double length, bool loopOn, double loopStart, double loopEnd)
    {
        double target = position + delta;
        const bool hasLoop = loopOn && loopEnd > loopStart + 0.05;

        if (hasLoop)
        {
            if (target < loopStart) return loopStart;
            if (target >= loopEnd - 0.05) return loopStart;
            return target;
        }

        return std::max (0.0, std::min (target, std::max (0.0, length - 0.05)));
    }
    /** The loop after pressing "[" (markStart) or "]" (end) at `position`: the pressed end is put at the position and the other end is kept if it still leaves at least half a second,
        otherwise it goes to the track's start (for "]") or end (for "["). Returns {start, end}. */
    static std::pair<double, double> markLoop (double position, double length, double loopStart, double loopEnd, bool markStart)
    {
        position = std::max (0.0, std::min (position, length));

        if (markStart)
        {
            const double end = (loopEnd > position + 0.5 && loopEnd <= length) ? loopEnd : length;
            return { position, end };
        }

        const double start = (loopStart >= 0.0 && loopStart < position - 0.5) ? loopStart : 0.0;
        return { start, position };
    }
    void skip (double delta) { seek (skipTarget (position.load(), delta, lengthSeconds.load(), loopOn.load(), loopStart.load(), loopEnd.load())); }
    double getPosition() const { return position.load(); }    // seconds into the track
    double getLength() const { return lengthSeconds.load(); } // 0 with no track
    bool hasTrack() const { return lengthSeconds.load() > 0.0; }

    void reset()
    {
        std::fill (accL.begin(), accL.end(), 0.0f);
        std::fill (accR.begin(), accR.end(), 0.0f);
        outCount = hop;   // nothing ready: the first frame is made on the first sample
        tau = 0.0;
        havePrev = false;
        prevStart = 0;
    }

    /** Adds the player's output to left and right. With no right (a mono output) the left gets the mix of both sides. */
    void process (float* left, float* right, int numSamples)
    {
        if (auto next = std::atomic_load (&pending); next != current)
        {
            if (current != nullptr)
                std::atomic_store (&retired, current);

            current = next;
            lengthSeconds.store (current != nullptr ? (double) current->length() / fs : 0.0);
            reset();
            position.store (0.0);
            seekTo.store (-1.0);
        }

        if (current == nullptr || numSamples <= 0)
            return;

        if (const double to = seekTo.exchange (-1.0); to >= 0.0)
        {
            reset();
            tau = std::max (0.0, std::min ((double) current->length(), to * fs));
            position.store (tau / fs);
        }

        if (! playing.load())
            return;

        const float gain = level.load();
        const float s = speed.load();

        for (int i = 0; i < numSamples; ++i)
        {
            if (outCount >= hop && ! makeFrame (s))
            {
                playing.store (false);
                reset();   // back to the start, ready to play again
                position.store (0.0);
                return;
            }

            if (right != nullptr)
            {
                left[i] += gain * outL[(size_t) outCount];
                right[i] += gain * outR[(size_t) outCount];
            }
            else
                left[i] += gain * 0.5f * (outL[(size_t) outCount] + outR[(size_t) outCount]);

            ++outCount;
        }

        position.store (std::max (0.0, tau - (double) hop * s) / fs);
    }

private:
    static float at (const std::vector<float>& x, int64_t i) { return i >= 0 && (size_t) i < x.size() ? x[(size_t) i] : 0.0f; }

    /** Shifts the accumulator by a hop, adds the next frame and takes the finished half out. Returns false at the end of a track that is not looping. */
    bool makeFrame (float s)
    {
        const auto& tl = current->left;
        const auto& tr = current->right;
        const int64_t length = (int64_t) current->length();

        if (havePrev)   // the last hop is out: what was in the second half is now the first
            for (int i = 0; i < hop; ++i)
            {
                accL[(size_t) i] = accL[(size_t) (i + hop)];
                accR[(size_t) i] = accR[(size_t) (i + hop)];
                accL[(size_t) (i + hop)] = 0.0f;
                accR[(size_t) (i + hop)] = 0.0f;
            }

        int64_t start = (int64_t) std::llround (tau);

        if (havePrev && s < 0.9995f)
        {
            // the natural continuation of the last frame, and the place near `start` whose waveform matches it best
            const int64_t natural = prevStart + hop;
            const int points = (int) template_.size();
            const int decimate = std::max (1, hop / points);

            for (int n = 0; n < points; ++n)
                template_[(size_t) n] = 0.5f * (at (tl, natural + (int64_t) n * decimate) + at (tr, natural + (int64_t) n * decimate));

            double templateEnergy = 1.0e-12;

            for (int n = 0; n < points; ++n)
                templateEnergy += (double) template_[(size_t) n] * template_[(size_t) n];

            const auto score = [&] (int64_t candidate)
            {
                double dot = 0.0, energy = 1.0e-12;

                for (int n = 0; n < points; ++n)
                {
                    const int64_t p = candidate + (int64_t) n * decimate;
                    const float v = 0.5f * (at (tl, p) + at (tr, p));
                    dot += (double) template_[(size_t) n] * v;
                    energy += (double) v * v;
                }

                return dot / std::sqrt (templateEnergy * energy);
            };

            double best = -2.0;
            int64_t bestAt = start;

            for (int k = -searchRange; k <= searchRange; k += 4)
                if (const double c = score (start + k); c > best)
                {
                    best = c;
                    bestAt = start + k;
                }

            const int64_t coarse = bestAt;

            for (int k = -3; k <= 3; ++k)
                if (const double c = score (coarse + k); c > best)
                {
                    best = c;
                    bestAt = coarse + k;
                }

            start = bestAt;
        }

        for (int n = 0; n < frame; ++n)
        {
            const float w = window[(size_t) n];
            accL[(size_t) n] += w * at (tl, start + n);
            accR[(size_t) n] += w * at (tr, start + n);
        }

        prevStart = start;
        havePrev = true;

        for (int i = 0; i < hop; ++i)
        {
            outL[(size_t) i] = accL[(size_t) i];
            outR[(size_t) i] = accR[(size_t) i];
        }

        outCount = 0;
        tau += (double) s * (double) hop;

        if (loopOn.load())
        {
            const double a = std::max (0.0, loopStart.load() * fs), b = std::min ((double) length, loopEnd.load() * fs);

            if (b - a >= (double) frame)
                while (tau >= b)
                    tau -= b - a;
        }

        return tau < (double) length + (double) frame;   // past that, the last frame has been played out
    }

    double fs = 44100.0;
    int frame = 2048, hop = 1024, searchRange = 512;
    std::vector<float> window, accL, accR, outL, outR, template_;
    int outCount = 1024;
    double tau = 0.0;
    int64_t prevStart = 0;
    bool havePrev = false;

    std::shared_ptr<const PlayTrack> current, pending, retired;
    std::atomic<bool> playing { false }, loopOn { false };
    std::atomic<float> speed { 1.0f }, level { 1.0f };
    std::atomic<double> loopStart { 0.0 }, loopEnd { 0.0 }, seekTo { -1.0 }, position { 0.0 }, lengthSeconds { 0.0 };
};
}
