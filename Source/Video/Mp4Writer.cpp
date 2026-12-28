#include "Mp4Writer.h"

#include <juce_audio_formats/juce_audio_formats.h>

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
    vOut->SetUINT32 (MF_MT_AVG_BITRATE, (UINT32) juce::jlimit (1500000.0, 24000000.0, (double) w * h * fps * 0.12));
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
    vIn->SetUINT32 (MF_MT_DEFAULT_STRIDE, (UINT32) (w * 4));   // positive: the top row comes first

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

    // Top-down in and top-down out: the input type's stride is positive, which is how Media Foundation says "top row first".
    // A frame taller than the (even) size loses its last row, a wider one its last column.
    juce::ignoreUnused (sourceHeight);

    for (int y = 0; y < h; ++y)
    {
        const juce::uint8* src = pixels + (size_t) y * (size_t) rowBytes;
        juce::uint8* dst = frame.data() + (size_t) y * (size_t) w * 4;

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


juce::String Mp4Writer::remuxWithSound (const juce::File& source, const juce::File& wav, double gainDb, const juce::File& dest)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> audio (formats.createReaderFor (wav));

    if (audio == nullptr)
        return "The take's WAV couldn't be read.";

    if (! ok (MFStartup (MF_VERSION)))
        return "Windows' media components aren't available on this PC.";

    struct Shutdown { ~Shutdown() { MFShutdown(); } } shutdown;

    ComPtr<IMFSourceReader> reader;

    if (! ok (MFCreateSourceReaderFromURL (source.getFullPathName().toWideCharPointer(), nullptr, &reader)))
        return "The video couldn't be read back.";

    reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
    reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

    ComPtr<IMFMediaType> videoType;

    if (! ok (reader->GetNativeMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &videoType)))
        return "The video has no picture track.";

    ComPtr<IMFAttributes> attrs;
    MFCreateAttributes (&attrs, 2);
    attrs->SetUINT32 (MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, FALSE);
    attrs->SetUINT32 (MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);

    ComPtr<IMFSinkWriter> sink;

    if (! ok (MFCreateSinkWriterFromURL (dest.getFullPathName().toWideCharPointer(), nullptr, attrs.Get(), &sink)))
        return "Couldn't create the louder video file.";

    DWORD videoStream = 0, audioStream = 0;

    // The picture goes through untouched: the same type in and out.
    if (! ok (sink->AddStream (videoType.Get(), &videoStream)) || ! ok (sink->SetInputMediaType (videoStream, videoType.Get(), nullptr)))
        return "Couldn't copy the picture into the louder video file.";

    const int rate = audio->sampleRate > 46000.0 && audio->sampleRate < 50000.0 ? 48000 : audio->sampleRate > 43000.0 && audio->sampleRate < 45000.0 ? 44100 : 48000;

    ComPtr<IMFMediaType> aOut, aIn;
    MFCreateMediaType (&aOut);
    aOut->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    aOut->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
    aOut->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    aOut->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
    aOut->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    aOut->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
    aOut->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 1);
    aOut->SetUINT32 (MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29);
    MFCreateMediaType (&aIn);
    aIn->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    aIn->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
    aIn->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    aIn->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
    aIn->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    aIn->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
    aIn->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) rate * 4);

    if (! ok (sink->AddStream (aOut.Get(), &audioStream)) || ! ok (sink->SetInputMediaType (audioStream, aIn.Get(), nullptr)))
        return "Couldn't set up the sound for the louder video file.";

    if (! ok (sink->BeginWriting()))
        return "Couldn't start writing the louder video file.";

    // The sound: read the WAV, turn it up, bring it to 44.1 or 48 kHz if it is at another rate, and feed it in step with the picture.
    const float gain = (float) std::pow (10.0, gainDb / 20.0);
    const double ratio = audio->sampleRate / (double) rate;
    const bool resample = std::abs (ratio - 1.0) > 1.0e-6;
    juce::LagrangeInterpolator interpolators[2];
    std::vector<float> pending[2];
    juce::AudioBuffer<float> chunk (2, 4096);
    std::vector<float> outL (6000), outR (6000);
    std::vector<juce::int16> interleaved (12000);
    juce::int64 readPos = 0, written = 0;
    bool audioDone = false;
    bool failed = false;

    auto feedAudio = [&] (double untilSeconds)
    {
        while (! audioDone && (double) written / (double) rate < untilSeconds && ! failed)
        {
            const int n = (int) juce::jmin ((juce::int64) 4096, audio->lengthInSamples - readPos);

            if (n <= 0)
            {
                audioDone = true;
                break;
            }

            chunk.clear();
            audio->read (&chunk, 0, n, readPos, true, true);
            readPos += n;

            if (audio->numChannels == 1)
                chunk.copyFrom (1, 0, chunk, 0, 0, n);

            int produced = 0;

            for (int c = 0; c < 2; ++c)
                chunk.applyGain (c, 0, n, gain);

            if (! resample)
            {
                std::copy (chunk.getReadPointer (0), chunk.getReadPointer (0) + n, outL.begin());
                std::copy (chunk.getReadPointer (1), chunk.getReadPointer (1) + n, outR.begin());
                produced = n;
            }
            else
            {
                pending[0].insert (pending[0].end(), chunk.getReadPointer (0), chunk.getReadPointer (0) + n);
                pending[1].insert (pending[1].end(), chunk.getReadPointer (1), chunk.getReadPointer (1) + n);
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
                auto sample = makeSample (interleaved.data(), (DWORD) produced * 4, (LONGLONG) (written * 10000000LL / rate),
                                          (LONGLONG) ((juce::int64) produced * 10000000LL / rate));

                if (sample == nullptr || ! ok (sink->WriteSample (audioStream, sample.Get())))
                    failed = true;

                written += produced;
            }
        }
    };

    for (;;)
    {
        DWORD flags = 0;
        LONGLONG time = 0;
        ComPtr<IMFSample> sample;

        if (! ok (reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &time, &sample)))
            return "The video couldn't be read back.";

        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
            break;

        if (sample == nullptr)
            continue;

        feedAudio ((double) time / 1.0e7);

        if (failed || ! ok (sink->WriteSample (videoStream, sample.Get())))
            return "Couldn't write the louder video file.";
    }

    feedAudio (1.0e12);   // the rest of the sound

    if (failed)
        return "Couldn't write the sound into the louder video file.";

    if (! ok (sink->Finalize()))
        return "The louder video file couldn't be finished.";

    return {};
}

#elif ! JUCE_MAC   // macOS: Mp4WriterMac.mm

struct Mp4Writer::Impl {};
Mp4Writer::Mp4Writer() {}
Mp4Writer::~Mp4Writer() {}
juce::String Mp4Writer::open (const juce::File&, int, int, int, int) { return "Video recording is only available on Windows and macOS."; }
bool Mp4Writer::writeVideo (const juce::uint8*, int, int, int, juce::int64) { return false; }
bool Mp4Writer::writeAudio (const juce::int16*, int, juce::int64) { return false; }
juce::String Mp4Writer::finish() { return {}; }
juce::String Mp4Writer::remuxWithSound (const juce::File&, const juce::File&, double, const juce::File&) { return "Video recording is only available on Windows and macOS."; }
#endif
}
