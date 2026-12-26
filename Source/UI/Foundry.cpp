#include "Foundry.h"

#include <BinaryData.h>

#include <array>
#include <cmath>
#include <map>

namespace ui::fd
{
//==============================================================================
static juce::Typeface::Ptr typefaceFor (Face face)
{
    static auto& faces = *new std::array<juce::Typeface::Ptr, 4>();
    auto& slot = faces[(int) face];

    if (slot == nullptr)
    {
        const char* name = face == Face::Medium ? "ArchivoMedium_ttf"
                         : face == Face::SemiBold ? "ArchivoSemiBold_ttf"
                         : face == Face::Bold ? "ArchivoBold_ttf" : "ArchivoExpandedExtraBold_ttf";
        int size = 0;
        const auto* data = BinaryData::getNamedResource (name, size);
        jassert (data != nullptr);
        slot = juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    return slot;
}

juce::Font font (Face face, float px, float spacingEm)
{
    juce::Font f (juce::FontOptions (typefaceFor (face)).withPointHeight (px));
    f.setExtraKerningFactor (spacingEm);
    return f;
}

float textWidth (const juce::Font& f, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (f, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}

//==============================================================================
const juce::Image& image (const juce::String& name)
{
    static auto& cache = *new std::map<juce::String, juce::Image>();   // lives to the end of the process, after JUCE has shut down
    auto found = cache.find (name);

    if (found == cache.end())
    {
        int size = 0;
        const auto* data = BinaryData::getNamedResource ((name + "_png").toRawUTF8(), size);
        jassert (data != nullptr);
        found = cache.emplace (name, juce::ImageFileFormat::loadFrom (data, (size_t) size)).first;
    }

    return found->second;
}

ArtInfo artInfo (const juce::String& name)
{
    static const std::map<juce::String, ArtInfo> table =
    {
        { "knob_body", { 256, 256, 40, 0 } },      { "window_bg", { 1200, 880, 0, 0 } },   { "plate_bg", { 1144, 588, 60, 0 } },
        { "chain_bg", { 1144, 118, 24, 0 } },      { "tile", { 98, 92, 24, 0 } },          { "tile_selected", { 98, 92, 48, 0 } },
        { "preset_bar_bg", { 1144, 50, 30, 22 } }, { "glass", { 160, 120, 20, 26 } },      { "selbox", { 160, 44, 14, 18 } },
        { "button_normal", { 120, 38, 20, 16 } },  { "button_on", { 120, 38, 20, 16 } },   { "button_disabled", { 120, 38, 20, 16 } },
        { "pad_normal", { 176, 74, 28, 30 } },     { "pad_selected", { 176, 74, 40, 30 } }, { "screw", { 15, 15, 8, 0 } },
        { "brand_orb", { 26, 26, 28, 0 } },        { "fader_thumb", { 36, 44, 26, 0 } },   { "cab_front", { 1144, 156, 0, 0 } },
        { "cab_panel", { 1144, 150, 20, 24 } },    { "speaker", { 120, 120, 40, 0 } },     { "footswitch", { 98, 98, 40, 0 } },
        { "pedal_comp", { 400, 578, 120, 0 } },    { "pedal_boost", { 400, 578, 120, 0 } }, { "pedal_drive", { 400, 578, 120, 0 } },
        { "pedal_delay", { 520, 578, 120, 0 } },   { "pedal_reverb", { 400, 578, 120, 0 } },
    };

    const auto found = table.find (name);
    jassert (found != table.end());
    return found != table.end() ? found->second : ArtInfo { 1, 1, 0, 0 };
}

void drawArt (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> object)
{
    const auto info = artInfo (name);
    const float sx = object.getWidth() / (float) info.w, sy = object.getHeight() / (float) info.h;
    const auto dest = juce::Rectangle<float> (object.getX() - (float) info.pad * sx, object.getY() - (float) info.pad * sy,
                                              (float) (info.w + 2 * info.pad) * sx, (float) (info.h + 2 * info.pad) * sy);
    g.drawImage (image (name), dest, juce::RectanglePlacement::stretchToFit);
}

void drawNineSlice (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> object)
{
    const auto info = artInfo (name);
    const auto& img = image (name);
    const float k = (float) img.getWidth() / (float) (info.w + 2 * info.pad);   // image px per design px (2)
    const float edge = (float) (info.pad + info.slice);                        // from the image's edge to the stretchable middle
    const auto dest = object.expanded ((float) info.pad);
    const float ex = juce::jmin (edge, dest.getWidth() * 0.5f), ey = juce::jmin (edge, dest.getHeight() * 0.5f);   // squeezed when the object is small

    const float dx[4] = { dest.getX(), dest.getX() + ex, dest.getRight() - ex, dest.getRight() };
    const float dy[4] = { dest.getY(), dest.getY() + ey, dest.getBottom() - ey, dest.getBottom() };
    const int sxs[4] = { 0, juce::roundToInt (edge * k), img.getWidth() - juce::roundToInt (edge * k), img.getWidth() };
    const int sys[4] = { 0, juce::roundToInt (edge * k), img.getHeight() - juce::roundToInt (edge * k), img.getHeight() };

    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
        {
            const float w = dx[col + 1] - dx[col], h = dy[row + 1] - dy[row];

            if (w <= 0.0f || h <= 0.0f)
                continue;

            g.drawImage (img, juce::roundToInt (dx[col]), juce::roundToInt (dy[row]), juce::roundToInt (dx[col + 1]) - juce::roundToInt (dx[col]),
                         juce::roundToInt (dy[row + 1]) - juce::roundToInt (dy[row]), sxs[col], sys[row], sxs[col + 1] - sxs[col], sys[row + 1] - sys[row]);
        }
}

void drawIcon (juce::Graphics& g, const juce::String& name, juce::Point<float> centre, float size, juce::Colour colour)
{
    static auto& cache = *new std::map<juce::String, std::unique_ptr<juce::Drawable>>();
    auto found = cache.find (name);

    if (found == cache.end())
    {
        int bytes = 0;
        const auto* data = BinaryData::getNamedResource ((name + "_svg").toRawUTF8(), bytes);
        found = cache.emplace (name, data != nullptr ? juce::Drawable::createFromImageData (data, (size_t) bytes) : nullptr).first;
    }

    if (found->second == nullptr)
        return;

    auto copy = found->second->createCopy();
    copy->replaceColour (juce::Colours::white, colour);
    copy->drawWithin (g, juce::Rectangle<float> (size, size).withCentre (centre), juce::RectanglePlacement::centred, 1.0f);
}

void drawReadout (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text, float fontPx)
{
    const float radius = fontPx > 18.0f ? 8.0f : 6.0f;
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRoundedRectangle (area.translated (0.0f, 1.0f), radius);
    g.setColour (juce::Colour (0xff060708));
    g.fillRoundedRectangle (area, radius);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black, 0.0f, area.getY(), juce::Colours::transparentBlack, 0.0f, area.getY() + 4.0f, false));
    g.fillRoundedRectangle (area, radius);
    g.setFont (font (Face::Bold, fontPx));
    g.setColour (ember().withAlpha (0.25f));
    g.drawText (text, area.expanded (1.0f), juce::Justification::centred, false);
    g.setColour (emberText());
    g.drawText (text, area, juce::Justification::centred, false);
}

void strokeGlow (juce::Graphics& g, const juce::Path& path, juce::Colour colour, float width, float glow)
{
    const juce::PathStrokeType wide (width + glow, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (colour.withAlpha (0.3f));
    g.strokePath (path, wide);
    g.setColour (colour);
    g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void drawCurveGlass (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& caption,
                     const std::function<double (double)>& response, double range, int seed)
{
    drawNineSlice (g, "glass", area);
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area.reduced (3.0f).toNearestInt());
    g.setOrigin (area.getPosition().toInt());

    const float w = area.getWidth(), h = area.getHeight(), top = 34.0f, ph = h - top - 30.0f;
    const double ln20 = std::log (20.0), ln20k = std::log (20000.0);
    const auto xOf = [&] (double f) { return (float) ((std::log (f) - ln20) / (ln20k - ln20)) * w; };

    g.setColour (juce::Colours::white.withAlpha (0.06f));

    for (int i = 1; i <= 5; ++i)
        g.drawHorizontalLine ((int) ((float) i * h / 6.0f), 0.0f, w);

    for (double f : { 100.0, 1000.0, 10000.0 })
        g.drawVerticalLine ((int) xOf (f), 0.0f, h);

    // Faint bars, as a spectrum would sit behind the curve: a fixed shape that leans with the curve.
    {
        const int n = juce::roundToInt (w / 7.5f);

        for (int i = 0; i < n; ++i)
        {
            const double x = (double) i / n, f = std::exp (ln20 + x * (ln20k - ln20)), lf = std::log (f);
            const double b = juce::jmax (0.04, (0.55 * std::exp (-std::pow (lf - std::log (140.0), 2.0) / 2.2) + 0.35 * std::exp (-std::pow (lf - std::log (1200.0), 2.0) / 1.2) + 0.18)
                                                * (0.7 + 0.3 * std::sin (i * 1.7 + seed) + 0.15 * std::sin (i * 4.1)) * std::pow (10.0, response (f) / 40.0));
            const float bh = (float) juce::jmin (0.95, b) * h;
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle ((float) i * w / (float) n + 1.0f, h - bh, w / (float) n - 2.0f, bh, 1.5f);
        }
    }

    juce::Path line, fill;
    const int steps = 140;

    for (int i = 0; i <= steps; ++i)
    {
        const double x = (double) i / steps, f = std::exp (ln20 + x * (ln20k - ln20));
        const float y = top + juce::jlimit (2.0f, ph - 2.0f, ph * 0.5f - (float) (response (f) / range) * ph * 0.5f);
        if (i == 0) line.startNewSubPath ((float) x * w, y); else line.lineTo ((float) x * w, y);
    }

    fill = line;
    fill.lineTo (w, top + ph);
    fill.lineTo (0.0f, top + ph);
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (ember().withAlpha (0.45f), 0.0f, top, ember().withAlpha (0.0f), 0.0f, top + ph, false));
    g.fillPath (fill);
    strokeGlow (g, line, ember(), 2.6f, 7.0f);

    g.setColour (juce::Colour (0xff7b7e86));
    g.setFont (font (Face::SemiBold, 12.5f));
    g.drawText (caption, juce::Rectangle<float> (16.0f, 8.0f, 300.0f, 20.0f), juce::Justification::centredLeft, false);
    g.setColour (juce::Colour (0xff6c6f77));
    g.setFont (font (Face::SemiBold, 11.5f));

    for (const auto& mark : { std::pair<double, const char*> { 100.0, "100 Hz" }, { 1000.0, "1 kHz" }, { 10000.0, "10 kHz" } })
        g.drawText (mark.second, juce::Rectangle<float> (xOf (mark.first) + 6.0f, h - 24.0f, 80.0f, 16.0f), juce::Justification::centredLeft, false);
}

//==============================================================================
Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff101215));
    setColour (juce::PopupMenu::textColourId, ink());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff34261f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xffffe1d2));
    setColour (juce::ComboBox::textColourId, ink());
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    const auto area = button.getLocalBounds().toFloat();
    const bool on = button.getToggleState() || button.getProperties().contains ("accent");
    const juce::String art = ! button.isEnabled() ? "button_disabled" : on ? "button_on" : "button_normal";

    drawNineSlice (g, art, area);

    if (button.isEnabled() && ! on && (highlighted || down))
    {
        g.setColour (juce::Colours::white.withAlpha (down ? 0.07f : 0.04f));
        g.fillRoundedRectangle (area.reduced (1.0f), 9.0f);
    }
}

