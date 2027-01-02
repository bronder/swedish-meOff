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
    /** Clip lamps beside the ladders, called once a tick (30 a second) with the loudest raw sample of the guitar at the input (before the Input knob) and of the output since the last call.
        A lamp comes on when the input reaches -0.1 dBFS or more (the interface itself is clipping) or the output is at or over full scale (a recording would clip), and stays on for 3 s. */
    void setClipPeaks (float rawInputPeak, float outputPeak);
    bool inputClipLit() const  { return inClipHold > 0; }
    bool outputClipLit() const { return outClipHold > 0; }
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
    int inClipHold = 0, outClipHold = 0;   // ticks left
};

/** The row of tools under the preset bar: Record / Tuner / Metronome. */
class ToolBar : public juce::Component
{
public:
    ToolBar();

    juce::TextButton recButton { "Record" }, tunerButton { "Tuner" }, metroButton { "Metronome" }, midiButton { "MIDI" }, recorderButton { "Recorder" }, playAlongButton { "Play along" };
    /** A safety limiter on the finished output (switch; the editor attaches it to "limit.on"). */
    juce::TextButton limitButton { "Limiter" };
    /** Mono: both outputs play the sum of the two sides (the editor attaches it to "output.mono"). */
    juce::TextButton monoButton { "Mono" };

    /** The processor's load for the small readout (0..1 is the range where the sound holds; above 1 it breaks up). Repaints only when the shown number changes. */
    void setCpu (float load);
    /** The readout's text, for instance "CPU 12%". */
    static juce::String cpuText (float load);
    int shownCpuPercent() const { return cpuPercent; }

    /** The lowest gain the limiter used since the last call (1 = none), called once a tick: a light beside the switch comes on when it limited and stays for about 0.4 s,
        with how far it turned the peak down (the most in that time). */
    void setLimiterGain (float lowestGain);
    /** 0 while the light is out, else the reduction it shows in dB (positive), for the tests. */
    float shownLimiterDb() const { return limitHold > 0 ? limitDb : 0.0f; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int cpuPercent = 0, limitHold = 0;
    float limitDb = 0.0f;
};
}
