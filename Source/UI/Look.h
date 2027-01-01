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
        case blocks::Comp: case blocks::Boost: case blocks::Drive: case blocks::Jade: case blocks::Lemon: case blocks::Gilt: case blocks::Gnaw: case blocks::Fuzz:  return juce::Colour (0xffe0a63c);
        case blocks::Amp:                                           return juce::Colour (0xffe9e6df);
        case blocks::Cab:                                           return juce::Colour (0xff5cc3b2);
        default:                                                    return juce::Colour (0xff9aa4ff);
    }
}

// The enamel of each pedal's enclosure.
inline juce::Colour pedalBody (int block)
{
    switch (block)
    {
        case blocks::Comp:   return juce::Colour (0xff2f6f8f);   // steel blue
        case blocks::Boost:  return juce::Colour (0xffb5472f);   // brick red
        case blocks::Drive:  return juce::Colour (0xffc7891f);   // amber
        case blocks::Jade:   return juce::Colour (0xff2f8a45);   // green
        case blocks::Lemon:  return juce::Colour (0xffe8d24a);   // lemon
        case blocks::Gilt:   return juce::Colour (0xffc7a867);   // champagne gold
        case blocks::Gnaw:   return juce::Colour (0xff2a2a2e);   // black
        case blocks::Fuzz:   return juce::Colour (0xff4a2a8a);   // violet
        case blocks::Octave: return juce::Colour (0xffcfc49a);   // cream
        case blocks::Harmonizer: return juce::Colour (0xff9a2a55);   // wine red
        case blocks::Contour: return juce::Colour (0xff3b4654);   // graphite
        case blocks::Wah:    return juce::Colour (0xff8a2a1e);   // brick red
        case blocks::Sustain: return juce::Colour (0xff1f5a8a);   // deep blue
        case blocks::Delay:  return juce::Colour (0xff2f7a56);   // bottle green
        case blocks::Reverb: return juce::Colour (0xff6a4aa0);   // violet
        case blocks::Trem:   return juce::Colour (0xffa84a6a);   // rose
        case blocks::Mod:    return juce::Colour (0xff33a7a0);   // teal
        case blocks::Chorus: return juce::Colour (0xffd8580c);   // orange
        case blocks::Flanger: return juce::Colour (0xff7a2742);  // wine
        default:             return juce::Colour (0xff3a3f47);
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
        if (slider.getProperties().contains ("cap"))
        {
            drawCapKnob (g, x, y, width, height, position, startAngle, endAngle, slider);
            return;
        }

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

    // A knob you could pick up: tick marks round it, a skirt, a domed cap and a pointer line.
    // The slider's "cap" and "ink" properties hold the colours of the cap and of the ticks and pointer.
    void drawCapKnob (juce::Graphics& g, int x, int y, int width, int height, float position,
                      float startAngle, float endAngle, juce::Slider& slider)
    {
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
        const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const auto cap = juce::Colour::fromString (slider.getProperties()["cap"].toString());
        const auto ink = juce::Colour::fromString (slider.getProperties()["ink"].toString());
        const float angle = startAngle + position * (endAngle - startAngle);

        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const float inner = r * (i % 5 == 0 ? 0.84f : 0.89f);
            g.setColour (ink.withAlpha (i % 5 == 0 ? 0.9f : 0.5f));
            g.drawLine (c.x + inner * std::sin (a), c.y - inner * std::cos (a), c.x + r * std::sin (a), c.y - r * std::cos (a), i % 5 == 0 ? 2.0f : 1.2f);
        }

        const float skirt = r * 0.76f, top = r * 0.62f;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (c.x - skirt + 1.0f, c.y - skirt + 3.0f, skirt * 2.0f, skirt * 2.0f);

        g.setGradientFill (juce::ColourGradient (cap.darker (0.2f), c.x, c.y - skirt, cap.darker (0.9f), c.x, c.y + skirt, false));
        g.fillEllipse (c.x - skirt, c.y - skirt, skirt * 2.0f, skirt * 2.0f);

        g.setGradientFill (juce::ColourGradient (cap.brighter (0.45f), c.x - top * 0.5f, c.y - top * 0.7f, cap.darker (0.6f), c.x + top * 0.6f, c.y + top, true));
        g.fillEllipse (c.x - top, c.y - top, top * 2.0f, top * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawEllipse (c.x - top + 0.5f, c.y - top + 0.5f, top * 2.0f - 1.0f, top * 2.0f - 1.0f, 1.0f);

        g.setColour (ink);
        g.drawLine (c.x + top * 0.2f * std::sin (angle), c.y - top * 0.2f * std::cos (angle),
                    c.x + top * 0.92f * std::sin (angle), c.y - top * 0.92f * std::cos (angle), juce::jmax (2.5f, r * 0.09f));
    }

    // A toggle button drawn as a small pill: lit with its accent colour when on.
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool) override
    {
        auto area = button.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = button.getToggleState();

        if (button.getProperties().contains ("footswitch"))
        {
            // A chrome stomp switch: a ring, a domed top, pressed in a little while the mouse is down.
            const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 4.0f;
            const auto c = area.getCentre();
            const float press = button.isDown() ? 1.5f : 0.0f;
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillEllipse (c.x - r, c.y - r + 3.0f, r * 2.0f, r * 2.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe8eaee), c.x, c.y - r, juce::Colour (0xff6d727b), c.x, c.y + r, false));
            g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
            const float t = r * 0.76f;
            g.setGradientFill (juce::ColourGradient (juce::Colour (highlighted ? 0xfff4f5f7 : 0xffd9dce1), c.x - t * 0.4f, c.y - t + press,
                                                     juce::Colour (0xff8b9099), c.x + t * 0.4f, c.y + t + press, false));
            g.fillEllipse (c.x - t, c.y - t + press, t * 2.0f, t * 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawEllipse (c.x - t, c.y - t + press, t * 2.0f, t * 2.0f, 1.0f);
            return;
        }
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
