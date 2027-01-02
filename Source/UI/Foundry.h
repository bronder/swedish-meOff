/*
    Foundry.h -- the "Foundry" interface kit: the art, fonts and colours of design/foundry, the helpers that draw them,
    and the controls built from them (a knob, buttons and drop-downs that look like the art).

    Everything is laid out on a 1200 x 1006 design grid; the editor scales one component holding the whole interface,
    so code here always works in design pixels.
*/
#pragma once

#include "../PluginProcessor.h"

#include <functional>

namespace ui::fd
{
// The chain strip is one row of five sections, 124 high: the grid is 820 high without it.
inline constexpr int gridWidth = 1500, stripHeight = 124, gridHeight = 880, gridInset = (gridWidth - 1200) / 2;   // the amp, cab, EQ and pedal pages are 1200 wide and sit centred; the boards and bars use the whole width
//   // the stage layout: top bar, amp head, cab / profiles / EQ, pedalboard, tools

inline juce::Colour ember()     { return juce::Colour (0xffff6a2b); }
inline juce::Colour gold()      { return juce::Colour (0xffd6b25e); }
inline juce::Colour goldHi()    { return juce::Colour (0xfff1dc9c); }
inline juce::Colour goldLo()    { return juce::Colour (0xff6b4e14); }
inline juce::Colour panelInk()  { return juce::Colour (0xff17100a); }   // text on the gold panels
inline juce::Colour cream()     { return juce::Colour (0xfff4ecd4); }
inline juce::Colour creamDim()  { return juce::Colour (0xffa8986f); }
inline juce::Colour lampOn()     { return juce::Colour (0xffff4a2a); }   // lit lamp, needle, record
inline juce::Colour pedalLed()  { return juce::Colour (0xff3ee6ea); }
inline juce::Colour enamelRed() { return juce::Colour (0xffb5121b); }
inline juce::Colour enamelYellow() { return juce::Colour (0xffffdf00); }
inline juce::Colour emberHot()  { return juce::Colour (0xffffd9c4); }
inline juce::Colour emberText() { return juce::Colour (0xffffb08a); }
inline juce::Colour ink()       { return juce::Colour (0xffe9e7e2); }   // headings, tile names
inline juce::Colour label()     { return juce::Colour (0xffb9bcc3); }
inline juce::Colour dim()       { return juce::Colour (0xff6f7480); }
inline juce::Colour track()     { return juce::Colour (0xff1f2227); }

float textWidth (const juce::Font&, const juce::String&);

enum class Face { Medium, SemiBold, Bold, Display, Fraktur, Grenze, Script };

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
/** A quiet dark panel with a hairline edge, for the tool windows. */
void drawQuietPanel (juce::Graphics&, juce::Rectangle<float> area);

/** A recessed glass window (curves, pedal pictures, tuner, metronome): a dark fill under the art so the flames never show through. */
void drawGlass (juce::Graphics&, juce::Rectangle<float> area);

/** A line icon (chain tiles) in one colour, centred on a point, `size` design px square. */
void drawIcon (juce::Graphics&, const juce::String& name, juce::Point<float> centre, float size, juce::Colour);

/** What a knob and its value window are drawn on: gold panels, black (top bar, EQ level), or a pedal (white, or red on the yellow Drive). */
enum class Skin { Gold, Black, Pedal, PedalYellow, Amp, Nam, Sprite, Fader };

/** A recessed readout: a black window with gold digits (yellow with a white or red rim on a pedal). */
void drawReadout (juce::Graphics&, juce::Rectangle<float> area, const juce::String& text, float fontPx, Skin skin = Skin::Gold);

/** Text in Grenze Gotisch at its 700 weight (the font file is its lightest; the outline is thickened). Uses the current colour. */
void drawGrenze (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area, float px, juce::Justification = juce::Justification::centredLeft);

/** A heading (group headings and side headings), with an optional small note after it and a rule to the right. */
void drawHeading (juce::Graphics&, juce::Rectangle<float> area, const juce::String& title, const juce::String& small, bool onGold, float px = 0.0f);

/** A glass window holding a frequency curve: grid, faint spectrum-like bars, the curve in ember with a glow and a fill under it,
    and the 100 Hz / 1 kHz / 10 kHz marks. `response` gives dB at a frequency; `range` is the dB at the top and bottom edge. */
void drawCurveGlass (juce::Graphics&, juce::Rectangle<float> area, const juce::String& caption,
                     const std::function<double (double)>& response, double range, int seed);

/** A caption on a black pill (the preset bar and the tool bar). `area` is where it sits; it is right-aligned in it unless `left`. */
void drawCaptionPill (juce::Graphics&, juce::Rectangle<float> area, const juce::String& text, bool left = false);

/** Strokes a path with a soft ember glow under it. */
void strokeGlow (juce::Graphics&, const juce::Path&, juce::Colour, float width, float glow = 6.0f);

/** Dresses a window the app did not draw itself (the audio settings dialog JUCE opens, the library windows): the dark title bar with gold text
    where the system supports it, and, for the audio settings, plainer wording and the app's own look inside. Safe to call again on the same window. */
void dressWindow (juce::Component& topLevel);

/** The wording and look inside the audio settings dialog's content (also used by the picture tool). */
void dressAudioSettings (juce::Component& content);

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

    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int width, int height, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions (juce::Graphics&, const juce::Rectangle<int>& area, bool highlighted, const juce::PopupMenu::Item&, const juce::PopupMenu::Options&) override;
    void drawPopupMenuSectionHeaderWithOptions (juce::Graphics&, const juce::Rectangle<int>& area, const juce::String& name, const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int standardHeight, int& w, int& h, const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String& text, int standardHeight, int& w, int& h, const juce::PopupMenu::Options&) override;
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override { return 7; }
    void drawAlertBox (juce::Graphics&, juce::AlertWindow&, const juce::Rectangle<int>& textArea, juce::TextLayout&) override;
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
    void setLabelText (const juce::String& t) { labelText = t; setTitle (t); repaint(); }
    void setXL (bool isXL) { xl = isXL; repaint(); }  // bigger value text, as the amp's gain knobs and the pedals' main knob
    void setShowText (bool label, bool value) { showLabel = label; showValue = value; repaint(); }
    /** On the amp's rendered knobs the value shows only under the mouse; this keeps it showing (the NAM unit's Input, Threshold and Level, in dB). */
    void setAlwaysValue (bool on) { if (alwaysValue != on) { alwaysValue = on; repaint(); } }
    /** Moves the name down, for knobs whose rings reach past their box. */
    void setLabelDrop (float px) { labelDrop = px; repaint(); }
    void setSkin (Skin s) { skin = s; repaint(); }
    /** Looks like another knob (its skin, size of text and what it shows). */
    void matchLook (const Knob& o) { skin = o.skin; xl = o.xl; showLabel = o.showLabel; showValue = o.showValue; labelDrop = o.labelDrop; repaint(); }
    /** Turns this into a vertical slider on a pedal's face (the seven-band EQ): `setBox` is then the slot's length, and the slot is an eighth as wide. The well itself is in the pedal's picture;
        this draws the cap that slides in it and the name under it. Click or drag anywhere on the slot. */
    void setFader (juce::Colour capColour)
    {
        setSliderStyle (juce::Slider::LinearVertical);
        setSliderSnapsToMousePosition (true);
        faderCap = capColour;
        skin = Skin::Fader;
        repaint();
    }

