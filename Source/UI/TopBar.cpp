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
            g.setColour ((hot ? fd::emberHot() : fd::ember()).withAlpha (0.28f));
            g.fillRoundedRectangle (r.expanded (2.5f), 4.0f);
        }

        g.setColour (on ? (hot ? fd::emberHot() : fd::ember()) : juce::Colour (0xff1a1c20));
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
      outKnob (p.apvts, "output.level", "Output level", decibels)
{
    for (auto* knob : { &inKnob, &outKnob })
    {
        knob->setShowText (false, false);
        addAndMakeVisible (*knob);
    }

    inKnob.onValueChange = [this] { repaint (660, 24, 80, 36); };
    outKnob.onValueChange = [this] { repaint (966, 24, 80, 36); };
    inKnob.setTooltip ("Input level (double-click for 0 dB)");
    outKnob.setTooltip ("Output level (double-click for 0 dB)");

    recButton.getProperties().set ("dot", true);
    recButton.setTooltip ("Record the mixed output to a WAV file in AmpSim/Recordings");
    tunerButton.setClickingTogglesState (true);
    metroButton.setClickingTogglesState (true);

    for (auto* button : { &recButton, &tunerButton, &metroButton })
        addAndMakeVisible (*button);
}

void TopBar::setLevels (float input, float output)
{
    inLevel = input;
    outLevel = output;
    repaint (560, 20, 640, 44);
}

void TopBar::resized()
{
    recButton.setBounds (juce::Rectangle<float> (197.0f, 23.0f, 101.0f, 38.0f).toNearestInt());
    tunerButton.setBounds (juce::Rectangle<float> (310.5f, 23.0f, 74.0f, 38.0f).toNearestInt());
    metroButton.setBounds (juce::Rectangle<float> (396.0f, 23.0f, 111.5f, 38.0f).toNearestInt());
    inKnob.setBox ({ 614.0f, 20.0f, 44.0f, 44.0f });
    outKnob.setBox ({ 920.0f, 20.0f, 44.0f, 44.0f });
}

void TopBar::paint (juce::Graphics& g)
{
    // Logo.
    fd::drawArt (g, "brand_orb", { 30.0f, 29.0f, 26.0f, 26.0f });
    // The wordmark, spelled exactly shred-meOff: 18 px, spacing 0.03 em, 12 px before the Record button (which starts at x 198).
    const juce::String brand ("shred-meOff");
    float brandSize = 18.0f;
    const float brandRoom = 198.0f - 12.0f - 68.0f;

    if (const float w = fd::textWidth (fd::font (fd::Face::Display, brandSize, 0.03f), brand); w > brandRoom)
        brandSize *= brandRoom / w;      // a guard: never reaches the button

    g.setColour (juce::Colour (0xffe7e5e0));
    g.setFont (fd::font (fd::Face::Display, brandSize, 0.03f));
    g.drawText (brand, juce::Rectangle<float> (68.0f, 24.0f, brandRoom + 8.0f, 36.0f), juce::Justification::centredLeft, false);

    // In and out: name, readout, ladder.
    const auto name = fd::font (fd::Face::Bold, 11.5f);
    g.setFont (name);
    g.setColour (fd::dim());
    g.drawText ("In", juce::Rectangle<float> (584.0f, 30.0f, 24.0f, 24.0f), juce::Justification::centredLeft, false);
    g.drawText ("Out", juce::Rectangle<float> (886.0f, 30.0f, 28.0f, 24.0f), juce::Justification::centredLeft, false);

    fd::drawReadout (g, { 668.0f, 31.0f, 62.0f, 21.5f }, decibels (inKnob.getValue()), 13.0f);
    fd::drawReadout (g, { 974.0f, 31.0f, 62.0f, 21.5f }, decibels (outKnob.getValue()), 13.0f);
    drawLadder (g, 742.0f, 34.0f, inLevel);
    drawLadder (g, 1048.0f, 34.0f, outLevel);
}
}
