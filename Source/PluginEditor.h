/*
    PluginEditor.h -- the front panel, in the "Foundry" design: a top bar, the signal chain as a strip of tiles, the page of
    whichever block is selected, and the preset bar. Everything is laid out on a 1200 x 1006 design grid inside one
    component (`content`) that is scaled to the window.
*/
#pragma once

#include "PluginProcessor.h"
#include "UI/ChainStrip.h"
#include "UI/Foundry.h"
#include "UI/HistoryBar.h"
#include "UI/Look.h"
#include "UI/Pages.h"
#include "UI/RecordWindow.h"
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
    bool keyPressed (const juce::KeyPress&) override;

    // For the screenshot tool and tests: open the page of a block, or a tool (0 none, 1 tuner, 2 metronome).
    void selectBlock (int block);
    int getSelectedBlock() const { return selected; }
    ui::ChainStrip& getStrip() { return strip; }   // for the interface checks
    ui::HistoryBar& getHistoryBar() { return historyBar; }
    void openTool (int tool) { showTool (tool == 1 ? static_cast<juce::Component*> (&tunerPanel) : tool == 2 ? static_cast<juce::Component*> (&metronomePanel) : tool == 3 ? static_cast<juce::Component*> (&midiPanel) : nullptr); }
    ui::RecordWindow& recordingWindow()   // opens it if needed (for the screenshot tool)
    {
        if (recordWindow == nullptr)
            recordWindow = std::make_unique<ui::RecordWindow> (processor);

        return *recordWindow;
    }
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
    Content content;
    ui::TopBar topBar;
    ui::ToolBar toolBar;
    ui::HistoryBar historyBar;
    ui::ChainStrip strip;
    ui::PresetBar rigPresets, blockPresets;
    ui::TunerPanel tunerPanel;
    ui::MetronomePanel metronomePanel;
    ui::MidiPanel midiPanel;
    std::array<std::unique_ptr<ui::Page>, blocks::Count> pages;
    int selected = blocks::Amp;
    std::unique_ptr<ui::RecordWindow> recordWindow;

    bool rememberSize = true;
    int lastSavedWidth = 0, lastSeenWidth = 0, sizeStillTicks = 0;
    float inputLevel = 0.0f, outputLevel = 0.0f;   // smoothed peaks, 0..1 on a decibel scale

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpEditor)
};
