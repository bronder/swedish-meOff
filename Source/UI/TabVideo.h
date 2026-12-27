/* TabVideo -- shows a take's video on the Tab page: any moment on request, kept ready by a thread of its own.

   Windows Media Foundation does the decoding (the same library the recorder writes with). The message thread asks for a time
   with setTime(); the thread seeks or reads forward to that frame and keeps the newest picture, shrunk to at most 960 pixels
   wide, for frame() to hand out. Nothing here waits for the picture, so the interface never stalls on the video. */
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <memory>

namespace ui
{
class TabVideo : private juce::Thread
{
public:
    TabVideo();
    ~TabVideo() override;

    /** Opens a video file. False if it can't be read. Message thread. */
    bool open (const juce::File& file);
    void close();
    bool isOpen() const { return opened; }

    int width() const { return fullWidth; }            // the video's own size
    int height() const { return fullHeight; }
    double fps() const { return frameRate; }
    double duration() const { return seconds; }

    /** Ask for the picture at this time (seconds). */
    void setTime (double timeSeconds) { wanted.store (timeSeconds); notify(); }

    /** The newest picture the thread has ready (maybe a moment behind the time asked for), and the time it belongs to. */
    juce::Image frame (double* timeOfFrame = nullptr) const;

private:
    void run() override;

    struct Reader;
    std::unique_ptr<Reader> reader;
    bool opened = false;
    int fullWidth = 0, fullHeight = 0;
    double frameRate = 0.0, seconds = 0.0;
    std::atomic<double> wanted { 0.0 };
    std::atomic<bool> reopen { false };
    juce::File fileToOpen;
    mutable juce::SpinLock lock;
    juce::Image latest;
    double latestTime = 0.0;
};
}
