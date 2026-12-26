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
#include "CameraCanvas.h"

#include <deque>
#include <map>
#include <utility>

namespace shred
{
class VideoRecorder : private juce::Thread
{
public:
    explicit VideoRecorder (AmpProcessor&);
    ~VideoRecorder() override;

    static constexpr int framesPerSecond = 30;   // the default; setFrameRate() before start() changes it

    void setFrameRate (int fps) { frameRate = juce::jlimit (15, 120, fps); }
    int getFrameRate() const { return frameRate; }

    /** Opens the file. The canvas is the picture size; `layout` says where each camera sits (last in front); each seed is a
        camera's first picture, which the file shows until that camera delivers the next one. Returns an error text, or empty. */
    juce::String start (const juce::File& mp4, int canvasWidth, int canvasHeight, const std::vector<Placement>& layout,
                        const std::vector<std::pair<int, juce::Image>>& seeds);

    /** From a camera, any thread. `clock` is the take's clock when it arrived, in seconds (see tapSeconds()). */
    void pushFrame (int camera, const juce::Image&, double clock);

    /** The cameras may be moved, resized or reordered during the take. */
    void setLayout (const std::vector<Placement>&);

    /** Seconds of the take's clock now (what pushFrame wants). */
    double tapSeconds() const;

    /** Call after the processor's recording has stopped: writes what is left and closes the file. Returns an error text, or empty. */
    juce::String stop();

    /** How far late the picture is shown, in seconds, to make up for the camera's delay (0.1 s by default, can be negative). */
    void setPictureDelay (double seconds) { pictureDelay.store (seconds); }

    bool hasFailed() const { return failed.load(); }

    /** How the cameras' pictures were used, for checking a take: `drawn` pictures put on the canvas (one per camera per tick),
        `repeated` of those the same picture as the tick before (the camera was late), `skipped` pictures that arrived but were
        never shown (the camera was faster than the file, or bunched up). */
    struct Stats { int drawn = 0, repeated = 0, skipped = 0; double composeMs = 0.0, writeMs = 0.0; int ticks = 0; };
    Stats getStats() const { return { statDrawn.load(), statRepeated.load(), statSkipped.load(), statComposeUs.load() / 1000.0, statWriteUs.load() / 1000.0, statTicks.load() }; }
    juce::File getFile() const { return file; }

private:
    struct Frame { juce::Image image; double time; bool shown = false; };

    void run() override;
    void emitVideo (double untilSeconds);
    void compose (double t);
    void convertAndWrite (const juce::Image&, juce::int64 index);

    AmpProcessor& processor;
    Mp4Writer writer;
    juce::File file;
    int frameRate = framesPerSecond;
    double sourceRate = 48000.0;
    int outRate = 48000;
    juce::int64 audioWritten = 0, nextFrame = 0;
    std::atomic<bool> finishing { false }, failed { false };
    std::atomic<double> pictureDelay { 0.1 };
    std::atomic<int> statDrawn { 0 }, statRepeated { 0 }, statSkipped { 0 }, statTicks { 0 };
    std::atomic<double> statComposeUs { 0.0 }, statWriteUs { 0.0 };
    std::map<int, const void*> lastShown;

    juce::CriticalSection frameLock;
    std::map<int, std::deque<Frame>> frames;   // by camera
    std::vector<Placement> layout;
    juce::Image canvas;

    // Resampling when the audio device isn't at 44.1 or 48 kHz (the AAC encoder takes only those).
    juce::LagrangeInterpolator interpolators[2];
    std::vector<float> pending[2];
    double owed = 0.0;
    juce::String finishError;
};
}