juce::Font Look::getTextButtonFont (juce::TextButton& button, int)
{
    return font (Face::SemiBold, button.getHeight() < 36 ? 13.0f : button.getHeight() >= 50 ? 17.0f : 14.0f, 0.02f);
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const bool on = button.getToggleState() || button.getProperties().contains ("accent");
    auto area = button.getLocalBounds();

    // A button with a "dot" property (Record) shows a red lamp before its text.
    if (button.getProperties().contains ("dot"))
    {
        const bool recording = on;
        const auto lamp = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ (float) area.getX() + 22.0f, (float) area.getCentreY() });
        const auto red = juce::Colour (0xffff3b30);
        g.setColour (red.withAlpha (recording ? 0.35f : 0.18f));
        g.fillEllipse (lamp.expanded (4.0f));
        g.setColour (red);
        g.fillEllipse (lamp);
        area.removeFromLeft (14);
    }

    // A chip (the delay's switches) shows a small lamp before its text: lit when on.
    if (button.getProperties().contains ("chip"))
    {
        const auto font13 = font (Face::SemiBold, 13.0f);
        const float textW = textWidth (font13, button.getButtonText()), total = 8.0f + 8.0f + textW;
        const float x0 = (float) area.getCentreX() - total * 0.5f;
        const auto lamp = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x0 + 4.0f, (float) area.getCentreY() });

        if (on)
        {
            g.setColour (ember().withAlpha (0.35f));
            g.fillEllipse (lamp.expanded (3.0f));
        }

        g.setColour (on ? ember() : juce::Colour (0xff2a2d33));
        g.fillEllipse (lamp);
        g.setFont (font13);
        g.setColour (! button.isEnabled() ? juce::Colour (0xff5a5d64) : on ? juce::Colour (0xffffe1d2) : juce::Colour (0xffc9c8c5));
        g.drawText (button.getButtonText(), juce::Rectangle<float> (x0 + 16.0f, (float) area.getY(), textW + 4.0f, (float) area.getHeight()), juce::Justification::centredLeft, false);
        return;
    }

    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.setColour (! button.isEnabled() ? juce::Colour (0xff5a5d64) : on ? juce::Colour (0xffffe1d2) : juce::Colour (0xffc9c8c5));
    g.drawText (button.getButtonText(), area, juce::Justification::centred, false);
}

