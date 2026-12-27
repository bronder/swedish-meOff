/* TakePlayer -- plays a recorded take (a WAV) through the amp's output, for the Tab page, and plays one test note.

   It adds to the output after the recording has taken its samples, like the metronome's click, so what it plays is never in
   a take. Slow speeds resample like a tape (the pitch drops); the Tab page says so. Loading happens on the message thread;
   process() is for the audio thread (no allocation, no waiting: if the message thread is just swapping the take, one block is skipped). */
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>

class TakePlayer
{
public:
    void prepare (double deviceRate) { rate = deviceRate; }

    bool load (const juce::File& wav)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (wav));

        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 60 * 60 * 96000LL)
            return false;

        auto data = std::make_shared<juce::AudioBuffer<float>> (2, (int) reader->lengthInSamples);
        reader->read (data.get(), 0, (int) reader->lengthInSamples, 0, true, true);

        if (reader->numChannels == 1)
            data->copyFrom (1, 0, *data, 0, 0, data->getNumSamples());

        playing.store (false);
        {
            const juce::SpinLock::ScopedLockType lock (swap);
            buffer = data;
            takeRate = reader->sampleRate;
        }
        position.store (0.0);
        return true;
    }

    void unload()
    {
        playing.store (false);
        const juce::SpinLock::ScopedLockType lock (swap);
        buffer.reset();
        position.store (0.0);
    }

    bool isLoaded() const { const juce::SpinLock::ScopedLockType lock (swap); return buffer != nullptr; }
    double lengthSeconds() const { const juce::SpinLock::ScopedLockType lock (swap); return buffer != nullptr ? (double) buffer->getNumSamples() / takeRate : 0.0; }

    void play (bool on) { playing.store (on); }
    bool isPlaying() const { return playing.load(); }
    void seek (double seconds) { position.store (juce::jmax (0.0, seconds) * takeRateAtomic()); }
    double positionSeconds() const { return position.load() / takeRateAtomic(); }
    void setSpeed (float s) { speed.store (juce::jlimit (0.25f, 2.0f, s)); }
    void setLoop (bool on, double fromSeconds, double toSeconds) { loopFrom.store (fromSeconds); loopTo.store (toSeconds); loopOn.store (on && toSeconds > fromSeconds); }

    /** One plucked-sounding test note, for hearing what a fix would sound like. */
    void playNote (int midi) { noteRequest.store (midi + 1); }

    void process (float* const* channels, int numChannels, int numSamples)
    {
        const int request = noteRequest.exchange (0);

        if (request > 0)
        {
            noteHz = 440.0 * std::pow (2.0, (request - 1 - 69) / 12.0);
            notePhase = 0.0;
            noteAge = 0;
            noteOn = true;
        }

        if (noteOn)
        {
            const double rise = 0.004 * rate, decay = std::exp (-1.0 / (0.55 * rate));
            const double step = 2.0 * juce::MathConstants<double>::pi * noteHz / rate;

            for (int i = 0; i < numSamples && noteOn; ++i)
            {
                const double env = std::pow (decay, (double) noteAge) * juce::jmin (1.0, (double) noteAge / rise);
                const float s = (float) (0.22 * env * (std::sin (notePhase) + 0.45 * std::sin (2.0 * notePhase) + 0.2 * std::sin (3.0 * notePhase)));

                for (int c = 0; c < numChannels; ++c)
                    channels[c][i] += s;

                notePhase += step;
                ++noteAge;

                if (env < 1.0e-4 && noteAge > (juce::int64) rise)
                    noteOn = false;
            }
        }

        if (! playing.load())
            return;

        const juce::SpinLock::ScopedTryLockType lock (swap);

        if (! lock.isLocked() || buffer == nullptr)
            return;

        const int length = buffer->getNumSamples();
        const double step = takeRate / rate * (double) speed.load();
        double pos = position.load();
        const bool loop = loopOn.load();
        const double loopStart = loopFrom.load() * takeRate, loopEnd = loopTo.load() * takeRate;
        const float* left = buffer->getReadPointer (0);
        const float* right = buffer->getReadPointer (1);

        for (int i = 0; i < numSamples; ++i)
        {
            if (loop && pos >= loopEnd)
                pos = loopStart;

            const int i0 = (int) pos;

            if (i0 >= length - 1)
            {
                playing.store (false);
                pos = (double) length - 1.0;
                break;
            }

            const float frac = (float) (pos - (double) i0);
            const float l = left[i0] + (left[i0 + 1] - left[i0]) * frac;
            const float r = right[i0] + (right[i0 + 1] - right[i0]) * frac;
            channels[0][i] += 0.9f * l;

            if (numChannels > 1)
                channels[1][i] += 0.9f * r;

            pos += step;
        }

        position.store (pos);
    }

private:
    double takeRateAtomic() const { return takeRate > 0.0 ? takeRate : 44100.0; }

    double rate = 44100.0, takeRate = 44100.0;
    mutable juce::SpinLock swap;
    std::shared_ptr<juce::AudioBuffer<float>> buffer;
    std::atomic<bool> playing { false }, loopOn { false };
    std::atomic<double> position { 0.0 }, loopFrom { 0.0 }, loopTo { 0.0 };
    std::atomic<float> speed { 1.0f };
    std::atomic<int> noteRequest { 0 };
    double noteHz = 440.0, notePhase = 0.0;
    juce::int64 noteAge = 0;
    bool noteOn = false;
};
