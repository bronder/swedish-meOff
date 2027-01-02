#include "PluginProcessor.h"
#include "RecorderSounds.h"
#include "NamLibrary.h"
#include "dsp/fx/InputCalibration.h"
#include "dsp/fx/SpringReverb.h"

#include <cstring>
#include <map>
#include "PluginEditor.h"
#include "FactoryPresets.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
// Knobs read 0-10 like the real thing; the engine wants 0-1.
constexpr float knobScale = 0.1f;

// A profile's trim: the Gain knob (0..1) reads centre = 0 dB, plus or minus 12 dB, as a linear gain.
inline float decibelsToGainFor (float knob01) { return std::pow (10.0f, (knob01 - 0.5f) * 24.0f * 0.05f); }

// The room's wet level against the dry sound at the middle of its knob (5), about 12 dB down.
// It scales linearly with the knob.
constexpr float roomWetPerKnobUnit = 0.12f / 5.0f;

// IRs are cut to this long. A cabinet's response is long over by then, and it
// keeps the convolution cheap.
constexpr double maxIrSeconds = 0.15;

// Only the start of a file is read. That leaves room for silence ahead of the
// IR, which gets trimmed off.
constexpr double maxFileSeconds = 0.25;

// Parameters added after the first release carry version hint 2; the originals keep 1.
juce::ParameterID withVersionHint (const char* identifier, int version = 1)
{
    return juce::ParameterID { identifier, version };
}

std::unique_ptr<juce::RangedAudioParameter> makeKnob (const char* identifier, const juce::String& name, float defaultValue, int version = 1, float step = 0.1f)
{
    return std::make_unique<juce::AudioParameterFloat> (withVersionHint (identifier, version), name,
                                                        juce::NormalisableRange<float> (0.0f, 10.0f, step),
                                                        defaultValue);
}

// The Harmonizer's Key, Scale and Interval knobs click between their choices (12 keys, 6 scales, 8 intervals) rather than turning smoothly.
float knobStepFor (const char* identifier)
{
    if (std::strcmp (identifier, "harmonizer.key") == 0)      return 10.0f / 11.0f;
    if (std::strcmp (identifier, "harmonizer.scale") == 0)    return 10.0f / 5.0f;
    if (std::strcmp (identifier, "harmonizer.interval") == 0) return 10.0f / 7.0f;

    return 0.1f;
}

std::unique_ptr<juce::AudioBuffer<float>> makeBuiltinCab (double sampleRate)
{
    const auto impulse = amp::makeDefaultCabImpulse (sampleRate);

    auto buffer = std::make_unique<juce::AudioBuffer<float>> (1, (int) impulse.size());
    buffer->copyFrom (0, 0, impulse.data(), (int) impulse.size());
    return buffer;
}

// Decodes the start of an audio file for use as the cabinet: resampled to the
// plugin's rate, then finished by amp::finishImpulse. A stereo file stays
// stereo, so each output gets its own side. Returns nullptr if the file can't
// be used. Reads from disk, so keep it off the audio thread.
std::unique_ptr<juce::AudioBuffer<float>> readIrFile (const juce::File& file, double sampleRate)
{
    if (sampleRate <= 0.0)
        return nullptr;

    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (manager.createReaderFor (file));

    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels <= 0)
        return nullptr;

    const int channels = juce::jmin (2, (int) reader->numChannels);
    const auto maxFileSamples = (juce::int64) juce::roundToInt (maxFileSeconds * reader->sampleRate);
    const int fileSamples = (int) juce::jmin (maxFileSamples, juce::jmax ((juce::int64) 0, reader->lengthInSamples));
    const auto maxSamples = (int) juce::roundToInt (maxIrSeconds * sampleRate);

    juce::AudioBuffer<float> ir { channels, fileSamples };

    if (! reader->read (ir.getArrayOfWritePointers(), channels, 0, fileSamples))
        return nullptr;

    if (! juce::approximatelyEqual (reader->sampleRate, sampleRate))
    {
        // File samples per plugin sample.
        const double speedRatio = reader->sampleRate / sampleRate;

        // The interpolator answers two file samples late; dropping that keeps
        // the IR where the file has it.
        const int late = juce::roundToInt (juce::LagrangeInterpolator::getBaseLatency() / speedRatio);
        const int samples = juce::jmax (1, juce::roundToInt (fileSamples / speedRatio));

        juce::AudioBuffer<float> raw { channels, samples + late };
        juce::AudioBuffer<float> resampled { channels, samples };

        for (int channel = 0; channel < channels; ++channel)
        {
            juce::LagrangeInterpolator interpolator;   // one per channel: it keeps state
            interpolator.process (speedRatio, ir.getReadPointer (channel), raw.getWritePointer (channel),
                                  samples + late, fileSamples, 0);
            resampled.copyFrom (channel, 0, raw, channel, late, samples);
        }

        ir = std::move (resampled);
    }

    const int length = amp::finishImpulse (ir.getArrayOfWritePointers(), channels, ir.getNumSamples(), maxSamples);

    if (length == 0)
        return nullptr;

    ir.setSize (channels, length, true);
    return std::make_unique<juce::AudioBuffer<float>> (std::move (ir));
}
} // namespace

//==============================================================================
const juce::Identifier AmpProcessor::cabIrProperty { "cabIrFile" };
const juce::Identifier AmpProcessor::cabIr2Property { "cabIr2File" };
const juce::Identifier AmpProcessor::chainOrderProperty { "chainOrder" };
const juce::Identifier AmpProcessor::hiddenBlocksProperty { "hiddenBlocks" };
const juce::Identifier AmpProcessor::namPathProperty1 { "namPath1" };
const juce::Identifier AmpProcessor::namPathProperty2 { "namPath2" };
const juce::Identifier AmpProcessor::rigPresetProperty { "rigPreset" };

//==============================================================================
//==============================================================================
// Undo / redo of the whole rig.
// Applies what the audio thread read from MIDI (see MidiControl.h) a few times a second on the message thread, whether or not the editor is open.
class MidiPump : private juce::Timer
{
public:
    explicit MidiPump (AmpProcessor& p) : owner (p) { startTimerHz (60); }
    ~MidiPump() override { stopTimer(); }

private:
    void timerCallback() override { owner.applyMidiActions(); }
    AmpProcessor& owner;
};

class RigHistory : private juce::ValueTree::Listener,
                   private juce::Timer
{
public:
    explicit RigHistory (AmpProcessor& p) : owner (p)
    {
        owner.apvts.state.addListener (this);
        slots[0].current = snapshot();
        startTimer (100);
    }

    ~RigHistory() override { owner.apvts.state.removeListener (this); }

    void reset()
    {
        slots[0] = {};
        slots[1] = {};
        active = 0;
        dirty = false;
        slots[0].current = snapshot();
        owner.historyBroadcaster.sendChangeMessage();
    }

    bool canUndo()
    {
        if (! slots[active].undo.empty())
            return true;

        if (! dirty)
            return false;

        // Something moved since the last step: is it a real change, or only the state tree catching up with a rounding?
        if (same (snapshot(), slots[active].current))
        {
            dirty = false;
            return false;
        }

        return true;
    }
    bool canRedo() const { return ! slots[active].redo.empty(); }
    int getSlot() const { return active; }

    bool undo()
    {
        commit (true);
        auto& s = slots[active];

        if (s.undo.empty())
            return false;

        s.redo.push_back (s.current);
        s.current = s.undo.back();
        s.undo.pop_back();
        apply (s.current);
        return true;
    }

    bool redo()
    {
        commit (true);
        auto& s = slots[active];

        if (s.redo.empty())
            return false;

        s.undo.push_back (s.current);
        s.current = s.redo.back();
        s.redo.pop_back();
        apply (s.current);
        return true;
    }

    void commit (bool force)
    {
        if (! force && ! dirty)
            return;

        if (! force && juce::Time::getMillisecondCounter() - lastChange < quietMs)
            return;

        dirty = false;
        const auto now = snapshot();
        auto& s = slots[active];

        if (same (now, s.current))
            return;

        s.undo.push_back (s.current);
        trim (s.undo);
        s.current = now;
        s.redo.clear();
        owner.historyBroadcaster.sendChangeMessage();
    }

private:
    struct Slot
    {
        juce::ValueTree current;
        std::vector<juce::ValueTree> undo, redo;
    };

    static constexpr juce::uint32 quietMs = 350;
    static constexpr size_t maxSteps = 200;

    static void trim (std::vector<juce::ValueTree>& v)
    {
        if (v.size() > maxSteps)
            v.erase (v.begin(), v.begin() + (long) (v.size() - maxSteps));
    }

    juce::ValueTree snapshot()
    {
        ++ignoring;
        auto copy = owner.apvts.copyState();   // brings the tree up to date with the knobs first
        --ignoring;

        for (int i = copy.getNumChildren(); --i >= 0;)
            if (copy.getChild (i).getProperty ("id").toString().startsWith ("metro.") || copy.getChild (i).getProperty ("id").toString().startsWith ("midi."))
                copy.removeChild (i, nullptr);

        return copy;
    }

    // The same rig, to within what a knob's float rounding does. The name of the loaded preset does not count.
    static bool same (const juce::ValueTree& a, const juce::ValueTree& b)
    {
        if (! a.isValid() || ! b.isValid())
            return false;

        const auto sameProperties = [] (const juce::ValueTree& x, const juce::ValueTree& y)
        {
            for (int i = 0; i < x.getNumProperties(); ++i)
            {
                const auto name = x.getPropertyName (i);

                if (name == AmpProcessor::rigPresetProperty)
                    continue;

                if (x.getProperty (name).toString() != y.getProperty (name).toString())
                    return false;
            }

            return true;
        };

        if (! sameProperties (a, b) || ! sameProperties (b, a))
            return false;

        std::map<juce::String, double> values;

        for (const auto& child : a)
            if (child.hasProperty ("id"))
                values[child.getProperty ("id").toString()] = (double) child.getProperty ("value");

        int matched = 0;

        for (const auto& child : b)
        {
            if (! child.hasProperty ("id"))
                continue;

            const auto it = values.find (child.getProperty ("id").toString());

            if (it == values.end())
                return false;

            const double v = (double) child.getProperty ("value");

            if (std::abs (v - it->second) > 1.0e-4 + 1.0e-5 * std::abs (v))
                return false;

            ++matched;
        }

        return matched == (int) values.size();
    }

    // Puts a snapshot into the rig. The metronome keeps what it has: it was left out of the snapshot, and it is a tool, not a sound.
    void apply (const juce::ValueTree& snap)
    {
        auto tree = snap.createCopy();

        for (auto* parameter : owner.getParameters())
            if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                if (withId->getParameterID().startsWith ("metro.") || withId->getParameterID().startsWith ("midi."))
                {
                    juce::ValueTree child ("PARAM");
                    child.setProperty ("id", withId->getParameterID(), nullptr);
                    child.setProperty ("value", (double) owner.apvts.getRawParameterValue (withId->getParameterID())->load(), nullptr);
                    tree.appendChild (child, nullptr);
                }

        ++ignoring;
        owner.applyState (tree);
        --ignoring;
        dirty = false;
        owner.presetBroadcaster.sendChangeMessage();
        owner.historyBroadcaster.sendChangeMessage();
    }

    void note()
    {
        if (ignoring == 0)
        {
            dirty = true;
            lastChange = juce::Time::getMillisecondCounter();
        }
    }

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { note(); }
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { note(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { note(); }
    void timerCallback() override { commit (false); }

    AmpProcessor& owner;
    Slot slots[2];
    int active = 0, ignoring = 0;
    bool dirty = false;
    juce::uint32 lastChange = 0;
};

// Does what the audio thread queued from MIDI: switches blocks, taps the tempo, loads factory presets (message thread only).
void AmpProcessor::applyMidiActions()
{
    if (learnDone.exchange (false))
    {
        saveMidiMap();
        const int from = learnedFrom.load();
        lastMidiResult = "CC " + juce::String (from) + " now does this: " + midiTargetLabel (ccRemap.target (from) >= 0 ? ccRemap.target (from) : from);
    }

    if (const float pedal = midiWahPedal.exchange (-1.0f); pedal >= 0.0f)
        if (auto* parameter = apvts.getParameter ("wah.pedal"))
        {
            if (std::abs (parameter->getValue() - pedal) > 1.0e-4f)
                parameter->setValueNotifyingHost (pedal);

            lastMidiResult = "CC 11 = " + juce::String (juce::roundToInt (pedal * 127.0f)) + ": Wah pedal " + juce::String (pedal * 10.0f, 1);
        }

    while (midiFifo.getNumReady() > 0)
    {
        int start1, size1, start2, size2;
        midiFifo.prepareToRead (1, start1, size1, start2, size2);

        if (size1 <= 0)
            break;

        const auto item = midiItems[start1];
        midiFifo.finishedRead (1);
        const auto& a = item.action;
        const juce::String what = item.status >= 0xC0 && item.status < 0xD0 ? "Program " + juce::String (item.d1)
                                                                              : "CC " + juce::String (item.d1) + " = " + juce::String (item.d2);

        if (a.kind == midictl::Kind::ToggleBlock)
        {
            const int block = a.index;
            const char* onId = block >= 0 && block < blocks::Count ? blocks::info (block).onId : nullptr;
            auto* parameter = onId != nullptr ? apvts.getParameter (onId) : nullptr;

            if (parameter == nullptr)
            {
                lastMidiResult = what + ": nothing to switch";
                continue;
            }

            const bool on = parameter->getValue() < 0.5f;
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (on ? 1.0f : 0.0f);
            parameter->endChangeGesture();
            lastMidiResult = what + ": " + juce::String (blocks::info (block).name) + (on ? " on" : " off");
        }
        else if (a.kind == midictl::Kind::ToggleSwitch)
        {
            static const char* ids[3] = { "channel", "double.on", "limit.on" };
            static const char* names[3] = { "Amp channel", "Doubler", "Limiter" };

            auto* parameter = apvts.getParameter (ids[juce::jlimit (0, 2, a.index)]);

            if (parameter != nullptr)
            {
                const bool on = parameter->getValue() < 0.5f;
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (on ? 1.0f : 0.0f);
                parameter->endChangeGesture();
                lastMidiResult = what + ": " + (a.index == 0 ? juce::String (on ? "Amp channel 2 (gain)" : "Amp channel 1 (clean)") : juce::String (names[a.index]) + (on ? " on" : " off"));
            }
        }
        else if (a.kind == midictl::Kind::Tap)
        {
            const double bpm = midiTap.tap (a.time);

            if (bpm > 0.0)
            {
                for (const char* id : { "metro.bpm", "delay.tempo" })
                    if (auto* parameter = apvts.getParameter (id))
                        parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) bpm));

                lastMidiResult = what + ": tempo " + juce::String (juce::roundToInt (bpm)) + " BPM";
            }
            else
                lastMidiResult = what + ": tap again";
        }
        else if (a.kind == midictl::Kind::StepPreset)
        {
            const auto result = stepRigPreset (a.index);
            lastMidiResult = what + (a.index > 0 ? ": next preset" : ": previous preset") + (result.ok ? ", " + result.message : ": " + result.message);
        }
        else if (a.kind == midictl::Kind::Preset)
        {
            const auto names = factoryPresetNames();

            if (a.index >= 0 && a.index < names.size() && loadFactoryPreset (names[a.index]).ok)
                lastMidiResult = what + ": " + names[a.index];
            else
                lastMidiResult = what + ": no such preset";
        }
    }
}

juce::String AmpProcessor::getLastMidiText() const
{
    if (const int target = learnTarget.load(); target >= 0)
        return "Learning: move a control on your device now, it will do \"" + midiTargetLabel (target) + "\"";

    if (midiCount.load() == 0)
        return "Nothing received yet";

    if (lastMidiResult.isNotEmpty())
        return lastMidiResult;

    return "Messages are arriving, none is a control yet";
}

juce::String AmpProcessor::getLastMidiMessage() const
{
    if (midiCount.load() == 0)
        return {};

    const int status = midiLastStatus.load();
    const int type = status & 0xf0;
    return (type == 0xB0 ? "CC " + juce::String (midiLastD1.load()) + " = " + juce::String (midiLastD2.load())
                         : type == 0xC0 ? "Program " + juce::String (midiLastD1.load())
                                        : "Message 0x" + juce::String::toHexString (status));
}

bool AmpProcessor::canUndoRig() const { return rigHistory != nullptr && rigHistory->canUndo(); }
bool AmpProcessor::canRedoRig() const { return rigHistory != nullptr && rigHistory->canRedo(); }
bool AmpProcessor::undoRig() { return rigHistory != nullptr && rigHistory->undo(); }
bool AmpProcessor::redoRig() { return rigHistory != nullptr && rigHistory->redo(); }
void AmpProcessor::flushRigHistory (bool force) { if (rigHistory != nullptr) rigHistory->commit (force); }
void AmpProcessor::resetRigHistory() { if (rigHistory != nullptr) rigHistory->reset(); }

