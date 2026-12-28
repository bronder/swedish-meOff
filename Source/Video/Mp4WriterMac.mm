/*
    Mp4WriterMac.mm -- the macOS side of Mp4Writer: H.264 + AAC in an MP4 through AVFoundation (AVAssetWriter), so no video
    library has to be built or shipped. Same promise as the Windows one: pictures and sound are stamped with their positions on
    the take's clock. Compiled with ARC (see CMakeLists.txt).
*/
#include "Mp4Writer.h"

#include <juce_audio_formats/juce_audio_formats.h>

#if JUCE_MAC

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

namespace shred
{
namespace
{
NSURL* urlFor (const juce::File& f) { return [NSURL fileURLWithPath: [NSString stringWithUTF8String: f.getFullPathName().toRawUTF8()]]; }

// Waits (briefly) for an input to take more data. A real-time input says no when the encoder is behind.
bool waitReady (AVAssetWriterInput* input, AVAssetWriter* writer)
{
    for (int i = 0; i < 4000; ++i)
    {
        if (writer.status == AVAssetWriterStatusFailed)
            return false;

        if (input.readyForMoreMediaData)
            return true;

        juce::Thread::sleep (1);
    }

    return false;
}

NSDictionary* aacSettings (int rate)
{
    return @{ AVFormatIDKey: @(kAudioFormatMPEG4AAC), AVSampleRateKey: @(rate), AVNumberOfChannelsKey: @2, AVEncoderBitRateKey: @192000 };
}

// Interleaved 16-bit stereo -> a CMSampleBuffer stamped `firstFrame` samples after the start (caller releases it with CFRelease).
CMSampleBufferRef makeAudioBuffer (const juce::int16* data, int frames, juce::int64 firstFrame, int rate)
{
    AudioStreamBasicDescription asbd {};
    asbd.mSampleRate = rate;
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
    asbd.mBytesPerPacket = 4;
    asbd.mFramesPerPacket = 1;
    asbd.mBytesPerFrame = 4;
    asbd.mChannelsPerFrame = 2;
    asbd.mBitsPerChannel = 16;

    CMAudioFormatDescriptionRef format = nullptr;

    if (CMAudioFormatDescriptionCreate (kCFAllocatorDefault, &asbd, 0, nullptr, 0, nullptr, nullptr, &format) != noErr)
        return nullptr;

    const size_t bytes = (size_t) frames * 4;
    CMBlockBufferRef block = nullptr;
    CMSampleBufferRef sample = nullptr;

    if (CMBlockBufferCreateWithMemoryBlock (kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes, kCMBlockBufferAssureMemoryNowFlag, &block) == noErr
        && CMBlockBufferReplaceDataBytes (data, block, 0, bytes) == noErr)
    {
        CMAudioSampleBufferCreateReadyWithPacketDescriptions (kCFAllocatorDefault, block, format, frames, CMTimeMake (firstFrame, rate), nullptr, &sample);
    }

    if (block != nullptr)
        CFRelease (block);

    CFRelease (format);
    return sample;
}
}

struct Mp4Writer::Impl
{
    AVAssetWriter* writer = nil;
    AVAssetWriterInput* video = nil;
    AVAssetWriterInput* audio = nil;
    AVAssetWriterInputPixelBufferAdaptor* adaptor = nil;
    bool writing = false;
};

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

    file.deleteFile();   // AVAssetWriter refuses to overwrite

    NSError* error = nil;
    impl->writer = [[AVAssetWriter alloc] initWithURL: urlFor (file) fileType: AVFileTypeMPEG4 error: &error];

    if (impl->writer == nil)
        return "Couldn't create the video file.";

