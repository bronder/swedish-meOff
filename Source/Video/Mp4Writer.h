/*
    Mp4Writer.h -- writes an MP4 file (H.264 video, AAC audio) through Windows' own Media Foundation encoders, so no
    video library has to be built or shipped. Frames and audio are handed over with their positions on the take's
    clock, so the two stay in step. On other systems open() just reports that video isn't available.
*/
#pragma once

#include <juce_core/juce_core.h>

namespace shred
{
class Mp4Writer
{
public:
    Mp4Writer();
    ~Mp4Writer();

    /** Opens the file. width and height are rounded down to even numbers (see width()/height()). Returns an error text, or empty. */
    juce::String open (const juce::File&, int width, int height, int framesPerSecond, int audioSampleRate);

    int width() const { return w; }
    int height() const { return h; }

    /** One picture, `frameIndex` frames after the start. `pixels` is top-down (the picture right way up), 3 (BGR) or 4 (BGRA) bytes a pixel. */
    bool writeVideo (const juce::uint8* pixels, int bytesPerPixel, int rowBytes, int sourceHeight, juce::int64 frameIndex);

    /** Interleaved 16-bit stereo, the first frame being `firstFrame` samples after the start. */
    bool writeAudio (const juce::int16* interleaved, int frames, juce::int64 firstFrame);

    /** Writes the end of the file. Returns an error text, or empty. */
    juce::String finish();

    /** Makes `dest` from `source`'s picture (copied as it is, not re-encoded) and the sound of `wav` turned up by `gainDb`.
        Used to give a take its louder soundtrack. Returns an error text, or empty. */
    static juce::String remuxWithSound (const juce::File& source, const juce::File& wav, double gainDb, const juce::File& dest);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    int w = 0, h = 0, fps = 30, rate = 48000;
};
}