//==============================================================================
// Play-along ---------------------------------------------------------------------------------------
juce::Result AmpProcessor::loadPlayAlongFile (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
        return juce::Result::fail ("That file is not audio the app can read (WAV, AIFF, FLAC or OGG).");

    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return juce::Result::fail ("That file is empty.");

    const double seconds = (double) reader->lengthInSamples / reader->sampleRate;

    if (seconds > maxPlayAlongSeconds)
        return juce::Result::fail ("That track is " + juce::String (juce::roundToInt (seconds / 60.0)) + " minutes long; tracks up to " + juce::String (juce::roundToInt (maxPlayAlongSeconds / 60.0)) + " minutes are kept in memory.");

    const double rate = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
    const int inLength = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> raw (2, inLength);
    reader->read (&raw, 0, inLength, 0, true, true);

    if (reader->numChannels < 2)
        raw.copyFrom (1, 0, raw, 0, 0, inLength);   // a mono file plays on both sides

    auto track = std::make_shared<amp::fx::PlayTrack>();
    const double ratio = reader->sampleRate / rate;
    const int outLength = ratio == 1.0 ? inLength : (int) ((double) inLength / ratio);
    track->left.assign ((size_t) outLength, 0.0f);
    track->right.assign ((size_t) outLength, 0.0f);

    for (int channel = 0; channel < 2; ++channel)
    {
        auto& out = channel == 0 ? track->left : track->right;

        if (ratio == 1.0)
            std::copy (raw.getReadPointer (channel), raw.getReadPointer (channel) + inLength, out.begin());
        else
        {
            juce::LagrangeInterpolator resampler;
            resampler.process (ratio, raw.getReadPointer (channel), out.data(), outLength, inLength, 0);
        }
    }

    // A picture of the track: the biggest sample in each of 1000 slices.
    playAlongPeaks.assign (1000, 0.0f);

    for (int i = 0; i < outLength; ++i)
    {
        const auto bin = (size_t) std::min (999, (int) ((juce::int64) i * 1000 / outLength));
        playAlongPeaks[bin] = std::max (playAlongPeaks[bin], std::max (std::abs (track->left[(size_t) i]), std::abs (track->right[(size_t) i])));
    }

    playAlong.setPlaying (false);
    playAlong.setLoop (false, 0.0, 0.0);
    playAlong.setTrack (track);
    playAlong.releaseRetired();
    playAlongFile = file;
    playAlongLoadedRate = rate;
    return juce::Result::ok();
}

void AmpProcessor::clearPlayAlong()
{
    playAlong.setPlaying (false);
    playAlong.setTrack ({});
    playAlong.releaseRetired();
    playAlongFile = juce::File();
    playAlongPeaks.clear();
}

// MIDI learn ---------------------------------------------------------------------------------------
std::vector<AmpProcessor::MidiTarget> AmpProcessor::midiTargets()
{
    std::vector<MidiTarget> list;

    for (int cc = 0; cc < 128; ++cc)
        if (midictl::isTarget (cc))
            list.push_back ({ cc, midiTargetLabel (cc) });

    return list;
}

juce::String AmpProcessor::midiTargetLabel (int cc)
{
    if (cc == midictl::expressionCc) return "Wah pedal (a continuous control)";
    if (cc == midictl::tapCc)        return "Tap tempo";
    if (cc == midictl::channelCc)    return "Amp channel (clean or gain)";
    if (cc == midictl::doublerCc)    return "Doubler on or off";
    if (cc == midictl::limiterCc)    return "Limiter on or off";
    if (cc == 44)                    return "Next preset";
    if (cc == 45)                    return "Previous preset";

    const int block = midictl::blockForCc (cc);
    return block >= 0 && block < blocks::Count ? juce::String (blocks::info (block).name) + " on or off" : "CC " + juce::String (cc);
}

void AmpProcessor::loadBarStore()
{
    if (barStoreLoaded)
        return;

    if (barCounterFile == juce::File())
        barCounterFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("shred-meOff").getChildFile ("playalong-bars.txt");

    barStore.fromText (barCounterFile.existsAsFile() ? barCounterFile.loadFileAsString().toStdString() : std::string());
    barStoreLoaded = true;
}

void AmpProcessor::rememberBarCounter (const juce::File& track)
{
    if (track == juce::File())
        return;

    loadBarStore();
    barStore.put (track.getFullPathName().toStdString(), barCounter);
    barCounterFile.getParentDirectory().createDirectory();
    barCounterFile.replaceWithText (juce::String (barStore.toText()));
}

bool AmpProcessor::recallBarCounter (const juce::File& track)
{
    loadBarStore();
    const auto* known = barStore.find (track.getFullPathName().toStdString());
    barCounter = known != nullptr ? *known : amp::fx::BarCounter {};
    return known != nullptr;
}

juce::File AmpProcessor::midiMapFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("shred-meOff").getChildFile ("midi-map.txt");
}

void AmpProcessor::startMidiLearn (int targetCc)
{
    if (midictl::isTarget (targetCc))
        learnTarget.store (targetCc);
}

std::vector<std::pair<int, int>> AmpProcessor::getMidiMappings() const
{
    std::vector<std::pair<int, int>> list;

    for (int cc = 0; cc < 128; ++cc)
        if (const int t = ccRemap.target (cc); t >= 0)
            list.push_back ({ cc, t });

    return list;
}

void AmpProcessor::clearMidiMap()
{
    ccRemap.clear();
    saveMidiMap();
}

void AmpProcessor::clearMidiMapping (int incoming)
{
    ccRemap.clearOne (incoming);
    saveMidiMap();
}

void AmpProcessor::saveMidiMap() const
{
    juce::String text;

    for (const auto& [from, to] : getMidiMappings())
        text << from << " " << to << "\n";

    const auto file = midiMapFile();

    if (text.isEmpty())
        file.deleteFile();
    else if (file.getParentDirectory().createDirectory())
        file.replaceWithText (text);
}

void AmpProcessor::loadMidiMap()
{
    ccRemap.clear();

    for (const auto& line : juce::StringArray::fromLines (midiMapFile().loadFileAsString()))
    {
        const auto parts = juce::StringArray::fromTokens (line, " ", "");

        if (parts.size() == 2)
            ccRemap.set (parts[0].getIntValue(), parts[1].getIntValue());
    }
}

AmpProcessor::AmpProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    loadMidiMap();
    playAlong.setLevel (0.7f);   // the play-along track starts a little under the full level of what it was made at
    orderRing[0] = blocks::defaultOrder();
    chainPacked.store (0);
    activePacked = 0;
    activeOrder = orderRing[0];

    for (int b = 0; b < blocks::Count; ++b)
    {
        const auto& info = blocks::info (b);

        if (info.onId != nullptr)
            fxPtrs[b].on = apvts.getRawParameterValue (info.onId);

        for (int k = 0; k < info.numKnobs; ++k)
            fxPtrs[b].knob[k] = apvts.getRawParameterValue (info.knobs[k].id);
    }

    // The four extra drive pedals start off the board (a rig saved without them gets the same on load).
    for (int b : { (int) blocks::Jade, (int) blocks::Lemon, (int) blocks::Gilt, (int) blocks::Gnaw, (int) blocks::Fuzz, (int) blocks::Octave, (int) blocks::Harmonizer, (int) blocks::Contour, (int) blocks::Wah, (int) blocks::Sustain })
        setBlockHidden (b, true);

    modMode = apvts.getRawParameterValue ("mod.mode");
    midiChannel = apvts.getRawParameterValue ("midi.channel");
    tremSync = apvts.getRawParameterValue ("trem.sync");
    tremHost = apvts.getRawParameterValue ("trem.host");
    tremDivision = apvts.getRawParameterValue ("trem.division");

    {
        const char* keys[3] = { "mod", "chorus", "flanger" };

        for (int i = 0; i < 3; ++i)
        {
            modSync[i]     = apvts.getRawParameterValue (juce::String (keys[i]) + ".sync");
            modHost[i]     = apvts.getRawParameterValue (juce::String (keys[i]) + ".host");
            modDivision[i] = apvts.getRawParameterValue (juce::String (keys[i]) + ".division");
        }
    }
    delayPingPong = apvts.getRawParameterValue ("delay.pingpong");   // kept for rigs saved before the delay had a mode
    delayMode = apvts.getRawParameterValue ("delay.mode");
    chorusType = apvts.getRawParameterValue ("chorus.type");
    delaySync = apvts.getRawParameterValue ("delay.sync");
    delayHost = apvts.getRawParameterValue ("delay.host");
    delayTempo = apvts.getRawParameterValue ("delay.tempo");
    delayDivision = apvts.getRawParameterValue ("delay.division");
    metroBpm = apvts.getRawParameterValue ("metro.bpm");
    metroBeats = apvts.getRawParameterValue ("metro.beats");
    metroLevel = apvts.getRawParameterValue ("metro.level");
    metroAccent = apvts.getRawParameterValue ("metro.accent");
    metroTrainer = apvts.getRawParameterValue ("metro.trainer");
    metroStep = apvts.getRawParameterValue ("metro.step");
    metroEvery = apvts.getRawParameterValue ("metro.every");
    metroTop = apvts.getRawParameterValue ("metro.top");
    metroSubdiv = apvts.getRawParameterValue ("metro.subdiv");
    metroDropout = apvts.getRawParameterValue ("metro.dropout");
    metroPlayBars = apvts.getRawParameterValue ("metro.playbars");
    metroSilentBars = apvts.getRawParameterValue ("metro.silentbars");
    inputLevelDb = apvts.getRawParameterValue ("input.level");
    outputLevelDb = apvts.getRawParameterValue ("output.level");
    doublerOn = apvts.getRawParameterValue ("double.on");
    doublerMs = apvts.getRawParameterValue ("double.ms");
    colorAmount = apvts.getRawParameterValue ("color.amount");
    colorMode = apvts.getRawParameterValue ("color.mode");
    colorOn = apvts.getRawParameterValue ("color.on");
    namIn1Db = apvts.getRawParameterValue ("nam.in1");
    namIn2Db = apvts.getRawParameterValue ("nam.in2");
    spaceAmount = apvts.getRawParameterValue ("space.amount");
    limiterOn = apvts.getRawParameterValue ("limit.on");
    monoOn = apvts.getRawParameterValue ("output.mono");

    roomBuilder = std::make_unique<RoomBuilder> (*this);
    roomBuilder->startThread();

    rigHistory = std::make_unique<RigHistory> (*this);
    midiPump = std::make_unique<MidiPump> (*this);

    // SHRED_NAM_SELFTEST=<file.nam> SHRED_NAM_SELFTEST_OUT=<result file>: load that profile into channel 1 of the real app, write what happened to the
    // result file and quit. For checking a build (the model types must all be linked in); does nothing when the variable is not set.
    if (const auto test = juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_SELFTEST", {}); test.isNotEmpty())
    {
        struct SelfTest : juce::Timer
        {
            SelfTest (AmpProcessor& p, juce::File f, juce::File o) : proc (p), file (f), out (o) { startTimer (2000); }   // after the app has restored its saved state
            void timerCallback() override
            {
                if (! started) { started = true; proc.loadNamProfile (0, file); startTimer (200); return; }
                const auto s = proc.nam.status (0);
                if (s.loading && ++ticks < 150) return;
                stopTimer();
                out.replaceWithText ((s.loaded ? "loaded: " + s.name : "error: " + s.error + " [" + s.path + "]") + "\n");
                if (auto* app = juce::JUCEApplicationBase::getInstance()) app->quit();
            }
            AmpProcessor& proc; juce::File file, out; int ticks = 0; bool started = false;
        };
        namSelfTest.reset (new SelfTest (*this, juce::File (test), juce::File (juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_SELFTEST_OUT", "namselftest.txt"))));
    }
}

AmpProcessor::~AmpProcessor()
{
    namSelfTest.reset();
    midiPump.reset();
    rigHistory.reset();
    stopRecording();
    recordThread.stopThread (2000);

    if (roomBuilder != nullptr)
        roomBuilder->stopThread (3000);
}

juce::AudioProcessorValueTreeState::ParameterLayout AmpProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Which preamp each channel uses: the built-in one or a Neural Amp Modeler profile (added after the first release, so version 2).
    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("amp.source1", 2), "Channel 1 Source", juce::StringArray { "Built-in", "NAM" }, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("amp.source2", 2), "Channel 2 Source", juce::StringArray { "Built-in", "NAM" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("amp.match", 2), "Match Profile Levels", true));
    // Input calibration: a profile that says what level it was captured at is fed that level. Off by default (so every saved rig sounds as it did);
    // the reference is the dBu your interface's instrument input shows as full scale with its gain at minimum (Volt 476: 12.5). Like the levels, both stay as they are when a preset loads.
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("amp.calib", 2), "Calibrate Profile Input", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("amp.calibref", 2), "Interface Full-Scale Level",
                                                             juce::NormalisableRange<float> (amp::fx::InputCalibration::minReferenceDbu, amp::fx::InputCalibration::maxReferenceDbu, 0.1f),
                                                             amp::fx::InputCalibration::defaultReferenceDbu,
                                                             juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dBu"; })));
    // What the cabinet block does while a profile plays: Auto bypasses it when the profile says it already includes a cabinet.
    const juce::StringArray cabModes { "Automatic", "Use the cab", "No cab" };
    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("amp.cabmode1", 2), "Channel 1 Profile Cab", cabModes, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("amp.cabmode2", 2), "Channel 2 Profile Cab", cabModes, 0));

    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("channel"), "Channel", false,
                                                            juce::AudioParameterBoolAttributes()
                                                                .withStringFromValueFunction ([] (bool second, int)
                                                                {
                                                                    return second ? "Ch 2" : "Ch 1";
                                                                })));

    layout.add (makeKnob ("gain1",   "Ch 1 Gain",    3.0f),
                makeKnob ("volume1", "Ch 1 Volume",  7.5f),
                makeKnob ("gain2",   "Ch 2 Gain",    5.2f),
                makeKnob ("volume2", "Ch 2 Volume",  6.0f));

    layout.add (makeKnob ("bass",     "Bass",     5.0f),
                makeKnob ("mid",      "Mid",      5.0f),
                makeKnob ("treble",   "Treble",   5.0f),
                makeKnob ("presence", "Presence", 5.0f));

    // Color: a little tape, tube or exciter character after the amp and cabinet. 0 is not in the sound at all (bit for bit), so every older rig sounds as it did.
    layout.add (makeKnob ("color.amount", "Color", 0.0f, 2));
    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("color.mode", 2), "Color Type", juce::StringArray { "Tape", "Tube", "Exciter" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("color.on", 2), "Color On", false));
    // The NAM input trim of each channel, in dB (the official plugin's plus or minus 20), apart from the built-in amp's Gain knob.
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("nam.in1", 2), "Ch 1 NAM Input", juce::NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("nam.in2", 2), "Ch 2 NAM Input", juce::NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 0.0f));
    // A marker, not a control: a state that has it was saved with the wider Input and Threshold ranges (one without it is converted on loading, to the same dB).
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("ranges.v2", 2), "Ranges v2", true, juce::AudioParameterBoolAttributes().withAutomatable (false)));   // off keeps the knob where it is; a rig saved before this switch existed has it on when Color was above 0

    // Space: a real stereo room after the cabinet (on the Cab page). 0 is not in the sound at all (bit for bit), so every older rig sounds as it did.
    layout.add (makeKnob ("space.amount", "Space", 0.0f, 2));

    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("cab"), "Cabinet", true));

    // The room reverb after the cabinet. 5 is the voicing the amp was tuned with; 0 bypasses it.
    layout.add (makeKnob ("room", "Reverb Mix", 5.0f));

    // The effect blocks. Each has an on/off switch (the new effects start off, the reverb stays on) and its knobs.
    // The reverb's only knob is "room", declared above; its switch is new.
    for (int b = 0; b < blocks::Count; ++b)
    {
        const auto& info = blocks::info (b);

        if (info.onId == nullptr)
            continue;

        if (b != blocks::Cab)   // the cabinet's switch is "cab", declared with the first parameters
            layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint (info.onId, 2), juce::String (info.name) + " On", info.defaultOn));

        for (int k = 0; k < info.numKnobs; ++k)
            if (std::strcmp (info.knobs[k].id, "room") != 0)   // the Room knob was declared with the first parameters
                layout.add (makeKnob (info.knobs[k].id, juce::String (info.name) + " " + info.knobs[k].label, info.knobs[k].def, 2, knobStepFor (info.knobs[k].id)));
    }

    // The delay's extras: ping-pong or centred repeats, and a tempo mode (a tempo and a note division in place of the Time knob).
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("delay.pingpong", 2), "Delay Ping-pong", false));
    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("delay.mode", 2), "Delay Type", juce::StringArray { "Stereo", "Analog", "Ping Pong" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("delay.sync", 2), "Delay Tempo Mode", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("delay.host", 2), "Delay Follow Host Tempo", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("delay.tempo", 2), "Delay Tempo",
                                                             juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f));

    juce::StringArray divisions;

    for (const char* name : amp::fx::delayDivisionNames)
        divisions.add (name);

    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("delay.division", 2), "Delay Note", divisions, 1));

    // The MIDI channel the controls listen on (Any, or 1 to 16).
    {
        juce::StringArray channels { "Any" };

        for (int c = 1; c <= 16; ++c)
            channels.add (juce::String (c));

        layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("midi.channel", 2), "MIDI Channel", channels, 0));
    }

    // The reverb's type: the room it always was, a plate, a hall, a cathedral or a spring. Rigs saved before it have the room.
    {
        juce::StringArray types;

        for (const char* name : amp::roomTypeNames)
            types.add (name);

        layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("reverb.type", 2), "Reverb Type", types, 0));
    }

    // Set once the Chorus's Mix knob is on its curve (chorusMixAmount). A rig or preset saved before it does not have it, and its Mix is moved over.
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("chorus.curve", 2), "Chorus Mix Curve", true));

    // The Chorus pedal's type: Classic (the chorus it always was) or one of four voicings. Rigs saved before it have Classic.
    {
        juce::StringArray types;

        for (const char* name : amp::fx::chorusTypeNames)
            types.add (name);

        layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("chorus.type", 2), "Chorus Type", types, 0));
    }

    // The old modulation block's mode (chorus, flanger or phaser). The three are pedals of their own now; this stays only so a saved rig that has it can be moved over.
    {
        juce::StringArray modes;

        for (const char* name : amp::fx::modModeNames)
            modes.add (name);

        layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("mod.mode", 2), "Modulation Mode", modes, 0));
    }

    // The tremolo's extras: a tempo mode (one cycle is one note at the host's tempo or the Metronome page's tempo).
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("trem.sync", 2), "Tremolo Tempo Mode", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("trem.host", 2), "Tremolo Follow Host Tempo", false));

    juce::StringArray tremoloDivisions;

    for (const char* name : amp::fx::tremoloDivisionNames)
        tremoloDivisions.add (name);

    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("trem.division", 2), "Tremolo Note", tremoloDivisions, 3));

    // The phaser, chorus and flanger can sweep in time too: one sweep is one length of time (two bars down to an eighth note) at the tempo.
    {
        juce::StringArray sweepLengths;

        for (const char* name : amp::fx::modDivisionNames)
            sweepLengths.add (name);

        const struct { const char* key; const char* name; } sweeps[] = { { "mod", "Phaser" }, { "chorus", "Chorus" }, { "flanger", "Flanger" } };

        for (const auto& sweep : sweeps)
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { juce::String (sweep.key) + ".sync", 2 }, juce::String (sweep.name) + " Tempo Mode", false));
            layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { juce::String (sweep.key) + ".host", 2 }, juce::String (sweep.name) + " Follow Host Tempo", false));
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { juce::String (sweep.key) + ".division", 2 }, juce::String (sweep.name) + " Sweep Length", sweepLengths, 1));
        }
    }

    // The metronome: tempo, beats in a bar, loudness and the accent on beat 1.
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("metro.bpm", 2), "Metronome Tempo",
                                                             juce::NormalisableRange<float> (30.0f, 300.0f, 0.1f), 100.0f));
    layout.add (std::make_unique<juce::AudioParameterInt> (withVersionHint ("metro.beats", 2), "Metronome Beats", 1, 12, 4));
    layout.add (makeKnob ("metro.level", "Metronome Level", 5.0f, 2));
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("metro.accent", 2), "Metronome Accent", true));

    // The speed trainer: from the tempo above, up by Step every Every bars, until Top. Off by default.
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("metro.trainer", 2), "Speed Trainer", false));
    layout.add (std::make_unique<juce::AudioParameterInt> (withVersionHint ("metro.step", 2), "Speed Trainer Step", 1, 20, 5));
    layout.add (std::make_unique<juce::AudioParameterInt> (withVersionHint ("metro.every", 2), "Speed Trainer Bars", 1, 32, 4));
    layout.add (std::make_unique<juce::AudioParameterInt> (withVersionHint ("metro.top", 2), "Speed Trainer Top Tempo", 30, 300, 160));

    // Subdivisions (quieter clicks between the beats) and silent bars (play some bars, then leave some out). Both off by default.
    layout.add (std::make_unique<juce::AudioParameterChoice> (withVersionHint ("metro.subdiv", 2), "Metronome Subdivision",
                                                              juce::StringArray { "Beats only", "Eighths", "Triplets", "Sixteenths" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("metro.dropout", 2), "Silent Bars", false));
    layout.add (std::make_unique<juce::AudioParameterInt> (withVersionHint ("metro.playbars", 2), "Silent Bars Play", 1, 8, 2));
    layout.add (std::make_unique<juce::AudioParameterInt> (withVersionHint ("metro.silentbars", 2), "Silent Bars Silent", 1, 8, 1));

    // The doubler: a second copy of the guitar a few ms late on the right, at the very end of the chain.
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("double.on", 2), "Doubler On", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("double.ms", 2), "Doubler Time",
                                                             juce::NormalisableRange<float> (amp::fx::Doubler::minMs, amp::fx::Doubler::maxMs, 1.0f), 5.0f,
                                                             juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; })));

    // The whole rig's input level (before the first block) and output level (after the last), in dB. 0 dB leaves the tone alone.
    const auto levelText = [] (float v, int) { return juce::String (v, 1) + " dB"; };
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("input.level", 2), "Input Level",
                                                             juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f,
                                                             juce::AudioParameterFloatAttributes().withStringFromValueFunction (levelText)));
    // A safety limiter on the finished output (off unless you switch it on; it stays as it is when a preset loads, like the levels).
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("limit.on", 2), "Output Limiter", false));
    // Mono: both outputs play the sum of left and right (for a single speaker or a PA); off unless you turn it on, and kept when a preset loads, like the levels.
    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("output.mono", 2), "Output Mono", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (withVersionHint ("output.level", 2), "Output Level",
                                                             juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                                             juce::AudioParameterFloatAttributes().withStringFromValueFunction (levelText)));

    return layout;
}