void Look::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    drawNineSlice (g, "selbox", juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height));
    g.setColour (dim());
    g.setFont (font (Face::Medium, 13.0f));
    g.drawText (juce::String::fromUTF8 ("\xe2\x96\xbe"), juce::Rectangle<int> (width - 30, 0, 24, height), juce::Justification::centred, false);
    juce::ignoreUnused (box);
}

void Look::positionComboBoxText (juce::ComboBox&, juce::Label& text)
{
    text.setBounds (14, 1, text.getParentWidth() - 44, text.getParentHeight() - 2);
    text.setFont (font (Face::Medium, 14.0f));
}

juce::Font Look::getComboBoxFont (juce::ComboBox&) { return font (Face::Medium, 14.0f); }
juce::Font Look::getPopupMenuFont()                { return font (Face::Medium, 14.0f); }

void Look::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (juce::Colour (0xff2a2c31));
    g.drawRect (0, 0, width, height, 1);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterId, const juce::String& text,
            std::function<juce::String (double)> format)
    : labelText (text)
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setMouseDragSensitivity (160);
    setTitle (text);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, parameterId, *this);

    if (format)
        textFromValueFunction = std::move (format);

    // The attachment sets the default value to return to; make sure double-click uses it.
    if (auto* parameter = apvts.getParameter (parameterId))
        setDoubleClickReturnValue (true, (double) parameter->convertFrom0to1 (parameter->getDefaultValue()));
}

