#include "Foundry.h"

#include <BinaryData.h>

#include <array>
#include <functional>
#include <cmath>
#include <map>

namespace ui::fd
{
//==============================================================================
static juce::Typeface::Ptr typefaceFor (Face face)
{
    static auto& faces = *new std::array<juce::Typeface::Ptr, 7>();
    auto& slot = faces[(int) face];

    if (slot == nullptr)
    {
        const char* name = face == Face::Medium ? "ArchivoMedium_ttf"
                         : face == Face::SemiBold ? "ArchivoSemiBold_ttf"
                         : face == Face::Bold ? "ArchivoBold_ttf" : face == Face::Fraktur ? "UnifrakturCookBold_ttf"
                         : face == Face::Grenze ? "GrenzeGotisch_ttf" : face == Face::Script ? "LobsterRegular_ttf" : "ArchivoExpandedExtraBold_ttf";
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
        { "knob_body", { 256, 256, 40, 0 } },   { "amp_head", { 1200, 516, 0, 0 } },   { "logo_plaque", { 560, 150, 0, 0 } },   { "logo_mark", { 426, 96, 0, 0 } },   { "nam_head", { 1200, 516, 0, 0 } },   { "nam_knob", { 76, 76, 0, 0 } },   { "amp_knob", { 76, 76, 0, 0 } },   { "amp_toggle_up", { 110, 110, 0, 0 } },   { "amp_toggle_down", { 110, 110, 0, 0 } },      { "window_bg", { 1200, 880, 0, 0 } },   { "plate_bg", { 1144, 588, 60, 0 } },
        { "chain_bg", { 1144, 118, 24, 20 } },     { "tile", { 98, 92, 24, 16 } },         { "tile_selected", { 98, 92, 48, 16 } },
        { "preset_bar_bg", { 1144, 50, 30, 22 } }, { "glass", { 160, 120, 20, 26 } },      { "selbox", { 160, 44, 14, 18 } },
        { "button_normal", { 120, 38, 20, 16 } },  { "button_on", { 120, 38, 20, 16 } },   { "button_disabled", { 120, 38, 20, 16 } },
        { "pad_normal", { 176, 74, 28, 30 } },     { "pad_selected", { 176, 74, 40, 30 } }, { "screw", { 15, 15, 8, 0 } },
        { "brand_orb", { 26, 26, 28, 0 } },        { "fader_thumb", { 36, 44, 26, 0 } },   { "cab_front", { 1144, 156, 0, 0 } }, { "cab_4x12", { 340, 372, 0, 0 } }, { "eq_rack", { 1092, 520, 0, 0 } },
        { "cab_panel", { 1144, 150, 20, 24 } },    { "speaker", { 120, 120, 40, 0 } },     { "footswitch", { 98, 98, 40, 0 } },
        { "pedal_gate", { 150, 336, 0, 0 } },      { "pedal_comp", { 172, 300, 0, 0 } },   { "pedal_boost", { 230, 330, 0, 0 } },  { "pedal_drive", { 206, 362, 0, 0 } },
        { "pedal_jade", { 206, 362, 0, 0 } },   { "pedal_lemon", { 206, 362, 0, 0 } },   { "pedal_gilt", { 206, 362, 0, 0 } },   { "pedal_gnaw", { 206, 362, 0, 0 } },
        { "pedal_fuzz", { 190, 360, 0, 0 } },   { "pedal_octave", { 230, 376, 0, 0 } },   { "pedal_harmonizer", { 250, 420, 0, 0 } },
        { "pedal_wah", { 250, 420, 0, 0 } },   { "pedal_sustain", { 230, 376, 0, 0 } },   { "pedal_sustain_off", { 230, 376, 0, 0 } },   { "pedal_wah_off", { 250, 420, 0, 0 } },   { "pedal_contour", { 310, 400, 0, 0 } },   { "pedal_contour_off", { 310, 400, 0, 0 } },   { "pedal_fuzz_off", { 190, 360, 0, 0 } },   { "pedal_octave_off", { 230, 376, 0, 0 } },   { "pedal_harmonizer_off", { 250, 420, 0, 0 } },
        { "pedal_jade_off", { 206, 362, 0, 0 } },   { "pedal_lemon_off", { 206, 362, 0, 0 } },   { "pedal_gilt_off", { 206, 362, 0, 0 } },   { "pedal_gnaw_off", { 206, 362, 0, 0 } },
        { "pedal_mod", { 252, 352, 0, 0 } },   { "pedal_chorus", { 270, 430, 0, 0 } },   { "pedal_flanger", { 300, 360, 0, 0 } },       { "pedal_trem", { 218, 316, 0, 0 } },   { "pedal_delay", { 320, 400, 0, 0 } },  { "pedal_reverb", { 360, 400, 0, 0 } },
        { "pedal_gate_off", { 150, 336, 0, 0 } },  { "pedal_comp_off", { 172, 300, 0, 0 } }, { "pedal_boost_off", { 230, 330, 0, 0 } }, { "pedal_drive_off", { 206, 362, 0, 0 } },
        { "pedal_mod_off", { 252, 352, 0, 0 } },   { "pedal_chorus_off", { 270, 430, 0, 0 } },   { "pedal_flanger_off", { 300, 360, 0, 0 } },   { "pedal_trem_off", { 218, 316, 0, 0 } }, { "pedal_delay_off", { 320, 400, 0, 0 } }, { "pedal_reverb_off", { 360, 400, 0, 0 } },
        { "pk_rubber", { 76, 76, 0, 0 } },         { "pk_dome", { 76, 76, 0, 0 } },        { "pk_ivory", { 76, 76, 0, 0 } },         { "pk_chrome", { 76, 76, 0, 0 } },
        { "foot_hex", { 80, 80, 0, 0 } },          { "foot_black", { 80, 80, 0, 0 } },  { "foot_steel", { 80, 80, 0, 0 } },
        { "knob_pedal", { 256, 256, 40, 0 } },     { "gold_panel", { 480, 300, 24, 24 } }, { "wordmark", { 190, 44, 18, 0 } },
        { "flames", { 1200, 880, 0, 0 } },         { "win_bg", { 1000, 720, 0, 0 } },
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

void drawGlass (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (juce::Colour (0xfa070605));
    g.fillRoundedRectangle (area.reduced (1.0f), 18.0f);
    drawNineSlice (g, "glass", area);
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

void drawReadout (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text, float fontPx, Skin skin)
{
    const float radius = fontPx > 18.0f ? 8.0f : 6.0f;
    const bool pedal = skin == Skin::Pedal || skin == Skin::PedalYellow;
    const auto digits = pedal ? juce::Colour (0xffffe84a) : goldHi();

    if (pedal)
    {
        g.setColour (skin == Skin::PedalYellow ? enamelRed() : juce::Colours::white.withAlpha (0.75f));
        g.fillRoundedRectangle (area.expanded (2.0f), radius + 2.0f);
    }
    else if (skin == Skin::Gold)
    {
        g.setColour (juce::Colours::white.withAlpha (0.14f));   // a thin lip of light under the window, as on the plate
        g.fillRoundedRectangle (area.translated (0.0f, 1.0f), radius);
    }

    g.setColour (juce::Colour (0xff070605));
    g.fillRoundedRectangle (area, radius);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black, 0.0f, area.getY(), juce::Colours::transparentBlack, 0.0f, area.getY() + 4.0f, false));
    g.fillRoundedRectangle (area, radius);

    if (skin == Skin::Black)
    {
        g.setColour (gold().withAlpha (0.85f));
        g.drawRoundedRectangle (area.reduced (0.5f), radius, 1.2f);
    }

    g.setFont (font (Face::Bold, fontPx));
    g.setColour (digits);
    g.drawText (text, area, juce::Justification::centred, false);
}

void drawGrenze (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, float px, juce::Justification j)
{
    // The outlines are made once per text and size, so the strip's 30 Hz repaints only fill ready-made paths.
    static auto& cache = *new std::map<juce::String, std::pair<juce::Path, float>>();
    const auto key = text + "|" + juce::String (px);
    auto found = cache.find (key);

    if (found == cache.end())
    {
        const auto f = font (Face::Bold, px);
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (f, text, 0.0f, 0.0f);
        juce::Path p;
        glyphs.createPath (p);
        found = cache.emplace (key, std::make_pair (p, textWidth (f, text))).first;
    }

    const auto f = font (Face::Bold, px);
    const float w = found->second.second;
    const float x = j.testFlags (juce::Justification::horizontallyCentred) ? area.getCentreX() - w * 0.5f
                  : j.testFlags (juce::Justification::right) ? area.getRight() - w : area.getX();
    const float baseline = area.getY() + (area.getHeight() - f.getHeight()) * 0.5f + f.getAscent();
    const auto t = juce::AffineTransform::translation (x, baseline);
    g.fillPath (found->second.first, t);
    const float bold = juce::jmax (0.45f, px * 0.022f);   // three fills a hair apart: heavier, with no stroke to show the font's overlapping contours
    g.fillPath (found->second.first, t.translated (bold, 0.0f));
    g.fillPath (found->second.first, t.translated (0.0f, bold * 0.6f));
}

void drawQuietPanel (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (juce::Colour (0xff101011));
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (juce::Colour (0xff2a2a2e));
    g.drawRoundedRectangle (area.reduced (0.5f), 10.0f, 1.0f);
}

void drawHeading (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, const juce::String& small, bool onGold, float px)
{
    if (px <= 0.0f)
        px = onGold ? 25.0f : 23.0f;

    const auto big = font (Face::Bold, px);
    const float w = textWidth (big, title);
    const auto ink = onGold ? panelInk() : juce::Colour (0xfff6dc8d);

    g.setColour (ink);
    drawGrenze (g, title, area.withWidth (w + 2.0f), px);

    float x = area.getX() + w + 10.0f;

    if (small.isNotEmpty())
    {
        const auto f = font (Face::SemiBold, 12.5f);
        const float w2 = textWidth (f, small);
        g.setColour (onGold ? panelInk().withAlpha (0.85f) : creamDim());
        g.setFont (f);
        g.drawText (small, juce::Rectangle<float> (x, area.getY() + 3.0f, w2 + 2.0f, area.getHeight()), juce::Justification::centredLeft, false);
        x += w2 + 16.0f;
    }
    else
        x += 6.0f;

    if (onGold)
    {
        g.setColour (panelInk().withAlpha (0.5f));
        g.fillRect (x, area.getCentreY() + 2.0f, area.getRight() - x, 1.0f);
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (gold().withAlpha (0.5f), x, area.getCentreY(), juce::Colours::transparentBlack, area.getRight(), area.getCentreY(), false));
        g.fillRect (x, area.getCentreY() + 2.0f, area.getRight() - x, 1.0f);
    }
}

void drawCaptionPill (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text, bool left)
{
    const auto f = font (Face::Bold, 12.5f);
    const float w = textWidth (f, text) + 22.0f, h = 22.0f;
    auto pill = juce::Rectangle<float> (w, h).withCentre (area.getCentre());
    if (! area.isEmpty())
        pill = left ? pill.withX (area.getX()) : pill.withRightX (area.getRight());
    g.setColour (juce::Colour (0xff050403));
    g.fillRoundedRectangle (pill, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawRoundedRectangle (pill.reduced (0.5f), 7.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.setFont (f);
    g.drawText (text, pill, juce::Justification::centred, false);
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
    drawGlass (g, area);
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

    g.setColour (creamDim());
    g.setFont (font (Face::SemiBold, 12.5f));
    g.drawText (caption, juce::Rectangle<float> (16.0f, 8.0f, 300.0f, 20.0f), juce::Justification::centredLeft, false);
    g.setColour (creamDim());
    g.setFont (font (Face::SemiBold, 11.5f));

    for (const auto& mark : { std::pair<double, const char*> { 100.0, "100 Hz" }, { 1000.0, "1 kHz" }, { 10000.0, "10 kHz" } })
    {
        const float lx = xOf (mark.first);

        if (lx + 6.0f + 52.0f > w)   // a label that would run off the glass sits on the other side of its line
            g.drawText (mark.second, juce::Rectangle<float> (lx - 86.0f, h - 24.0f, 80.0f, 16.0f), juce::Justification::centredRight, false);
        else
            g.drawText (mark.second, juce::Rectangle<float> (lx + 6.0f, h - 24.0f, 80.0f, 16.0f), juce::Justification::centredLeft, false);
    }
}

//==============================================================================
namespace
{
void allChildren (juce::Component& c, const std::function<void (juce::Component&)>& fn)
{
    for (auto* child : c.getChildren())
    {
        fn (*child);
        allChildren (*child, fn);
    }
}
}

void dressAudioSettings (juce::Component& content)
{
    allChildren (content, [] (juce::Component& c)
    {
        if (auto* label = dynamic_cast<juce::Label*> (&c))
        {
            if (label->getText().startsWith ("Feedback Loop"))
                label->setText ("When you hear a howl:", juce::dontSendNotification);
        }
        else if (auto* toggle = dynamic_cast<juce::ToggleButton*> (&c))
        {
            if (toggle->getButtonText().startsWith ("Mute audio input"))
                toggle->setButtonText ("Mute the input (stops speaker feedback)");
        }
    });
}

void dressWindow (juce::Component& top)
{
    if (top.getProperties().getWithDefault ("shredDressed", false))
        return;

    top.getProperties().set ("shredDressed", true);

   #if JUCE_WINDOWS
    if (auto* peer = top.getPeer())
    {
        if (void* hwnd = peer->getNativeHandle())
        {
            using SetAttribute = long (__stdcall*) (void*, unsigned long, const void*, unsigned long);

            static juce::DynamicLibrary dll ("dwmapi.dll");

            if (auto set = (SetAttribute) dll.getFunction ("DwmSetWindowAttribute"))
                {
                    const unsigned long dark = 1, caption = 0x000a0e12 /* 120e0a as BGR */, text = 0x0088d2f0 /* goldHi-ish */, border = 0x0027374a;
                    set (hwnd, 20, &dark, sizeof dark);       // dark title bar
                    set (hwnd, 35, &caption, sizeof caption); // caption colour (Windows 11)
                    set (hwnd, 36, &text, sizeof text);       // caption text
                    set (hwnd, 34, &border, sizeof border);   // window border
                }
        }
    }
   #endif

    if (top.getName().startsWith ("Audio/MIDI"))
        dressAudioSettings (top);
}

//==============================================================================
Look::Look()
{
    // The colours of everything JUCE draws for us that the app has no picture for: the audio settings dialog, lists, plain labels and tick boxes.
    setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff120e0a));
    setColour (juce::DocumentWindow::textColourId, goldHi());
    setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff0b0907));
    setColour (juce::ListBox::outlineColourId, goldLo());
    setColour (juce::ListBox::textColourId, cream());
    setColour (juce::Label::textColourId, cream());
    setColour (juce::ToggleButton::textColourId, cream());
    setColour (juce::ToggleButton::tickColourId, goldHi());
    setColour (juce::ToggleButton::tickDisabledColourId, goldLo());
    setColour (juce::TextButton::textColourOffId, cream());
    setColour (juce::ScrollBar::thumbColourId, goldLo());
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0b0907));
    setColour (juce::PopupMenu::textColourId, cream());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff4a3a14));
    setColour (juce::PopupMenu::highlightedTextColourId, goldHi());
    setColour (juce::ComboBox::textColourId, cream());
    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff120e0a));
    setColour (juce::AlertWindow::textColourId, cream());
    setColour (juce::AlertWindow::outlineColourId, goldLo());
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff070605));
    setColour (juce::TextEditor::textColourId, cream());
    setColour (juce::TextEditor::outlineColourId, goldLo());
    setColour (juce::TextEditor::focusedOutlineColourId, gold());
    setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff5a4618));
    setColour (juce::TextEditor::highlightedTextColourId, goldHi());
    setColour (juce::CaretComponent::caretColourId, gold());
}

