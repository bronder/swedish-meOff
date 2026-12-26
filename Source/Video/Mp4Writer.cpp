#include "Mp4Writer.h"

#if JUCE_WINDOWS
 #include <juce_core/juce_core.h>
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mfreadwrite.h>
 #include <mferror.h>
 #include <wrl/client.h>

 #pragma comment (lib, "mfplat.lib")
 #pragma comment (lib, "mfreadwrite.lib")
 #pragma comment (lib, "mfuuid.lib")
#endif

namespace shred
{
#if JUCE_WINDOWS
using Microsoft::WRL::ComPtr;

struct Mp4Writer::Impl
{
    bool started = false, writing = false;
    ComPtr<IMFSinkWriter> sink;
    DWORD videoStream = 0, audioStream = 0;
    std::vector<juce::uint8> scratch;
};

namespace
{
bool ok (HRESULT hr) { return SUCCEEDED (hr); }

ComPtr<IMFSample> makeSample (const void* data, DWORD bytes, LONGLONG time, LONGLONG duration, std::vector<juce::uint8>* scratch = nullptr)
{
    juce::ignoreUnused (scratch);
    ComPtr<IMFMediaBuffer> buffer;

    if (! ok (MFCreateMemoryBuffer (bytes, &buffer)))
        return {};

    BYTE* dest = nullptr;

    if (! ok (buffer->Lock (&dest, nullptr, nullptr)))
        return {};

    if (data != nullptr)
        memcpy (dest, data, bytes);

    buffer->Unlock();
    buffer->SetCurrentLength (bytes);

    ComPtr<IMFSample> sample;

    if (! ok (MFCreateSample (&sample)))
        return {};

    sample->AddBuffer (buffer.Get());
    sample->SetSampleTime (time);
    sample->SetSampleDuration (duration);
    return sample;
}
}

Mp4Writer::Mp4Writer() : impl (std::make_unique<Impl>()) {}

Mp4Writer::~Mp4Writer()
{
    finish();
}

juce::String Mp4Writer::open (const juce::File& file, int width, int height, int framesPerSecond, int audioSampleRate)
{
    w = width & ~1;
    h = height & ~1;
    fps = framesPerSecond;
    rate = audioSampleRate;

    if (w < 16 || h < 16)
        return "The camera's picture is too small.";

    if (! ok (MFStartup (MF_VERSION)))
        return "Windows' media components aren't available on this PC.";

    impl->started = true;

    ComPtr<IMFAttributes> attrs;
    MFCreateAttributes (&attrs, 2);
    attrs->SetUINT32 (MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, FALSE);
    attrs->SetUINT32 (MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);

    if (! ok (MFCreateSinkWriterFromURL (file.getFullPathName().toWideCharPointer(), nullptr, attrs.Get(), &impl->sink)))
        return "Couldn't create the video file.";

    // Video: H.264 out, plain RGB in.
    ComPtr<IMFMediaType> vOut, vIn;
    MFCreateMediaType (&vOut);
    vOut->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    vOut->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_H264);
    vOut->SetUINT32 (MF_MT_AVG_BITRATE, (UINT32) juce::jlimit (1500000.0, 12000000.0, (double) w * h * fps * 0.12));
    vOut->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize (vOut.Get(), MF_MT_FRAME_SIZE, (UINT32) w, (UINT32) h);
    MFSetAttributeRatio (vOut.Get(), MF_MT_FRAME_RATE, (UINT32) fps, 1);
    MFSetAttributeRatio (vOut.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

    if (! ok (impl->sink->AddStream (vOut.Get(), &impl->videoStream)))
        return "This PC has no H.264 video encoder (Windows N editions need the Media Feature Pack).";

    MFCreateMediaType (&vIn);
    vIn->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
    vIn->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    vIn->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize (vIn.Get(), MF_MT_FRAME_SIZE, (UINT32) w, (UINT32) h);
    MFSetAttributeRatio (vIn.Get(), MF_MT_FRAME_RATE, (UINT32) fps, 1);
    MFSetAttributeRatio (vIn.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    vIn->SetUINT32 (MF_MT_DEFAULT_STRIDE, (UINT32) (w * 4));   // positive: bottom-up rows, as RGB32 is by default

    if (! ok (impl->sink->SetInputMediaType (impl->videoStream, vIn.Get(), nullptr)))
        return "Couldn't set up the video encoder.";

    // Audio: AAC out, 16-bit PCM in.
    ComPtr<IMFMediaType> aOut, aIn;
    MFCreateMediaType (&aOut);
    aOut->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    aOut->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
    aOut->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    aOut->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
    aOut->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    aOut->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);   // 192 kbit/s
    aOut->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 1);
    aOut->SetUINT32 (MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29);