//==============================================================================
void AmpProcessor::startInputLevel()
{
    levelRawPeak.store (0.0f);
    levelSamplesLeft.store ((long long) (inputLevelListenSeconds * (rate > 0.0 ? rate : 48000.0)));
    levelListening.store (true);
}

bool AmpProcessor::pollInputLevel (amp::fx::InputLevel::Result& result)
{
    if (! levelListening.load() || levelSamplesLeft.load() > 0)
        return false;

    levelListening.store (false);
    result = amp::fx::InputLevel::decide (levelRawPeak.load());

    if (result.outcome != amp::fx::InputLevel::Outcome::NoSignal)
        if (auto* p = apvts.getParameter ("input.level"))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (result.levelDb));
            p->endChangeGesture();
        }

    return true;
}

void AmpProcessor::startGateListen()
{
    gateHeardPeak.store (0.0f);
    gateSamplesLeft.store ((long long) (gateListenSeconds * (rate > 0.0 ? rate : 48000.0)));
    gateListening.store (true);
}

bool AmpProcessor::pollGateListen (amp::fx::GateSet::Result& result)
{
    if (! gateListening.load() || gateSamplesLeft.load() > 0)
        return false;

    gateListening.store (false);
    result = amp::fx::GateSet::decide (gateHeardPeak.load());

    if (result.outcome == amp::fx::GateSet::Outcome::Set)
        if (auto* p = apvts.getParameter ("gate.threshold"))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (amp::fx::GateSet::knobFor (result.thresholdDb)));
            p->endChangeGesture();
        }

    return true;
}

void AmpProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int maxBlock = juce::jmax (1, samplesPerBlock);

    engine.prepare (sampleRate, maxBlock);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = (juce::uint32) maxBlock;
    spec.numChannels = 2;

    // The sample rate may have changed, so the cabinet is loaded again at the new one.
    cabSim.prepare (sampleRate, maxBlock, 2);
    useSavedIr (sampleRate);

    // The room: one impulse per side, so a mono guitar comes out wide. Built for the knobs as they are now.
    {
        float knobs[4];
        readRoomKnobs (knobs);
        roomRate.store (sampleRate);

        {
            const juce::SpinLock::ScopedLockType lock (roomLock);
            pendingRoom.reset();   // anything built for an earlier sample rate
        }

        room.prepare (maxBlock);
        room.setNow (makeRoomEngine (sampleRate, knobs[0], knobs[1], knobs[2], (int) (knobs[3] + 0.5f)));

        for (int i = 0; i < 4; ++i)
            roomApplied[i].store (knobs[i]);
    }

    roomWet.setSize (2, maxBlock);
    roomWet.clear();
    springReverb.prepare (sampleRate);
    springActive = false;
    for (auto& pd : roomPreDelay) pd.prepare (sampleRate);
    for (auto& lc : roomLowCut) lc.prepare (sampleRate);
    roomLevel.reset (sampleRate, 0.02);
    roomLevel.setCurrentAndTargetValue (0.0f);
    roomRunning = false;
    shimmerFb.setSize (2, maxBlock);
    shimmerFb.clear();
    shimmerHeard.setSize (2, maxBlock);
    shimmerHeard.clear();
    shimmerGain.reset (sampleRate, 0.05);
    shimmerGain.setCurrentAndTargetValue (0.0f);
    shimmerShift[0].prepare (sampleRate);
    shimmerShift[1].prepare (sampleRate);

    for (int c = 0; c < 2; ++c)
        shimmerVoiceFx[c].prepare (sampleRate, juce::jlimit (1, 3, shimmerVoicing.load()), c);
    for (int c = 0; c < 2; ++c)
    {
        shimmerRing[c].assign (shimmerRingMask + 1u, 0.0f);
        shimmerHeardRing[c].assign (shimmerRingMask + 1u, 0.0f);
    }

    shimmerDelaySamples.reset (sampleRate, 0.15);
    shimmerDelaySamples.setCurrentAndTargetValue (0.0f);
    shimmerShapeKey[0] = shimmerShapeKey[1] = shimmerShapeKey[2] = -1.0f;
    shimmerRunning = false;

    dryCopy.setSize (2, maxBlock);
    dryCopy.clear();
    guitarCopy.setSize (1, maxBlock);
    guitarCopy.clear();
    cabinetMix.reset (sampleRate, 0.02);

    rate = sampleRate;
    stopRecording();   // a new sample rate would make a mess of a file that is half written
    eqMeter.prepare (sampleRate, maxBlock, 2);
    tuner.prepare (sampleRate, maxBlock);
    metronome.prepare (sampleRate, maxBlock, 2);
    doubler.prepare (sampleRate, maxBlock);
    color.prepare (sampleRate, maxBlock);
    prepareSpace (sampleRate, maxBlock);
    limiter.prepare (sampleRate);
    multitrack.prepare (sampleRate, maxBlock);
    playAlong.prepare (sampleRate);

    if (playAlongFile != juce::File() && std::abs (playAlongLoadedRate - sampleRate) > 0.5)
        loadPlayAlongFile (playAlongFile);   // the track was made for another rate

    multitrackRateOff = multitrack.isReady() && std::abs (multitrack.sampleRate() - sampleRate) > 0.5;
    nam.prepare (sampleRate, maxBlock);
    tunerMute.reset (sampleRate, 0.03);
    tunerMute.setCurrentAndTargetValue (1.0f);
    inputGain.reset (sampleRate, 0.02);
    inputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inputLevelDb->load()));
    outputGain.reset (sampleRate, 0.02);
    monoMix.reset (sampleRate, 0.02);
    monoMix.setCurrentAndTargetValue (monoOn->load() > 0.5f ? 1.0f : 0.0f);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputLevelDb->load()));

    // The effect blocks.
    gate.prepare (sampleRate, maxBlock, 2);
    tremolo.prepare (sampleRate, maxBlock, 2);
    modulation.prepare (sampleRate, maxBlock, 2);
    chorus.prepare (sampleRate, maxBlock, 2);
    flanger.prepare (sampleRate, maxBlock, 2);
    compressor.prepare (sampleRate, maxBlock, 2);
    boost.prepare (sampleRate, maxBlock, 2);
    drive.prepare (sampleRate, maxBlock, 2);
    jade.prepare (sampleRate, maxBlock, 2);
    lemon.prepare (sampleRate, maxBlock, 2);
    gilt.prepare (sampleRate, maxBlock, 2);
    gnaw.prepare (sampleRate, maxBlock, 2);
    fuzz.prepare (sampleRate, maxBlock, 2);
    octave.prepare (sampleRate, maxBlock, 2);
    harmonizer.prepare (sampleRate, maxBlock, 2);
    contour.prepare (sampleRate, maxBlock, 2);
    wah.prepare (sampleRate, maxBlock, 2);
    sustainer.prepare (sampleRate, maxBlock, 2);
    eq.prepare (sampleRate, maxBlock, 2);
    delay.prepare (sampleRate, maxBlock, 2);

    for (auto& slot : slots)
    {
        slot.dry.setSize (2, maxBlock);
        slot.dry.clear();
        slot.history.setSize (2, 512);
        slot.history.clear();
        slot.writePos = 0;
        slot.mix.reset (sampleRate, 0.02);
        slot.mix.setCurrentAndTargetValue (0.0f);
        slot.running = false;
    }

    slots[blocks::Gate].latency  = gate.getLatencySamples();
    slots[blocks::Trem].latency  = tremolo.getLatencySamples();
    slots[blocks::Mod].latency   = modulation.getLatencySamples();
    slots[blocks::Chorus].latency  = chorus.getLatencySamples();
    slots[blocks::Flanger].latency = flanger.getLatencySamples();
    slots[blocks::Comp].latency  = compressor.getLatencySamples();
    slots[blocks::Boost].latency = boost.getLatencySamples();
    slots[blocks::Drive].latency = drive.getLatencySamples();
    slots[blocks::Jade].latency  = jade.getLatencySamples();
    slots[blocks::Lemon].latency = lemon.getLatencySamples();
    slots[blocks::Gilt].latency  = gilt.getLatencySamples();
    slots[blocks::Gnaw].latency  = gnaw.getLatencySamples();
    slots[blocks::Fuzz].latency  = fuzz.getLatencySamples();
    slots[blocks::Octave].latency = octave.getLatencySamples();
    slots[blocks::Harmonizer].latency = harmonizer.getLatencySamples();
    slots[blocks::Contour].latency = contour.getLatencySamples();
    slots[blocks::Wah].latency = wah.getLatencySamples();
    slots[blocks::Sustain].latency = sustainer.getLatencySamples();
    slots[blocks::Eq].latency    = eq.getLatencySamples();
    slots[blocks::Delay].latency = delay.getLatencySamples();

    resetEffects();
    orderGain.reset (sampleRate, 0.006);
    orderGain.setCurrentAndTargetValue (1.0f);
    orderFadingOut = false;
    activePacked = chainPacked.load();
    activeOrder = orderRing[(size_t) (activePacked % orderRing.size())];

    // The oversampling filters delay the audio; tell the host so it can line it back up. The room adds none.
    setLatencySamples (engine.getLatencySamples() + cabSim.getLatencySamples() + gate.getLatencySamples() + tremolo.getLatencySamples() + modulation.getLatencySamples() + chorus.getLatencySamples() + flanger.getLatencySamples() + compressor.getLatencySamples()
                       + boost.getLatencySamples() + drive.getLatencySamples() + jade.getLatencySamples() + lemon.getLatencySamples() + gilt.getLatencySamples() + gnaw.getLatencySamples() + fuzz.getLatencySamples() + eq.getLatencySamples() + delay.getLatencySamples());
}

void AmpProcessor::releaseResources()
{
    engine.reset();
    cabSim.reset();
    room.reset();
    roomRunning = false;
    resetEffects();
}

void AmpProcessor::readRoomKnobs (float (&out)[4]) const
{
    for (int i = 0; i < 3; ++i)
        out[i] = knobValue (blocks::Reverb, i + 1);

    out[3] = apvts.getRawParameterValue ("reverb.type")->load();
    amp::displayRoomType.store ((int) (out[3] + 0.5f));
}

std::unique_ptr<juce::AudioBuffer<float>> AmpProcessor::makeRoomBuffer (double sampleRate, float decay, float size, float tone, int type)
{
    auto left = amp::makeRoomImpulse (sampleRate, 1, decay, size, tone, type), right = amp::makeRoomImpulse (sampleRate, 2, decay, size, tone, type);

    // The convolution's head block delays its output by amp::roomConvolutionLatency samples; the impulse's own leading silence pays it back, so the room starts when it always did
    // (where the silence is shorter than that, the smallest Sizes and the two room types that start at once, the room starts late by the difference: at most 256 samples, 5.3 ms at 48 kHz).
    const int trim = std::min (amp::roomConvolutionLatency, amp::roomLeadingSilence (left, right));
    const int length = (int) left.size() - trim;
    auto ir = std::make_unique<juce::AudioBuffer<float>> (2, length);
    ir->copyFrom (0, 0, left.data() + trim, length);
    ir->copyFrom (1, 0, right.data() + trim, length);
    return ir;
}

std::unique_ptr<amp::fx::roomconv::Engine> AmpProcessor::makeRoomEngine (double sampleRate, float decay, float size, float tone, int type)
{
    auto ir = makeRoomBuffer (sampleRate, decay, size, tone, type);
    return amp::fx::roomconv::makeEngine (ir->getReadPointer (0), ir->getReadPointer (1), (size_t) ir->getNumSamples());
}

// Watches the reverb's Decay, Size and Tone. When they have changed and held still for a moment, builds the new
// impulse here, off the audio thread, and leaves it for the audio thread to load.
void AmpProcessor::RoomBuilder::run()
{
    float seen[4] = { -1.0f, -1.0f, -1.0f, -1.0f };

    while (! threadShouldExit())
    {
        wait (80);

        while (auto old = owner.room.takeRetired())   // rooms the audio thread has finished with are freed here, not there
            old.reset();

        const double rate = owner.roomRate.load();

        if (rate <= 0.0)
            continue;

        float now[4];
        owner.readRoomKnobs (now);

        const bool changedFromLoaded = now[0] != owner.roomApplied[0].load() || now[1] != owner.roomApplied[1].load()
                                       || now[2] != owner.roomApplied[2].load() || now[3] != owner.roomApplied[3].load();
        const bool held = now[0] == seen[0] && now[1] == seen[1] && now[2] == seen[2] && now[3] == seen[3];

        for (int i = 0; i < 4; ++i)
            seen[i] = now[i];

        if (! changedFromLoaded || ! held)
            continue;

        auto ir = makeRoomEngine (rate, now[0], now[1], now[2], (int) (now[3] + 0.5f));

        {
            const juce::SpinLock::ScopedLockType lock (owner.roomLock);
            owner.pendingRoom = std::move (ir);
        }

        for (int i = 0; i < 4; ++i)
            owner.roomApplied[i].store (now[i]);
    }
}

// Audio thread (or prepareToPlay): load the impulse the builder left, if any.
void AmpProcessor::applyPendingRoom (double sampleRate)
{
    juce::ignoreUnused (sampleRate);
    std::unique_ptr<amp::fx::roomconv::Engine> ir;

    {
        const juce::SpinLock::ScopedTryLockType lock (roomLock);

        if (lock.isLocked())
            ir = std::move (pendingRoom);
    }

    if (ir != nullptr)
        room.swapIn (std::move (ir));
}

