/*
    MfCapture.h -- a webcam read through Windows' Media Foundation, for the one thing JUCE's camera class can't do: choose
    the frame rate. (It always takes the camera's default, usually 30 pictures a second.) Used for 60 fps; everything
    else goes through juce::CameraDevice as before.

    The camera is found again by its device path (JUCE's DirectShow list and Media Foundation's list can be in a
    different order, the path is the same). Pictures arrive on a Media Foundation thread, are converted to a top-down
    juce::Image and handed to the sink.
*/
#pragma once

#include <juce_graphics/juce_graphics.h>

#include <atomic>
#include <functional>

#if JUCE_WINDOWS
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mfreadwrite.h>
 #include <wrl/client.h>
 #pragma comment (lib, "mfplat.lib")
 #pragma comment (lib, "mfreadwrite.lib")
 #pragma comment (lib, "mfuuid.lib")
 #pragma comment (lib, "mf.lib")

namespace shred
{
class MfCapture : public IMFSourceReaderCallback
{
public:
    using Sink = std::function<void (const juce::Image&)>;

    /** The part of a device path that is the same in DirectShow's and Media Foundation's names for one camera. */
    static juce::String keyOf (const juce::String& path)
    {
        return path.toLowerCase().upToFirstOccurrenceOf ("#{", false, false);
    }

    /** Opens the camera whose key it is, at the largest picture within maxW x maxH that does `fps`. Returns an error text, or empty. */
    juce::String open (const juce::String& deviceKey, int maxW, int maxH, int wantedFps, Sink newSink)
    {
        close();

        if (FAILED (MFStartup (MF_VERSION)))
            return "Windows' camera interface isn't available.";

        started = true;
        Microsoft::WRL::ComPtr<IMFAttributes> search;
        MFCreateAttributes (&search, 1);
        search->SetGUID (MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        IMFActivate** devices = nullptr;
        UINT32 count = 0;
        MFEnumDeviceSources (search.Get(), &devices, &count);

        for (UINT32 d = 0; d < count && source == nullptr; ++d)
        {
            WCHAR* link = nullptr;
            UINT32 len = 0;

            if (SUCCEEDED (devices[d]->GetAllocatedString (MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, &link, &len)))
            {
                if (keyOf (juce::String (link)) == deviceKey)
                    devices[d]->ActivateObject (IID_PPV_ARGS (&source));

                CoTaskMemFree (link);
            }
        }

        for (UINT32 d = 0; d < count; ++d)
            devices[d]->Release();

        CoTaskMemFree (devices);

        if (source == nullptr)
            return "Windows' camera interface couldn't find this camera.";

        Microsoft::WRL::ComPtr<IMFAttributes> readerAttributes;
        MFCreateAttributes (&readerAttributes, 3);
        readerAttributes->SetUnknown (MF_SOURCE_READER_ASYNC_CALLBACK, static_cast<IMFSourceReaderCallback*> (this));
        readerAttributes->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

        if (FAILED (MFCreateSourceReaderFromMediaSource (source.Get(), readerAttributes.Get(), &reader)))
        {
            close();
            return "Windows' camera interface couldn't start reading this camera.";
        }

        const int limits[][2] = { { maxW, maxH }, { 1280, 720 }, { 1920, 1080 }, { 1920, 1440 } };
        bool chosen = false;

        for (const auto& limit : limits)
            if ((chosen = chooseType (limit[0], limit[1], wantedFps)))
                break;

        if (! chosen)
        {
            close();
            return "This camera doesn't offer " + juce::String (wantedFps) + " pictures a second.";
        }

        // The converted picture: RGB, the same size and rate.
        Microsoft::WRL::ComPtr<IMFMediaType> out;
        MFCreateMediaType (&out);
        out->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
        out->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);

        if (FAILED (reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, out.Get())))
        {
            close();
            return "Windows couldn't convert this camera's pictures.";
        }

        Microsoft::WRL::ComPtr<IMFMediaType> current;
        reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current);
        UINT32 w = 0, h = 0, num = 0, den = 1;
        MFGetAttributeSize (current.Get(), MF_MT_FRAME_SIZE, &w, &h);
        MFGetAttributeRatio (current.Get(), MF_MT_FRAME_RATE, &num, &den);
        width = (int) w;
        height = (int) h;
        rate = den != 0 ? (int) std::lround ((double) num / (double) den) : 0;
        defaultStride = (LONG) MFGetAttributeUINT32 (current.Get(), MF_MT_DEFAULT_STRIDE, 0);

        {
            const juce::ScopedLock lock (sinkLock);
            sink = std::move (newSink);
        }

        closing = false;
        failedFlag = false;

