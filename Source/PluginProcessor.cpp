#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
// Knobs read 0-10 like the real thing; the engine wants 0-1.
constexpr float knobScale = 0.1f;

// The room's wet level against the dry sound at the middle of its knob (5), about 12 dB down.
// It scales linearly with the knob.
constexpr float roomWetPerKnobUnit = 0.12f / 5.0f;

// IRs are cut to this long. A cabinet's response is long over by then, and it
// keeps the convolution cheap.
constexpr double maxIrSeconds = 0.15;

// Only the start of a file is read. That leaves room for silence ahead of the
// IR, which gets trimmed off.
constexpr double maxFileSeconds = 0.25;

juce::ParameterID withVersionHint (const char* identifier)
{
    return juce::ParameterID { identifier, 1 };
}

std::unique_ptr<juce::RangedAudioParameter> makeKnob (const char* identifier, const char* name, float defaultValue)
{
    return std::make_unique<juce::AudioParameterFloat> (withVersionHint (identifier), name,
                                                        juce::NormalisableRange<float> (0.0f, 10.0f, 0.1f),
                                                        defaultValue);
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

//==============================================================================
AmpProcessor::AmpProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
}

AmpProcessor::~AmpProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout AmpProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("channel"), "Channel", false,
                                                            juce::AudioParameterBoolAttributes()
                                                                .withStringFromValueFunction ([] (bool second, int)
                                                                {
                                                                    return second ? "Ch 2" : "Ch 1";
                                                                })));

    layout.add (makeKnob ("gain1",   "Ch 1 Gain",    3.0f),
                makeKnob ("volume1", "Ch 1 Volume",  7.5f),
                makeKnob ("gain2",   "Ch 2 Gain",    6.0f),
                makeKnob ("volume2", "Ch 2 Volume",  6.0f));

    layout.add (makeKnob ("bass",     "Bass",     5.0f),
                makeKnob ("mid",      "Mid",      5.0f),
                makeKnob ("treble",   "Treble",   5.0f),
                makeKnob ("presence", "Presence", 5.0f));

    layout.add (std::make_unique<juce::AudioParameterBool> (withVersionHint ("cab"), "Cabinet", true));

    // The room reverb after the cabinet. 5 is the voicing the amp was tuned with; 0 bypasses it.
    layout.add (makeKnob ("room", "Room", 5.0f));

    return layout;
}

//==============================================================================
void AmpProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int maxBlock = juce::jmax (1, samplesPerBlock);

    engine.prepare (sampleRate, maxBlock);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = (juce::uint32) maxBlock;
    spec.numChannels = 2;

    // The sample rate may have changed, so the cabinet is loaded again at the new one.
    cabinet.prepare (spec);
    useSavedIr (sampleRate);
    applyPendingIr (sampleRate);
    cabinet.prepare (spec);   // runs the load just requested to completion, so the cabinet is in place from the first block

    // The room: one impulse per side, so a mono guitar comes out wide.
    {
        auto left = amp::makeRoomImpulse (sampleRate, 1), right = amp::makeRoomImpulse (sampleRate, 2);
        juce::AudioBuffer<float> ir (2, (int) left.size());
        ir.copyFrom (0, 0, left.data(), (int) left.size());
        ir.copyFrom (1, 0, right.data(), (int) right.size());
        room.prepare (spec);
        room.loadImpulseResponse (std::move (ir), sampleRate, juce::dsp::Convolution::Stereo::yes,
                                  juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        room.prepare (spec);   // completes the load
    }

    roomWet.setSize (2, maxBlock);
    roomWet.clear();
    roomLevel.reset (sampleRate, 0.02);
    roomLevel.setCurrentAndTargetValue (0.0f);
    roomRunning = false;

    dryCopy.setSize (2, maxBlock);
    dryCopy.clear();
    cabinetMix.reset (sampleRate, 0.02);

    // The oversampling filters delay the audio; tell the host so it can line it back up.
    setLatencySamples (engine.getLatencySamples() + cabinet.getLatency());   // the room adds none
}