    void setLabelColour (juce::Colour c) { labelColour = c; hasLabelColour = true; }
    void setLabelScale (float s) { if (labelScale != s) { labelScale = s; repaint(); } }   // a smaller name when the pedal is drawn small
    /** A rendered knob (one of the pedals' sprites): the picture, a pointer drawn here (0 line, 1 dot, 2 wedge) so it turns with the value, and the name. */
    void setSprite (const juce::String& art, int pointerKindToUse, juce::Colour pointerColour)
    {
        spriteArt = art; pointerKind = pointerKindToUse; pointerInk = pointerColour; skin = Skin::Sprite; repaint();
    }

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { juce::Slider::mouseExit (e); repaint(); }
    bool hitTest (int x, int y) override;   // the knob and its label, not the glow room round them, so knobs close together do not steal each other's clicks

private:
    juce::String labelText;
    bool xl = false, showLabel = true, showValue = true;
    float labelDrop = 0.0f;
    bool alwaysValue = false;
    Skin skin = Skin::Gold;
    juce::Colour faderCap = juce::Colour (0xffd8d9dc);
    juce::String spriteArt;
    float labelScale = 1.0f;
    int pointerKind = 0;
    juce::Colour pointerInk = juce::Colours::white;
    bool hasLabelColour = false;
    juce::Colour labelColour = label();
    juce::Rectangle<float> boxInside;                  // the knob, in this component's coordinates
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};
}
