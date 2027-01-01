#include "RecorderSession.h"

namespace recorder
{
using amp::fx::Multitrack;

juce::File folder()
{
    // The checks point this somewhere of their own, so they never touch the player's session.
    const auto custom = juce::SystemStats::getEnvironmentVariable ("SHRED_RECORDER_FOLDER", {});

    if (custom.isNotEmpty())
        return juce::File (custom);

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("Recorder");
}

static juce::File trackFile (int t) { return folder().getChildFile ("track " + juce::String (t + 1) + ".wav"); }
static juce::File settingsFile() { return folder().getChildFile ("session.xml"); }

static float levelGain (float lv)
{
    return lv < 1.0f ? lv * 0.1259f : std::pow (10.0f, (lv - 7.0f) * 3.0f / 20.0f);
}

juce::String save (const Multitrack& m, const Settings& s)
{
    if (! folder().createDirectory())
        return "Could not make the folder " + folder().getFullPathName();

    juce::WavAudioFormat wav;

    for (int t = 0; t < Multitrack::tracks; ++t)
    {
        const auto file = trackFile (t);
        const auto frames = (int) std::min<int64_t> (m.usedFrames (t), m.capacityFrames());

        if (frames <= 0)
        {
            file.deleteFile();
            continue;
        }

        file.deleteFile();
        std::unique_ptr<juce::FileOutputStream> out (file.createOutputStream());

        if (out == nullptr)
            return "Could not write " + file.getFullPathName();

        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (out.get(), m.sampleRate(), 2, 24, {}, 0));

        if (writer == nullptr)
            return "Could not write " + file.getFullPathName();

        out.release();   // the writer owns the stream now
        const float* data[2] = { m.channel (t, 0), m.channel (t, 1) };

        if (! writer->writeFromFloatArrays (data, 2, frames))
            return "Could not write " + file.getFullPathName();
    }

    juce::XmlElement xml ("recorder");
    xml.setAttribute ("tempo", (double) s.tempo);
    xml.setAttribute ("bars", s.bars);
    xml.setAttribute ("loop", s.loop);
    xml.setAttribute ("loopStart", s.loopStart);
    xml.setAttribute ("loopEnd", s.loopEnd);
    xml.setAttribute ("countIn", s.countIn);
    xml.setAttribute ("click", s.clickDuring);
    xml.setAttribute ("nudgeMs", (double) s.nudgeMs);
    xml.setAttribute ("clickVolume", (double) s.clickVolume);
    xml.setAttribute ("backingLevels", 2);   // 2: drums and keys start at a quarter of the bar
    xml.setAttribute ("drumsOn", s.drumsOn);
    xml.setAttribute ("drumPattern", s.drumPattern);
    xml.setAttribute ("drumFill", s.drumFill);
    xml.setAttribute ("drumSwing", (double) s.drumSwing);
    xml.setAttribute ("drumLevel", (double) s.drumLevel);
    xml.setAttribute ("keysOn", s.keysOn);
    xml.setAttribute ("keysSound", s.keysSound);
    xml.setAttribute ("keysStyle", s.keysStyle);
    xml.setAttribute ("keysKey", s.keysKey);
    xml.setAttribute ("keysProgression", s.keysProgression);
    xml.setAttribute ("keysLevel", (double) s.keysLevel);
    {
        juce::StringArray list;
        for (int b = 0; b < amp::fx::Keys::maxBars; ++b) list.add (juce::String (s.chords[b]));
        xml.setAttribute ("chords", list.joinIntoString (","));
    }
    xml.setAttribute ("rate", m.sampleRate());

    for (int t = 0; t < Multitrack::tracks; ++t)
    {
        xml.setAttribute ("level" + juce::String (t), (double) s.levels[t]);
        xml.setAttribute ("mute" + juce::String (t), s.mutes[t]);
    }

    return xml.writeTo (settingsFile()) ? juce::String() : "Could not write the session settings";
}