    const double bitrate = juce::jlimit (1500000.0, 24000000.0, (double) w * h * fps * 0.12);
    NSDictionary* videoSettings = @{ AVVideoCodecKey: AVVideoCodecTypeH264, AVVideoWidthKey: @(w), AVVideoHeightKey: @(h),
                                     AVVideoCompressionPropertiesKey: @{ AVVideoAverageBitRateKey: @(bitrate),
                                                                         AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
                                                                         AVVideoExpectedSourceFrameRateKey: @(fps),
                                                                         AVVideoMaxKeyFrameIntervalKey: @(fps * 2) } };
    impl->video = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeVideo outputSettings: videoSettings];
    impl->video.expectsMediaDataInRealTime = YES;
    impl->adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput: impl->video
                                                                                   sourcePixelBufferAttributes: @{ (id) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
                                                                                                                   (id) kCVPixelBufferWidthKey: @(w), (id) kCVPixelBufferHeightKey: @(h) }];

    impl->audio = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeAudio outputSettings: aacSettings (rate)];
    impl->audio.expectsMediaDataInRealTime = YES;

    if (! [impl->writer canAddInput: impl->video] || ! [impl->writer canAddInput: impl->audio])
        return "This Mac couldn't set up the H.264 or AAC encoder.";

    [impl->writer addInput: impl->video];
    [impl->writer addInput: impl->audio];

    if (! [impl->writer startWriting])
        return "Couldn't start writing the video file.";

    [impl->writer startSessionAtSourceTime: kCMTimeZero];
    impl->writing = true;
    return {};
}

bool Mp4Writer::writeVideo (const juce::uint8* pixels, int bytesPerPixel, int rowBytes, int sourceHeight, juce::int64 frameIndex)
{
    juce::ignoreUnused (sourceHeight);

    if (! impl->writing || (bytesPerPixel != 3 && bytesPerPixel != 4) || ! waitReady (impl->video, impl->writer))
        return false;

    CVPixelBufferRef buffer = nullptr;

    if (CVPixelBufferPoolCreatePixelBuffer (kCFAllocatorDefault, impl->adaptor.pixelBufferPool, &buffer) != kCVReturnSuccess || buffer == nullptr)
        return false;

    CVPixelBufferLockBaseAddress (buffer, 0);
    auto* base = (juce::uint8*) CVPixelBufferGetBaseAddress (buffer);
    const size_t stride = CVPixelBufferGetBytesPerRow (buffer);

    for (int y = 0; y < h; ++y)
    {
        const juce::uint8* src = pixels + (size_t) y * (size_t) rowBytes;
        juce::uint8* dst = base + (size_t) y * stride;

        if (bytesPerPixel == 4)
        {
            memcpy (dst, src, (size_t) w * 4);
        }
        else
        {
            for (int x = 0; x < w; ++x, src += 3, dst += 4)
            {
                dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = 255;
            }
        }
    }

    CVPixelBufferUnlockBaseAddress (buffer, 0);
    const bool ok = [impl->adaptor appendPixelBuffer: buffer withPresentationTime: CMTimeMake (frameIndex, fps)];
    CVPixelBufferRelease (buffer);
    return ok;
}

bool Mp4Writer::writeAudio (const juce::int16* interleaved, int frames, juce::int64 firstFrame)
{
    if (! impl->writing || frames <= 0 || ! waitReady (impl->audio, impl->writer))
        return false;

    auto* sample = makeAudioBuffer (interleaved, frames, firstFrame, rate);

    if (sample == nullptr)
        return false;

    const bool ok = [impl->audio appendSampleBuffer: sample];
    CFRelease (sample);
    return ok;
}

juce::String Mp4Writer::finish()
{
    juce::String error;

    if (impl->writing)
    {
        impl->writing = false;
        [impl->video markAsFinished];
        [impl->audio markAsFinished];
        dispatch_semaphore_t done = dispatch_semaphore_create (0);
        [impl->writer finishWritingWithCompletionHandler: ^{ dispatch_semaphore_signal (done); }];
        dispatch_semaphore_wait (done, dispatch_time (DISPATCH_TIME_NOW, 60 * NSEC_PER_SEC));

        if (impl->writer.status != AVAssetWriterStatusCompleted)
            error = "The video file couldn't be finished.";
    }

    impl->writer = nil;
    impl->video = nil;
    impl->audio = nil;
    impl->adaptor = nil;
    return error;
}

