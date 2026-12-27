#include "TabVideo.h"

#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>
#include <propvarutil.h>
#pragma comment (lib, "mfplat.lib")
#pragma comment (lib, "mfreadwrite.lib")
#pragma comment (lib, "mfuuid.lib")
#pragma comment (lib, "propsys.lib")

namespace ui
{
using Microsoft::WRL::ComPtr;

struct TabVideo::Reader
{
    ComPtr<IMFSourceReader> source;
    LONG stride = 0;
    int width = 0, height = 0;
    double position = -1.0;           // time of the last frame read
    bool haveFrame = false;
};

TabVideo::TabVideo() : juce::Thread ("Tab video") {}

TabVideo::~TabVideo()
{
    signalThreadShouldExit();
    notify();
    stopThread (3000);
}

bool TabVideo::open (const juce::File& file)
{
    close();
    CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    MFStartup (MF_VERSION);

    auto r = std::make_unique<Reader>();
    ComPtr<IMFAttributes> attributes;
    MFCreateAttributes (&attributes, 1);
    attributes->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

    if (FAILED (MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), attributes.Get(), &r->source)))
        return false;

    ComPtr<IMFMediaType> type;
    MFCreateMediaType (&type);
    type->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    type->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);

    if (FAILED (r->source->SetCurrentMediaType (MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, type.Get())))
        return false;

    r->source->SetStreamSelection (MF_SOURCE_READER_ALL_STREAMS, FALSE);
    r->source->SetStreamSelection (MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

    ComPtr<IMFMediaType> current;
    r->source->GetCurrentMediaType (MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current);
    UINT32 w = 0, h = 0, num = 0, den = 1, s = 0;
    MFGetAttributeSize (current.Get(), MF_MT_FRAME_SIZE, &w, &h);
    MFGetAttributeRatio (current.Get(), MF_MT_FRAME_RATE, &num, &den);
    r->stride = SUCCEEDED (current->GetUINT32 (MF_MT_DEFAULT_STRIDE, &s)) ? (LONG) s : (LONG) w * 4;
    r->width = (int) w;
    r->height = (int) h;

    PROPVARIANT duration;
    PropVariantInit (&duration);
    double length = 0.0;

    if (SUCCEEDED (r->source->GetPresentationAttribute (MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &duration)) && duration.vt == VT_UI8)
        length = (double) duration.uhVal.QuadPart / 1.0e7;

    PropVariantClear (&duration);

    if (w == 0 || h == 0)
        return false;

    fullWidth = r->width;
    fullHeight = r->height;
    frameRate = den != 0 && num != 0 ? (double) num / (double) den : 30.0;
    seconds = length;
    reader = std::move (r);
    opened = true;
    {
        const juce::SpinLock::ScopedLockType guard (lock);
        latest = {};
    }
    wanted.store (0.0);
    startThread (juce::Thread::Priority::normal);
    notify();
    return true;
}

void TabVideo::close()
{
    if (isThreadRunning())
    {
        signalThreadShouldExit();
        notify();
        stopThread (3000);
    }

    reader.reset();
    opened = false;
    fullWidth = fullHeight = 0;
    const juce::SpinLock::ScopedLockType guard (lock);
    latest = {};
}

juce::Image TabVideo::frame (double* timeOfFrame) const
{
    const juce::SpinLock::ScopedLockType guard (lock);

    if (timeOfFrame != nullptr)
        *timeOfFrame = latestTime;

    return latest;
}

void TabVideo::run()
{
    CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    MFStartup (MF_VERSION);
    double served = -1.0e9;

    while (! threadShouldExit())
    {
        const double target = wanted.load();

        if (reader == nullptr || std::abs (target - served) < 1.0e-6)
        {
            wait (200);
            continue;
        }

        served = target;
        auto& r = *reader;
        const double half = 0.5 / juce::jmax (1.0, frameRate);

        // A jump (backwards, or far ahead) is a seek; a step forward just reads on.
        if (! r.haveFrame || target < r.position - half || target > r.position + 1.0)
        {
            PROPVARIANT where;
            PropVariantInit (&where);
            where.vt = VT_I8;
            where.hVal.QuadPart = (LONGLONG) (juce::jmax (0.0, target) * 1.0e7);
            r.source->SetCurrentPosition (GUID_NULL, where);
            r.position = -1.0;
            r.haveFrame = false;
        }

        ComPtr<IMFSample> keep;
        double keepTime = 0.0;

        for (int guard = 0; guard < 600 && ! threadShouldExit(); ++guard)
        {
            DWORD flags = 0;
            LONGLONG stamp = 0;
            ComPtr<IMFSample> sample;

            if (FAILED (r.source->ReadSample (MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &stamp, &sample)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM))
                break;

            if (sample == nullptr)
                continue;

            keep = sample;
            keepTime = (double) stamp / 1.0e7;
            r.position = keepTime;
            r.haveFrame = true;

            if (keepTime >= target - half)
                break;
        }

        if (keep == nullptr)
            continue;

        // To a picture at most 960 wide (every second or third pixel: quick, and plenty for a small window).
        ComPtr<IMFMediaBuffer> buffer;
        keep->ConvertToContiguousBuffer (&buffer);
        BYTE* data = nullptr;
        DWORD length = 0;

        if (buffer == nullptr || FAILED (buffer->Lock (&data, nullptr, &length)))
            continue;

        const int shrink = juce::jmax (1, (r.width + 959) / 960);
        const int outW = r.width / shrink, outH = r.height / shrink;
        juce::Image image (juce::Image::ARGB, outW, outH, false);
        {
            juce::Image::BitmapData out (image, juce::Image::BitmapData::writeOnly);
            const int rowBytes = (int) (r.stride < 0 ? -r.stride : r.stride);

            for (int y = 0; y < outH; ++y)
            {
                const int sy = y * shrink;
                const BYTE* src = r.stride < 0 ? data + (size_t) (r.height - 1 - sy) * (size_t) rowBytes : data + (size_t) sy * (size_t) rowBytes;
                auto* dst = reinterpret_cast<juce::uint32*> (out.getLinePointer (y));

                for (int x = 0; x < outW; ++x)
                {
                    const BYTE* p = src + (size_t) x * (size_t) shrink * 4;
                    dst[x] = 0xff000000u | ((juce::uint32) p[2] << 16) | ((juce::uint32) p[1] << 8) | (juce::uint32) p[0];
                }
            }
        }
        buffer->Unlock();

        const juce::SpinLock::ScopedLockType guard (lock);
        latest = image;
        latestTime = keepTime;
    }

    MFShutdown();
}
}