void Look::drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert, const juce::Rectangle<int>& textArea, juce::TextLayout& layout)
{
    const auto r = alert.getLocalBounds().toFloat();
    g.fillAll (juce::Colour (0xff060504));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1c1610), 0.0f, 0.0f, juce::Colour (0xff0d0a07), 0.0f, r.getHeight(), false));
    g.fillRoundedRectangle (r.reduced (1.5f), 8.0f);
    g.setColour (goldLo().withAlpha (0.9f));
    g.drawRoundedRectangle (r.reduced (1.5f), 8.0f, 1.2f);
    g.setColour (gold().withAlpha (0.16f));
    g.drawLine (12.0f, 2.5f, r.getWidth() - 12.0f, 2.5f, 1.0f);
    g.setColour (alert.findColour (juce::AlertWindow::textColourId));
    layout.draw (g, textArea.toFloat());
}

// A switch (clicks toggle it) or a choice (radio group) shows an indicator before its text: a lamp for a switch,
// a ring with a dot for a choice. Lit and gold means on; dark with a hollow indicator means off.
static bool buttonIsSwitch (juce::Button& b) { return b.getClickingTogglesState() && b.getRadioGroupId() == 0 && ! b.getProperties().contains ("dot") && ! b.getProperties().contains ("chip"); }
static bool buttonIsChoice (juce::Button& b) { return b.getRadioGroupId() != 0 && ! b.getProperties().contains ("dot") && ! b.getProperties().contains ("chip"); }

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    const auto area = button.getLocalBounds().toFloat();
    const bool on = button.getToggleState() || button.getProperties().contains ("accent");

    if (on && button.isEnabled())
    {
        // Drawn, not taken from the picture, so a stretched button never shows seams.
        const auto plate = area.reduced (1.0f);
        g.setGradientFill (juce::ColourGradient (goldHi(), 0.0f, plate.getY(), gold().darker (0.25f), 0.0f, plate.getBottom(), false));
        g.fillRoundedRectangle (plate, 9.0f);
        g.setColour (juce::Colour (0xff2a1c06).withAlpha (0.55f));
        g.drawRoundedRectangle (plate.reduced (0.5f), 9.0f, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawHorizontalLine ((int) plate.getY() + 2, plate.getX() + 8.0f, plate.getRight() - 8.0f);

        if (down)
        {
            g.setColour (juce::Colours::black.withAlpha (0.12f));
            g.fillRoundedRectangle (plate, 9.0f);
        }
        return;
    }

    drawNineSlice (g, ! button.isEnabled() ? "button_disabled" : "button_normal", area);

    if (button.isEnabled() && (highlighted || down))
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
        const auto red = lampOn();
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
            g.setColour (lampOn().withAlpha (0.4f));
            g.fillEllipse (lamp.expanded (3.0f));
        }

        g.setColour (on ? lampOn() : juce::Colour (0xff2a2d33));
        g.fillEllipse (lamp);
        g.setFont (font13);
        g.setColour (! button.isEnabled() ? juce::Colour (0xff6a6350) : on ? panelInk() : cream());
        g.drawText (button.getButtonText(), juce::Rectangle<float> (x0 + 16.0f, (float) area.getY(), textW + 4.0f, (float) area.getHeight()), juce::Justification::centredLeft, false);
        return;
    }

    const auto textFont = getTextButtonFont (button, button.getHeight());
    const bool isSwitch = buttonIsSwitch (button), isChoice = buttonIsChoice (button);
    const auto ink = ! button.isEnabled() ? juce::Colour (0xff6a6350) : on ? panelInk() : (isSwitch || isChoice) ? creamDim() : cream();
    g.setFont (textFont);
    g.setColour (ink);

    if ((isSwitch || isChoice) && (float) area.getWidth() >= textWidth (textFont, button.getButtonText()) + 28.0f)
    {
        const float textW = textWidth (textFont, button.getButtonText()), total = 11.0f + 7.0f + textW;
        const float x0 = (float) area.getCentreX() - total * 0.5f;
        const auto mark = juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ x0 + 5.5f, (float) area.getCentreY() });

        if (isSwitch)
        {
            if (button.getToggleState())
            {
                g.setColour (lampOn().withAlpha (0.35f));
                g.fillEllipse (mark.expanded (3.0f));
                g.setColour (lampOn());
                g.fillEllipse (mark);
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.fillEllipse (mark.reduced (3.0f).translated (-1.0f, -1.0f));
                g.setColour (panelInk().withAlpha (0.8f));
                g.drawEllipse (mark, 1.2f);
            }
            else
            {
                g.setColour (juce::Colour (0xff0b0907));
                g.fillEllipse (mark);
                g.setColour (creamDim().withAlpha (0.8f));
                g.drawEllipse (mark.reduced (0.5f), 1.3f);
            }
        }
        else
        {
            g.setColour (on ? panelInk() : creamDim().withAlpha (0.85f));
            g.drawEllipse (mark.reduced (0.5f), 1.5f);

            if (on)
                g.fillEllipse (mark.reduced (3.0f));
        }

        g.setColour (ink);
        g.drawText (button.getButtonText(), juce::Rectangle<float> (x0 + 18.0f, (float) area.getY(), textW + 4.0f, (float) area.getHeight()), juce::Justification::centredLeft, false);
        return;
    }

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
    drawPopupMenuBackgroundWithOptions (g, width, height, {});
}

