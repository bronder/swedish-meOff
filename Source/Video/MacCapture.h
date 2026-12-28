/*
    MacCapture.h -- a webcam read through AVFoundation, for the one thing JUCE's camera class can't do on a Mac: choose the
    frame rate (it takes the camera's default, usually 30 pictures a second). Used for rates above 30; everything else
    goes through juce::CameraDevice as before. The Mac counterpart of MfCapture.h.

    The camera is found again by its name (and, when two cameras share one, by its place among those) because JUCE
    and AVFoundation both list the cameras by name. Pictures arrive on a private queue, are copied into a top-down
    juce::Image and handed to the sink.
*/
#pragma once

#include <juce_graphics/juce_graphics.h>

#include <functional>
#include <memory>

namespace shred
{
class MacCapture
{
public:
    using Sink = std::function<void (const juce::Image&)>;

    MacCapture();
    ~MacCapture();

    /** Opens the `nth` camera called `name` (0 for the first) at the largest picture within maxW x maxH that does at least
        `wantedFps`. Returns an error text, or empty. */
    juce::String open (const juce::String& name, int nth, int maxW, int maxH, int wantedFps, Sink newSink);
    void close();

    int getRate() const;            // the rate asked of the camera once open
    int getWidth() const;
    int getHeight() const;
    bool hasFailed() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
