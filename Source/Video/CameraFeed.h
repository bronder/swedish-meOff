/*
    CameraFeed.h -- a webcam, open only while the recording window wants it. The pictures go to a callback (any thread)
    and the newest one is kept for the preview.
*/
#pragma once

#include <juce_video/juce_video.h>

#include "MfCapture.h"
#if JUCE_MAC
 #include "MacCapture.h"
#endif
#if JUCE_WINDOWS
 #include <dshow.h>
 #pragma comment (lib, "strmiids.lib")
#endif

#include <functional>

namespace shred
{
class CameraFeed : private juce::CameraDevice::Listener
{
public:
    CameraFeed() = default;
    ~CameraFeed() override { close(); }

    static juce::StringArray cameras() { return juce::CameraDevice::getAvailableDevices(); }

    /** Opens camera `index`; `quality` 2 asks for up to 1920 x 1080, 1 for up to 1280 x 720, 0 for up to 640 x 480. Returns an error text, or empty.
        `fps` above 30 goes through Windows' Media Foundation or the Mac's AVFoundation (JUCE's camera class can't choose a rate); if the camera
        can't do it, it is opened at its usual rate instead and fpsInUse() says so. */
    juce::String open (int index, int quality, int fps = 30)
    {
        close();
        rateInUse = 30;
        failed = false;

#if JUCE_WINDOWS
        if (fps > 30)
        {
            const auto key = devicePathKey (index);

            if (key.isNotEmpty())
            {
                mf.Attach (new MfCapture());
                const auto error = mf->open (key, quality >= 2 ? 1920 : quality == 1 ? 1280 : 960, quality >= 2 ? 1080 : quality == 1 ? 720 : 540, fps, [this] (const juce::Image& image) { deliver (image); });

                if (error.isEmpty())
                {
                    rateInUse = juce::jmax (1, mf->getRate());
                    return {};
                }

                mf.Reset();
            }
        }
#elif JUCE_MAC
        if (fps > 30)
        {
            const auto names = cameras();

            if (juce::isPositiveAndBelow (index, names.size()))
            {
                int nth = 0;

                for (int i = 0; i < index; ++i)
                    if (names[i] == names[index])
                        ++nth;

                mac = std::make_unique<MacCapture>();
                const auto error = mac->open (names[index], nth, quality >= 2 ? 1920 : quality == 1 ? 1280 : 960, quality >= 2 ? 1080 : quality == 1 ? 720 : 540, fps, [this] (const juce::Image& image) { deliver (image); });

                if (error.isEmpty())
                {
                    rateInUse = juce::jmax (1, mac->getRate());
                    return {};
                }

                mac.reset();
            }
        }
#else
        juce::ignoreUnused (fps);
#endif
        // Cameras differ in the sizes they offer, so each wish falls back to something wider rather than failing.
        struct Range { int minW, minH, maxW, maxH; };
        const bool hd = quality >= 1;
        const Range wishes[] = { quality >= 2 ? Range { 1280, 720, 1920, 1080 } : hd ? Range { 640, 360, 1280, 720 } : Range { 320, 240, 640, 480 },
                                 quality >= 2 ? Range { 1, 1, 1920, 1080 }      : hd ? Range { 1, 1, 1280, 720 }     : Range { 1, 1, 960, 540 },
                                 Range { 1, 1, 1280, 720 },
                                 Range { 1, 1, 1920, 1080 },
                                 Range { 1, 1, 4096, 4096 } };

        for (const auto& w : wishes)
        {
            camera.reset (juce::CameraDevice::openDevice (index, w.minW, w.minH, w.maxW, w.maxH));

            if (camera != nullptr)
                break;
        }

        if (camera == nullptr)
            return "The camera couldn't be opened. Another program may be using it.";

        camera->onErrorOccurred = [this] (const juce::String& e) { errorText = e; failed = true; };
        failed = false;
        camera->addListener (this);
        return {};
    }

    /** The pictures a second the open camera really delivers: 30, or 60 when asked for and the camera did it. */
    int fpsInUse() const { return rateInUse; }

    void close()
    {
#if JUCE_WINDOWS
        if (mf != nullptr)
        {
            mf->close();
            mf.Reset();
        }
#elif JUCE_MAC
        mac.reset();
#endif

        if (camera != nullptr)
        {
            camera->removeListener (this);
            camera.reset();
        }

        const juce::ScopedLock lock (lock_);
        latest = {};
        count = 0;
    }

    bool isOpen() const
    {
#if JUCE_WINDOWS
        if (mf != nullptr)
            return true;
#elif JUCE_MAC
        if (mac != nullptr)
            return true;
#endif
        return camera != nullptr;
    }

    bool hasFailed() const
    {
#if JUCE_WINDOWS
        if (mf != nullptr && mf->hasFailed())
            return true;
#elif JUCE_MAC
        if (mac != nullptr && mac->hasFailed())
            return true;
#endif
        return failed;
    }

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
    void imageReceived (const juce::Image& image) override { deliver (image); }

    void deliver (const juce::Image& image)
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

#if JUCE_WINDOWS
    // The same walk JUCE does through DirectShow's cameras, to find the one at `wanted` and read where it sits (its device path).
    static juce::String devicePathKey (int wanted)
    {
        Microsoft::WRL::ComPtr<ICreateDevEnum> devEnum;

        if (FAILED (CoCreateInstance (CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (devEnum.GetAddressOf()))))
            return {};

        Microsoft::WRL::ComPtr<IEnumMoniker> enumerator;

        if (FAILED (devEnum->CreateClassEnumerator (CLSID_VideoInputDeviceCategory, enumerator.GetAddressOf(), 0)) || enumerator == nullptr)
            return {};

        int index = 0;
        Microsoft::WRL::ComPtr<IMoniker> moniker;
        ULONG fetched = 0;

        while (enumerator->Next (1, moniker.ReleaseAndGetAddressOf(), &fetched) == S_OK)
        {
            Microsoft::WRL::ComPtr<IBaseFilter> filter;

            if (FAILED (moniker->BindToObject (nullptr, nullptr, __uuidof (IBaseFilter), (void**) filter.GetAddressOf())))
                continue;

            Microsoft::WRL::ComPtr<IPropertyBag> bag;

            if (FAILED (moniker->BindToStorage (nullptr, nullptr, IID_IPropertyBag, (void**) bag.GetAddressOf())))
                continue;

            VARIANT name;
            VariantInit (&name);
            name.vt = VT_BSTR;
            const bool named = SUCCEEDED (bag->Read (L"FriendlyName", &name, nullptr));
            VariantClear (&name);

            if (! named)
                continue;

            if (index == wanted)
            {
                VARIANT path;
                VariantInit (&path);
                path.vt = VT_BSTR;
                juce::String result;

                if (SUCCEEDED (bag->Read (L"DevicePath", &path, nullptr)) && path.bstrVal != nullptr)
                    result = MfCapture::keyOf (juce::String (path.bstrVal));

                VariantClear (&path);
                return result;
            }

            ++index;
        }

        return {};
    }

    Microsoft::WRL::ComPtr<MfCapture> mf;
#endif

#if JUCE_MAC
    std::unique_ptr<MacCapture> mac;
#endif

    int rateInUse = 30;
    std::unique_ptr<juce::CameraDevice> camera;
    mutable juce::CriticalSection lock_;
    juce::Image latest;
    int count = 0;
    bool failed = false;
    juce::String errorText;
    std::function<void (const juce::Image&)> callback;
};
}
