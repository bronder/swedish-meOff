/*
    VideoRecorder.h -- turns the camera's pictures and the take's sound into one MP4 file.

    The sound is the amp's mixed output (the processor's audio tap), not the camera's microphone. The take's clock is
    the number of audio samples handed over, so each picture is stamped with where it falls in the sound: that is
    what keeps them in step, however the camera's frame rate wanders. The file has a steady frame rate; for each tick the
    newest picture that had arrived by then is used (repeated if none is new).
*/
#pragma once

#include "../PluginProcessor.h"
#include "Mp4Writer.h"

#include <deque>

namespace shred
{
class VideoRecorder : private juce::Thread
{
public:
    explicit VideoRecorder (AmpProcessor&);
    ~VideoRecorder() override;

    static constexpr int framesPerSecond = 30;

    /** The seed picture is what the file shows until the camera delivers the next one. Returns an error text, or empty. */
    juce::String start (const juce::File& mp4, const juce::Image& seed);

    /** From the camera, any thread. `clock` is the take's clock when it arrived, in seconds (see tapSeconds()). */
    void pushFrame (const juce::Image&, double clock);

    /** Seconds of the take's clock now (what pushFrame wants). */
    double tapSeconds() const;

    /** Call after the processor's recording has stopped: writes what is left and closes the file. Returns an error text, or empty. */
    juce::String stop();

    /** How far late the picture is shown, in seconds, to make up for the camera's delay (0.1 s by default, can be negative). */
    void setPictureDelay (double seconds) { pictureDelay.store (seconds); }

    bool hasFailed() const { return failed.load(); }
    juce::File getFile() const { return file; }

private:
    struct Frame { juce::Image image; double time; };

    void run() override;
    void emitVideo (double untilSeconds);
    void convertAndWrite (const juce::Image&, juce::int64 index);

    AmpProcessor& processor;
    Mp4Writer writer;
    juce::File file;
    double sourceRate = 48000.0;
    int outRate = 48000;
    juce::int64 audioWritten = 0, nextFrame = 0;
    std::atomic<bool> finishing { false }, failed { false };
    std::atomic<double> pictureDelay { 0.1 };

    juce::CriticalSection frameLock;
    std::deque<Frame> frames;
    juce::Image current;

    // Resampling when the audio device isn't at 44.1 or 48 kHz (the AAC encoder takes only those).
    juce::LagrangeInterpolator interpolators[2];
    std::vector<float> pending[2];
    double owed = 0.0;
    juce::String finishError;
};
}