        if (FAILED (reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, nullptr, nullptr, nullptr)))
        {
            close();
            return "The camera couldn't be started.";
        }

        return {};
    }

    void close()
    {
        closing = true;

        {
            const juce::ScopedLock lock (sinkLock);
            sink = {};
        }

        if (reader != nullptr)
        {
            flushed = false;

            if (SUCCEEDED (reader->Flush ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM)))
                for (int i = 0; i < 100 && ! flushed.load(); ++i)
                    juce::Thread::sleep (20);
        }

        if (source != nullptr)
            source->Shutdown();

        reader.Reset();
        source.Reset();

        if (started)
        {
            MFShutdown();
            started = false;
        }
    }

    ~MfCapture() { close(); }

    bool isOpen() const { return reader != nullptr; }
    bool hasFailed() const { return failedFlag.load(); }
    int getWidth() const { return width; }
    int getHeight() const { return height; }
    int getRate() const { return rate; }

    // IUnknown
    STDMETHODIMP QueryInterface (REFIID riid, void** ppv) override
    {
        if (riid == IID_IUnknown || riid == __uuidof (IMFSourceReaderCallback))
        {
            *ppv = static_cast<IMFSourceReaderCallback*> (this);
            AddRef();
            return S_OK;
        }

        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_ (ULONG) AddRef() override { return (ULONG) ++refs; }
    STDMETHODIMP_ (ULONG) Release() override { const long n = --refs; if (n == 0) delete this; return (ULONG) n; }

    // IMFSourceReaderCallback
    STDMETHODIMP OnReadSample (HRESULT status, DWORD, DWORD flags, LONGLONG, IMFSample* sample) override
    {
        if (closing.load())
            return S_OK;

        if (FAILED (status) || (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)) != 0)
        {
            failedFlag = true;
            return S_OK;
        }

        if (sample != nullptr)
            deliver (sample);

        if (! closing.load() && reader != nullptr)
            reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, nullptr, nullptr, nullptr);

        return S_OK;
    }

    STDMETHODIMP OnEvent (DWORD, IMFMediaEvent*) override { return S_OK; }
    STDMETHODIMP OnFlush (DWORD) override { flushed = true; return S_OK; }

private:
    // Picks the camera's own picture type: the biggest size within the limit that reaches `wanted` pictures a second, then sets that rate.
    bool chooseType (int maxW, int maxH, int wanted)
    {
        Microsoft::WRL::ComPtr<IMFMediaType> best;
        double bestScore = -1.0;

        for (DWORD i = 0;; ++i)
        {
            Microsoft::WRL::ComPtr<IMFMediaType> type;

            if (FAILED (reader->GetNativeMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, i, &type)))
                break;

            UINT32 w = 0, h = 0, num = 0, den = 1;
            MFGetAttributeSize (type.Get(), MF_MT_FRAME_SIZE, &w, &h);
            MFGetAttributeRatio (type.Get(), MF_MT_FRAME_RATE_RANGE_MAX, &num, &den);
            const double maxRate = den != 0 ? (double) num / (double) den : 0.0;
            GUID sub {};
            type->GetGUID (MF_MT_SUBTYPE, &sub);

            // The camera's own compressed pictures take the least from the USB connection; uncompressed ones are the fallback.
            const double kind = sub == MFVideoFormat_MJPG ? 3.0 : sub == MFVideoFormat_NV12 ? 2.0 : sub == MFVideoFormat_YUY2 ? 1.0 : 0.0;

            if (kind == 0.0 || w == 0 || h == 0 || (int) w > maxW || (int) h > maxH || (int) w < (int) h || maxRate + 0.5 < (double) wanted)
                continue;

            const double score = (double) w * (double) h * 10.0 + kind;

            if (score > bestScore)
            {
                bestScore = score;
                best = type;
            }
        }

        if (best == nullptr)
            return false;

        MFSetAttributeRatio (best.Get(), MF_MT_FRAME_RATE, (UINT32) wanted, 1);
        return SUCCEEDED (reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, best.Get()));
    }

    void deliver (IMFSample* sample)
    {
        Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;

        if (FAILED (sample->ConvertToContiguousBuffer (&buffer)))
            return;

        BYTE* scan0 = nullptr;
        LONG pitch = 0;
        bool locked2D = false;
        Microsoft::WRL::ComPtr<IMF2DBuffer> twoD;

        if (SUCCEEDED (buffer.As (&twoD)) && SUCCEEDED (twoD->Lock2D (&scan0, &pitch)))
        {
            locked2D = true;   // scan0 is the top row; the pitch is negative if the rows are stored bottom-up
        }
        else
        {
            BYTE* data = nullptr;

            if (FAILED (buffer->Lock (&data, nullptr, nullptr)))
                return;

            // A plain buffer: RGB32's default is bottom-up, unless the type said otherwise.
            pitch = defaultStride != 0 ? defaultStride : -(LONG) (width * 4);
            scan0 = pitch < 0 ? data + (ptrdiff_t) (height - 1) * (-pitch) : data;
        }

        juce::Image image (juce::Image::RGB, width, height, false, juce::SoftwareImageType());
        {
            juce::Image::BitmapData out (image, juce::Image::BitmapData::writeOnly);

            for (int y = 0; y < height; ++y)
            {
                const BYTE* src = scan0 + (ptrdiff_t) y * pitch;
                auto* dst = out.getLinePointer (y);

                for (int x = 0; x < width; ++x, src += 4, dst += out.pixelStride)
                {
                    dst[0] = src[0];
                    dst[1] = src[1];
                    dst[2] = src[2];
                }
            }
        }

        if (locked2D)
            twoD->Unlock2D();
        else
            buffer->Unlock();

        Sink f;

        {
            const juce::ScopedLock lock (sinkLock);
            f = sink;
        }

        if (f)
            f (image);
    }

    Microsoft::WRL::ComPtr<IMFMediaSource> source;
    Microsoft::WRL::ComPtr<IMFSourceReader> reader;
    std::atomic<long> refs { 1 };
    std::atomic<bool> closing { false }, flushed { false }, failedFlag { false };
    juce::CriticalSection sinkLock;
    Sink sink;
    int width = 0, height = 0, rate = 0;
    LONG defaultStride = 0;
    bool started = false;
};
}
#endif
