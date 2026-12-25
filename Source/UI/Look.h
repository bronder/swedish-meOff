/*
    Look.h -- colours and the look of the controls. One look for the whole editor:
    charcoal panels, and a colour for each part of the chain (amber before the amp,
    white for the amp, teal for the cabinet, violet for what comes after).
*/
#pragma once

#include "../Blocks.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
inline juce::Colour bgColour()      { return juce::Colour (0xff121417); }
inline juce::Colour panelColour()   { return juce::Colour (0xff1c1f24); }
inline juce::Colour panel2Colour()  { return juce::Colour (0xff23272d); }
inline juce::Colour edgeColour()    { return juce::Colour (0xff353a42); }
inline juce::Colour textColour()    { return juce::Colour (0xffe9e6df); }
inline juce::Colour mutedColour()   { return juce::Colour (0xff9a9fa8); }

inline juce::Colour accentFor (int block)
{
    switch (block)
    {
        case blocks::Comp: case blocks::Boost: case blocks::Drive:  return juce::Colour (0xffe0a63c);
        case blocks::Amp:                                           return juce::Colour (0xffe9e6df);
        case blocks::Cab:                                           return juce::Colour (0xff5cc3b2);
        default:                                                    return juce::Colour (0xff9aa4ff);
    }
}

inline juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::Slider::textBoxTextColourId, textColour());
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff343a43));
        setColour (juce::Label::textColourId, mutedColour());
        setColour (juce::TextButton::buttonColourId, panel2Colour());
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe0a63c));
        setColour (juce::TextButton::textColourOffId, mutedColour());
        setColour (juce::TextButton::textColourOnId, juce::Colour (0xff16130a));
        setColour (juce::ComboBox::backgroundColourId, bgColour());
        setColour (juce::ComboBox::textColourId, textColour());
        setColour (juce::ComboBox::outlineColourId, edgeColour());
        setColour (juce::ComboBox::arrowColourId, mutedColour());
        setColour (juce::PopupMenu::backgroundColourId, panelColour());
        setColour (juce::PopupMenu::textColourId, textColour());
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a404a));
        setColour (juce::TooltipWindow::backgroundColourId, panel2Colour());
        setColour (juce::TooltipWindow::textColourId, textColour());
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
        const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const auto centre = bounds.getCentre();
        const float stroke = juce::jmax (2.0f, diameter * 0.07f);
        const float radius = diameter * 0.5f - stroke;
        const float angle = startAngle + position * (endAngle - startAngle);
        const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);

        g.setColour (juce::Colour (0xff2b2f36));
        g.fillEllipse (centre.x - radius + stroke * 1.4f, centre.y - radius + stroke * 1.4f, (radius - stroke * 1.4f) * 2.0f, (radius - stroke * 1.4f) * 2.0f);

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId));
        g.strokePath (track, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path value;
        value.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour (accent);
        g.strokePath (value, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float inner = radius - stroke * 1.2f;
        g.setColour (juce::Colour (0xfff1eee6));
        g.drawLine (centre.x + inner * 0.25f * std::sin (angle), centre.y - inner * 0.25f * std::cos (angle),
                      centre.x + inner * std::sin (angle), centre.y - inner * std::cos (angle), juce::jmin (3.5f, stroke * 0.5f));
    }

    // A toggle button drawn as a small pill: lit with its accent colour when on.
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool) override
    {
        auto area = button.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = button.getToggleState();
        const auto accent = button.findColour (juce::ToggleButton::tickColourId);

        g.setColour (on ? accent : panel2Colour());
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (on ? accent : (highlighted ? mutedColour() : edgeColour()));
        g.drawRoundedRectangle (area, 5.0f, 1.0f);
        g.setColour (on ? juce::Colour (0xff16130a) : mutedColour());
        g.setFont (font (area.getHeight() * 0.52f, true));
        g.drawText (button.getButtonText().toUpperCase(), area, juce::Justification::centred);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return font ((float) buttonHeight * 0.5f, true);
    }

    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        return font (juce::jmin (15.0f, (float) box.getHeight() * 0.6f));
    }
};
}
