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
    float kx[4], ky[4], kd[4];
    float footX, footY, footSize;
    int footArt;
    float lampX, lampY, lampR;
    juce::uint32 led;
    float disp[4];
    float selX, selY;
    float foot2X, foot2Y, foot2Size;
    juce::uint32 led2;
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
        case blocks::Boost:  return { 0, 2, 1 };
        case blocks::Reverb: return { 0, 1, 3, 4 };
        case blocks::Delay:  return { 0, 1, 2, 3 };
        default:             return { 0, 1, 2 };
    }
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
