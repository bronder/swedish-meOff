/*
    PluginProcessor.h -- the JUCE side of the amp: parameters, state, and the
    bridge from the host's audio buffers to the framework-free engine in
    dsp/AmpDSP.h.
*/
#pragma once

#include "dsp/AmpDSP.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

class AmpProcessor : public juce::AudioProcessor
{
public:
    AmpProcessor();
    ~AmpProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // Keep in step with PRODUCT_NAME in CMakeLists.txt.
    const juce::String getName() const override { return "AmpSim"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // For the editor: switch the cabinet to an IR file, or back to the built-in
    // one. Both read the disk or build the IR on the calling thread and hand the
    // result to the audio thread, which alone may touch the convolution.
    // requestIrFile returns false if the file can't be used, and leaves the
    // cabinet as it was.
    bool requestIrFile (const juce::File& file);
    void requestBuiltinCab();

    // The folder whose audio files the editor lists next to the built-in cabinet:
    // AmpSim/IRs in the user's home folder (not Documents, which is often synced to the cloud). Drop a file in to add a cabinet.
    static juce::File irFolder();

    // What the IR file chooser should offer: the audio formats this build can decode.
    static juce::String irFilePatterns();

    // Tells the editor when the cabinet's IR has changed. Callbacks arrive on the message thread.
    juce::ChangeBroadcaster irBroadcaster;

    // Where the chosen IR file is remembered in the plugin's state.
    static const juce::Identifier cabIrProperty;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

private:
    void useSavedIr (double sampleRate);      // queues the IR the state names, or the built-in one
    void useBuiltinIr (double sampleRate);
    void queueIr (std::unique_ptr<juce::AudioBuffer<float>>);
    void applyPendingIr (double sampleRate);  // the audio thread, or prepareToPlay
    juce::File savedIrFile() const;

    amp::Amp engine;
    juce::dsp::Convolution cabinet;
    juce::dsp::Convolution room;                   // the reverb: a synthesised room, mixed in after the cabinet

    juce::AudioBuffer<float> dryCopy;              // the amp's output, kept for the cabinet's on/off crossfade
    juce::AudioBuffer<float> roomWet;
    juce::SmoothedValue<float> roomLevel;         // wet gain; 0 means the room is bypassed
    bool roomRunning = false;
    juce::SmoothedValue<float> cabinetMix;        // 0 = cabinet off, 1 = on

    juce::SpinLock irQueueLock;
    std::unique_ptr<juce::AudioBuffer<float>> pendingIr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpProcessor)
};
