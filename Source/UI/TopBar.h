/*
    TopBar.h -- the strip across the top of the Foundry interface: logo, Record / Tuner / Metronome, and the input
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

    juce::TextButton recButton { "Record" }, tunerButton { "Tuner" }, metroButton { "Metronome" };

    /** The levels the ladders show, 0..1 on a -60..0 dB scale. */
    void setLevels (float input, float output);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    AmpProcessor& processor;
    fd::Knob inKnob, outKnob;
    float inLevel = 0.0f, outLevel = 0.0f;
};
}
