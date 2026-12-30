#include "TopBar.h"

namespace ui
{
namespace
{
juce::String decibels (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; }

void drawLadder (juce::Graphics& g, float x, float y, float level)
{
    const int segments = 8;
    const int lit = juce::roundToInt (level * (float) segments);

    for (int i = 0; i < segments; ++i)
    {
        const auto r = juce::Rectangle<float> (x + (float) i * 9.0f, y, 7.0f, 16.0f);
        const bool on = i < lit;
        const bool hot = on && i >= segments - 2;

        if (on)
        {
            g.setColour ((hot ? juce::Colour (0xffe8321c) : fd::goldHi()).withAlpha (0.22f));
            g.fillRoundedRectangle (r.expanded (2.5f), 4.0f);
        }

        g.setColour (on ? (hot ? juce::Colour (0xffe8321c) : fd::goldHi()) : juce::Colour (0xff1a1713));
        g.fillRoundedRectangle (r, 2.0f);

        if (! on)
        {
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawHorizontalLine ((int) r.getY(), r.getX() + 1.0f, r.getRight() - 1.0f);
        }
    }
}
}

TopBar::TopBar (AmpProcessor& p)
    : processor (p),
      inKnob (p.apvts, "input.level", "Input level", decibels),
      outKnob (p.apvts, "output.level", "Output level", decibels),
      doubleKnob (p.apvts, "double.ms", "Doubler time", [] (double v) { return juce::String (juce::roundToInt (v)) + " ms"; })
{
    for (auto* knob : { &inKnob, &outKnob, &doubleKnob })
    {
        knob->setShowText (false, false);
        knob->setSkin (fd::Skin::Black);
        addAndMakeVisible (*knob);
    }

    inKnob.setTooltip ("Input level (double-click for 0 dB)");
    outKnob.setTooltip ("Output level (double-click for 0 dB)");
    doubleKnob.setTooltip ("Doubler time: the right side of the output plays this many milliseconds later than the left, 3 to 40 (double-click for 20 ms)");

    // The doubler: a second copy of the guitar a few ms late, spread to the right, so one guitar sounds like two.
    doubleButton.setClickingTogglesState (true);
    doubleButton.getProperties().set ("chip", true);
    doubleButton.setTooltip ("Doubler: delays the right side of the output a few milliseconds against the left, so one guitar sounds like two. Heard in recordings too.");
    addAndMakeVisible (doubleButton);
    doubleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "double.on", doubleButton);

}

void TopBar::setLevels (float input, float output)
{
    inLevel = input;
    outLevel = output;
    repaint (770, 10, 430, 44);
}

namespace
{
}

void TopBar::resized()
{
    inKnob.setBox ({ 802.0f, 14.0f, 34.0f, 34.0f });
    outKnob.setBox ({ 950.0f, 14.0f, 34.0f, 34.0f });
    doubleButton.setBounds (1074, 14, 68, 34);
    doubleKnob.setBox ({ 1150.0f, 16.0f, 30.0f, 30.0f });
}

void TopBar::paint (juce::Graphics& g)
{
    // The wordmark, spelled exactly shred-meOff: gold blackletter, drawn as art.
    fd::drawArt (g, "wordmark", { 20.0f, 12.0f, 150.0f, 34.7f });

    // In and out: name and ladder (the readouts are in the knobs' tooltips and on the status line).
    g.setFont (fd::font (fd::Face::Bold, 12.0f));
    g.setColour (fd::cream());
    g.drawText ("In", juce::Rectangle<float> (782.0f, 20.0f, 20.0f, 22.0f), juce::Justification::centredLeft, false);
    g.drawText ("Out", juce::Rectangle<float> (922.0f, 20.0f, 30.0f, 22.0f), juce::Justification::centredLeft, false);
    drawLadder (g, 844.0f, 23.0f, inLevel);
    drawLadder (g, 992.0f, 23.0f, outLevel);
}

ToolBar::ToolBar()
{
    recButton.getProperties().set ("dot", true);
    recButton.setTooltip ("Record the mixed output to a WAV file in AmpSim/Recordings");
    tunerButton.setClickingTogglesState (true);
    metroButton.setClickingTogglesState (true);
    midiButton.setClickingTogglesState (true);
    midiButton.setTooltip ("MIDI control: footswitch and keyboard messages that switch blocks, tap the tempo and load presets");

    for (auto* button : { &recButton, &tunerButton, &metroButton, &midiButton })
        addAndMakeVisible (*button);
}

void ToolBar::resized()
{
    recButton.setBounds (6, 2, 104, 32);
    tunerButton.setBounds (6 + 112, 2, 78, 32);
    metroButton.setBounds (6 + 198, 2, 112, 32);
    midiButton.setBounds (6 + 318, 2, 72, 32);
}

void ToolBar::paint (juce::Graphics& g)
{
    fd::drawNineSlice (g, "preset_bar_bg", getLocalBounds().toFloat());
}
}
