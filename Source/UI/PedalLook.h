/*
    PedalLook.h -- how each pedal looks and where its parts sit (from tools/pedal_art), shared by the board and the large pedal pages.
*/
#pragma once

#include "../Blocks.h"
#include "Foundry.h"

#include <vector>

namespace ui
{
namespace pedallook
{
/** How one pedal looks and is laid out on the board, in its own design pixels (the card is this size times a scale). From tools/pedal_art. */
struct PedalSpec
{
    int block;
    const char* art;
    float w, h;
    int font;
    float nameSize, nameSpacing;
    bool caps;
    float nameX, nameY;
    juce::uint32 nameInk;
    int knobArt, pointer;
    juce::uint32 pointerInk, labelInk;
    float reserved;
    int nKnobs;
    float kx[10], ky[10], kd[10];
    float footX, footY, footSize;
    int footArt;
    float lampX, lampY, lampR;
    juce::uint32 led;
    float disp[4];
    float selX, selY;
    float foot2X, foot2Y, foot2Size;
    juce::uint32 led2;
    float bandY;              // a printed section label across the face (the Reverb's SHIMMER row), or -1
    const char* bandText;
    float moreX, moreY;       // the small MORE button that opens the large page, or -1 on a pedal that shows everything
    const char* sub;          // the small second line under the name (OVERDRIVE), or ""
    float subX, subY, subSize;
};

inline const PedalSpec pedalSpecs[] =
{
#include "PedalSpecs.inc"
};

inline const PedalSpec* specFor (int block)
{
    for (const auto& s : pedalSpecs)
        if (s.block == block)
            return &s;

    return nullptr;
}

inline fd::Face faceFor (int font)
{
    switch (font)
    {
        case 0:  return fd::Face::Medium;
        case 1:  return fd::Face::SemiBold;
        case 2:  return fd::Face::Bold;
        case 3:  return fd::Face::Display;
        case 4:  return fd::Face::Fraktur;
        case 5:  return fd::Face::Grenze;
        default: return fd::Face::Script;
    }
}

inline const char* knobSprite (int art)
{
    static const char* names[] = { "pk_rubber", "pk_dome", "pk_ivory", "pk_chrome" };
    return names[juce::jlimit (0, 3, art)];
}

// The knobs a pedal shows on the board (indices into its block's knob list); the rest are on its large page.
inline std::vector<int> shownKnobs (int b)
{
    switch (b)
    {
        case blocks::Comp:   return { 0, 1 };
        case blocks::Boost:  return { 0, 3, 1, 2 };   // Gain, then Bass, Treble, Level
        case blocks::Reverb: return { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
        case blocks::Delay:  return { 0, 1, 2, 3 };
        case blocks::Mod:    return { 0, 1, 3, 2 };         // the phaser: Rate, Depth, Feedback, Mix
        case blocks::Flanger: return { 0, 1, 3, 4, 2 };   // Rate, Depth, Manual, Feedback, Mix
        case blocks::Chorus: return { 0, 1, 5, 2 };       // Rate, Depth, Tone, Mix (Width and Low cut are on the page)
        case blocks::Lemon:  return { 0, 1 };
        case blocks::Octave: return { 0, 1, 2, 3 };
        case blocks::Harmonizer: return { 0, 1, 2, 3, 4 };
        case blocks::Contour: return { 0, 1, 2, 3, 4, 5, 6, 7 };
        case blocks::Wah:    return { 0, 1, 2, 3 };
        case blocks::Sustain: return { 0, 1, 2, 3 };
        default:             return { 0, 1, 2 };
    }
}


/** The name printed under a knob on the face: the Reverb's shimmer row says what each does inside the SHIMMER band. */
/** The shadow a stomp cap casts on the pedal below and to the right of it (the key light is top left), so it stands up off the face. */
inline void paintCapShadow (juce::Graphics& g, juce::Point<float> centre, float radius)
{
    for (int i = 6; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.07f));
        const float grow = (float) i * radius * 0.05f;
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f + grow, radius * 2.0f + grow).withCentre (centre + juce::Point<float> (radius * 0.16f, radius * 0.26f)));
    }

    g.setColour (juce::Colours::white);   // the art that follows is drawn with the current colour's opacity
}

