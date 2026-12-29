// MacCapture.mm -- see MacCapture.h.
#include "MacCapture.h"

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <atomic>
#include <cstring>

@interface ShredFrameSink : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
{
@public
    shred::MacCapture::Sink sink;
    std::atomic<int> width, height;
}
@end

@implementation ShredFrameSink
- (void) captureOutput: (AVCaptureOutput*) output didOutputSampleBuffer: (CMSampleBufferRef) buffer fromConnection: (AVCaptureConnection*) connection
{
    (void) output; (void) connection;
    CVImageBufferRef pixels = CMSampleBufferGetImageBuffer (buffer);

    if (pixels == nullptr || ! sink)
        return;

    CVPixelBufferLockBaseAddress (pixels, kCVPixelBufferLock_ReadOnly);
    const int w = (int) CVPixelBufferGetWidth (pixels), h = (int) CVPixelBufferGetHeight (pixels);
    const auto* src = static_cast<const uint8_t*> (CVPixelBufferGetBaseAddress (pixels));
    const size_t stride = CVPixelBufferGetBytesPerRow (pixels);
    width = w;
    height = h;

    if (src != nullptr && w > 0 && h > 0)
    {
        // BGRA in memory is what juce::Image's ARGB pixels are on a little-endian machine.
        juce::Image image (juce::Image::ARGB, w, h, false);
        juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);

        for (int y = 0; y < h; ++y)
            std::memcpy (data.getLinePointer (y), src + (size_t) y * stride, (size_t) w * 4);

        sink (image);
    }

    CVPixelBufferUnlockBaseAddress (pixels, kCVPixelBufferLock_ReadOnly);
}
@end

namespace shred
{
struct MacCapture::Impl
{
    AVCaptureSession* session = nil;
    AVCaptureDeviceInput* input = nil;
    AVCaptureVideoDataOutput* output = nil;
    ShredFrameSink* receiver = nil;
    dispatch_queue_t queue = nil;
    int rate = 0;
    std::atomic<bool> failed { false };
    id errorObserver = nil;
};

MacCapture::MacCapture() : impl (new Impl) {}
MacCapture::~MacCapture() { close(); }

int MacCapture::getRate() const   { return impl->rate; }
int MacCapture::getWidth() const  { return impl->receiver != nil ? impl->receiver->width.load() : 0; }
int MacCapture::getHeight() const { return impl->receiver != nil ? impl->receiver->height.load() : 0; }
bool MacCapture::hasFailed() const { return impl->failed.load(); }

juce::String MacCapture::open (const juce::String& name, int nth, int maxW, int maxH, int wantedFps, Sink newSink)
{
    close();
    @autoreleasepool
    {
        // The same list JUCE's camera class walks, so the names and their order agree.
        #pragma clang diagnostic push
        #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        NSArray<AVCaptureDevice*>* devices = [AVCaptureDevice devicesWithMediaType: AVMediaTypeVideo];
        #pragma clang diagnostic pop
        AVCaptureDevice* device = nil;
        int seen = 0;

        for (AVCaptureDevice* d in devices)
            if (juce::String::fromUTF8 ([d.localizedName UTF8String]) == name && seen++ == nth)
            {
                device = d;
                break;
            }

        if (device == nil)
            return "The Mac's camera interface couldn't find this camera.";

        // The biggest format inside the limit whose rate range reaches the wish.
        const int limits[][2] = { { maxW, maxH }, { 1280, 720 }, { 1920, 1080 }, { 1920, 1440 } };
        AVCaptureDeviceFormat* chosen = nil;

        for (const auto& limit : limits)
        {
            long bestArea = 0;

            for (AVCaptureDeviceFormat* f in device.formats)
            {
                const auto dims = CMVideoFormatDescriptionGetDimensions (f.formatDescription);

                if (dims.width > limit[0] || dims.height > limit[1])
                    continue;

                bool ok = false;

                for (AVFrameRateRange* r in f.videoSupportedFrameRateRanges)
                    ok = ok || (r.maxFrameRate >= wantedFps - 0.01 && r.minFrameRate <= wantedFps + 0.01);

                const long area = (long) dims.width * dims.height;

                if (ok && area > bestArea)
                {
                    bestArea = area;
                    chosen = f;
                }
            }

            if (chosen != nil)
                break;
        }

        if (chosen == nil)
            return "This camera doesn't offer " + juce::String (wantedFps) + " pictures a second.";

        NSError* error = nil;
        impl->input = [AVCaptureDeviceInput deviceInputWithDevice: device error: &error];

        if (impl->input == nil)
            return "The camera couldn't be opened. Another program may be using it.";

        impl->session = [[AVCaptureSession alloc] init];
        impl->output = [[AVCaptureVideoDataOutput alloc] init];
        impl->output.videoSettings = @{ (NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) };
        impl->output.alwaysDiscardsLateVideoFrames = YES;
        impl->receiver = [[ShredFrameSink alloc] init];
        impl->receiver->width = 0;
        impl->receiver->height = 0;
        impl->receiver->sink = std::move (newSink);
        impl->queue = dispatch_queue_create ("shred.maccapture", DISPATCH_QUEUE_SERIAL);
        [impl->output setSampleBufferDelegate: impl->receiver queue: impl->queue];

        if (! [impl->session canAddInput: impl->input] || ! [impl->session canAddOutput: impl->output])
        {
            close();
            return "The Mac's camera interface couldn't read this camera.";
        }

        [impl->session addInput: impl->input];
        [impl->session addOutput: impl->output];

        // On a Mac the session keeps whatever format the camera is set to once it is attached, so set it now.
        if (! [device lockForConfiguration: &error])
        {
            close();
            return "The Mac's camera interface couldn't set up this camera.";
        }

        device.activeFormat = chosen;
        const CMTime frame = CMTimeMake (1, wantedFps);
        device.activeVideoMinFrameDuration = frame;
        device.activeVideoMaxFrameDuration = frame;
        [device unlockForConfiguration];

        auto* flag = &impl->failed;
        impl->errorObserver = [[NSNotificationCenter defaultCenter] addObserverForName: AVCaptureSessionRuntimeErrorNotification
                                                                               object: impl->session queue: nil
                                                                           usingBlock: ^(NSNotification*) { flag->store (true); }];
        impl->rate = wantedFps;
        [impl->session startRunning];
        return {};
    }
}

void MacCapture::close()
{
    @autoreleasepool
    {
        if (impl->errorObserver != nil)
        {
            [[NSNotificationCenter defaultCenter] removeObserver: impl->errorObserver];
            impl->errorObserver = nil;
        }

        if (impl->session != nil)
            [impl->session stopRunning];

        if (impl->output != nil)
            [impl->output setSampleBufferDelegate: nil queue: nil];

        if (impl->queue != nil)
            dispatch_sync (impl->queue, ^{});   // a picture still being handed over finishes first

        if (impl->receiver != nil)
            impl->receiver->sink = nullptr;

        impl->session = nil;
        impl->input = nil;
        impl->output = nil;
        impl->receiver = nil;
        impl->queue = nil;
        impl->rate = 0;
        impl->failed = false;
    }
}
}