void Knob::setBox (juce::Rectangle<float> box)
{
    // Room round the knob for the glow and the shadow, and under it for the label and the value.
    const float m = juce::jmax (24.0f, box.getWidth() * 0.22f);
    const float below = (showLabel ? 24.0f : 0.0f) + (showValue ? 36.0f : 0.0f) + 8.0f;
    const auto bounds = juce::Rectangle<float> (box.getX() - m - 20.0f, box.getY() - m, box.getWidth() + 2.0f * m + 40.0f, box.getHeight() + 2.0f * m + below);
    setBounds (bounds.toNearestInt());
    boxInside = box.translated (-(float) getX(), -(float) getY());
}

void Knob::paint (juce::Graphics& g)
{
    const float d = boxInside.getWidth();
    const auto c = boxInside.getCentre();
    const double v = juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()));
    const float a0 = -juce::MathConstants<float>::pi * 0.75f, a1 = juce::MathConstants<float>::pi * 0.75f;
    const float angle = a0 + (a1 - a0) * (float) v;

    drawArt (g, "knob_body", boxInside.withSizeKeepingCentre (d, d));

    // The ring: a track, and the value in ember with a glow.
    const float r = d * 0.46f, stroke = juce::jmax (2.5f, d * 0.034f);
    juce::Path trackArc, valueArc;
    trackArc.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
    g.setColour (track());
    g.strokePath (trackArc, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (v > 0.002)
    {
        valueArc.addCentredArc (c.x, c.y, r, r, 0.0f, a0, angle, true);
        strokeGlow (g, valueArc, ember(), stroke, 5.0f);
    }

    // The pointer sits on the cap: from 0.23 d out to 0.07 d from the centre, 3.2 px wide.
    {
        const float w = 3.2f, top = d * 0.230f, len = d * 0.157f;
        juce::Path pointer;
        pointer.addRoundedRectangle (-w * 0.5f, -top, w, len, 2.0f);
        const auto t = juce::AffineTransform::rotation (angle).translated (c.x, c.y);
        juce::Path halo;
        halo.addRoundedRectangle (-w * 1.4f, -top - 2.0f, w * 2.8f, len + 4.0f, 4.0f);
        g.setColour (ember().withAlpha (0.22f));
        g.fillPath (halo, t);
        g.setColour (ember());
        g.fillPath (pointer, t);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        juce::Path core;
        core.addRoundedRectangle (-0.5f, -top + 1.0f, 1.0f, len - 2.0f, 0.5f);
        g.fillPath (core, t);
    }

    const bool sm = ! xl && d <= 100.0f;
    const float labelH = xl ? 18.0f : sm ? 15.5f : 17.0f, labelPx = xl ? 15.0f : sm ? 12.5f : 14.0f;
    const float valueDy = xl ? 22.0f : sm ? 19.5f : 21.0f, valueH = xl ? 31.0f : sm ? 20.0f : 22.0f;
    const float valueW = xl ? 84.0f : sm ? 50.0f : 58.0f, valuePx = xl ? 21.0f : sm ? 13.5f : 15.0f;
    float y = boxInside.getBottom() + 2.0f;

    if (showLabel)
    {
        g.setColour (labelColour);
        g.setFont (font (Face::SemiBold, labelPx, 0.02f));
        g.drawText (labelText, juce::Rectangle<float> (boxInside.getX() - 30.0f, y, d + 60.0f, labelH), juce::Justification::centred, false);
    }

    if (showValue)
    {
        const auto text = getTextFromValue (getValue());
        const float w = juce::jmax (valueW, textWidth (font (Face::Bold, valuePx), text) + (xl ? 28.0f : 20.0f));
        const float vy = showLabel ? y + valueDy : y + 2.0f;
        drawReadout (g, juce::Rectangle<float> (w, valueH).withCentre ({ c.x, vy + valueH * 0.5f }), text, valuePx);
    }
}
}