bool load (Multitrack& m, Settings& s)
{
    const auto xml = juce::XmlDocument::parse (settingsFile());

    if (xml == nullptr || ! xml->hasTagName ("recorder"))
        return false;

    s.tempo = (float) xml->getDoubleAttribute ("tempo", 100.0);
    s.bars = juce::jlimit (1, 64, xml->getIntAttribute ("bars", 8));
    s.loop = xml->getBoolAttribute ("loop", false);
    s.loopStart = xml->getIntAttribute ("loopStart", 0);
    s.loopEnd = xml->getIntAttribute ("loopEnd", s.bars);
    s.countIn = xml->getBoolAttribute ("countIn", true);
    s.clickDuring = xml->getBoolAttribute ("click", true);
    s.nudgeMs = (float) xml->getDoubleAttribute ("nudgeMs", 0.0);
    s.clickVolume = (float) xml->getDoubleAttribute ("clickVolume", 7.0);
    s.drumsOn = xml->getBoolAttribute ("drumsOn", false);
    s.drumPattern = juce::jlimit (0, amp::fx::Drums::patternCount - 1, xml->getIntAttribute ("drumPattern", 0));
    s.drumFill = juce::jlimit (0, 16, xml->getIntAttribute ("drumFill", 0));
    s.drumSwing = (float) xml->getDoubleAttribute ("drumSwing", 0.0);
    s.drumLevel = (float) xml->getDoubleAttribute ("drumLevel", 2.5);
    s.keysOn = xml->getBoolAttribute ("keysOn", false);
    s.keysSound = juce::jlimit (0, amp::fx::Keys::soundCount - 1, xml->getIntAttribute ("keysSound", 1));
    s.keysStyle = juce::jlimit (0, amp::fx::Keys::styleCount - 1, xml->getIntAttribute ("keysStyle", 0));
    s.keysKey = juce::jlimit (0, 11, xml->getIntAttribute ("keysKey", 0));
    s.keysProgression = juce::jlimit (0, amp::fx::Keys::progressionCount - 1, xml->getIntAttribute ("keysProgression", 0));
    s.keysLevel = (float) xml->getDoubleAttribute ("keysLevel", 2.5);

    // A session saved before the levels started at a quarter of the bar still holds the old default of 6: start those at the new one.
    if (! xml->hasAttribute ("backingLevels"))
    {
        if (s.drumLevel == 6.0f) s.drumLevel = 2.5f;
        if (s.keysLevel == 6.0f) s.keysLevel = 2.5f;
    }
    {
        // A session saved before the keys existed has no chords: write the chosen progression.
        amp::fx::Keys fresh;
        fresh.fillProgression (s.keysKey, s.keysProgression);
        juce::StringArray list;
        list.addTokens (xml->getStringAttribute ("chords"), ",", "");
        for (int b = 0; b < amp::fx::Keys::maxBars; ++b)
            s.chords[b] = b < list.size() ? juce::jlimit (0, 96, list[b].getIntValue()) : fresh.getChord (b);
    }

    for (int t = 0; t < Multitrack::tracks; ++t)
    {
        s.levels[t] = (float) xml->getDoubleAttribute ("level" + juce::String (t), 7.0);
        s.mutes[t] = xml->getBoolAttribute ("mute" + juce::String (t), false);
    }

    // Takes recorded at another sample rate would play at the wrong speed; they are left on disk and not loaded.
    if (std::abs (xml->getDoubleAttribute ("rate", m.sampleRate()) - m.sampleRate()) > 0.5)
        return true;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    for (int t = 0; t < Multitrack::tracks; ++t)
    {
        const auto file = trackFile (t);

        if (! file.existsAsFile())
            continue;

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr || reader->sampleRate <= 0.0)
            continue;

        const auto frames = (int) std::min<juce::int64> (reader->lengthInSamples, m.capacityFrames());
        float* left = m.channelForLoad (t, 0);
        float* right = m.channelForLoad (t, 1);

        if (left == nullptr || right == nullptr)
            continue;

        juce::AudioBuffer<float> buffer (2, frames);
        reader->read (&buffer, 0, frames, 0, true, true);
        std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + frames, left);
        std::copy (buffer.getReadPointer (reader->numChannels > 1 ? 1 : 0), buffer.getReadPointer (reader->numChannels > 1 ? 1 : 0) + frames, right);
        m.noteLoaded (t, frames);
    }

    return true;
}

juce::String exportMix (const Multitrack& m, const Settings& s, const juce::File& destination)
{
    const double barSamples = m.barSamplesFor (s.tempo);
    const auto frames = (int) std::llround (barSamples * s.bars);

    if (frames <= 0 || frames > m.capacityFrames())
        return "Nothing to mix";

    juce::AudioBuffer<float> mix (2, frames);
    mix.clear();
    bool any = false;
    bool anySolo = false; // solo is a live listening aid; the export uses levels and mutes only
    juce::ignoreUnused (anySolo);

    for (int t = 0; t < Multitrack::tracks; ++t)
    {
        if (s.mutes[t] || ! m.hasAudio (t))
            continue;

        const float g = levelGain (s.levels[t]);
        const int n = (int) std::min<int64_t> (frames, m.usedFrames (t));

        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::addWithMultiply (mix.getWritePointer (c), m.channel (t, c), g, n);

        any = true;
    }

    if (s.drumsOn)
    {
        amp::fx::Drums drums;
        drums.prepare (m.sampleRate());
        drums.setOn (true);
        drums.setPattern (s.drumPattern);
        drums.setFillEvery (s.drumFill);
        drums.setSwing (s.drumSwing);
        drums.setLevel (s.drumLevel);
        drums.locate (0, barSamples / (double) Multitrack::beatsPerBar);
        float* l = mix.getWritePointer (0);
        float* r = mix.getWritePointer (1);

        for (int i = 0; i < frames; ++i)
            drums.tick (i, l[i], r[i]);

        any = true;
    }

    if (s.keysOn)
    {
        amp::fx::Keys keys;
        keys.prepare (m.sampleRate());
        keys.setOn (true);
        keys.setSound (s.keysSound);
        keys.setStyle (s.keysStyle);
        keys.setLevel (s.keysLevel);
        for (int b = 0; b < amp::fx::Keys::maxBars; ++b) keys.setChord (b, s.chords[b]);
        keys.locate (0, barSamples / (double) Multitrack::beatsPerBar);
        float* l = mix.getWritePointer (0);
        float* r = mix.getWritePointer (1);

        for (int i = 0; i < frames; ++i)
            keys.tick (i, l[i], r[i]);

        any = true;
    }

    if (! any)
        return "Every track is empty or muted";

    destination.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> out (destination.createOutputStream());

    if (out == nullptr)
        return "Could not write " + destination.getFullPathName();

    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (out.get(), m.sampleRate(), 2, 24, {}, 0));

    if (writer == nullptr)
        return "Could not write " + destination.getFullPathName();

    out.release();
    return writer->writeFromAudioSampleBuffer (mix, 0, frames) ? juce::String() : "Could not write " + destination.getFullPathName();
}
}