juce::File AmpProcessor::spaceRoomFile()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("Space").getChildFile ("room.wav");
}

// Message thread (prepareToPlay): find the room for this sample rate. Your own file comes first, then the response ToneGrid installed (read in place, never
// copied anywhere), then the room that is made inside this program.
void AmpProcessor::prepareSpace (double sampleRate, int maxBlock)
{
    const auto yourFile = spaceRoomFile();
    auto room = amp::fx::findSpaceRoom (sampleRate, yourFile.existsAsFile() ? std::filesystem::path (yourFile.getFullPathName().toWideCharPointer()) : std::filesystem::path(),
                                        amp::fx::toneGridRoomPath());
    spaceRoomSourceKind.store ((int) room->source);
    space.prepare (sampleRate, maxBlock, room);
}

void AmpProcessor::resetEffects()
{
    springReverb.reset();
    springActive = false;
    gate.reset();
    tremolo.reset();
    modulation.reset();
    chorus.reset();
    flanger.reset();
    compressor.reset();
    boost.reset();
    drive.reset();
    jade.reset();
    lemon.reset();
    gilt.reset();
    gnaw.reset();
    fuzz.reset();
    octave.reset();
    harmonizer.reset();
    contour.reset();
    wah.reset();
    sustainer.reset();
    eq.reset();
    delay.reset();
    doubler.reset();
    color.reset();
    space.reset();
    limiter.reset();

    for (auto& slot : slots)
        slot.running = false;
}

bool AmpProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();

    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;

    // One guitar in (or no input at all, if the host has none to give), one or two channels out.
    const auto input = layouts.getMainInputChannelSet();
    return input == juce::AudioChannelSet::mono() || input.isDisabled();
}

//==============================================================================
void AmpProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const auto started = juce::Time::getHighResolutionTicks();
    const int samples = buffer.getNumSamples();
    processBlockInner (buffer, midi);

    if (samples > 0 && getSampleRate() > 0.0)
    {
        const double seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - started);
        const float load = (float) (seconds / ((double) samples / getSampleRate()));
        const float now = cpuLoad.load (std::memory_order_relaxed);
        cpuLoad.store (load > now ? now + (load - now) * 0.5f : now + (load - now) * 0.02f, std::memory_order_relaxed);   // up quickly, down over about a second
    }
}

void AmpProcessor::processBlockInner (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // MIDI: read the messages that are controls, stamp them with where they fall, and queue them for the message thread.
    if (! midi.isEmpty())
    {
        const int channel = juce::roundToInt (midiChannel->load());
        const double rate = std::max (1.0, getSampleRate());

        for (const auto metadata : midi)
        {
            const auto message = metadata.getMessage();
            const auto* data = metadata.data;
            const int length = metadata.numBytes;

            if (length < 2)
                continue;

            int d1 = data[1];
            const int d2 = length > 2 ? data[2] : 0;

            if ((data[0] & 0xf0) == 0xB0)   // MIDI learn: the next control change (on the channel we listen to) is taught to do the chosen job; afterwards a taught number is read as the one it stands for
            {
                const int target = learnTarget.load();
                const bool heard = channel == 0 || (data[0] & 0x0f) + 1 == channel;

                if (target >= 0 && heard && (target == midictl::expressionCc || d2 >= 64))
                {
                    ccRemap.set (d1, target);
                    learnedFrom.store (d1);
                    learnTarget.store (-1);
                    learnDone.store (true);
                    midiCount.fetch_add (1);
                    midiLastStatus.store (data[0]);
                    midiLastD1.store (data[1]);
                    midiLastD2.store (d2);
                    continue;
                }

                d1 = ccRemap.map (d1);
            }

            auto action = midictl::parse (data[0], d1, d2, channel);
            midiCount.fetch_add (1);
            midiLastStatus.store (data[0]);
            midiLastD1.store (data[1]);
            midiLastD2.store (length > 2 ? data[2] : 0);

            if (action.kind == midictl::Kind::None)
                continue;

            if (action.kind == midictl::Kind::Expression)   // continuous: only the last position matters, so it does not go through the queue
            {
                midiWahPedal.store (action.value);
                continue;
            }

            action.time = (midiClock + (double) metadata.samplePosition) / rate;
            int start1, size1, start2, size2;
            midiFifo.prepareToWrite (1, start1, size1, start2, size2);

            if (size1 > 0)
            {
                midiItems[start1] = { action, data[0], data[1], length > 2 ? data[2] : 0 };
                midiFifo.finishedWrite (1);
            }

            juce::ignoreUnused (message);
        }
    }

    midiClock += (double) buffer.getNumSamples();
    applyPendingRoom (getSampleRate());

    {
        double bpm = 0.0;

        if (auto* playHead = getPlayHead())
            if (auto position = playHead->getPosition())
                if (auto tempo = position->getBpm())
                    bpm = *tempo;

        hostBpm.store (bpm);
    }

    auto knob = [this] (const char* identifier)
    {
        return apvts.getRawParameterValue (identifier)->load() * knobScale;
    };

    amp::Params params;
    // A channel runs its profile only when the source says NAM and a profile is loaded; its Gain knob is then the trim in front of the profile (centre = 0 dB, +-12 dB).
    const bool useNam1 = apvts.getRawParameterValue ("amp.source1")->load() > 0.5f && nam.hasModel (0);
    const bool useNam2 = apvts.getRawParameterValue ("amp.source2")->load() > 0.5f && nam.hasModel (1);
    const bool match = apvts.getRawParameterValue ("amp.match")->load() > 0.5f;
    params.channel  = apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1.0f : 0.0f;
    params.gain1    = knob ("gain1");
    params.volume1  = knob ("volume1");
    params.gain2    = knob ("gain2");
    params.volume2  = knob ("volume2");
    params.bass     = knob ("bass");
    params.mid      = knob ("mid");
    params.treble   = knob ("treble");
    params.presence = knob ("presence");
    params.nam1 = useNam1;
    params.nam2 = useNam2;
    // Calibration: a profile that states its capture level is fed that level (reference - capture, less the Input level knob); one that does not is left as it is.
    const bool calibrate = apvts.getRawParameterValue ("amp.calib")->load() > 0.5f;
    const float calibRef = apvts.getRawParameterValue ("amp.calibref")->load();
    const float calibKnob = inputLevelDb->load();
    const auto calibGain = [&] (int slot)
    {
        return calibrate ? juce::Decibels::decibelsToGain (amp::fx::InputCalibration::gainDb (calibRef, nam.inputLevelDbu (slot), calibKnob)) : 1.0f;
    };
    params.namIn1 = juce::Decibels::decibelsToGain (namIn1Db->load()) * calibGain (0);
    params.namOut1 = match ? nam.levelMatchGain (0) : 1.0f;
    params.namIn2 = juce::Decibels::decibelsToGain (namIn2Db->load()) * calibGain (1);
    params.namOut2 = match ? nam.levelMatchGain (1) : 1.0f;

    // Never more than was prepared for, should a host misbehave.
    const int numChannels = juce::jmin (buffer.getNumChannels(), dryCopy.getNumChannels());
    const int numSamples  = juce::jmin (buffer.getNumSamples(),  dryCopy.getNumSamples());

    if (numSamples < buffer.getNumSamples())
        buffer.clear (numSamples, buffer.getNumSamples() - numSamples);

    if (getTotalNumInputChannels() == 0 || numChannels == 0 || numSamples == 0)
    {
        buffer.clear();
        return;
    }

    // The chain: blocks in the order the user chose. Before the amp there is one channel, the mono guitar; the amp
    // sends its output to every output channel, and everything after it works on all of them.
    float* channels[2] = { buffer.getWritePointer (0), numChannels > 1 ? buffer.getWritePointer (1) : nullptr };
    int active = 1;

    // The tuner hears the raw guitar, before the input level knob.
    const bool tuning = tunerOpen.load();

    if (tuning)
        tuner.push (channels[0], numSamples);

    // A take also keeps the raw guitar (before the input level and everything else), for work on the playing itself.
    if (recording.load() || countInActive.load())
        guitarCopy.copyFrom (0, 0, channels[0], numSamples);

    // The loudest raw sample, before the input level, for the clip lamp and for "Set level".
    float raw = 0.0f;

    for (int n = 0; n < numSamples; ++n)
        raw = juce::jmax (raw, std::abs (channels[0][n]));

    raisePeak (rawInputPeak, raw);

    // "Set level" listens to the raw guitar, before the input level (and stops by itself when its time is up).
    if (levelListening.load())
    {
        raisePeak (levelRawPeak, raw);
        const auto left = levelSamplesLeft.load() - numSamples;
        levelSamplesLeft.store (left > 0 ? left : 0);
    }

    // The input level, before everything else; the meter shows what reaches the chain.
    inputGain.setTargetValue (juce::Decibels::decibelsToGain (inputLevelDb->load()));

    if (inputGain.isSmoothing() || inputGain.getTargetValue() != 1.0f)
        for (int n = 0; n < numSamples; ++n)
            channels[0][n] *= inputGain.getNextValue();

    {
        float peak = 0.0f;

        for (int n = 0; n < numSamples; ++n)
            peak = juce::jmax (peak, std::abs (channels[0][n]));

        raisePeak (inputPeak, peak);

        // "Set threshold" listens to what reaches the chain (and stops by itself when its time is up).
        if (gateListening.load())
        {
            raisePeak (gateHeardPeak, peak);
            const auto left = gateSamplesLeft.load() - numSamples;
            gateSamplesLeft.store (left > 0 ? left : 0);
        }
    }

    // A new order is swapped in under a short fade to silence, so moving a block never clicks.
    if (chainPacked.load() != activePacked && ! orderFadingOut)
    {
        orderGain.setTargetValue (0.0f);
        orderFadingOut = true;
    }

    const auto& order = activeOrder;

    for (int b : order)
    {
        switch (b)
        {
            case blocks::Gate:
                gate.setParams ({ knobValue (blocks::Gate, 0), knobValue (blocks::Gate, 1), knobValue (blocks::Gate, 2), knobValue (blocks::Gate, 3) });
                runEffect (slots[b], gate, blockOn (blocks::Gate), channels, active, numSamples);
                break;

            case blocks::Trem:
            {
                // In tempo mode one cycle is one note: at the host's tempo (if asked and it has one), else the Metronome page's tempo.
                float hz = 0.0f;

                if (tremSync->load() > 0.5f)
                {
                    const double host = hostBpm.load();
                    const double bpm = (tremHost->load() > 0.5f && host > 0.0) ? host : (double) metroBpm->load();
                    hz = (float) amp::fx::tremoloSyncHz (bpm, (int) tremDivision->load());
                }

                tremoloHz.store (hz > 0.0f ? hz : amp::fx::tremoloRateHz (knobValue (blocks::Trem, 0)));
                tremolo.setParams ({ knobValue (blocks::Trem, 0), knobValue (blocks::Trem, 1), knobValue (blocks::Trem, 2), hz, knobValue (blocks::Trem, 3) });
                runEffect (slots[b], tremolo, blockOn (blocks::Trem), channels, active, numSamples);
                break;
            }

            case blocks::Mod:   // the phaser: rate, depth, mix, feedback
                {
                    const float hz = modulationSyncHz (0);
                    modulationHz[0].store (hz > 0.0f ? hz : amp::fx::modulationRateHz (knobValue (blocks::Mod, 0)));
                    modulation.setParams ({ knobValue (blocks::Mod, 0), knobValue (blocks::Mod, 1), knobValue (blocks::Mod, 2), (int) amp::fx::ModMode::Phaser, knobValue (blocks::Mod, 3), 0.0f, knobValue (blocks::Mod, 4), hz, knobValue (blocks::Mod, 5) });
                }
                runEffect (slots[b], modulation, blockOn (blocks::Mod), channels, active, numSamples);
                break;

            case blocks::Chorus:
            {
                const float hz = modulationSyncHz (1);
                modulationHz[1].store (hz > 0.0f ? hz : amp::fx::modulationRateHz (knobValue (blocks::Chorus, 0)));
                chorus.setParams ({ knobValue (blocks::Chorus, 0), knobValue (blocks::Chorus, 1), amp::fx::chorusMixAmount (knobValue (blocks::Chorus, 2)), (int) amp::fx::ModMode::Chorus, -1.0f, 0.0f, knobValue (blocks::Chorus, 3), hz, knobValue (blocks::Chorus, 4),
                                  (int) (chorusType->load() + 0.5f), 10.0f * knobValue (blocks::Chorus, 5) });
                runEffect (slots[b], chorus, blockOn (blocks::Chorus), channels, active, numSamples);
                break;
            }

            case blocks::Flanger:   // rate, depth, mix, manual, feedback
            {
                const float hz = modulationSyncHz (2);
                modulationHz[2].store (hz > 0.0f ? hz : amp::fx::modulationRateHz (knobValue (blocks::Flanger, 0)));
                flanger.setParams ({ knobValue (blocks::Flanger, 0), knobValue (blocks::Flanger, 1), knobValue (blocks::Flanger, 2), (int) amp::fx::ModMode::Flanger,
                                     knobValue (blocks::Flanger, 4), knobValue (blocks::Flanger, 3), knobValue (blocks::Flanger, 5), hz, knobValue (blocks::Flanger, 6) });
                runEffect (slots[b], flanger, blockOn (blocks::Flanger), channels, active, numSamples);
                break;
            }

            case blocks::Comp:
                compressor.setParams ({ knobValue (blocks::Comp, 0), knobValue (blocks::Comp, 1), knobValue (blocks::Comp, 2), 1.0f });   // blend: no longer a control, fully compressed
                runEffect (slots[b], compressor, blockOn (blocks::Comp), channels, active, numSamples);
                compReductionDb.store (blockOn (blocks::Comp) ? compressor.takePeakReductionDb() : 0.0f);
                break;

            case blocks::Boost:
                boost.setParams ({ knobValue (blocks::Boost, 0), knobValue (blocks::Boost, 1), knobValue (blocks::Boost, 3), knobValue (blocks::Boost, 2) });   // gain, treble, bass, level
                runEffect (slots[b], boost, blockOn (blocks::Boost), channels, active, numSamples);
                break;

            case blocks::Drive:
                drive.setParams ({ knobValue (blocks::Drive, 0), knobValue (blocks::Drive, 1), knobValue (blocks::Drive, 2) });
                runEffect (slots[b], drive, blockOn (blocks::Drive), channels, active, numSamples);
                break;

            case blocks::Jade:   // drive, tone, level
                jade.setParams ({ knobValue (blocks::Jade, 0), knobValue (blocks::Jade, 1), knobValue (blocks::Jade, 2) });
                runEffect (slots[b], jade, blockOn (blocks::Jade), channels, active, numSamples);
                break;

            case blocks::Lemon:   // gain, level
                lemon.setParams ({ knobValue (blocks::Lemon, 0), knobValue (blocks::Lemon, 1) });
                runEffect (slots[b], lemon, blockOn (blocks::Lemon), channels, active, numSamples);
                break;

            case blocks::Gilt:   // gain, treble, level
                gilt.setParams ({ knobValue (blocks::Gilt, 0), knobValue (blocks::Gilt, 1), knobValue (blocks::Gilt, 2) });
                runEffect (slots[b], gilt, blockOn (blocks::Gilt), channels, active, numSamples);
                break;

            case blocks::Gnaw:   // distortion, filter, volume
                gnaw.setParams ({ knobValue (blocks::Gnaw, 0), knobValue (blocks::Gnaw, 1), knobValue (blocks::Gnaw, 2) });
                runEffect (slots[b], gnaw, blockOn (blocks::Gnaw), channels, active, numSamples);
                break;

            case blocks::Fuzz:   // fuzz, tone, level
                fuzz.setParams ({ knobValue (blocks::Fuzz, 0), knobValue (blocks::Fuzz, 1), knobValue (blocks::Fuzz, 2) });
                runEffect (slots[b], fuzz, blockOn (blocks::Fuzz), channels, active, numSamples);
                break;

            case blocks::Octave:   // down, up, dry, tone
                octave.setParams ({ knobValue (blocks::Octave, 0), knobValue (blocks::Octave, 1), knobValue (blocks::Octave, 2), knobValue (blocks::Octave, 3) });
                runEffect (slots[b], octave, blockOn (blocks::Octave), channels, active, numSamples);
                break;

            case blocks::Harmonizer:   // key, scale, interval, harmony, tone, chords
                harmonizer.setParams ({ knobValue (blocks::Harmonizer, 0), knobValue (blocks::Harmonizer, 1), knobValue (blocks::Harmonizer, 2), knobValue (blocks::Harmonizer, 3), knobValue (blocks::Harmonizer, 4), knobValue (blocks::Harmonizer, 5) });
                runEffect (slots[b], harmonizer, blockOn (blocks::Harmonizer), channels, active, numSamples);
                break;

            case blocks::Wah:   // pedal, peak, auto, level
                wah.setParams ({ knobValue (blocks::Wah, 0), knobValue (blocks::Wah, 1), knobValue (blocks::Wah, 2), knobValue (blocks::Wah, 3) });
                runEffect (slots[b], wah, blockOn (blocks::Wah), channels, active, numSamples);
                wahPosition.store (wah.currentPosition());
                break;

            case blocks::Sustain:   // sustain, tone, bloom, level
                sustainer.setParams ({ knobValue (blocks::Sustain, 0), knobValue (blocks::Sustain, 1), knobValue (blocks::Sustain, 2), knobValue (blocks::Sustain, 3), knobValue (blocks::Sustain, 4) });
                runEffect (slots[b], sustainer, blockOn (blocks::Sustain), channels, active, numSamples);
                sustainLevelDb.store (sustainer.currentLevelDb());
                sustainGainDb.store (sustainer.currentGainDb());
                break;

            case blocks::Contour:   // the seven sliders, then Level
            {
                amp::fx::Eq7Params contourParams;

                for (int band = 0; band < amp::fx::eq7Bands; ++band)
                    contourParams.band[band] = knobValue (blocks::Contour, band);

                contourParams.level = knobValue (blocks::Contour, amp::fx::eq7Bands);
                contour.setParams (contourParams);
                runEffect (slots[b], contour, blockOn (blocks::Contour), channels, active, numSamples);
                break;
            }

            case blocks::Amp:
                nam.blockBegin();
                engine.process (channels, 1, numSamples, params, nam.stage (0), nam.stage (1));
                nam.blockEnd();

                for (int channel = 1; channel < numChannels; ++channel)
                    buffer.copyFrom (channel, 0, buffer, 0, 0, numSamples);

                active = numChannels;
                break;

            case blocks::Cab:
                processCabinet (channels, active, numSamples);
                color.setParams ({ juce::jlimit (0, 2, (int) (colorMode->load() + 0.5f)), colorOn->load() > 0.5f ? colorAmount->load() * 0.1f : 0.0f });
                color.process (channels, active, numSamples);   // off (0) leaves the samples alone

                space.setAmount (spaceAmount->load() * 0.1f);

                if (space.engaged())   // Space adds a left and a right side to the sound; off (0) does not touch a sample
                {
                    if (active < 2 && numChannels >= 2)
                    {
                        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
                        active = 2;
                    }

                    space.process (channels, active, numSamples);
                }

                break;

            case blocks::Eq:
            {
                amp::fx::Eq10Params eqParams;

                for (int band = 0; band < amp::fx::eqBands; ++band)
                    eqParams.band[band] = knobValue (blocks::Eq, band);

                eqParams.level = knobValue (blocks::Eq, amp::fx::eqBands);
                eq.setParams (eqParams);
                eqMeter.push (channels, active, numSamples);
                runEffect (slots[b], eq, blockOn (blocks::Eq), channels, active, numSamples);
                break;
            }

            case blocks::Delay:
            {
                amp::fx::DelayParams delayParams;
                delayParams.time = knobValue (blocks::Delay, 0);
                delayParams.feedback = knobValue (blocks::Delay, 1);
                delayParams.mix = knobValue (blocks::Delay, 2);
                delayParams.tone = knobValue (blocks::Delay, 3);
                delayParams.duck = knobValue (blocks::Delay, 4);
                delayParams.duckReturn = knobValue (blocks::Delay, 5);
                delayParams.wobble = knobValue (blocks::Delay, 6);
                delayParams.lowCut = knobValue (blocks::Delay, 7);
                const int delayKind = juce::jlimit (0, 2, (int) (delayMode->load() + 0.5f));   // Stereo, Analog or Ping Pong
                delayParams.pingPong = delayKind == 2;
                delayParams.analog = delayKind == 1;

                if (delaySync->load() > 0.5f)
                {
                    const double host = hostBpm.load();
                    const double bpm = (delayHost->load() > 0.5f && host > 0.0) ? host : (double) delayTempo->load();
                    delayParams.timeMs = (float) amp::fx::delaySyncMs (bpm, (int) delayDivision->load());
                }

                delayMs.store (delayParams.timeMs > 0.0f ? delayParams.timeMs : 40.0f * std::pow (25.0f, delayParams.time));
                delay.setParams (delayParams);
                runEffect (slots[b], delay, blockOn (blocks::Delay), channels, active, numSamples);
                break;
            }

            case blocks::Reverb:
                processReverb (channels, active, numSamples);
                break;

            default:
                break;
        }
    }

    // The doubler, last in the chain and before the output level (a mono chain is copied to the right first).
    if (numChannels >= 2)
    {
        if (active < 2 && doublerOn->load() > 0.5f)
            buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

        doubler.setParams ({ doublerOn->load() > 0.5f, doublerMs->load() });
        doubler.process (channels, 2, numSamples);
    }

    if (orderFadingOut || orderGain.isSmoothing())
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const float gain = orderGain.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
                buffer.getWritePointer (channel)[n] *= gain;
        }

        if (orderFadingOut && ! orderGain.isSmoothing())
        {
            activePacked = chainPacked.load();
            activeOrder = orderRing[(size_t) (activePacked % orderRing.size())];
            resetEffects();
            orderGain.setTargetValue (1.0f);
            orderFadingOut = false;
        }
    }

    // The output level, after everything else.
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputLevelDb->load()));

    if (outputGain.isSmoothing() || outputGain.getTargetValue() != 1.0f)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const float gain = outputGain.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
                buffer.getWritePointer (channel)[n] *= gain;
        }
    }

    // Mono: both sides play the average of the two. Nothing runs while it is off (and settled).
    monoMix.setTargetValue (monoOn->load() > 0.5f ? 1.0f : 0.0f);

    if (numChannels >= 2 && (monoMix.isSmoothing() || monoMix.getTargetValue() > 0.5f))
    {
        auto* left = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);

        for (int n = 0; n < numSamples; ++n)
        {
            const float mix = monoMix.getNextValue();
            const float mid = 0.5f * (left[n] + right[n]);
            left[n] += mix * (mid - left[n]);
            right[n] += mix * (mid - right[n]);
        }
    }

    // The safety limiter, after the output level (so a hot Output knob is caught too), before the tuner mute and the recorder (so a take has it).
    {
        const bool limit = limiterOn->load() > 0.5f;

        if (limiter.busy (limit))
        {
            const float lowest = limiter.process (buffer.getArrayOfWritePointers(), numChannels, numSamples, limit);

            // the lowest gain since the window last looked, for the light beside the switch
            if (lowest < limiterLowest.load (std::memory_order_relaxed))
                limiterLowest.store (lowest, std::memory_order_relaxed);
        }
    }

    // While the tuner is open the output goes quiet.
    tunerMute.setTargetValue (tuning ? 0.0f : 1.0f);

    if (tunerMute.isSmoothing() || tunerMute.getTargetValue() != 1.0f)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const float gain = tunerMute.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
                buffer.getWritePointer (channel)[n] *= gain;
        }
    }

    // The four-track recorder records what is heard here (after the output level) and plays the other tracks and its click on top, so a
    // Record-button take includes them.
    if (! multitrackRateOff)
        multitrack.process (buffer.getArrayOfWritePointers(), numChannels, numSamples);

    // A count-in clicks the metronome (not recorded) and starts the take, to the sample, on the beat after the last click.
    int captureFrom = 0;
    bool capturing = recording.load();
    bool clicksForCountIn = false;

    if (countInActive.load())
    {
        if (countInRestart.exchange (false))
            metronome.reset();

        const auto left = countInLeft.load();

        if (left <= (juce::int64) numSamples)
        {
            captureFrom = (int) left;
            countInActive.store (false);
            recording.store (true);

            if (tapArmed.load())
                tapOn.store (true);

            capturing = true;
        }
        else
        {
            clicksForCountIn = true;
            countInLeft.store (left - numSamples);
        }
    }

    // The recording takes the mix as it is here: after the output level, before the metronome's click.
    if (capturing)
    {
        const float* source[2] = { buffer.getReadPointer (0) + captureFrom, buffer.getReadPointer (numChannels > 1 ? 1 : 0) + captureFrom };
        const int count = numSamples - captureFrom;

        {
            const juce::SpinLock::ScopedTryLockType lock (writerLock);

            if (lock.isLocked() && writer != nullptr)
            {
                writer->write (source, count);
                recordedSamples += count;

                // The same samples, the same moment: the guitar file is exactly as long as the take and starts on the same sample.
                if (guitarWriter != nullptr)
                {
                    const float* guitar[1] = { guitarCopy.getReadPointer (0) + captureFrom };
                    guitarWriter->write (guitar, count);
                }
            }
        }

        if (tapOn.load() && count > 0)
        {
            int s1, n1, s2, n2;
            tapFifo.prepareToWrite (count, s1, n1, s2, n2);

            if (n1 + n2 < count)
            {
                tapOverflow.store (true);
            }
            else
            {
                std::copy (source[0], source[0] + n1, tapLeft.begin() + s1);
                std::copy (source[1], source[1] + n1, tapRight.begin() + s1);

                if (n2 > 0)
                {
                    std::copy (source[0] + n1, source[0] + n1 + n2, tapLeft.begin() + s2);
                    std::copy (source[1] + n1, source[1] + n1 + n2, tapRight.begin() + s2);
                }

                tapFifo.finishedWrite (count);
                tapPushed += count;
            }
        }
    }

    // The click: the count-in's four, and (if asked) the same click carried on through the take, in step with it. It is added to the
    // output after the take has copied its samples, so it is never in the take, the video's sound or the clean guitar file.
    const bool clickingTake = capturing && clickDuringTake.load() && takeStartedWithCountIn.load();
    amp::fx::MetronomeParams metro;
    metro.running = metroRunning.load() || clicksForCountIn || clickingTake;
    metro.bpm = metroBpm->load();
    metro.beatsPerBar = (clicksForCountIn || clickingTake) ? countInBeatsTotal : juce::roundToInt (metroBeats->load());
    metro.level = metroLevel->load() * 0.1f;
    metro.accent = clicksForCountIn || clickingTake || metroAccent->load() > 0.5f;

    // The speed trainer belongs to the metronome page only: the count-in and the click kept going through a take run at the set tempo.
    metro.trainer = ! (clicksForCountIn || clickingTake) && metroTrainer->load() > 0.5f;
    metro.stepBpm = metroStep->load();
    metro.everyBars = juce::roundToInt (metroEvery->load());
    metro.topBpm = metroTop->load();

    // Subdivisions and silent bars are the page's too; the count-in and the kept-on click stay plain beats.
    const bool plainClick = clicksForCountIn || clickingTake;
    metro.subdivision = plainClick ? 1 : juce::jlimit (0, 3, juce::roundToInt (metroSubdiv->load())) + 1;
    metro.dropout = ! plainClick && metroDropout->load() > 0.5f;
    metro.playBars = juce::roundToInt (metroPlayBars->load());
    metro.silentBars = juce::roundToInt (metroSilentBars->load());

    if (clicksForCountIn || clickingTake)
        metro.level = clickVolume.load() * 0.1f;   // the recording click's own volume, changeable at any moment
    metronome.setParams (metro);
    metronome.process (buffer.getArrayOfWritePointers(), numChannels, numSamples);

    // The recorder's click, added where the metronome's is: after a take has copied the output, so it is never in one.
    if (! multitrackRateOff)
        multitrack.addClick (buffer.getArrayOfWritePointers(), numChannels, numSamples);

    float peak = 0.0f;

    for (int channel = 0; channel < numChannels; ++channel)
        for (int n = 0; n < numSamples; ++n)
            peak = juce::jmax (peak, std::abs (buffer.getReadPointer (channel)[n]));

    raisePeak (outputPeak, peak);

    // The play-along track, last of all: after the take has copied the output, and after the peak meter, so it is never recorded and never moves the meter.
    if (! tuning)
        playAlong.process (buffer.getWritePointer (0), numChannels > 1 ? buffer.getWritePointer (1) : nullptr, numSamples);
}