void Look::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int width, int height, const juce::PopupMenu::Options&)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    g.fillAll (juce::Colour (0xff060504));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1c1610), 0.0f, 0.0f, juce::Colour (0xff0d0a07), 0.0f, (float) height, false));
    g.fillRoundedRectangle (r.reduced (1.5f), 7.0f);
    g.setColour (goldLo().withAlpha (0.9f));
    g.drawRoundedRectangle (r.reduced (1.5f), 7.0f, 1.2f);
    g.setColour (gold().withAlpha (0.16f));                       // a lit top edge
    g.drawLine (10.0f, 2.5f, (float) width - 10.0f, 2.5f, 1.0f);
}

void Look::getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int, int& w, int& h, const juce::PopupMenu::Options&)
{
    if (isSeparator) { w = 20; h = 11; return; }
    w = (int) textWidth (getPopupMenuFont(), text) + 62;
    h = 32;
}

void Look::getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String& text, int, int& w, int& h, const juce::PopupMenu::Options&)
{
    w = (int) textWidth (font (Face::SemiBold, 11.0f, 0.16f), text.toUpperCase()) + 36;
    h = 30;
}

void Look::drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name, const juce::PopupMenu::Options&)
{
    auto r = area.toFloat().reduced (12.0f, 0.0f);
    g.setColour (gold());
    g.setFont (font (Face::SemiBold, 11.0f, 0.16f));
    g.drawText (name.toUpperCase(), r.withTrimmedBottom (4.0f), juce::Justification::bottomLeft, false);
    g.setColour (goldLo().withAlpha (0.8f));
    g.drawLine (r.getX(), r.getBottom() - 1.5f, r.getRight(), r.getBottom() - 1.5f, 1.0f);
}