juce::String Mp4Writer::remuxWithSound (const juce::File& source, const juce::File& wav, double gainDb, const juce::File& dest)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> audio (formats.createReaderFor (wav));

    if (audio == nullptr)
        return "The take's WAV couldn't be read.";

    AVURLAsset* asset = [AVURLAsset URLAssetWithURL: urlFor (source) options: nil];
    NSArray<AVAssetTrack*>* tracks = [asset tracksWithMediaType: AVMediaTypeVideo];

    if (tracks.count == 0)
        return "The video has no picture track.";

    AVAssetTrack* track = tracks.firstObject;
    NSError* error = nil;
    AVAssetReader* reader = [AVAssetReader assetReaderWithAsset: asset error: &error];
    AVAssetReaderTrackOutput* readerOut = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack: track outputSettings: nil];   // the picture as it is, not decoded

    if (reader == nil || ! [reader canAddOutput: readerOut])
        return "The video couldn't be read back.";

    [reader addOutput: readerOut];

    dest.deleteFile();
    AVAssetWriter* writer = [[AVAssetWriter alloc] initWithURL: urlFor (dest) fileType: AVFileTypeMPEG4 error: &error];

    if (writer == nil)
        return "Couldn't create the louder video file.";

    CMFormatDescriptionRef hint = (__bridge CMFormatDescriptionRef) track.formatDescriptions.firstObject;
    AVAssetWriterInput* videoIn = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeVideo outputSettings: nil sourceFormatHint: hint];
    const int rate = audio->sampleRate > 46000.0 && audio->sampleRate < 50000.0 ? 48000 : audio->sampleRate > 43000.0 && audio->sampleRate < 45000.0 ? 44100 : 48000;
    AVAssetWriterInput* audioIn = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeAudio outputSettings: aacSettings (rate)];

    videoIn.expectsMediaDataInRealTime = YES;   // otherwise the writer holds the picture back until sound has been written
    audioIn.expectsMediaDataInRealTime = YES;

    if (! [writer canAddInput: videoIn] || ! [writer canAddInput: audioIn])
        return "Couldn't set up the louder video file.";

    [writer addInput: videoIn];
    [writer addInput: audioIn];

    if (! [reader startReading] || ! [writer startWriting])
        return "Couldn't start writing the louder video file.";

    [writer startSessionAtSourceTime: kCMTimeZero];

    const float gain = (float) std::pow (10.0, gainDb / 20.0);
    const double ratio = audio->sampleRate / (double) rate;
    const bool resample = std::abs (ratio - 1.0) > 1.0e-6;
    juce::LagrangeInterpolator interpolators[2];
    std::vector<float> pending[2];
    juce::AudioBuffer<float> chunk (2, 4096);
    std::vector<float> outL (6000), outR (6000);
    std::vector<juce::int16> interleaved (12000);
    juce::int64 readPos = 0, written = 0;
    bool audioDone = false, failed = false;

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
                auto* sample = makeAudioBuffer (interleaved.data(), produced, written, rate);

                if (sample == nullptr || ! waitReady (audioIn, writer) || ! [audioIn appendSampleBuffer: sample])
                    failed = true;

                if (sample != nullptr)
                    CFRelease (sample);

                written += produced;
            }
        }
    };

    while (CMSampleBufferRef sample = [readerOut copyNextSampleBuffer])
    {
        feedAudio (CMTimeGetSeconds (CMSampleBufferGetPresentationTimeStamp (sample)));
        const bool ok = ! failed && waitReady (videoIn, writer) && [videoIn appendSampleBuffer: sample];
        CFRelease (sample);

        if (! ok)
            return "Couldn't write the louder video file.";
    }

    if (reader.status == AVAssetReaderStatusFailed)
        return "The video couldn't be read back.";

    feedAudio (1.0e12);

    if (failed)
        return "Couldn't write the sound into the louder video file.";

    [videoIn markAsFinished];
    [audioIn markAsFinished];
    dispatch_semaphore_t done = dispatch_semaphore_create (0);
    [writer finishWritingWithCompletionHandler: ^{ dispatch_semaphore_signal (done); }];
    dispatch_semaphore_wait (done, dispatch_time (DISPATCH_TIME_NOW, 120 * NSEC_PER_SEC));

    if (writer.status != AVAssetWriterStatusCompleted)
        return "The louder video file couldn't be finished.";

    return {};
}
}

#endif