// Passes the input through the slot's history, delayed by the effect's latency, into `out` (which may be the same
// buffers as `in`). Called on every block so the history is never stale.
void AmpProcessor::delayInto (FxSlot& slot, const float* const* in, float* const* out, int numChannels, int numSamples)
{
    const int size = slot.history.getNumSamples();

    for (int channel = 0; channel < numChannels; ++channel)
    {
        float* history = slot.history.getWritePointer (channel);
        int pos = slot.writePos;

        for (int n = 0; n < numSamples; ++n)
        {
            const float x = in[channel][n];
            history[pos] = x;
            out[channel][n] = slot.latency > 0 ? history[(pos - slot.latency + size) % size] : x;
            pos = (pos + 1) % size;
        }
    }

    slot.writePos = (slot.writePos + numSamples) % size;
}

double AmpProcessor::tapTempoFromKeyboard()
{
    const double bpm = keyTap.tap (juce::Time::getMillisecondCounterHiRes() * 0.001);

    if (bpm > 0.0)
        for (const char* id : { "metro.bpm", "delay.tempo" })
            if (auto* parameter = apvts.getParameter (id))
                parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) bpm));

    return bpm;
}

// Runs one effect with its on/off crossfade. Switched off and settled, it isn't run at all (the audio only takes the
// delay the effect would have added); switched on it starts from silence (reset) and fades in, so it never replays
// an old tail.
template <class Effect>
void AmpProcessor::runEffect (FxSlot& slot, Effect& effect, bool on, float* const* channels, int numChannels, int numSamples)
{
    slot.mix.setTargetValue (on ? 1.0f : 0.0f);

    if (! on && ! slot.mix.isSmoothing())
    {
        slot.running = false;
        delayInto (slot, channels, channels, numChannels, numSamples);
        return;
    }

    if (! slot.running)
    {
        effect.reset();
        slot.running = true;
    }

    float* dryChannels[2] = { slot.dry.getWritePointer (0), slot.dry.getWritePointer (1) };

    if (on && ! slot.mix.isSmoothing())
    {
        delayInto (slot, channels, dryChannels, numChannels, numSamples);   // keeps the history current
        effect.process (channels, numChannels, numSamples);
        return;
    }

    delayInto (slot, channels, dryChannels, numChannels, numSamples);
    effect.process (channels, numChannels, numSamples);

    for (int n = 0; n < numSamples; ++n)
    {
        const float mix = slot.mix.getNextValue();

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float dry = dryChannels[channel][n];
            channels[channel][n] = dry + (channels[channel][n] - dry) * mix;
        }
    }
}

bool AmpProcessor::cabBypassedByProfile() const
{
    const int slot = apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0;

    if (apvts.getRawParameterValue (slot == 0 ? "amp.source1" : "amp.source2")->load() < 0.5f || ! nam.hasModel (slot))
        return false;

    const int mode = (int) (apvts.getRawParameterValue (slot == 0 ? "amp.cabmode1" : "amp.cabmode2")->load() + 0.5f);
    return mode == 2 || (mode == 0 && nam.includesCab (slot));
}

// The cabinet, faded in and out so switching it doesn't click.
void AmpProcessor::processCabinet (float* const* channels, int numChannels, int numSamples)
{
    for (int channel = 0; channel < numChannels; ++channel)
        dryCopy.copyFrom (channel, 0, channels[channel], numSamples);

    cabinetMix.setTargetValue (apvts.getRawParameterValue ("cab")->load() > 0.5f && ! cabBypassedByProfile() ? 1.0f : 0.0f);

    amp::fx::CabSimParams cabParams;
    cabParams.blend    = knobValue (blocks::Cab, 0);
    cabParams.level    = knobValue (blocks::Cab, 1);
    cabParams.align    = knobValue (blocks::Cab, 2);
    cabParams.position = knobValue (blocks::Cab, 3);
    cabParams.distance = knobValue (blocks::Cab, 4);
    cabParams.lowCut   = knobValue (blocks::Cab, 5);
    cabParams.highCut  = knobValue (blocks::Cab, 6);
    cabSim.setParams (cabParams);
    cabSim.process (channels, numChannels, numSamples);

    // One fade position per sample, shared by every channel.
    for (int n = 0; n < numSamples; ++n)
    {
        const float mix = cabinetMix.getNextValue();

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float dry = dryCopy.getReadPointer (channel)[n];
            const float throughCab = channels[channel][n] * amp::cabMakeupGain;
            channels[channel][n] = dry + (throughCab - dry) * mix;
        }
    }
}

// The reverb's wet signal, in place: the spring tank for the Spring type, the convolution for the others (switching between them clears the one that was not running).
void AmpProcessor::runRoom (juce::dsp::AudioBlock<float> block, int numChannels)
{
    const bool spring = (int) (apvts.getRawParameterValue ("reverb.type")->load() + 0.5f) == (int) amp::RoomType::Spring;

    if (spring)
    {
        if (! springActive)
        {
            springReverb.reset();
            springActive = true;
        }

        springReverb.setControls (knobValue (blocks::Reverb, 1), knobValue (blocks::Reverb, 2), knobValue (blocks::Reverb, 3));
        auto* left = block.getChannelPointer (0);
        springReverb.process (left, numChannels > 1 ? block.getChannelPointer (1) : left, (int) block.getNumSamples());
        return;
    }

    if (springActive)
    {
        room.reset();
        springActive = false;
    }

    float* chans[2] = { block.getChannelPointer (0), numChannels > 1 ? block.getChannelPointer (1) : nullptr };
    room.process (chans, numChannels, (int) block.getNumSamples());
}