    if (! ok (impl->sink->AddStream (aOut.Get(), &impl->audioStream)))
        return "This PC has no AAC audio encoder.";

    MFCreateMediaType (&aIn);
    aIn->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    aIn->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
    aIn->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    aIn->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
    aIn->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    aIn->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
    aIn->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) rate * 4);

    if (! ok (impl->sink->SetInputMediaType (impl->audioStream, aIn.Get(), nullptr)))
        return "Couldn't set up the audio encoder.";

    if (! ok (impl->sink->BeginWriting()))
        return "Couldn't start writing the video file.";

    impl->writing = true;
    return {};
}

bool Mp4Writer::writeVideo (const juce::uint8* pixels, int bytesPerPixel, int rowBytes, int sourceHeight, juce::int64 frameIndex)
{
    if (! impl->writing || (bytesPerPixel != 3 && bytesPerPixel != 4))
        return false;

    auto& frame = impl->scratch;
    frame.resize ((size_t) w * (size_t) h * 4);

    // Top-down in, bottom-up out; a frame taller than the (even) size loses its last row, a wider one its last column.
    juce::ignoreUnused (sourceHeight);

    for (int y = 0; y < h; ++y)
    {
        const juce::uint8* src = pixels + (size_t) y * (size_t) rowBytes;
        juce::uint8* dst = frame.data() + (size_t) (h - 1 - y) * (size_t) w * 4;

        if (bytesPerPixel == 4)
        {
            memcpy (dst, src, (size_t) w * 4);
        }
        else
        {
            for (int x = 0; x < w; ++x)
            {
                dst[0] = src[0];
                dst[1] = src[1];
                dst[2] = src[2];
                dst[3] = 255;
                src += 3;
                dst += 4;
            }
        }
    }

    const LONGLONG time = (LONGLONG) (frameIndex * 10000000LL / fps);
    const LONGLONG next = (LONGLONG) ((frameIndex + 1) * 10000000LL / fps);
    auto sample = makeSample (frame.data(), (DWORD) frame.size(), time, next - time);
    return sample != nullptr && ok (impl->sink->WriteSample (impl->videoStream, sample.Get()));
}

bool Mp4Writer::writeAudio (const juce::int16* interleaved, int frames, juce::int64 firstFrame)
{
    if (! impl->writing || frames <= 0)
        return false;

    const LONGLONG time = (LONGLONG) (firstFrame * 10000000LL / rate);
    const LONGLONG duration = (LONGLONG) ((juce::int64) frames * 10000000LL / rate);
    auto sample = makeSample (interleaved, (DWORD) frames * 4, time, duration);
    return sample != nullptr && ok (impl->sink->WriteSample (impl->audioStream, sample.Get()));
}

juce::String Mp4Writer::finish()
{
    juce::String error;

    if (impl->writing)
    {
        impl->writing = false;

        if (! ok (impl->sink->Finalize()))
            error = "The video file couldn't be finished.";
    }

    impl->sink.Reset();

    if (impl->started)
    {
        impl->started = false;
        MFShutdown();
    }

    return error;
}

#else

struct Mp4Writer::Impl {};
Mp4Writer::Mp4Writer() {}
Mp4Writer::~Mp4Writer() {}
juce::String Mp4Writer::open (const juce::File&, int, int, int, int) { return "Video recording is only available on Windows."; }
bool Mp4Writer::writeVideo (const juce::uint8*, int, int, int, juce::int64) { return false; }
bool Mp4Writer::writeAudio (const juce::int16*, int, juce::int64) { return false; }
juce::String Mp4Writer::finish() { return {}; }
#endif
}