inline const char* faceLabel (int b, int index, const char* label)
{
    if (b == blocks::Reverb)
    {
        static const char* shimmer[] = { "Amt", "Delay", "Swell", "Tone", "Low" };

        if (index >= 4 && index <= 8)
            return shimmer[index - 4];
    }

    if (b == blocks::Trem && index == 2 && juce::String (label).equalsIgnoreCase ("Shape"))
        return "Wave";   // three knobs close together: the short word fits

    if (b == blocks::Gnaw && index == 0)
        return "Dist";   // the long word runs past the knob's edge

    if (b == blocks::Gate && index == 0)
        return "Thresh";   // the side knob has less room than the long word

    if (b == blocks::Boost && index == 1)
        return "Treb";   // three small knobs side by side: the short word fits

    return label;
}

/** The small second line under a pedal's name, drawn live so it stays sharp. (ox, oy) is the pedal's top left, sc its scale. */
inline void paintSub (juce::Graphics& g, const PedalSpec* spec, float ox, float oy, float sc, juce::Colour ink)
{
    if (spec->sub == nullptr || spec->sub[0] == 0)
        return;

    g.setColour (ink);
    g.setFont (fd::font (fd::Face::Bold, juce::jmax (7.0f, spec->subSize * sc), 0.2f));
    g.drawText (spec->sub, juce::Rectangle<float> (ox + (spec->subX - 90.0f) * sc, oy + (spec->subY - 8.0f) * sc, 180.0f * sc, 16.0f * sc), juce::Justification::centred, false);
}

/** A printed section label across a pedal's face: a hairline, the word, a hairline (the Reverb's SHIMMER row). (ox, oy) is the pedal's top left, sc its scale. */
inline void paintBand (juce::Graphics& g, const PedalSpec* spec, float ox, float oy, float sc, juce::Colour ink)
{
    const juce::String text (spec->bandText);
    const auto font = fd::font (fd::Face::Bold, juce::jmax (8.0f, 11.5f * sc), 0.32f);
    const float tw = fd::textWidth (font, text) + 4.0f, cx = ox + spec->w * 0.5f * sc, y = oy + spec->bandY * sc;
    g.setColour (ink.withAlpha (0.55f));
    g.drawHorizontalLine (juce::roundToInt (y), ox + 26.0f * sc, cx - tw * 0.5f - 10.0f * sc);
    g.drawHorizontalLine (juce::roundToInt (y), cx + tw * 0.5f + 10.0f * sc, ox + (spec->w - 26.0f) * sc);
    g.setColour (ink);
    g.setFont (font);
    g.drawText (text, juce::Rectangle<float> (tw + 8.0f, 16.0f * sc).withCentre ({ cx, y }), juce::Justification::centred, false);
}

/** One pedal lamp: a lit jewel with a glow, or a dark one. */
inline void paintLamp (juce::Graphics& g, juce::Point<float> at, float radius, juce::Colour led, bool lit)
{
    if (lit)
    {
        g.setGradientFill (juce::ColourGradient (led.withAlpha (0.5f), at.x, at.y, led.withAlpha (0.0f), at.x + radius * 3.2f, at.y, true));
        g.fillEllipse (at.x - radius * 3.2f, at.y - radius * 3.2f, radius * 6.4f, radius * 6.4f);
    }

    const auto disc = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (at);
    g.setGradientFill (juce::ColourGradient (lit ? led.brighter (0.8f) : led.darker (2.4f), at.x - radius * 0.4f, at.y - radius * 0.5f,
                                             lit ? led.darker (0.2f) : led.darker (3.4f), at.x + radius, at.y + radius, true));
    g.fillEllipse (disc);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawEllipse (disc, 0.8f);
}
}
}
