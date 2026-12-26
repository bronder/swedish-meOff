#include "Normalize.h"

#include <cmath>

namespace shred
{
NormalizeResult measureTake (const juce::File& wav)
{
    NormalizeResult result;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (wav));

    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        result.note = "The take couldn't be read.";
        return result;
    }

    const int window = juce::jmax (1, juce::roundToInt (reader->sampleRate * 0.4));
    const int block = 16384;
    juce::AudioBuffer<float> buffer ((int) reader->numChannels, block);

    double peak = 0.0, windowPower = 0.0, playingPower = 0.0;
    juce::int64 windowCount = 0, playingWindows = 0;
    int inWindow = 0;

    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += block)
    {
        const int n = (int) juce::jmin ((juce::int64) block, reader->lengthInSamples - pos);
        reader->read (&buffer, 0, n, pos, true, true);

        for (int i = 0; i < n; ++i)
        {
            double power = 0.0;

            for (int c = 0; c < buffer.getNumChannels(); ++c)
            {
                const double v = buffer.getSample (c, i);
                peak = juce::jmax (peak, std::abs (v));
                power += v * v;
            }

            windowPower += power / (double) buffer.getNumChannels();

            if (++inWindow == window)
            {
                const double mean = windowPower / (double) window;

                if (mean > 3.0e-6)   // above about -55 dBFS RMS: something is being played
                {
                    playingPower += mean;
                    ++playingWindows;
                }

                ++windowCount;
                windowPower = 0.0;
                inWindow = 0;
            }
        }
    }

    result.peakDb = peak > 0.0 ? 20.0 * std::log10 (peak) : -200.0;

    if (playingWindows == 0 || result.peakDb < quietestPeakDb)
    {
        result.note = "The take is too quiet to turn up without bringing up the hiss, so it was left as it is.";
        return result;
    }

    result.measured = true;
    result.loudnessDb = 10.0 * std::log10 (playingPower / (double) playingWindows);
    const double forLoudness = targetLoudnessDb - result.loudnessDb;
    const double forPeak = peakCeilingDb - result.peakDb;
    const double gain = juce::jlimit (0.0, maxGainDb, juce::jmin (forLoudness, forPeak));

    if (gain < 0.5)
    {
        result.note = forPeak < 0.5 && forLoudness >= 0.5 ? "The take is already as loud as it can be without clipping."
                                                          : "The take is already loud enough.";
        return result;
    }

    result.gainDb = gain;
    return result;
}

juce::String applyGainToWav (const juce::File& wav, double gainDb)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (wav));

    if (reader == nullptr)
        return "The take couldn't be read.";

    const auto temp = wav.getSiblingFile (wav.getFileNameWithoutExtension() + " (louder).tmp");
    temp.deleteFile();

    {
        auto stream = temp.createOutputStream();

        if (stream == nullptr)
            return "Couldn't write next to the take.";

        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (stream.get(), reader->sampleRate, reader->numChannels, 24, {}, 0));

        if (writer == nullptr)
            return "Couldn't write the louder take.";

        stream.release();

        const float gain = (float) std::pow (10.0, gainDb / 20.0);
        const int block = 16384;
        juce::AudioBuffer<float> buffer ((int) reader->numChannels, block);

        for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += block)
        {
            const int n = (int) juce::jmin ((juce::int64) block, reader->lengthInSamples - pos);
            reader->read (&buffer, 0, n, pos, true, true);
            buffer.applyGain (0, n, gain);

            for (int c = 0; c < buffer.getNumChannels(); ++c)   // the ceiling makes this a no-op; it is only a seatbelt
                juce::FloatVectorOperations::clip (buffer.getWritePointer (c), buffer.getReadPointer (c), -1.0f, 1.0f, n);

            if (! writer->writeFromAudioSampleBuffer (buffer, 0, n))
            {
                writer.reset();
                temp.deleteFile();
                return "Couldn't write the louder take (is the disk full?).";
            }
        }
    }

    reader.reset();

    if (! temp.moveFileTo (wav))
    {
        temp.deleteFile();
        return "Couldn't replace the take with the louder one.";
    }

    return {};
}
}
