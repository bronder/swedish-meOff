/*
    CameraFeed.h -- a webcam, open only while the recording window wants it. The pictures go to a callback (any thread)
    and the newest one is kept for the preview.
*/
#pragma once

#include <juce_video/juce_video.h>

#include <functional>

namespace shred
{
class CameraFeed : private juce::CameraDevice::Listener
{
public:
    CameraFeed() = default;
    ~CameraFeed() override { close(); }

    static juce::StringArray cameras() { return juce::CameraDevice::getAvailableDevices(); }

    /** Opens camera `index`; `hd` asks for up to 1280 x 720, otherwise up to 640 x 480. Returns an error text, or empty. */
    juce::String open (int index, bool hd)
    {
        close();
        const int maxW = hd ? 1280 : 640, maxH = hd ? 720 : 480;
        camera.reset (juce::CameraDevice::openDevice (index, 320, 240, maxW, maxH));

        if (camera == nullptr)
            return "The camera couldn't be opened. Another program may be using it.";

        camera->onErrorOccurred = [this] (const juce::String& e) { errorText = e; failed = true; };
        failed = false;
        camera->addListener (this);
        return {};
    }

    void close()
    {
        if (camera != nullptr)
        {
            camera->removeListener (this);
            camera.reset();
        }

        const juce::ScopedLock lock (lock_);
        latest = {};
        count = 0;
    }

    bool isOpen() const { return camera != nullptr; }
    bool hasFailed() const { return failed; }
    juce::String getName() const { return camera != nullptr ? camera->getName() : juce::String(); }

    juce::Image newest() const { const juce::ScopedLock lock (lock_); return latest; }
    int framesSeen() const { const juce::ScopedLock lock (lock_); return count; }

    /** Called with each picture on the camera's thread. Set it before the pictures should matter; clear it with {}. */
    void setCallback (std::function<void (const juce::Image&)> f)
    {
        const juce::ScopedLock lock (lock_);
        callback = std::move (f);
    }

private:
    void imageReceived (const juce::Image& image) override
    {
        std::function<void (const juce::Image&)> f;

        {
            const juce::ScopedLock lock (lock_);
            latest = image;
            ++count;
            f = callback;
        }

        if (f)
            f (image);
    }

    std::unique_ptr<juce::CameraDevice> camera;
    mutable juce::CriticalSection lock_;
    juce::Image latest;
    int count = 0;
    bool failed = false;
    juce::String errorText;
    std::function<void (const juce::Image&)> callback;
};
}