// The room reverb, added to the sound. At 0 (or switched off) it is bypassed outright, and its memory cleared so it
// doesn't replay an old tail when it is turned up.
void AmpProcessor::processReverb (float* const* channels, int numChannels, int numSamples)
{
    const float amount = blockOn (blocks::Reverb) ? apvts.getRawParameterValue ("room")->load() * roomWetPerKnobUnit : 0.0f;
    roomLevel.setTargetValue (amount);

    if (roomLevel.getTargetValue() > 0.0f || roomLevel.isSmoothing())
    {
        if (! roomRunning)
        {
            room.reset();
            springReverb.reset();
            for (auto& pd : roomPreDelay) pd.reset();
            for (auto& lc : roomLowCut) lc.reset();
            roomRunning = true;
        }

        for (int channel = 0; channel < numChannels; ++channel)
            roomWet.copyFrom (channel, 0, channels[channel], numSamples);

        // Pre-delay: the room hears the guitar a little late (0 to 120 ms; at 0 the copy is untouched).
        {
            const float preMs = amp::fx::preDelayMs (apvts.getRawParameterValue ("reverb.predelay")->load());

            for (int channel = 0; channel < numChannels && channel < 2; ++channel)
            {
                roomPreDelay[channel].setMs (preMs);

                if (roomPreDelay[channel].active())
                    roomPreDelay[channel].process (roomWet.getWritePointer (channel), numSamples);
            }
        }

        // Low cut: the room is not fed the low end (0 to 10, 64 Hz to 564 Hz; at 0 the copy is untouched).
        {
            const float cutKnob = apvts.getRawParameterValue ("reverb.lowcut")->load();

            for (int channel = 0; channel < numChannels && channel < 2; ++channel)
            {
                roomLowCut[channel].setKnob (cutKnob);

                if (roomLowCut[channel].active())
                    roomLowCut[channel].process (roomWet.getWritePointer (channel), numSamples);
            }
        }

        // Shimmer: the last block's wet, an octave up, goes back in with the guitar (a block late, so it blooms rather than rings at once).
        // At 0 none of this runs, and the reverb is exactly what it was.
        shimmerGain.setTargetValue (blockOn (blocks::Reverb) ? apvts.getRawParameterValue ("reverb.shimmer")->load() * (0.9f / 10.0f) : 0.0f);
        const bool shimmer = shimmerGain.getTargetValue() > 0.0f || shimmerGain.isSmoothing();

        const int voicing = shimmerVoicing.load();

        if (shimmer && voicing > 0)
        {
            // The redesigned shimmer. The room is run in slices of at most 64 samples, and what the shifter makes of one slice goes back in
            // exactly 64 samples later (plus the Delay knob's wait), so the loop is the same whatever buffer the host uses.
            const bool starting = ! shimmerRunning;

            if (starting)
            {
                shimmerRunning = true;

                for (int c = 0; c < 2; ++c)
                {
                    shimmerVoiceFx[c].reset();
                    std::fill (shimmerRing[c].begin(), shimmerRing[c].end(), 0.0f);
                    std::fill (shimmerHeardRing[c].begin(), shimmerHeardRing[c].end(), 0.0f);
                }

                shimmerTime = 0;
            }

            // The shimmer's own controls (all in the middle, or at 0 for Delay, is the voicing as it was).
            const float delayKnob = apvts.getRawParameterValue ("reverb.shdelay")->load();
            const float swellKnob = apvts.getRawParameterValue ("reverb.shswell")->load();
            const float toneKnob  = apvts.getRawParameterValue ("reverb.shtone")->load();
            const float lowKnob   = apvts.getRawParameterValue ("reverb.shlow")->load();
            const float downMix   = 0.45f * (lowKnob / 5.0f);
            shimmerDelaySamples.setTargetValue (0.8f * (delayKnob / 10.0f) * (float) getSampleRate());

            if (starting)   // the wait is whatever the knob says from the first sample, not a glide up from none
                shimmerDelaySamples.setCurrentAndTargetValue (shimmerDelaySamples.getTargetValue());

            if (swellKnob != shimmerShapeKey[0] || toneKnob != shimmerShapeKey[1] || lowKnob != shimmerShapeKey[2])
            {
                shimmerShapeKey[0] = swellKnob; shimmerShapeKey[1] = toneKnob; shimmerShapeKey[2] = lowKnob;

                for (auto& v : shimmerVoiceFx)
                    v.setShape (std::pow (4.0f, (swellKnob - 5.0f) / 5.0f), std::pow (2.0f, (toneKnob - 5.0f) / 5.0f), downMix);
            }

            // More octave-down, or a brighter top, puts more into the loop, so it comes back lower to keep the tail dying away.
            const float toneScale = std::pow (2.0f, (toneKnob - 5.0f) / 5.0f);
            const float downLoud  = std::min (1.0f, 1.45f / (1.0f + downMix));
            const float loudness  = voicing == 3 ? downLoud * downLoud * (toneScale > 1.0f ? 1.0f / toneScale : 1.0f) : 1.0f;
            const float fbScale = (voicing == 1 ? 1.0f : voicing == 2 ? 1.12f : 0.85f) * loudness;
            const float heardScale = ((voicing == 1 ? 0.4f : 0.75f) / 0.9f) * (voicing == 3 ? downLoud : 1.0f);
            const unsigned mask = shimmerRingMask;
            float gains[64];

            for (int start = 0; start < numSamples; start += 64)
            {
                const int len = juce::jmin (64, numSamples - start);

                for (int i = 0; i < len; ++i)
                    gains[i] = shimmerGain.getNextValue();

                const float wait = shimmerDelaySamples.getNextValue();
                shimmerDelaySamples.skip (len - 1);
                const float offset = 64.0f + wait;
                const int whole = (int) offset;
                const float part = offset - (float) whole;

                for (int channel = 0; channel < numChannels; ++channel)
                {
                    auto* wet = roomWet.getWritePointer (channel);
                    const int c = juce::jmin (channel, 1);
                    const auto* ring = shimmerRing[c].data();

                    for (int i = 0; i < len; ++i)
                    {
                        const unsigned t = shimmerTime + (unsigned) i;
                        const float a = ring[(t - (unsigned) whole) & mask];
                        const float b = ring[(t - (unsigned) whole - 1u) & mask];
                        wet[start + i] += (part == 0.0f ? a : a + (b - a) * part) * gains[i] * fbScale;
                    }
                }

                juce::dsp::AudioBlock<float> slice (roomWet.getArrayOfWritePointers(), (size_t) numChannels, (size_t) start, (size_t) len);
                runRoom (slice, numChannels);

                for (int channel = 0; channel < numChannels; ++channel)
                {
                    const int c = juce::jmin (channel, 1);
                    auto* ring = shimmerRing[c].data();
                    auto* heardRing = shimmerHeardRing[c].data();

                    for (int i = 0; i < len; ++i)
                    {
                        float heard = 0.0f;
                        const unsigned t = shimmerTime + (unsigned) i;
                        ring[t & mask] = shimmerVoiceFx[c].process (roomWet.getReadPointer (channel)[start + i], heard);
                        heardRing[t & mask] = heard;

                        // The copy you hear waits the same Delay before it blooms.
                        const int w = (int) wait;
                        const float f = wait - (float) w;
                        const float a = heardRing[(t - (unsigned) w) & mask];
                        const float b = heardRing[(t - (unsigned) w - 1u) & mask];
                        shimmerHeard.getWritePointer (channel)[start + i] = (f == 0.0f ? a : a + (b - a) * f) * gains[i] * heardScale;
                    }
                }

                shimmerTime += (unsigned) len;
            }

            for (int n = 0; n < numSamples; ++n)
            {
                const float level = roomLevel.getNextValue();

                for (int channel = 0; channel < numChannels; ++channel)
                    channels[channel][n] += roomWet.getReadPointer (channel)[n] * level + shimmerHeard.getReadPointer (channel)[n];
            }
        }
        else
        {
            if (shimmer)
            {
                if (! shimmerRunning)
                {
                    shimmerRunning = true;
                    shimmerFb.clear();
                    shimmerShift[0].reset();
                    shimmerShift[1].reset();
                }

                for (int n = 0; n < numSamples; ++n)
                {
                    const float g = shimmerGain.getNextValue();

                    for (int channel = 0; channel < numChannels; ++channel)
                        roomWet.getWritePointer (channel)[n] += shimmerFb.getReadPointer (channel)[n] * g;
                }
            }
            else
            {
                shimmerRunning = false;
            }

            juce::dsp::AudioBlock<float> roomBlock (roomWet.getArrayOfWritePointers(), (size_t) numChannels, 0, (size_t) numSamples);
            runRoom (roomBlock, numChannels);

            if (shimmer)
            {
                for (int channel = 0; channel < numChannels; ++channel)
                    for (int n = 0; n < numSamples; ++n)
                        shimmerFb.getWritePointer (channel)[n] = shimmerShift[channel].process (roomWet.getReadPointer (channel)[n]);
            }

            for (int n = 0; n < numSamples; ++n)
            {
                const float level = roomLevel.getNextValue();

                for (int channel = 0; channel < numChannels; ++channel)
                    channels[channel][n] += roomWet.getReadPointer (channel)[n] * level;
            }

            // The octave-up itself is heard too (the room's own level is far below it), so Shimmer is a voice of its own: 0 to 20% as the knob goes up.
            if (shimmer)
            {
                const float voice = shimmerGain.getCurrentValue() * (0.2f / 0.9f);

                for (int channel = 0; channel < numChannels; ++channel)
                    for (int n = 0; n < numSamples; ++n)
                        channels[channel][n] += shimmerFb.getReadPointer (channel)[n] * voice;
            }
        }
        }
    else
    {
        roomRunning = false;
        shimmerRunning = false;
    }
}

juce::AudioProcessorEditor* AmpProcessor::createEditor()
{
    return new AmpEditor (*this);
}

//==============================================================================
void AmpProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void AmpProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        applyState (juce::ValueTree::fromXml (*xml));
        resetRigHistory();   // a session or host state coming in is a start, not a step
    }
}

/** The Chorus's Mix was linear; now it is on a curve (chorusMixAmount). Takes the Mix as the old scale had it and sets the knob that gives the same amount. */
void AmpProcessor::moveChorusMixToCurve()
{
    if (auto* mix = apvts.getParameter ("chorus.mix"))
        mix->setValueNotifyingHost (mix->convertTo0to1 (10.0f * amp::fx::chorusMixKnobFor (apvts.getRawParameterValue ("chorus.mix")->load() * 0.1f)));

    if (auto* curve = apvts.getParameter ("chorus.curve"))
        curve->setValueNotifyingHost (1.0f);
}

void AmpProcessor::applyState (const juce::ValueTree& loaded)
{
    // A state saved before a parameter existed doesn't mention it. Put those on their defaults, rather than
    // leaving whatever value they had before the state arrived.
    juce::StringArray saved;

    for (const auto& child : loaded)
        if (child.hasProperty ("id"))
            saved.add (child.getProperty ("id").toString());

    apvts.replaceState (loaded);

    for (auto* parameter : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            if (! saved.contains (withId->getParameterID()))
                withId->setValueNotifyingHost (withId->getDefaultValue());

    // A rig saved with the narrower ranges: the NAM Input takes the dB its Gain knob gave, and the gate's Threshold keeps the dB it had.
    if (! saved.contains ("ranges.v2"))
    {
        const auto setKnob = [this] (const char* id, float knobValue)
        {
            if (auto* p = apvts.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (knobValue));
        };

        setKnob ("nam.in1", (apvts.getRawParameterValue ("gain1")->load() - 5.0f) * 2.4f);
        setKnob ("nam.in2", (apvts.getRawParameterValue ("gain2")->load() - 5.0f) * 2.4f);
        if (saved.contains ("gate.threshold"))   // a rig from before the gate keeps the new default
            setKnob ("gate.threshold", 2.5f + 0.45f * apvts.getRawParameterValue ("gate.threshold")->load());
    }

    // A rig saved before Color had its own switch: Color is on when its knob was above 0, so it sounds as it did.
    if (! saved.contains ("color.on"))
        if (auto* on = apvts.getParameter ("color.on"))
            on->setValueNotifyingHost (apvts.getRawParameterValue ("color.amount")->load() > 0.0f ? 1.0f : 0.0f);

    // A rig saved before the four extra drive pedals existed keeps them off the board.
    for (int b : { (int) blocks::Jade, (int) blocks::Lemon, (int) blocks::Gilt, (int) blocks::Gnaw, (int) blocks::Fuzz, (int) blocks::Octave, (int) blocks::Harmonizer, (int) blocks::Contour, (int) blocks::Wah, (int) blocks::Sustain })
        if (! saved.contains (blocks::info (b).onId))
            setBlockHidden (b, true);

    // A boost saved before it had Bass and Level used one Tone knob as a tilt. Treble is that knob, bass is its mirror
    // and level is unity, which sounds exactly as it did.
    if (! saved.contains ("boost.bass") || ! saved.contains ("boost.out"))
    {
        if (auto* tone = apvts.getParameter ("boost.tone"))
            if (! saved.contains ("boost.bass"))
                if (auto* bass = apvts.getParameter ("boost.bass"))
                    bass->setValueNotifyingHost (1.0f - tone->getValue());

        if (! saved.contains ("boost.out"))
            if (auto* out = apvts.getParameter ("boost.out"))
                out->setValueNotifyingHost (out->convertTo0to1 (5.0f));
    }

    // A rig saved before the delay had a type: ping-pong on is Ping Pong, off is Stereo (which sounds as the centred repeats did).
    if (saved.contains ("delay.pingpong") && ! saved.contains ("delay.mode"))
        if (auto* kind = apvts.getParameter ("delay.mode"))
            kind->setValueNotifyingHost (kind->convertTo0to1 (apvts.getRawParameterValue ("delay.pingpong")->load() > 0.5f ? 2.0f : 0.0f));

    // A rig saved when one Modulation block held a chorus, a flanger and a phaser (picked by a mode) moves to the pedal of that kind:
    // its knobs and switch go over, and the new pedal takes the old one's place in the chain. It sounds as it did.
    int movedTo = -1;

    if (saved.contains ("mod.mode") && ! saved.contains ("chorus.on"))
    {
        const auto setKnob = [this] (const char* id, float knobValue)
        {
            if (auto* p = apvts.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (knobValue));
        };
        const auto getKnob = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
        const int mode = (int) (getKnob ("mod.mode") + 0.5f);
        const bool wasOn = getKnob ("mod.on") > 0.5f;
        const float rate = getKnob ("mod.rate"), depth = getKnob ("mod.depth"), mix = getKnob ("mod.mix");

        if (mode == (int) amp::fx::ModMode::Chorus || mode == (int) amp::fx::ModMode::Flanger)
        {
            const bool flanger = mode == (int) amp::fx::ModMode::Flanger;
            const juce::String id = flanger ? "flanger" : "chorus";
            setKnob ((id + ".rate").toRawUTF8(), rate);
            setKnob ((id + ".depth").toRawUTF8(), depth);
            setKnob ((id + ".mix").toRawUTF8(), mix);

            if (flanger)
            {
                setKnob ("flanger.manual", 0.0f);
                setKnob ("flanger.feedback", amp::fx::modFlangerFeedback / 0.9f * 10.0f);   // the fixed amount it always had
            }

            setKnob ((id + ".on").toRawUTF8(), wasOn ? 1.0f : 0.0f);
            setKnob ("mod.on", 0.0f);
            movedTo = flanger ? (int) blocks::Flanger : (int) blocks::Chorus;
        }
        else
            setKnob ("mod.feedback", amp::fx::modPhaserFeedback / 0.9f * 10.0f);
    }

    // A rig saved before the Chorus's Mix had its curve: the Mix moves to the knob setting that gives what it gave.
    if (! saved.contains ("chorus.curve") && (saved.contains ("chorus.mix") || movedTo == (int) blocks::Chorus))
        moveChorusMixToCurve();

    auto order = blocks::fromString (apvts.state.getProperty (chainOrderProperty, juce::var()).toString().toStdString());

    if (movedTo >= 0)
        order = blocks::moved (order, movedTo, blocks::Mod);

    publishOrder (order);
    chainBroadcaster.sendChangeMessage();

    // The profiles the rig names: load them (or let go of the ones it no longer names).
    for (int slot = 0; slot < 2; ++slot)
    {
        const auto path = apvts.state.getProperty (slot == 0 ? namPathProperty1 : namPathProperty2).toString();

        if (path.isEmpty())
            nam.clear (slot);
        else if (nam.status (slot).path != path)
            nam.load (slot, juce::File (path));
    }

    // The recalled state may name another cabinet. Before audio starts there
    // is no sample rate to load it at; prepareToPlay does that instead.
    if (getSampleRate() > 0.0)
        useSavedIr (getSampleRate());
}

//==============================================================================
// Recording
bool AmpProcessor::openRecorder()
{
    if (multitrackRateOff || rate <= 0.0)
        return false;

    if (! (multitrack.isReady() || multitrack.allocate (rate, 120.0)))
        return false;

    amp::RecorderSounds::instance().attach (multitrack);      // the drums and keys play recorded instruments (their synthesised sounds if these can't be read)
    return true;
}

juce::File AmpProcessor::recordingFolder()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("Recordings");
}

juce::File AmpProcessor::startRecording (int countInBeats, bool withTap)
{
    if (recording.load() || countInActive.load() || rate <= 0.0)
        return {};

    const auto folder = recordingFolder();

    if (! folder.createDirectory())
        return {};

    // A name from the time; a second take within the same second gets a number. Nothing is ever overwritten.
    const auto stamp = juce::Time::getCurrentTime().formatted ("shred-meOff %Y-%m-%d %H-%M-%S");
    auto file = folder.getChildFile (stamp + ".wav");

    for (int n = 2; file.exists(); ++n)
        file = folder.getChildFile (stamp + " (" + juce::String (n) + ").wav");

    juce::WavAudioFormat wav;
    auto stream = file.createOutputStream();
    const auto guitarFile = file.getSiblingFile (file.getFileNameWithoutExtension() + " (clean guitar).wav");

    if (stream == nullptr)
        return {};

    std::unique_ptr<juce::AudioFormatWriter> fileWriter (wav.createWriterFor (stream.get(), rate, 2, 24, {}, 0));

    if (fileWriter == nullptr)
        return {};

    stream.release();   // the writer owns it now

    if (! recordThread.isThreadRunning())
        recordThread.startThread();

    // The raw guitar, mono and 24-bit, beside the take. If it can't be made the take is still recorded.
    std::unique_ptr<juce::AudioFormatWriter> guitarFileWriter;

    if (auto guitarStream = guitarFile.createOutputStream())
    {
        guitarFileWriter.reset (wav.createWriterFor (guitarStream.get(), rate, 1, 24, {}, 0));

        if (guitarFileWriter != nullptr)
            guitarStream.release();
    }

    {
        const juce::SpinLock::ScopedLockType lock (writerLock);
        writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (fileWriter.release(), recordThread, 65536);

        if (guitarFileWriter != nullptr)
            guitarWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (guitarFileWriter.release(), recordThread, 65536);

        recordedSamples.store (0);
    }

    {
        const juce::ScopedLock lock (recordingInfoLock);
        lastRecordingFile = file;
        lastGuitarFile = guitarWriter != nullptr ? guitarFile : juce::File();
    }

    // Whatever the tap held from an earlier take is dropped.
    tapFifo.reset();
    tapPushed.store (0);
    tapOverflow.store (false);
    tapOn.store (false);
    tapArmed.store (withTap);

    takeStartedWithCountIn.store (countInBeats > 0);

    if (countInBeats > 0)
    {
        countInBeatsTotal = juce::jlimit (1, 12, countInBeats);
        const double beatSamples = 60.0 * rate / (double) juce::jlimit (30.0f, 300.0f, metroBpm->load());
        countInLeft.store ((juce::int64) std::llround (beatSamples * countInBeatsTotal));
        countInRestart.store (true);
        countInActive.store (true);   // the audio thread starts the take when the count-in is over
    }
    else
    {
        tapOn.store (withTap);
        recording.store (true);
    }

    return file;
}

