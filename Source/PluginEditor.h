/*
    PluginEditor.h -- the front panel: a header with level meters, the signal chain
    as a strip of blocks, and the page of whichever block is selected.
*/
#pragma once

#include "PluginProcessor.h"
#include "UI/ChainStrip.h"
#include "UI/Look.h"
#include "UI/Pages.h"

#include <array>
#include <memory>

class AmpEditor : public juce::AudioProcessorEditor,
                  private juce::Timer
{
public:
    explicit AmpEditor (AmpProcessor&);
    ~AmpEditor() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    // For the screenshot tool and tests: open the page of a block.
    void selectBlock (int block);
    void setRememberSize (bool remember) { rememberSize = remember; }   // the tools that render at odd sizes turn this off
    void openTool (int tool) { showTool (tool == 1 ? static_cast<juce::Component*> (&tunerPanel) : tool == 2 ? &metronomePanel : nullptr); }   // 0 none, 1 tuner, 2 metronome

private:
    void timerCallback() override;
    float scale() const { return (float) getWidth() / 760.0f; }

    AmpProcessor& processor;
    ui::Look look;
    ui::ChainStrip strip;
    ui::PresetBar rigPresets, blockPresets;
    ui::TunerPanel tunerPanel;
    ui::MetronomePanel metronomePanel;
    juce::TextButton recButton { "Rec" }, tunerButton { "Tuner" }, metroButton { "Metro" };
    void showTool (juce::Component* panel);   // opens the tuner or the metronome over the page, or closes it
    void toggleRecording();
    juce::Rectangle<int> pageArea;
    std::array<std::unique_ptr<ui::Page>, blocks::Count> pages;
    int selected = blocks::Amp;

    bool rememberSize = true;
    int lastSavedWidth = 0, lastSeenWidth = 0, sizeStillTicks = 0;
    float inputLevel = 0.0f, outputLevel = 0.0f;   // smoothed peaks, 0..1 on a decibel scale
    juce::Rectangle<int> headerArea, inputMeter, outputMeter;

    // The global levels: before the first block and after the last.
    juce::Slider inputKnob, outputKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inputAttachment, outputAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpEditor)
};