void AmpProcessor::releaseResources()
{
    engine.reset();
    cabinet.reset();
    room.reset();
    roomRunning = false;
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
void AmpProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    applyPendingIr (getSampleRate());

    auto knob = [this] (const char* identifier)
    {
        return apvts.getRawParameterValue (identifier)->load() * knobScale;
    };

    amp::Params params;
    params.channel  = apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1.0f : 0.0f;
    params.gain1    = knob ("gain1");
    params.volume1  = knob ("volume1");
    params.gain2    = knob ("gain2");
    params.volume2  = knob ("volume2");
    params.bass     = knob ("bass");
    params.mid      = knob ("mid");
    params.treble   = knob ("treble");
    params.presence = knob ("presence");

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

    // One guitar in: the first input channel feeds the amp...
    float* input = buffer.getWritePointer (0);
    engine.process (&input, 1, numSamples, params);

    // ...and every output gets it.
    for (int channel = 1; channel < numChannels; ++channel)
        buffer.copyFrom (channel, 0, buffer, 0, 0, numSamples);

    // The cabinet comes last, faded in and out so switching it doesn't click.
    for (int channel = 0; channel < numChannels; ++channel)
        dryCopy.copyFrom (channel, 0, buffer, channel, 0, numSamples);

    cabinetMix.setTargetValue (apvts.getRawParameterValue ("cab")->load() > 0.5f ? 1.0f : 0.0f);

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), numChannels, 0, (size_t) numSamples);
    juce::dsp::ProcessContextReplacing<float> context (block);
    cabinet.process (context);

    float* wet[2] = {};
    const float* dry[2] = {};

    for (int channel = 0; channel < numChannels; ++channel)
    {
        wet[channel] = buffer.getWritePointer (channel);
        dry[channel] = dryCopy.getReadPointer (channel);
    }

    // One fade position per sample, shared by every channel.
    for (int n = 0; n < numSamples; ++n)
    {
        const float mix = cabinetMix.getNextValue();

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float throughCab = wet[channel][n] * amp::cabMakeupGain;
            wet[channel][n] = dry[channel][n] + (throughCab - dry[channel][n]) * mix;
        }
    }

    // The room goes last, added to the sound. At 0 it is bypassed outright, and
    // its memory cleared so it doesn't replay an old tail when it is turned up.
    roomLevel.setTargetValue (apvts.getRawParameterValue ("room")->load() * roomWetPerKnobUnit);

    if (roomLevel.getTargetValue() > 0.0f || roomLevel.isSmoothing())
    {
        if (! roomRunning)
        {
            room.reset();
            roomRunning = true;
        }

        for (int channel = 0; channel < numChannels; ++channel)
            roomWet.copyFrom (channel, 0, buffer, channel, 0, numSamples);

        juce::dsp::AudioBlock<float> roomBlock (roomWet.getArrayOfWritePointers(), numChannels, 0, (size_t) numSamples);
        juce::dsp::ProcessContextReplacing<float> roomContext (roomBlock);
        room.process (roomContext);

        for (int n = 0; n < numSamples; ++n)
        {
            const float level = roomLevel.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
                buffer.getWritePointer (channel)[n] += roomWet.getReadPointer (channel)[n] * level;
        }
    }
    else
    {
        roomRunning = false;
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
        apvts.replaceState (juce::ValueTree::fromXml (*xml));

        // The recalled state may name another cabinet. Before audio starts there
        // is no sample rate to load it at; prepareToPlay does that instead.
        if (getSampleRate() > 0.0)
            useSavedIr (getSampleRate());
    }
}

//==============================================================================
bool AmpProcessor::requestIrFile (const juce::File& file)
{
    if (auto ir = readIrFile (file, getSampleRate()))
    {
        apvts.state.setProperty (cabIrProperty, file.getFullPathName(), nullptr);
        irBroadcaster.sendChangeMessage();
        queueIr (std::move (ir));
        return true;
    }

    return false;
}

void AmpProcessor::requestBuiltinCab()
{
    if (getSampleRate() > 0.0)
        useBuiltinIr (getSampleRate());
}

juce::File AmpProcessor::irFolder()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("IRs");
}

juce::String AmpProcessor::irFilePatterns()
{
    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    return manager.getWildcardForAllFormats();
}

void AmpProcessor::useSavedIr (double sampleRate)
{
    const auto file = savedIrFile();

    if (file.getFullPathName().isNotEmpty())
        if (auto ir = readIrFile (file, sampleRate))
        {
            queueIr (std::move (ir));
            return;
        }

    // The file is gone or can't be read: the built-in cabinet stands in, and the state says so.
    useBuiltinIr (sampleRate);
}

void AmpProcessor::useBuiltinIr (double sampleRate)
{
    apvts.state.setProperty (cabIrProperty, juce::var(), nullptr);
    irBroadcaster.sendChangeMessage();
    queueIr (makeBuiltinCab (sampleRate));
}

void AmpProcessor::queueIr (std::unique_ptr<juce::AudioBuffer<float>> ir)
{
    const juce::SpinLock::ScopedLockType lock (irQueueLock);
    pendingIr = std::move (ir);
}

void AmpProcessor::applyPendingIr (double sampleRate)
{
    std::unique_ptr<juce::AudioBuffer<float>> ir;

    {
        const juce::SpinLock::ScopedTryLockType lock (irQueueLock);

        if (lock.isLocked())
            ir = std::move (pendingIr);
    }

    if (ir == nullptr)
        return;

    // JUCE builds the engine for the new IR on a background thread and crosses over to it.
    cabinet.loadImpulseResponse (std::move (*ir), sampleRate, juce::dsp::Convolution::Stereo::yes,
                                 juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
}

juce::File AmpProcessor::savedIrFile() const
{
    return juce::File (apvts.state.getProperty (cabIrProperty, juce::var()).toString());
}

//==============================================================================
// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AmpProcessor();
}