void AmpProcessor::cancelCountIn()
{
    if (! countInActive.exchange (false))
        return;

    stopRecording();
    getLastRecording().deleteFile();
    getLastGuitarRecording().deleteFile();
}

int AmpProcessor::pullAudioTap (float* left, float* right, int maxSamples)
{
    int s1, n1, s2, n2;
    tapFifo.prepareToRead (maxSamples, s1, n1, s2, n2);

    std::copy (tapLeft.begin() + s1, tapLeft.begin() + s1 + n1, left);
    std::copy (tapRight.begin() + s1, tapRight.begin() + s1 + n1, right);

    if (n2 > 0)
    {
        std::copy (tapLeft.begin() + s2, tapLeft.begin() + s2 + n2, left + n1);
        std::copy (tapRight.begin() + s2, tapRight.begin() + s2 + n2, right + n1);
    }

    tapFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void AmpProcessor::stopRecording()
{
    countInActive.store (false);
    recording.store (false);
    tapOn.store (false);
    tapArmed.store (false);

    // Destroying the writer flushes what is queued and closes the file (on this thread; the audio thread only try-locks).
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> old, oldGuitar;

    {
        const juce::SpinLock::ScopedLockType lock (writerLock);
        old = std::move (writer);
        oldGuitar = std::move (guitarWriter);
    }
}

//==============================================================================
// Presets
juce::File AmpProcessor::presetRoot()
{
    if (const auto overridden = juce::SystemStats::getEnvironmentVariable ("SHRED_PRESET_FOLDER", {}); overridden.isNotEmpty())
        return juce::File (overridden);

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("Presets");
}

juce::File AmpProcessor::presetFolder (int block)
{
    return presetRoot().getChildFile (block < 0 ? juce::String ("Rig") : juce::String (blocks::info (block).key));
}

juce::File AmpProcessor::favouritesFilePath() { return presetRoot().getChildFile ("favourites.txt"); }

juce::StringArray AmpProcessor::listPresets (int block) const
{
    juce::StringArray names;

    for (const auto& file : presetFolder (block).findChildFiles (juce::File::findFiles, false, "*.ampsimpreset"))
        names.add (file.getFileNameWithoutExtension());

    names.sortNatural();

    if (block < 0)   // the whole-rig list keeps the order the player gave it; presets it does not name follow in name order
    {
        juce::StringArray ordered;

        for (const auto& line : juce::StringArray::fromLines (presetOrderFile().loadFileAsString()))
            if (line.startsWith ("rig|") && names.contains (line.substring (4)))
                ordered.addIfNotAlreadyThere (line.substring (4));

        for (const auto& name : names)
            ordered.addIfNotAlreadyThere (name);

        return ordered;
    }

    return names;
}

juce::File AmpProcessor::presetOrderFile()
{
    return presetRoot().getChildFile ("order.txt");
}

void AmpProcessor::moveRigPreset (const juce::String& name, int delta)
{
    auto names = listPresets (-1);
    const int at = names.indexOf (name);
    const int to = at + delta;

    if (at < 0 || to < 0 || to >= names.size())
        return;

    names.move (at, to);
    juce::StringArray lines;

    for (const auto& n : names)
        lines.add ("rig|" + n);

    presetOrderFile().getParentDirectory().createDirectory();
    presetOrderFile().replaceWithText (lines.joinIntoString ("\n") + "\n");
}

AmpProcessor::RigPresetInfo AmpProcessor::rigPresetInfo (const juce::String& name) const
{
    RigPresetInfo info;

    if (name.startsWith (factoryPrefix))
    {
        for (const auto& preset : factory::presets())
            if (name.substring (factoryPrefix.length()) == preset.name)
            {
                info.valid = true;

                for (const auto& v : preset.values)
                    if (juce::String (v.id) == "channel")
                        info.channel = v.value > 0.5f ? 1 : 0;

                for (const auto& v : preset.values)
                    if (juce::String (v.id) == (info.channel == 0 ? "gain1" : "gain2"))
                        info.gain = v.value;
            }

        return info;
    }

    auto xml = juce::XmlDocument::parse (presetFolder (-1).getChildFile (juce::File::createLegalFileName (name) + ".ampsimpreset"));

    if (xml == nullptr)
        return info;

    info.valid = true;
    float source[2] = { 0.0f, 0.0f }, gain[2] = { 5.0f, 5.0f };

    if (auto* p = apvts.getParameter ("gain1")) gain[0] = p->convertFrom0to1 (p->getDefaultValue());
    if (auto* p = apvts.getParameter ("gain2")) gain[1] = p->convertFrom0to1 (p->getDefaultValue());

    for (auto* param : xml->getChildWithTagNameIterator ("PARAM"))
    {
        const auto id = param->getStringAttribute ("id");
        const auto value = (float) param->getDoubleAttribute ("value");

        if (id == "channel")      info.channel = value > 0.5f ? 1 : 0;
        else if (id == "amp.source1") source[0] = value;
        else if (id == "amp.source2") source[1] = value;
        else if (id == "gain1")   gain[0] = value;
        else if (id == "gain2")   gain[1] = value;
    }

    info.namPath = xml->getStringAttribute (info.channel == 0 ? namPathProperty1.toString() : namPathProperty2.toString());
    info.nam = source[info.channel] > 0.5f && info.namPath.isNotEmpty();
    info.gain = gain[info.channel];
    return info;
}

AmpProcessor::PresetResult AmpProcessor::renameRigPreset (const juce::String& from, const juce::String& to)
{
    const auto clean = juce::File::createLegalFileName (to.trim());

    if (clean.isEmpty())
        return { false, "Give the preset a name." };

    const auto folder = presetFolder (-1);
    const auto source = folder.getChildFile (juce::File::createLegalFileName (from) + ".ampsimpreset");
    const auto target = folder.getChildFile (clean + ".ampsimpreset");

    if (! source.existsAsFile())
        return { false, "There is no preset called \"" + from + "\"." };

    if (clean == juce::File::createLegalFileName (from))
        return { true, clean };

    const bool onlyCase = clean.equalsIgnoreCase (juce::File::createLegalFileName (from));

    if (target.existsAsFile() && ! onlyCase)
        return { false, "There is already a preset called \"" + clean + "\"." };

    if (onlyCase)
    {
        const auto temp = folder.getChildFile (clean + ".renaming");

        if (! source.moveFileTo (temp) || ! temp.moveFileTo (target))
            return { false, "Couldn't rename the preset file." };
    }
    else if (! source.moveFileTo (target))
        return { false, "Couldn't rename the preset file." };

    const auto rewrite = [&] (const juce::File& file)
    {
        if (! file.existsAsFile())
            return;

        juce::StringArray lines;

        for (const auto& line : juce::StringArray::fromLines (file.loadFileAsString()))
            if (line.isNotEmpty())
                lines.add (line == "rig|" + juce::File::createLegalFileName (from) ? "rig|" + clean : line);

        file.replaceWithText (lines.joinIntoString ("\n") + "\n");
    };

    rewrite (presetOrderFile());
    rewrite (favouritesFilePath());

    if (currentRigPreset() == juce::File::createLegalFileName (from))
        apvts.state.setProperty (rigPresetProperty, clean, nullptr);

    return { true, clean };
}

AmpProcessor::PresetResult AmpProcessor::duplicateRigPreset (const juce::String& name)
{
    const auto folder = presetFolder (-1);
    const bool isFactory = name.startsWith (factoryPrefix);
    const auto base = isFactory ? name.substring (factoryPrefix.length()) : juce::File::createLegalFileName (name);
    std::unique_ptr<juce::XmlElement> xml;

    if (isFactory)
    {
        const auto tree = factoryTree (base);

        if (! tree.isValid())
            return { false, "There is no factory preset called \"" + base + "\"." };

        xml = tree.createXml();
    }
    else
        xml = juce::XmlDocument::parse (folder.getChildFile (base + ".ampsimpreset"));

    if (xml == nullptr)
        return { false, "Couldn't read the preset \"" + base + "\"." };

    juce::String copy = base + " copy";

    for (int n = 2; folder.getChildFile (juce::File::createLegalFileName (copy) + ".ampsimpreset").existsAsFile(); ++n)
        copy = base + " copy " + juce::String (n);

    copy = juce::File::createLegalFileName (copy);

    if (! folder.createDirectory() || ! xml->writeTo (folder.getChildFile (copy + ".ampsimpreset")))
        return { false, "Couldn't write the preset file." };

    // the copy goes right under the original, when that is one of yours
    if (! isFactory)
    {
        auto names = listPresets (-1);
        const int at = names.indexOf (copy), after = names.indexOf (base);

        if (at >= 0 && after >= 0)
        {
            names.move (at, juce::jmin (after + 1, names.size() - 1));
            juce::StringArray lines;

            for (const auto& n : names)
                lines.add ("rig|" + n);

            presetOrderFile().getParentDirectory().createDirectory();
            presetOrderFile().replaceWithText (lines.joinIntoString ("\n") + "\n");
        }
    }

    return { true, copy };
}

// The parameters a block preset holds: the block's knobs, and for some blocks the extras that live beside them.
// The on/off switch stays out, so loading a sound into a bypassed pedal doesn't switch it on.
juce::StringArray AmpProcessor::blockParameterIds (int block)
{
    juce::StringArray ids;
    const auto& info = blocks::info (block);

    if (block == blocks::Amp)
        ids.addArray ({ "channel", "gain1", "volume1", "gain2", "volume2", "bass", "mid", "treble", "presence", "color.amount", "color.mode", "color.on", "nam.in1", "nam.in2", "ranges.v2" });

    if (block == blocks::Gate)
        ids.add ("ranges.v2");

    for (int k = 0; k < info.numKnobs; ++k)
        ids.add (info.knobs[k].id);

    if (block == blocks::Cab)
        ids.add ("space.amount");

    if (block == blocks::Delay)
        ids.addArray ({ "delay.mode", "delay.sync", "delay.host", "delay.tempo", "delay.division" });

    if (block == blocks::Reverb)
        ids.add ("reverb.type");

    if (block == blocks::Chorus)
        ids.addArray ({ "chorus.type", "chorus.curve" });

    if (block == blocks::Trem)
        ids.addArray ({ "trem.sync", "trem.host", "trem.division" });

    if (blocks::isModulation (block))
        ids.addArray ({ juce::String (info.key) + ".sync", juce::String (info.key) + ".host", juce::String (info.key) + ".division" });

    return ids;
}

AmpProcessor::PresetResult AmpProcessor::savePreset (int block, const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());

    if (clean.isEmpty())
        return { false, "Give the preset a name." };

    const auto folder = presetFolder (block);

    if (! folder.createDirectory())
        return { false, "Couldn't create the folder " + folder.getFullPathName() };

    std::unique_ptr<juce::XmlElement> xml;

    if (block < 0)
    {
        apvts.state.setProperty (rigPresetProperty, clean, nullptr);
        xml = apvts.copyState().createXml();
    }
    else
    {
        xml = std::make_unique<juce::XmlElement> ("BlockPreset");
        xml->setAttribute ("block", blocks::info (block).key);

        for (const auto& id : blockParameterIds (block))
            if (auto* value = apvts.getRawParameterValue (id))
            {
                auto* param = xml->createNewChildElement ("PARAM");
                param->setAttribute ("id", id);
                param->setAttribute ("value", (double) value->load());
            }

        if (block == blocks::Cab)
        {
            xml->setAttribute ("ir1", savedIrFile (0).getFullPathName());
            xml->setAttribute ("ir2", savedIrFile (1).getFullPathName());
        }
    }

    if (xml == nullptr || ! xml->writeTo (folder.getChildFile (clean + ".ampsimpreset")))
        return { false, "Couldn't write the preset file." };

    return { true, {} };
}

juce::ValueTree AmpProcessor::factoryTree (const juce::String& name) const
{
    const factory::Preset* found = nullptr;

    for (const auto& preset : factory::presets())
        if (name == preset.name)
            found = &preset;

    if (found == nullptr)
        return {};

    // Every parameter on its default, then the preset's values. The input and output levels and the metronome keep what they have.
    juce::ValueTree tree (apvts.state.getType());

    for (auto* parameter : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (parameter))
        {
            const auto id = withId->getParameterID();
            const bool keep = id.startsWith ("metro.") || id.startsWith ("midi.") || id == "input.level" || id == "output.level" || id == "limit.on" || id == "output.mono" || id == "amp.calib" || id == "amp.calibref";
            float value = keep ? apvts.getRawParameterValue (id)->load()
                               : withId->convertFrom0to1 (withId->getDefaultValue());

            if (! keep)
                for (const auto& v : found->values)
                    if (id == v.id)
                        value = v.value;

            juce::ValueTree child ("PARAM");
            child.setProperty ("id", id, nullptr);
            child.setProperty ("value", (double) value, nullptr);
            tree.appendChild (child, nullptr);
        }

    return tree;
}

juce::StringArray AmpProcessor::factoryPresetNames()
{
    juce::StringArray names;

    for (const auto& preset : factory::presets())
        names.add (preset.name);

    return names;
}

juce::String AmpProcessor::factoryPresetAbout (const juce::String& name)
{
    for (const auto& preset : factory::presets())
        if (name == preset.name)
            return preset.about;

    return {};
}

const juce::String AmpProcessor::factoryPrefix { "factory:" };

AmpProcessor::PresetResult AmpProcessor::loadFactoryPreset (const juce::String& name)
{
    auto tree = factoryTree (name);

    if (! tree.isValid())
        return { false, "There is no factory preset called \"" + name + "\"." };

    applyState (tree);   // no chain order and no IR files in it: the default order and the built-in cabinet
    apvts.state.setProperty (rigPresetProperty, factoryPrefix + name, nullptr);
    presetBroadcaster.sendChangeMessage();
    return { true, {} };
}

// Cycles a second for a tempo-locked phaser, chorus or flanger (slot 0, 1, 2), or 0 when it is not in tempo mode: the host's tempo if asked and it has one, else the Metronome page's.
float AmpProcessor::modulationSyncHz (int slot) const
{
    if (modSync[slot]->load() <= 0.5f)
        return 0.0f;

    const double host = hostBpm.load();
    const double bpm = (modHost[slot]->load() > 0.5f && host > 0.0) ? host : (double) metroBpm->load();
    return (float) amp::fx::modSyncHz (bpm, (int) modDivision[slot]->load());
}

//==============================================================================
// Favourites and stepping through the presets
namespace
{
juce::File favouritesFile()
{
    return AmpProcessor::favouritesFilePath();
}

// Block -1 is the whole-rig list; -2 is the cabinet impulse responses (the name is the file's full path).
juce::String favouriteKey (int block) { return block == -2 ? juce::String ("ir") : block < 0 ? juce::String ("rig") : juce::String (blocks::info (block).key); }

juce::StringArray readFavourites (int block)
{
    juce::StringArray names;
    const auto key = favouriteKey (block) + "|";

    for (const auto& line : juce::StringArray::fromLines (favouritesFile().loadFileAsString()))
        if (line.startsWith (key) && line.length() > key.length())
            names.addIfNotAlreadyThere (line.substring (key.length()));

    return names;
}
}

juce::StringArray AmpProcessor::favouritePresets (int block) const
{
    const auto marked = readFavourites (block);
    juce::StringArray shown;

    for (const auto& name : listPresets (block))
        if (marked.contains (name))
            shown.add (name);

    if (block < 0)
        for (const auto& name : factoryPresetNames())
            if (marked.contains (factoryPrefix + name))
                shown.add (factoryPrefix + name);

    return shown;
}

bool AmpProcessor::isFavouritePreset (int block, const juce::String& name) const
{
    return readFavourites (block).contains (name);
}

juce::StringArray AmpProcessor::favouriteNames (int block) const
{
    return readFavourites (block);
}

void AmpProcessor::setFavouritePreset (int block, const juce::String& name, bool favourite)
{
    const auto key = favouriteKey (block) + "|";
    juce::StringArray lines;

    for (const auto& line : juce::StringArray::fromLines (favouritesFile().loadFileAsString()))
        if (line.isNotEmpty() && line != key + name)
            lines.add (line);

    if (favourite && name.isNotEmpty())
        lines.add (key + name);

    favouritesFile().getParentDirectory().createDirectory();
    favouritesFile().replaceWithText (lines.joinIntoString ("\n") + (lines.isEmpty() ? "" : "\n"));
}