void Look::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool highlighted, const juce::PopupMenu::Item& item, const juce::PopupMenu::Options&)
{
    if (item.isSeparator)
    {
        g.setColour (goldLo().withAlpha (0.7f));
        g.drawLine ((float) area.getX() + 12.0f, (float) area.getCentreY(), (float) area.getRight() - 12.0f, (float) area.getCentreY(), 1.0f);
        return;
    }

    const bool active = item.isEnabled;
    auto r = area.toFloat().reduced (4.0f, 1.0f);

    if (highlighted && active)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a4618), r.getX(), r.getY(), juce::Colour (0xff3a2d0e), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (gold());
        g.fillRoundedRectangle (r.getX() + 1.5f, r.getY() + 6.0f, 3.0f, r.getHeight() - 12.0f, 1.5f);
    }

    auto text = r.reduced (14.0f, 0.0f);

    if (item.isTicked)
    {
        g.setColour (active ? gold() : dim());
        g.fillEllipse (r.getX() + 6.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
    }

    if (item.subMenu != nullptr)
    {
        g.setColour (active ? creamDim() : dim());
        g.setFont (font (Face::Medium, 12.0f));
        g.drawText (juce::String::fromUTF8 ("\xe2\x96\xb8"), text.removeFromRight (14.0f), juce::Justification::centred, false);
    }

    g.setColour (! active ? dim() : highlighted ? goldHi() : item.colour != juce::Colour() ? item.colour : cream());
    g.setFont (getPopupMenuFont());
    g.drawFittedText (item.text, text.toNearestInt(), juce::Justification::centredLeft, 1);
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
    if (skin == Skin::Fader)
    {
        // `box` is the slot's length; the slot itself is a fifth as wide, with the room of a cap on each side, and the name under it.
        const float length = box.getHeight(), capW = juce::jmax (10.0f, length * 0.12f);
        const auto slot = juce::Rectangle<float> (capW, length).withCentre (box.getCentre());
        const auto area = slot.expanded (capW * 0.8f, capW * 0.6f).withBottom (slot.getBottom() + capW * 0.6f + 34.0f);
        setBounds (area.toNearestInt());
        boxInside = slot.translated (-(float) getX(), -(float) getY());
        return;
    }

    const float m = juce::jmax (24.0f, box.getWidth() * 0.22f);
    const float below = (showLabel ? 24.0f : 0.0f) + (showValue ? 36.0f : 0.0f) + 8.0f;
    const auto bounds = juce::Rectangle<float> (box.getX() - m - 20.0f, box.getY() - m, box.getWidth() + 2.0f * m + 40.0f, box.getHeight() + 2.0f * m + below);
    setBounds (bounds.toNearestInt());
    boxInside = box.translated (-(float) getX(), -(float) getY());
}

