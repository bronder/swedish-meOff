/*
    TopBar.h -- the strip across the top of the Foundry interface: logo and the input
    and output trims with their readouts and level ladders. Positions are on the 1200 x 880 design grid
    (design/foundry/layout/amp.json); the bar covers the grid's top 84 px.
*/
#pragma once

#include "Foundry.h"

namespace ui
{
class TopBar : public juce::Component
{
public:
    explicit TopBar (AmpProcessor&);

    /** The levels the ladders show, 0..1 on a -60..0 dB scale. */
    void setLevels (float input, float output);
    float shownInput() const  { return inLevel; }    // what the ladders are showing (the checks read these)
    float shownOutput() const { return outLevel; }
    /** Where the two ladders are drawn, in this component's own pixels (they move right as the window widens). */
    juce::Rectangle<int> laddersArea() const;

    /** The "Set level" helper: the button starts (or cancels) listening; the editor's timer keeps its label and puts the words on the status line. */
    void setLevelListening (bool listening) { levelButton.setButtonText (listening ? "Cancel" : "Set level"); }
    juce::TextButton levelButton { "Set level" };

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    AmpProcessor& processor;
    fd::Knob inKnob, outKnob, doubleKnob;
    juce::TextButton doubleButton { "Doubler" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> doubleAttachment;
    float inLevel = 0.0f, outLevel = 0.0f;
};

/** The row of tools under the preset bar: Record / Tuner / Metronome. */
class ToolBar : public juce::Component
{
public:
    ToolBar();

    juce::TextButton recButton { "Record" }, tunerButton { "Tuner" }, metroButton { "Metronome" }, midiButton { "MIDI" }, recorderButton { "Recorder" }, playAlongButton { "Play along" };
    /** A safety limiter on the finished output (switch; the editor attaches it to "limit.on"). */
    juce::TextButton limitButton { "Limiter" };

    /** The processor's load for the small readout (0..1 is the range where the sound holds; above 1 it breaks up). Repaints only when the shown number changes. */
    void setCpu (float load);
    /** The readout's text, for instance "CPU 12%". */
    static juce::String cpuText (float load);
    int shownCpuPercent() const { return cpuPercent; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int cpuPercent = 0;
};
}
