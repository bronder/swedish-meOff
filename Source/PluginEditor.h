/*
    PluginEditor.h -- the front panel, in the "Foundry" design, laid out as a stage: a top bar (rig, undo, levels, doubler), the amp head,
    a row of cab / profiles / EQ, the pedalboard, a status line and the tools. Clicking a pedal, the cab, the EQ or a tool opens it large over the
    stage. Everything is laid out on a 1200 x 880 design grid inside one component (`content`) that is scaled to the window.
*/
#pragma once

#include "PluginProcessor.h"
#include "UI/Foundry.h"
#include "UI/HistoryBar.h"
#include "UI/Look.h"
#include "UI/Pages.h"
#include "UI/RecordWindow.h"
#include "UI/RecorderPanel.h"
#include "UI/Stage.h"
#include "UI/TabStrip.h"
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

    // For the screenshot tool and tests: open the large page of a block (-1 closes it), or a tool (0 none, 1 tuner, 2 metronome, 3 MIDI, 4 recorder).
    void selectBlock (int block);
    int getSelectedBlock() const { return selected; }
    juce::String shownStatus() const { return statusLine.getText(); }   // the words on the line under the board (the checks read them)
    float shownInputLevel() const  { return inputLevel; }     // the meters' positions, 0..1 on -60..0 dB (read by the checks)
    float shownOutputLevel() const { return outputLevel; }
    const ui::TopBar& getTopBar() const { return topBar; }
    const ui::ToolBar& getToolBar() const { return toolBar; }
    void tickForTest() { timerCallback(); }
    ui::PedalBoard& getBoard() { return boardPre; }       // Pre-Effects
    ui::PedalBoard& getPostBoard() { return boardPost; }  // Post-Effects
    void showTab (int tab);                               // 0 Pre-Effects, 1 Amp, 2 Cab, 3 EQ, 4 Post-Effects
    bool isShowingNamUnit() const { return ampNam; }
    int getTab() const { return tabs.getCurrent(); }
    ui::HistoryBar& getHistoryBar() { return historyBar; }
    bool isOverlayOpen() const { return overlay.isVisible(); }
    void closeOverlay();
    void openTool (int tool) { showTool (tool == 1 ? static_cast<juce::Component*> (&tunerPanel) : tool == 2 ? static_cast<juce::Component*> (&metronomePanel) : tool == 3 ? static_cast<juce::Component*> (&midiPanel) : tool == 4 ? static_cast<juce::Component*> (&recorderPanel) : tool == 5 ? static_cast<juce::Component*> (&playAlongPanel) : nullptr); }
    ui::RecorderPanel& getRecorderPanel() { return recorderPanel; }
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

    /** The dimmed layer over the stage that holds a large page or a tool. */
    struct Overlay : public juce::Component
    {
        Overlay();

        std::function<void()> onClose;
        juce::TextButton close { "Close" };
        juce::String title;
        static inline const juce::Rectangle<int> panel { 28 + ui::fd::gridInset, 84, 1144, 588 };   // in the overlay's own coordinates

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
    };

    void timerCallback() override;
    void showTool (juce::Component* panel);
    void showInOverlay (juce::Component* page, const juce::String& title, int block);
    void toggleRecording();
    void refreshAmpMode (int channel, bool nam);
    void setStatus (const juce::String&);
    ui::AmpPage* largeAmp() { return static_cast<ui::AmpPage*> (pages[(size_t) blocks::Amp].get()); }

    AmpProcessor& processor;
    ui::fd::Look foundryLook;
    Content content;
    ui::TopBar topBar;
    ui::ToolBar toolBar;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limitAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> monoAttachment;
    ui::HistoryBar historyBar;
    ui::PresetBar rigPresets, overlayPresets;
    ui::AmpPage ampHead;
    ui::TabStrip tabs;
    ui::AmpBackdrop ampBackdrop;
    ui::PresetBar tabPresets;   // the presets of the block whose tab is showing (Amp, Cab, EQ)
    ui::SourceBar sourceBar;
    ui::NamFace namFace;
    bool ampNam = false, ampModeKnown = false;
    int ampChannel = 0;
    ui::PedalBoard boardPre, boardPost;
    juce::Label statusLine;
    Overlay overlay;
    ui::TunerPanel tunerPanel;
    ui::MetronomePanel metronomePanel;
    ui::MidiPanel midiPanel;
    ui::PlayAlongPanel playAlongPanel;
    ui::RecorderPanel recorderPanel;
    std::array<std::unique_ptr<ui::Page>, blocks::Count> pages;
    int selected = -1;
    juce::Component* shownPage = nullptr;
    std::unique_ptr<ui::RecordWindow> recordWindow;

    bool rememberSize = true;
    int lastSavedWidth = 0, lastSeenWidth = 0, sizeStillTicks = 0, dressTick = 0;
    bool levelStatusUp = false;
    int levelShowTicks = 0;   // how long the words after "Set level" stay on the top bar
    float inputLevel = 0.0f, outputLevel = 0.0f;   // smoothed peaks, 0..1 on a decibel scale

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpEditor)
};