bool Knob::hitTest (int x, int y)
{
    if (skin == Skin::Fader)
        return boxInside.expanded (boxInside.getWidth() * 0.7f, boxInside.getWidth() * 0.6f).withBottom (boxInside.getBottom() + boxInside.getWidth() * 0.6f + 30.0f).contains ((float) x, (float) y);

    const auto area = boxInside.expanded (6.0f).withBottom (boxInside.getBottom() + (showLabel ? 18.0f : 0.0f) + (showValue ? 26.0f : 0.0f));
    return area.contains ((float) x, (float) y);
}

void Knob::paint (juce::Graphics& g)
{
    const float d = boxInside.getWidth();
    const auto c = boxInside.getCentre();
    const double v = juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()));
    const float a0 = -juce::MathConstants<float>::pi * 0.75f, a1 = juce::MathConstants<float>::pi * 0.75f;
    const float angle = a0 + (a1 - a0) * (float) v;
    const bool pedal = skin == Skin::Pedal || skin == Skin::PedalYellow;

    if (skin == Skin::Fader)
    {
        // The cap sliding in the pedal's slot: a shadow, a brushed-metal body with a lighter top edge, a dark ridge each side of a white line across the middle.
        const float capW = boxInside.getWidth() * 1.5f, capH = capW * 0.62f;
        const float travelTop = boxInside.getY() + capH * 0.5f + 1.0f, travelBottom = boxInside.getBottom() - capH * 0.5f - 1.0f;
        const float cy = travelBottom - (float) v * (travelBottom - travelTop), cx = boxInside.getCentreX();
        const auto cap = juce::Rectangle<float> (capW, capH).withCentre ({ cx, cy });

        for (int i = 5; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.fillRoundedRectangle (cap.expanded ((float) i * 0.8f).translated (capW * 0.06f, capH * 0.22f), 3.0f + (float) i);
        }

        g.setGradientFill (juce::ColourGradient (faderCap.brighter (0.35f), cap.getX(), cap.getY(), faderCap.darker (0.45f), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.drawHorizontalLine ((int) cap.getY() + 1, cap.getX() + 3.0f, cap.getRight() - 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (cap, 3.0f, 0.9f);

        for (float dy : { -0.26f, 0.26f })
        {
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.drawHorizontalLine ((int) (cy + dy * capH), cap.getX() + 3.0f, cap.getRight() - 3.0f);
        }

        g.setColour (juce::Colours::white);
        g.fillRect (juce::Rectangle<float> (capW - 6.0f, juce::jmax (2.0f, capH * 0.09f)).withCentre ({ cx, cy }));

        const float by = boxInside.getBottom() + capH * 0.5f + 6.0f;

        if (isMouseOverOrDragging() || ! showLabel)
            drawReadout (g, juce::Rectangle<float> (juce::jmax (52.0f, capW + 16.0f), 19.0f).withCentre ({ cx, by + 10.0f }), getTextFromValue (getValue()), 12.0f, Skin::Gold);
        else
        {
            g.setColour (hasLabelColour ? labelColour : juce::Colours::white);
            g.setFont (font (Face::Bold, 11.5f * labelScale, 0.06f));
            g.drawText (labelText, juce::Rectangle<float> (cx - 26.0f, by, 52.0f, 17.0f * labelScale), juce::Justification::centred, false);
        }

        return;
    }

    if (skin == Skin::Amp || skin == Skin::Nam)
    {
        // The rendered amp knob (its skirt is 58 of the picture's 76 units); the pointer is drawn here, so it turns with the value.
        const float k = d * 76.0f / 58.0f;
        drawArt (g, skin == Skin::Nam ? "nam_knob" : "amp_knob", boxInside.withSizeKeepingCentre (k, k));
        const auto ta = juce::AffineTransform::rotation (angle).translated (c.x, c.y);
        juce::Path pointer;
        pointer.addRoundedRectangle (-1.9f * d / 58.0f, -d * 0.335f, 3.8f * d / 58.0f, d * 0.24f, 1.6f);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillPath (pointer, ta.translated (0.0f, 0.8f));
        g.setColour (juce::Colour (0xff0d0b09));
        g.fillPath (pointer, ta);

        // The value, while the mouse is over the knob or turning it (the amp has no value boxes), or all the time where the knob asks for it.
        if (isMouseOverOrDragging() || alwaysValue)
            drawReadout (g, juce::Rectangle<float> (60.0f, 20.0f).withCentre ({ c.x, c.y + d * 0.5f + 8.0f }), getTextFromValue (getValue()), 13.0f, Skin::Gold);

        return;
    }

    if (skin == Skin::Sprite)
    {
        // A pedal's rendered knob (its skirt is 58 of the picture's 76 units); the pointer turns with the value; the name sits under it and gives way to the value while it is used.
        const float k = d * 76.0f / 58.0f;
        drawArt (g, spriteArt, boxInside.withSizeKeepingCentre (k, k));
        const auto ta = juce::AffineTransform::rotation (angle).translated (c.x, c.y);
        juce::Path pointer;

        if (pointerKind == 1)
            pointer.addEllipse (-d * 0.05f, -d * 0.40f, d * 0.10f, d * 0.10f);
        else if (pointerKind == 2)
        {
            pointer.startNewSubPath (0.0f, -d * 0.60f);
            pointer.lineTo (d * 0.17f, -d * 0.05f);
            pointer.lineTo (-d * 0.17f, -d * 0.05f);
            pointer.closeSubPath();
            pointer = pointer.createPathWithRoundedCorners (d * 0.05f);
        }
        else
            pointer.addRoundedRectangle (-1.8f * d / 58.0f, -d * 0.40f, 3.6f * d / 58.0f, d * 0.26f, 1.5f);

        g.setColour (juce::Colours::black.withAlpha (pointerKind == 2 ? 0.45f : 0.22f));
        g.fillPath (pointer, ta.translated (0.0f, pointerKind == 2 ? 1.6f : 0.8f));
        g.setColour (pointerInk);
        g.fillPath (pointer, ta);

        const float by = boxInside.getBottom() + juce::jmax (4.0f, d * 0.12f);

        if (isMouseOverOrDragging() || ! showLabel)
            drawReadout (g, juce::Rectangle<float> (juce::jmax (52.0f, d + 8.0f), 20.0f).withCentre ({ c.x, by + 11.0f }), getTextFromValue (getValue()), 13.0f, Skin::Gold);
        else
        {
            g.setColour (hasLabelColour ? labelColour : juce::Colours::white);
            g.setFont (font (Face::Bold, 11.5f * labelScale, 0.1f));
            g.drawText (labelText.toUpperCase(), juce::Rectangle<float> (boxInside.getX() - 30.0f, by, d + 60.0f, 17.0f * labelScale), juce::Justification::centred, false);
        }

        return;
    }

    drawArt (g, pedal ? "knob_pedal" : "knob_body", boxInside.withSizeKeepingCentre (d, d));

    // The ring: a faint track, and the value on top of it. Dark on gold, cream on black, white on a coloured pedal, red on the yellow one.
    const auto arcColour = skin == Skin::Gold ? panelInk() : skin == Skin::Black ? juce::Colour (0xfff6ecd0)
                         : skin == Skin::Pedal ? juce::Colours::white : enamelRed();
    const float r = d * 0.46f, stroke = juce::jmax (2.5f, d * 0.034f);
    juce::Path trackArc, valueArc;
    trackArc.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
    g.setColour (arcColour.withAlpha (skin == Skin::Pedal ? 0.25f : 0.22f));
    g.strokePath (trackArc, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (v > 0.002)
    {
        valueArc.addCentredArc (c.x, c.y, r, r, 0.0f, a0, angle, true);
        g.setColour (arcColour);
        g.strokePath (valueArc, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const auto t = juce::AffineTransform::rotation (angle).translated (c.x, c.y);

    if (pedal)
    {
        // A white index dot near the rim of the silver cap.
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (juce::Rectangle<float> (7.4f, 7.4f).withCentre (juce::Point<float> (0.0f, -d * 0.262f).transformedBy (t)));
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (juce::Point<float> (0.0f, -d * 0.262f).transformedBy (t)));
    }
    else
    {
        // A cream line from just outside the cap's gold ring in towards the middle.
        const float w = 3.4f, top = d * 0.335f, len = d * 0.215f;
        juce::Path pointer;
        pointer.addRoundedRectangle (-w * 0.5f, -top, w, len, 1.7f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillPath (pointer, t.translated (0.0f, 1.2f));
        g.setColour (juce::Colour (0xfff6ecd0));
        g.fillPath (pointer, t);
    }

    const bool sm = ! xl && d <= 100.0f;
    const float labelH = xl ? 18.0f : sm ? 15.5f : 17.0f, labelPx = xl ? 14.0f : sm ? 11.5f : 12.5f;
    const float valueDy = xl ? 22.0f : sm ? 19.5f : 21.0f, valueH = xl ? 31.0f : sm ? 20.0f : 22.0f;
    const float valueW = xl ? 84.0f : sm ? 50.0f : 58.0f, valuePx = xl ? 21.0f : sm ? 13.5f : 15.0f;
    float y = boxInside.getBottom() + 2.0f + labelDrop;

    if (showLabel)
    {
        const auto ink = hasLabelColour ? labelColour : skin == Skin::Gold ? panelInk() : skin == Skin::Black ? cream()
                       : skin == Skin::Pedal ? juce::Colours::white : enamelRed();
        g.setColour (ink);
        const bool plain = skin == Skin::Black;   // on black the names are in sentence case, on gold and on pedals in capitals
        g.setFont (plain ? font (Face::SemiBold, labelPx + 1.5f, 0.02f) : font (Face::Bold, labelPx, 0.1f));
        g.drawText (plain ? labelText : labelText.toUpperCase(), juce::Rectangle<float> (boxInside.getX() - 30.0f, y, d + 60.0f, labelH), juce::Justification::centred, false);
    }

    if (showValue)
    {
        const auto text = getTextFromValue (getValue());
        const float w = juce::jmax (valueW, textWidth (font (Face::Bold, valuePx), text) + (xl ? 28.0f : 20.0f));
        const float vy = showLabel ? y + valueDy : y + 2.0f;
        drawReadout (g, juce::Rectangle<float> (w, valueH).withCentre ({ c.x, vy + valueH * 0.5f }), text, valuePx, skin);
    }
}
}