AmpProcessor::PresetResult AmpProcessor::stepRigPreset (int direction)
{
    auto order = favouritePresets (-1);

    if (order.isEmpty())
    {
        order = listPresets (-1);

        for (const auto& name : factoryPresetNames())
            order.add (factoryPrefix + name);
    }

    if (order.isEmpty())
        return { false, "There are no presets." };

    const int n = order.size();
    const int at = order.indexOf (currentRigPreset());
    const int next = at < 0 ? (direction > 0 ? 0 : n - 1) : ((at + (direction > 0 ? 1 : n - 1)) % n);
    const auto name = order[next];
    const auto result = name.startsWith (factoryPrefix) ? loadFactoryPreset (name.substring (factoryPrefix.length())) : loadPreset (-1, name);

    if (! result.ok)
        return result;

    return { true, name.startsWith (factoryPrefix) ? name.substring (factoryPrefix.length()) : name };
}

bool AmpProcessor::rigPresetEdited (const juce::String& name) const
{
    if (name.startsWith (factoryPrefix))
    {
        const auto saved = factoryTree (name.substring (factoryPrefix.length()));

        if (! saved.isValid())
            return false;

        for (const auto& child : saved)
            if (auto* now = apvts.getRawParameterValue (child.getProperty ("id").toString()))
                if (std::abs ((double) now->load() - (double) child.getProperty ("value")) > 0.002)
                    return true;

        for (const auto& property : { cabIrProperty, cabIr2Property })
            if (apvts.state.getProperty (property).toString().isNotEmpty())
                return true;

        return apvts.state.getProperty (chainOrderProperty).toString().isNotEmpty()
               && apvts.state.getProperty (chainOrderProperty).toString() != juce::String (blocks::toString (blocks::defaultOrder()));
    }

    auto xml = juce::XmlDocument::parse (presetFolder (-1).getChildFile (juce::File::createLegalFileName (name) + ".ampsimpreset"));

    if (xml == nullptr)
        return false;

    const auto saved = juce::ValueTree::fromXml (*xml);

    for (const auto& child : saved)
    {
        if (! child.hasProperty ("id"))
            continue;

        if (auto* now = apvts.getRawParameterValue (child.getProperty ("id").toString()))
            if (std::abs ((double) now->load() - (double) child.getProperty ("value")) > 0.002)
                return true;
    }

    for (const auto& property : { cabIrProperty, cabIr2Property, chainOrderProperty })
        if (saved.getProperty (property).toString() != apvts.state.getProperty (property).toString())
            return true;

    return false;
}

AmpProcessor::PresetResult AmpProcessor::loadPreset (int block, const juce::String& name)
{
    const auto file = presetFolder (block).getChildFile (juce::File::createLegalFileName (name) + ".ampsimpreset");
    auto xml = juce::XmlDocument::parse (file);

    if (xml == nullptr)
        return { false, "Couldn't read the preset \"" + name + "\"." };

    juce::StringArray missing;

    if (block < 0)
    {
        if (xml->getTagName() != apvts.state.getType().toString())
            return { false, "\"" + name + "\" is not a rig preset." };

        auto tree = juce::ValueTree::fromXml (*xml);

        for (const auto& property : { cabIrProperty, cabIr2Property })
        {
            const auto path = tree.getProperty (property).toString();

            if (path.isNotEmpty() && ! juce::File (path).existsAsFile())
                missing.add (juce::File (path).getFileName());
        }

        const float channelKept = midiChannel->load();
        applyState (tree);   // a missing IR file falls back to the built-in cabinet, or an empty second slot

        if (auto* channel = apvts.getParameter ("midi.channel"))   // the MIDI channel belongs to the player's gear, not to a sound
            channel->setValueNotifyingHost (channel->convertTo0to1 (channelKept));
        apvts.state.setProperty (rigPresetProperty, juce::File::createLegalFileName (name), nullptr);
    }
    else
    {
        if (xml->getTagName() != "BlockPreset" || xml->getStringAttribute ("block") != blocks::info (block).key)
            return { false, "\"" + name + "\" is not a " + blocks::info (block).name + " preset." };

        bool hasBoostBass = false, hasBoostOut = false, hasColor = false, hasSpace = false, hasColorOn = false, hasRanges = false, hasChorusType = false, hasChorusCurve = false;

        for (auto* param : xml->getChildWithTagNameIterator ("PARAM"))
        {
            const auto id = param->getStringAttribute ("id");
            hasBoostBass = hasBoostBass || id == "boost.bass";
            hasBoostOut = hasBoostOut || id == "boost.out";
            hasColor = hasColor || id == "color.amount";
            hasColorOn = hasColorOn || id == "color.on";
            hasRanges = hasRanges || id == "ranges.v2";
            hasSpace = hasSpace || id == "space.amount";
            hasChorusType = hasChorusType || id == "chorus.type";
            hasChorusCurve = hasChorusCurve || id == "chorus.curve";

            if (auto* parameter = apvts.getParameter (id))
            {
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) param->getDoubleAttribute ("value")));
                parameter->endChangeGesture();
            }
        }

        if (block == blocks::Chorus)
        {
            if (! hasChorusType)   // a chorus preset from before the types: Classic, Tone open, so it sounds as it did
            {
                if (auto* kind = apvts.getParameter ("chorus.type"))
                    kind->setValueNotifyingHost (0.0f);

                if (auto* tone = apvts.getParameter ("chorus.tone"))
                    tone->setValueNotifyingHost (tone->convertTo0to1 (10.0f));
            }

            if (! hasChorusCurve)   // and from before the Mix curve: the Mix moves to the knob setting that gives what it gave
                moveChorusMixToCurve();
        }

        if (block == blocks::Amp && ! hasColor)   // an amp preset from before Color existed: Color off, so it sounds as it did
            if (auto* colorKnob = apvts.getParameter ("color.amount"))
                colorKnob->setValueNotifyingHost (0.0f);

        if (! hasRanges && (block == blocks::Amp || block == blocks::Gate))   // a preset from before the wider Input and Threshold: the same dB
        {
            const auto setKnob = [this] (const char* id, float knobValue)
            {
                if (auto* p = apvts.getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 (knobValue));
            };

            if (block == blocks::Amp)
            {
                setKnob ("nam.in1", (apvts.getRawParameterValue ("gain1")->load() - 5.0f) * 2.4f);
                setKnob ("nam.in2", (apvts.getRawParameterValue ("gain2")->load() - 5.0f) * 2.4f);
            }
            else
                setKnob ("gate.threshold", 2.5f + 0.45f * apvts.getRawParameterValue ("gate.threshold")->load());
        }

        if (block == blocks::Amp && ! hasColorOn)   // an amp preset from before Color had a switch: on when its Color was above 0
            if (auto* colorSwitch = apvts.getParameter ("color.on"))
                colorSwitch->setValueNotifyingHost (apvts.getRawParameterValue ("color.amount")->load() > 0.0f ? 1.0f : 0.0f);

        if (block == blocks::Cab && ! hasSpace)   // a cabinet preset from before Space existed: Space off, so it sounds as it did
            if (auto* spaceKnob = apvts.getParameter ("space.amount"))
                spaceKnob->setValueNotifyingHost (0.0f);

        if (block == blocks::Boost)   // a boost preset from before Bass and Level existed: same sound as it had
        {
            if (! hasBoostBass)
                if (auto* tone = apvts.getParameter ("boost.tone"))
                    if (auto* bass = apvts.getParameter ("boost.bass"))
                        bass->setValueNotifyingHost (1.0f - tone->getValue());

            if (! hasBoostOut)
                if (auto* out = apvts.getParameter ("boost.out"))
                    out->setValueNotifyingHost (out->convertTo0to1 (5.0f));
        }

        if (block == blocks::Cab && xml->hasAttribute ("ir1"))
        {
            const juce::File ir1 (xml->getStringAttribute ("ir1")), ir2 (xml->getStringAttribute ("ir2"));

            if (ir1.getFullPathName().isEmpty())
                requestBuiltinCab();
            else if (! requestIrFile (ir1, 0))
            {
                missing.add (ir1.getFileName());
                requestBuiltinCab();
            }

            if (ir2.getFullPathName().isEmpty())
                clearSecondIr();
            else if (! requestIrFile (ir2, 1))
            {
                missing.add (ir2.getFileName());
                clearSecondIr();
            }
        }
    }

    presetBroadcaster.sendChangeMessage();

    if (missing.isEmpty())
        return { true, {} };

    return { true, "Loaded, but the impulse response file " + missing.joinIntoString (", ") + " is missing, so the built-in cabinet or an empty slot stands in." };
}

bool AmpProcessor::deletePreset (int block, const juce::String& name)
{
    return presetFolder (block).getChildFile (juce::File::createLegalFileName (name) + ".ampsimpreset").deleteFile();
}

//==============================================================================
void AmpProcessor::loadNamProfile (int channel, const juce::File& chosen)
{
    // A profile from anywhere else on the PC is copied into the NAM library first (the original is left alone) and the copy is what is loaded,
    // so it can be found and loaded again from the Library window.
    auto file = chosen;
    juce::String problem;
    juce::File inLibrary;

    if (chosen.existsAsFile() && namlib::importFile (chosen, inLibrary, problem))
        file = inLibrary;

    apvts.state.setProperty (channel == 0 ? namPathProperty1 : namPathProperty2, file.getFullPathName(), nullptr);
    nam.load (channel, file);
    namLibraryBroadcaster.sendChangeMessage();
}

void AmpProcessor::clearNamProfile (int channel)
{
    apvts.state.removeProperty (channel == 0 ? namPathProperty1 : namPathProperty2, nullptr);
    nam.clear (channel);

    if (auto* source = apvts.getParameter (channel == 0 ? "amp.source1" : "amp.source2"))
        source->setValueNotifyingHost (0.0f);
}

/** Hands a new order to the audio thread. Each order goes in the next slot of a small ring and the counter that names the slot is published after it, so the audio thread
    never sees half an order (there are more blocks than a single 64-bit number can rank). A slot is not reused until 64 changes later. */
void AmpProcessor::publishOrder (const blocks::Order& order)
{
    const juce::ScopedLock lock (orderLock);
    const auto current = chainPacked.load();

    if (orderRing[(size_t) (current % orderRing.size())] == order)
        return;

    const auto next = current + 1;
    orderRing[(size_t) (next % orderRing.size())] = order;
    chainPacked.store (next);
}

blocks::Order AmpProcessor::getChainOrder() const
{
    return orderRing[(size_t) (chainPacked.load() % orderRing.size())];
}

void AmpProcessor::setChainOrder (const blocks::Order& order)
{
    if (! blocks::isValid (order))
        return;

    apvts.state.setProperty (chainOrderProperty, juce::String (blocks::toString (order)), nullptr);
    publishOrder (order);
    chainBroadcaster.sendChangeMessage();
}

int AmpProcessor::getHiddenMask() const
{
    int mask = 0;

    for (const auto& key : juce::StringArray::fromTokens (apvts.state.getProperty (hiddenBlocksProperty).toString(), ",", ""))
        for (int b = 0; b < blocks::Count; ++b)
            if (key == blocks::info (b).key && blocks::info (b).movable)
                mask |= 1 << b;

    return mask;
}

void AmpProcessor::resetChain()
{
    flushRigHistory (true);

    const auto setKnob = [this] (const char* id, float knobValue)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (knobValue));
    };

    setKnob ("color.amount", 0.0f);
    setKnob ("color.on", 0.0f);
    setKnob ("nam.in1", 0.0f);
    setKnob ("nam.in2", 0.0f);
    setKnob ("space.amount", 0.0f);

    for (const char* id : { "gain1", "volume1", "gain2", "volume2", "bass", "mid", "treble", "presence",
                            "eq.b0", "eq.b1", "eq.b2", "eq.b3", "eq.b4", "eq.b5", "eq.b6", "eq.b7", "eq.b8", "eq.b9" })
        setKnob (id, 5.0f);

    for (int b = 0; b < blocks::Count; ++b)
        if (blocks::info (b).movable && blocks::info (b).onId != nullptr)
            setBlockHidden (b, true);   // switches it off and takes it off the board

    setChainOrder (blocks::defaultOrder());
    flushRigHistory (true);
}

void AmpProcessor::setBlockHidden (int block, bool hidden)
{
    if (! blocks::info (block).movable)
        return;

    int mask = getHiddenMask();
    mask = hidden ? (mask | (1 << block)) : (mask & ~(1 << block));
    juce::StringArray keys;

    for (int b = 0; b < blocks::Count; ++b)
        if (mask & (1 << b))
            keys.add (blocks::info (b).key);

    apvts.state.setProperty (hiddenBlocksProperty, keys.joinIntoString (","), nullptr);

    if (hidden)
        if (auto* parameter = apvts.getParameter (blocks::info (block).onId))
            parameter->setValueNotifyingHost (0.0f);

    chainBroadcaster.sendChangeMessage();
}

//==============================================================================
bool AmpProcessor::requestIrFile (const juce::File& file, int slot)
{
    if (auto ir = readIrFile (file, getSampleRate()))
    {
        apvts.state.setProperty (slot == 0 ? cabIrProperty : cabIr2Property, file.getFullPathName(), nullptr);
        sendIr (slot, *ir);
        irBroadcaster.sendChangeMessage();
        return true;
    }

    return false;
}

void AmpProcessor::requestBuiltinCab()
{
    if (getSampleRate() > 0.0)
        useBuiltinIr (getSampleRate());
}

void AmpProcessor::clearSecondIr()
{
    apvts.state.setProperty (cabIr2Property, juce::var(), nullptr);
    cabSim.setImpulse (1, nullptr, 0, 0);
    irBroadcaster.sendChangeMessage();
}

juce::File AmpProcessor::irFolder()
{
    // SHRED_IR_FOLDER points the library somewhere else; the tests use it so they never touch the real one.
    const auto override_ = juce::SystemStats::getEnvironmentVariable ("SHRED_IR_FOLDER", {});

    if (override_.isNotEmpty())
        return juce::File (override_);

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("IRs");
}

juce::String AmpProcessor::irFilePatterns()
{
    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    return manager.getWildcardForAllFormats();
}

// Hands an IR to the cabinet. The cabinet builds its spectra here, on the calling thread, and the audio thread
// crosses over to them without a click.
void AmpProcessor::sendIr (int slot, const juce::AudioBuffer<float>& ir)
{
    cabSim.setImpulse (slot, ir.getArrayOfReadPointers(), ir.getNumChannels(), ir.getNumSamples());
}

void AmpProcessor::useSavedIr (double sampleRate)
{
    const auto file = savedIrFile();
    std::unique_ptr<juce::AudioBuffer<float>> ir;

    if (file.getFullPathName().isNotEmpty())
        ir = readIrFile (file, sampleRate);

    if (ir != nullptr)
        sendIr (0, *ir);
    else
        useBuiltinIr (sampleRate);   // the file is gone or can't be read: the built-in cabinet stands in, and the state says so

    // The second slot: its file if there is one that can be read, otherwise empty.
    const auto file2 = savedIrFile (1);

    if (file2.getFullPathName().isNotEmpty())
    {
        if (auto ir2 = readIrFile (file2, sampleRate))
        {
            sendIr (1, *ir2);
            return;
        }

        apvts.state.setProperty (cabIr2Property, juce::var(), nullptr);
        irBroadcaster.sendChangeMessage();
    }

    cabSim.setImpulse (1, nullptr, 0, 0);
}

void AmpProcessor::useBuiltinIr (double sampleRate)
{
    apvts.state.setProperty (cabIrProperty, juce::var(), nullptr);
    irBroadcaster.sendChangeMessage();
    sendIr (0, *makeBuiltinCab (sampleRate));
}

juce::File AmpProcessor::savedIrFile (int slot) const
{
    return juce::File (apvts.state.getProperty (slot == 0 ? cabIrProperty : cabIr2Property, juce::var()).toString());
}

bool AmpProcessor::deleteIrFile (const juce::File& file, juce::String& problem)
{
    if (file.getParentDirectory() != irFolder())
    {
        problem = "\"" + file.getFileName() + "\" isn't in the IR folder, so it was left alone.";
        return false;
    }

    if (! file.existsAsFile())
    {
        problem = "\"" + file.getFileName() + "\" is already gone.";
        return false;
    }

#if JUCE_MAC
    const char* binName = "Trash";
#else
    const char* binName = "Recycle Bin";
#endif
    if (! file.moveToTrash())
    {
        problem = "Couldn't move \"" + file.getFileName() + "\" to the " + juce::String (binName) + ". Is another program using it?";
        return false;
    }

    // Let go of it in whichever slot had it, before anything tries to read it again.
    if (savedIrFile (1) == file)
        clearSecondIr();

    if (savedIrFile (0) == file)
        requestBuiltinCab();

    return true;
}

juce::StringArray AmpProcessor::presetsUsingIr (const juce::File& file) const
{
    juce::StringArray names;

    const auto scan = [&] (int block, const char* a, const char* b, const juce::String& label)
    {
        for (const auto& preset : presetFolder (block).findChildFiles (juce::File::findFiles, false, "*.ampsimpreset"))
            if (auto xml = juce::XmlDocument::parse (preset))
            {
                const juce::File one (xml->getStringAttribute (a)), two (xml->getStringAttribute (b));

                if ((one != juce::File {} && one == file) || (two != juce::File {} && two == file))
                    names.add (label + preset.getFileNameWithoutExtension());
            }
    };

    scan (-1, cabIrProperty.toString().toRawUTF8(), cabIr2Property.toString().toRawUTF8(), "Rig: ");
    scan (blocks::Cab, "ir1", "ir2", "Cab: ");
    return names;
}

//==============================================================================
// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AmpProcessor();
}
