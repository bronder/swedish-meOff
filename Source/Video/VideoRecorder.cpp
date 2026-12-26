#include "VideoRecorder.h"

namespace shred
{
VideoRecorder::VideoRecorder (AmpProcessor& p) : juce::Thread ("shred-meOff video"), processor (p) {}

VideoRecorder::~VideoRecorder()
{
    finishing.store (true);
    stopThread (5000);
    writer.finish();
}

double VideoRecorder::tapSeconds() const
{
    return (double) processor.tapSamples() / juce::jmax (1.0, processor.currentSampleRate());
}

juce::String VideoRecorder::start (const juce::File& mp4, const juce::Image& seed)
{
    if (! seed.isValid())
        return "The camera hasn't sent a picture yet.";

    file = mp4;
    sourceRate = processor.currentSampleRate();
    outRate = juce::approximatelyEqual (sourceRate, 44100.0) ? 44100 : 48000;

    const auto error = writer.open (mp4, seed.getWidth(), seed.getHeight(), framesPerSecond, outRate);

    if (error.isNotEmpty())
        return error;

    {
        const juce::ScopedLock lock (frameLock);
        frames.clear();
        frames.push_back ({ seed, -1.0e9 });
    }

    for (auto& i : interpolators)
        i.reset();

    pending[0].clear();
    pending[1].clear();
    owed = 0.0;
    audioWritten = 0;
    nextFrame = 0;
    finishing.store (false);
    failed.store (false);
    startThread (juce::Thread::Priority::low);   // behind the audio; the picture is tied to the audio clock, so a late write costs nothing
    return {};
}

void VideoRecorder::pushFrame (const juce::Image& image, double clock)
{
    if (! isThreadRunning() || finishing.load())
        return;

    const juce::ScopedLock lock (frameLock);
    frames.push_back ({ image, clock - pictureDelay.load() });

    while (frames.size() > 24)
        frames.pop_front();
}

juce::String VideoRecorder::stop()
{
    if (isThreadRunning())
    {
        finishing.store (true);
        stopThread (10000);
    }

    const auto error = writer.finish();
    return finishError.isNotEmpty() ? finishError : error;
}

void VideoRecorder::convertAndWrite (const juce::Image& image, juce::int64 index)
{
    const juce::Image::BitmapData data (image, juce::Image::BitmapData::readOnly);

    if (data.pixelStride == 3 || data.pixelStride == 4)
    {
        if (! writer.writeVideo (data.data, data.pixelStride, data.lineStride, image.getHeight(), index))
            failed.store (true);
    }
    else
    {
        failed.store (true);
    }
}

void VideoRecorder::emitVideo (double untilSeconds)
{
    while ((double) nextFrame / (double) framesPerSecond <= untilSeconds)
    {
        const double t = (double) nextFrame / (double) framesPerSecond;

        {
            const juce::ScopedLock lock (frameLock);

            // The newest picture that had arrived by t; older ones are no longer needed.
            while (frames.size() > 1 && frames[1].time <= t)
                frames.pop_front();

            current = frames.front().image;
        }

        // A camera whose picture changes size mid-take would corrupt the file; keep the size the file started with.
        if (current.getWidth() >= writer.width() && current.getHeight() >= writer.height())
            convertAndWrite (current, nextFrame);

        ++nextFrame;
    }
}

void VideoRecorder::run()
{
    std::vector<float> left (4096), right (4096), outL (6000), outR (6000);
    std::vector<juce::int16> interleaved (12000);
    const bool resample = outRate != juce::roundToInt (sourceRate);
    const double ratio = sourceRate / (double) outRate;

    for (;;)
    {
        const bool closing = finishing.load();
        const int n = processor.pullAudioTap (left.data(), right.data(), 4096);

        if (n > 0)
        {
            int produced = 0;

            if (! resample)
            {
                std::copy (left.begin(), left.begin() + n, outL.begin());
                std::copy (right.begin(), right.begin() + n, outR.begin());
                produced = n;
            }
            else
            {
                pending[0].insert (pending[0].end(), left.begin(), left.begin() + n);
                pending[1].insert (pending[1].end(), right.begin(), right.begin() + n);

                const int available = (int) pending[0].size() - 8;
                const int want = juce::jmin (5000, available > 0 ? (int) std::floor ((double) available / ratio) : 0);

                if (want > 0)
                {
                    const int used = interpolators[0].process (ratio, pending[0].data(), outL.data(), want);
                    interpolators[1].process (ratio, pending[1].data(), outR.data(), want);

                    for (auto& p : pending)
                        p.erase (p.begin(), p.begin() + juce::jmin ((int) p.size(), used));

                    produced = want;
                }
            }

            for (int i = 0; i < produced; ++i)
            {
                interleaved[(size_t) i * 2]     = (juce::int16) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, outL[(size_t) i]) * 32767.0f);
                interleaved[(size_t) i * 2 + 1] = (juce::int16) juce::roundToInt (juce::jlimit (-1.0f, 1.0f, outR[(size_t) i]) * 32767.0f);
            }

            if (produced > 0)
            {
                if (! writer.writeAudio (interleaved.data(), produced, audioWritten))
                    failed.store (true);

                audioWritten += produced;
            }
        }

        const double audioSeconds = (double) audioWritten / (double) outRate;

        // While recording, wait a moment so each picture has had time to arrive; at the end, everything up to the last sound.
        emitVideo (closing ? audioSeconds : audioSeconds - juce::jmax (0.0, pictureDelay.load()) - 0.06);

        if (closing && n == 0)
            break;

        if (n == 0)
            wait (6);
    }
}
}
