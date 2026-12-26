/*
    Foundry.h -- the "Foundry" interface kit: the art, fonts and colours of design/foundry, the helpers that draw them,
    and the controls built from them (a knob, buttons and drop-downs that look like the art).

    Everything is laid out on a 1200 x 880 design grid; the editor scales one component holding the whole interface,
    so code here always works in design pixels.
*/
#pragma once

#include "../PluginProcessor.h"

#include <functional>

namespace ui::fd
{
inline constexpr int gridWidth = 1200, gridHeight = 880;

inline juce::Colour ember()     { return juce::Colour (0xffff6a2b); }
inline juce::Colour emberHot()  { return juce::Colour (0xffffd9c4); }
inline juce::Colour emberText() { return juce::Colour (0xffffb08a); }
inline juce::Colour ink()       { return juce::Colour (0xffe9e7e2); }   // headings, tile names
inline juce::Colour label()     { return juce::Colour (0xffb9bcc3); }
inline juce::Colour dim()       { return juce::Colour (0xff6f7480); }
inline juce::Colour track()     { return juce::Colour (0xff1f2227); }

float textWidth (const juce::Font&, const juce::String&);

enum class Face { Medium, SemiBold, Bold, Display };

/** An Archivo face at a size in design pixels, with letter spacing in em. */
juce::Font font (Face face, float px, float spacingEm = 0.0f);

/** An embedded PNG by name ("knob_body"), loaded once. */
const juce::Image& image (const juce::String& name);

struct ArtInfo { int w, h, pad, slice; };   // design pixels; the PNG is twice this, padding included
ArtInfo artInfo (const juce::String& name);

/** Draws a piece of art so that its object (the part inside the transparent padding) fills `object`. */
void drawArt (juce::Graphics&, const juce::String& name, juce::Rectangle<float> object);

/** The same for a stretchable piece: the corners keep their size and the edges and middle stretch. */
void drawNineSlice (juce::Graphics&, const juce::String& name, juce::Rectangle<float> object);

/** A line icon (chain tiles) in one colour, centred on a point, `size` design px square. */
void drawIcon (juce::Graphics&, const juce::String& name, juce::Point<float> centre, float size, juce::Colour);

/** A recessed readout: glass with text in ember. */
void drawReadout (juce::Graphics&, juce::Rectangle<float> area, const juce::String& text, float fontPx);

/** A glass window holding a frequency curve: grid, faint spectrum-like bars, the curve in ember with a glow and a fill under it,
    and the 100 Hz / 1 kHz / 10 kHz marks. `response` gives dB at a frequency; `range` is the dB at the top and bottom edge. */
void drawCurveGlass (juce::Graphics&, juce::Rectangle<float> area, const juce::String& caption,
                     const std::function<double (double)>& response, double range, int seed);

/** Strokes a path with a soft ember glow under it. */
void strokeGlow (juce::Graphics&, const juce::Path&, juce::Colour, float width, float glow = 6.0f);

/** Buttons, drop-downs and menus drawn from the art. */
class Look : public juce::LookAndFeel_V4
{
public:
    Look();

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
};

/** A rotary knob with its label and value, bound to a parameter. `box` is where the knob itself sits (design px);
    the label goes under it and the value window under that. Drag up and down (about 160 px for the whole range),
    wheel to step, double-click to reset. */
class Knob : public juce::Slider
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& parameterId, const juce::String& labelText,
          std::function<juce::String (double)> format = {});

    void setBox (juce::Rectangle<float> box);         // in the parent's coordinates
    void setXL (bool isXL) { xl = isXL; repaint(); }  // bigger value text, as the amp's gain knobs and the pedals' main knob
    void setShowText (bool label, bool value) { showLabel = label; showValue = value; repaint(); }
    void setLabelColour (juce::Colour c) { labelColour = c; }

    void paint (juce::Graphics&) override;

private:
    juce::String labelText;
    bool xl = false, showLabel = true, showValue = true;
    juce::Colour labelColour = label();
    juce::Rectangle<float> boxInside;                  // the knob, in this component's coordinates
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};
}
