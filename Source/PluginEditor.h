/*
    PluginEditor.h -- the front panel, in the "Foundry" design: a top bar, the signal chain as a strip of tiles, the page of
    whichever block is selected, and the preset bar. Everything is laid out on a 1200 x 880 design grid inside one
    component (`content`) that is scaled to the window.
*/
#pragma once

#include "PluginProcessor.h"
#include "UI/ChainStrip.h"
#include "UI/Foundry.h"
#include "UI/Look.h"
#include "UI/Pages.h"
#include "UI/TopBar.h"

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

    // For the screenshot tool and tests: open the page of a block, or a tool (0 none, 1 tuner, 2 metronome).
    void selectBlock (int block);
    void openTool (int tool) { showTool (tool == 1 ? static_cast<juce::Component*> (&tunerPanel) : tool == 2 ? &metronomePanel : nullptr); }
    void setRememberSize (bool remember) { rememberSize = remember; }   // the tools that render at odd sizes turn this off

private:
    struct Content : public juce::Component
    {
        void paint (juce::Graphics&) override;
    };

    void timerCallback() override;
    void showTool (juce::Component* panel);
    void toggleRecording();

    AmpProcessor& processor;
    ui::fd::Look foundryLook;
    ui::Look legacyLook;                 // the pages not yet redrawn in the Foundry style keep the earlier look
    Content content;
    ui::TopBar topBar;
    ui::ChainStrip strip;
    ui::PresetBar rigPresets, blockPresets;
    ui::TunerPanel tunerPanel;
    ui::MetronomePanel metronomePanel;
    std::array<std::unique_ptr<ui::Page>, blocks::Count> pages;
    int selected = blocks::Amp;

    bool rememberSize = true;
    int lastSavedWidth = 0, lastSeenWidth = 0, sizeStillTicks = 0;
    float inputLevel = 0.0f, outputLevel = 0.0f;   // smoothed peaks, 0..1 on a decibel scale

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpEditor)
};
