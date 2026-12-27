#include "TopBar.h"

namespace ui
{
namespace
{
juce::String decibels (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; }

void drawLadder (juce::Graphics& g, float x, float y, float level)
{
    const int segments = 14;
    const int lit = juce::roundToInt (level * (float) segments);

    for (int i = 0; i < segments; ++i)
    {
        const auto r = juce::Rectangle<float> (x + (float) i * 9.0f, y, 7.0f, 16.0f);
        const bool on = i < lit;
        const bool hot = on && i >= 12;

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

    inKnob.onValueChange = [this] { repaint (420, 24, 80, 36); };
    outKnob.onValueChange = [this] { repaint (966, 24, 80, 36); };
    inKnob.setTooltip ("Input level (double-click for 0 dB)");
    outKnob.setTooltip ("Output level (double-click for 0 dB)");
    doubleKnob.setTooltip ("Doubler time: the right side of the output plays this many milliseconds later than the left, 3 to 40 (double-click for 20 ms)");
    doubleKnob.onValueChange = [this] { repaint (736, 24, 130, 36); };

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
    repaint (330, 20, 870, 44);
}

namespace
{
}

void TopBar::resized()
{
    inKnob.setBox ({ 374.0f, 20.0f, 44.0f, 44.0f });
    outKnob.setBox ({ 920.0f, 20.0f, 44.0f, 44.0f });
    doubleButton.setBounds (636, 25, 98, 34);
    doubleKnob.setBox ({ 742.0f, 20.0f, 44.0f, 44.0f });
}

void TopBar::paint (juce::Graphics& g)
{
    // The wordmark, spelled exactly shred-meOff: gold blackletter, drawn as art.
    fd::drawArt (g, "wordmark", { 28.0f, 20.0f, 190.0f, 44.0f });

    // In and out: name, readout, ladder.
    const auto name = fd::font (fd::Face::Bold, 11.5f);
    g.setFont (name);
    g.setColour (fd::cream());
    g.drawText ("In", juce::Rectangle<float> (344.0f, 30.0f, 24.0f, 24.0f), juce::Justification::centredLeft, false);
    g.drawText ("Out", juce::Rectangle<float> (886.0f, 30.0f, 28.0f, 24.0f), juce::Justification::centredLeft, false);

    fd::drawReadout (g, { 428.0f, 31.0f, 62.0f, 21.5f }, decibels (inKnob.getValue()), 13.0f, fd::Skin::Black);
    fd::drawReadout (g, { 974.0f, 31.0f, 62.0f, 21.5f }, decibels (outKnob.getValue()), 13.0f, fd::Skin::Black);
    fd::drawReadout (g, { 796.0f, 31.0f, 62.0f, 21.5f }, juce::String (doubleKnob.getValue(), 0) + " ms", 13.0f, fd::Skin::Black);
    drawLadder (g, 502.0f, 34.0f, inLevel);
    drawLadder (g, 1048.0f, 34.0f, outLevel);
}

ToolBar::ToolBar()
{
    recButton.getProperties().set ("dot", true);
    recButton.setTooltip ("Record the mixed output to a WAV file in AmpSim/Recordings");
    tunerButton.setClickingTogglesState (true);
    metroButton.setClickingTogglesState (true);
    tabButton.setClickingTogglesState (true);
    tabButton.setTooltip ("Work out the tab of a recorded take from the video of your hand");

    for (auto* button : { &recButton, &tunerButton, &metroButton })
        addAndMakeVisible (*button);

#if SHRED_TAB_ENGINE
    addAndMakeVisible (tabButton);
#endif
}

void ToolBar::resized()
{
    // Same button sizes as before, inside a bar 50 px high; the bar starts with a caption like the preset bar's.
    recButton.setBounds (96, 6, 101, 38);
    tunerButton.setBounds (96 + 113, 6, 74, 38);
    metroButton.setBounds (96 + 199, 6, 112, 38);
    tabButton.setBounds (96 + 323, 6, 74, 38);
}

void ToolBar::paint (juce::Graphics& g)
{
    fd::drawNineSlice (g, "preset_bar_bg", getLocalBounds().toFloat());
    fd::drawCaptionPill (g, { 16.0f, 13.0f, 60.0f, 24.0f }, "Tools", true);
}
}
