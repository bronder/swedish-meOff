/*
    RecorderSounds.h -- the recorded instrument sounds of the recorder's drums and keys (Source/sounds: FLAC files and sounds.json, built into the
    program as BinaryData by cmake/FoundryArt.cmake). They come from open-licence recordings: see Source/sounds/README.md.

    Decoding all of it takes a moment, so it is done once, the first time the recorder opens. The decoded sets are kept for as long as the program runs,
    which is why the audio thread may hold plain pointers to them.
*/
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>

#include <BinaryData.h>
#include <map>
#include <memory>

#include "dsp/fx/Multitrack.h"

namespace amp
{
class RecorderSounds
{
public:
    static RecorderSounds& instance()
    {
        static RecorderSounds sounds;
        return sounds;
    }

    /** Decodes everything (once). Message thread. Returns false if the sounds could not be read, and then the recorder plays its synthesised ones. */
    bool load()
    {
        if (loaded)
            return ! sets.empty();

        loaded = true;
        int size = 0;
        const char* text = BinaryData::getNamedResource ("sounds_json", size);

        if (text == nullptr)
            return false;

        const auto root = juce::JSON::parse (juce::String::fromUTF8 (text, size));
        const auto* all = root.getProperty ("sets", {}).getDynamicObject();

        if (all == nullptr)
            return false;

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        for (const auto& entry : all->getProperties())
        {
            auto set = std::make_unique<fx::SampleSet>();
            set->layers = juce::jmax (1, (int) entry.value.getProperty ("layers", 1));
            set->roundRobins = juce::jmax (1, (int) entry.value.getProperty ("roundRobins", 1));
            set->releaseSeconds = (float) (double) entry.value.getProperty ("release", 0.3);

            if (const auto* zones = entry.value.getProperty ("zones", {}).getArray())
            {
                for (const auto& zv : *zones)
                {
                    const auto name = zv.getProperty ("file", {}).toString() + "_flac";
                    int bytes = 0;
                    const char* data = BinaryData::getNamedResource (name.toRawUTF8(), bytes);

                    if (data == nullptr)
                        continue;

                    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (data, (size_t) bytes, false)));

                    if (reader == nullptr || reader->lengthInSamples <= 0)
                        continue;

                    juce::AudioBuffer<float> buffer ((int) juce::jmax (2u, reader->numChannels), (int) reader->lengthInSamples);
                    reader->read (&buffer, 0, (int) reader->lengthInSamples, 0, true, true);

                    fx::SampleZone z;
                    z.rate = reader->sampleRate;
                    z.layer = (int) zv.getProperty ("layer", 0);
                    z.roundRobin = (int) zv.getProperty ("rr", 0);
                    z.rootKey = (float) (double) zv.getProperty ("root", 60);
                    z.loKey = (int) zv.getProperty ("lo", 0);
                    z.hiKey = (int) zv.getProperty ("hi", 127);
                    z.tuneCents = (float) (double) zv.getProperty ("tune", 0.0);
                    z.gain = juce::Decibels::decibelsToGain ((float) (double) zv.getProperty ("gainDb", 0.0));
                    const int n = buffer.getNumSamples();
                    z.left.assign (buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
                    z.right.assign (buffer.getReadPointer (reader->numChannels > 1 ? 1 : 0), buffer.getReadPointer (reader->numChannels > 1 ? 1 : 0) + n);
                    set->zones.push_back (std::move (z));
                }
            }

            if (! set->zones.empty())
                sets[entry.name.toString()] = std::move (set);
        }

        return ! sets.empty();
    }

    const fx::SampleSet* find (const juce::String& name) const
    {
        const auto it = sets.find (name);
        return it != sets.end() ? it->second.get() : nullptr;
    }

    /** Gives the recorder's drums and keys their recordings (whatever is missing keeps its synthesised sound). Safe to call again. */
    void attach (fx::Multitrack& recorder)
    {
        if (! load())
            return;

        auto& d = recorder.drums();
        d.setKit (fx::Drums::Kick, find ("kick"));
        d.setKit (fx::Drums::Snare, find ("snare"));
        d.setKit (fx::Drums::HatClosed, find ("hatc"));
        d.setKit (fx::Drums::HatOpen, find ("hato"));
        d.setKit (fx::Drums::Tom, find ("tom1"));
        d.setKit (fx::Drums::TomLow, find ("tom2"));
        d.setKit (fx::Drums::Ride, find ("ride"));
        d.setKit (fx::Drums::Crash, find ("crash"));

        auto& k = recorder.keys();
        k.setSamples (fx::Keys::Piano, find ("piano"));
        k.setSamples (fx::Keys::Rhodes, find ("wurlitzer"));
    }

    int setCount() const { return (int) sets.size(); }

private:
    RecorderSounds() = default;
    bool loaded = false;
    std::map<juce::String, std::unique_ptr<fx::SampleSet>> sets;
};
}
