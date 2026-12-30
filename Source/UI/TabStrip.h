/*
    TabStrip.h -- the five section tabs across the top: Pre-Effects, Amp, Cab, EQ, Post-Effects. One section fills the screen at a time.
    Each tab is a small line drawing of the gear (drawn here, no pictures) with its name underneath; the current one is lit.
*/
#pragma once

#include "Foundry.h"

#include <functional>

namespace ui
{
class TabStrip : public juce::Component
{
public:
    static constexpr int count = 5;
    std::function<void (int)> onChange;

    int getCurrent() const { return current; }

    void setCurrent (int tab)
    {
        if (tab == current)
            return;

        current = tab;
        repaint();
    }

    juce::Rectangle<int> tabBounds (int i) const
    {
        const int w = 128, total = w * count;
        return { (getWidth() - total) / 2 + i * w, 2, w, getHeight() - 4 };
    }

    void paint (juce::Graphics& g) override
    {
        static const char* names[count] = { "Pre-Effects", "Amp", "Cab", "EQ", "Post-Effects" };

        for (int i = 0; i < count; ++i)
        {
            const auto r = tabBounds (i).toFloat();
            const bool on = i == current, hot = i == hovered;

            if (on || hot)
            {
                g.setColour (juce::Colour (on ? 0xff2a2a2d : 0xff1f1f21));
                g.fillRoundedRectangle (r.reduced (6.0f, 0.0f), 12.0f);
            }

            const auto ink = on ? juce::Colours::white : hot ? fd::cream() : fd::creamDim();
            drawIcon (g, i, juce::Rectangle<float> (34.0f, 34.0f).withCentre ({ r.getCentreX(), r.getY() + 25.0f }), ink);

            g.setColour (on ? fd::goldHi() : ink);
            g.setFont (fd::font (fd::Face::SemiBold, 12.5f, 0.04f));
            g.drawText (names[i], juce::Rectangle<float> (r.getX(), r.getY() + 44.0f, r.getWidth(), 16.0f), juce::Justification::centred, false);

            if (on)
            {
                g.setColour (fd::gold());
                g.fillEllipse (r.getCentreX() - 2.0f, r.getBottom() - 4.0f, 4.0f, 4.0f);
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHovered (hit (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { setHovered (-1); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = hit (e.getPosition());

        if (i >= 0 && i != current)
        {
            current = i;
            repaint();

            if (onChange)
                onChange (i);
        }
    }

private:
    int hit (juce::Point<int> p) const
    {
        for (int i = 0; i < count; ++i)
            if (tabBounds (i).contains (p))
                return i;

        return -1;
    }

    void setHovered (int i)
    {
        if (i != hovered)
        {
            hovered = i;
            setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    static void drawIcon (juce::Graphics& g, int which, juce::Rectangle<float> b, juce::Colour ink)
    {
        const auto at = [&] (float x, float y) { return juce::Point<float> (b.getX() + x * b.getWidth() / 36.0f, b.getY() + y * b.getHeight() / 36.0f); };
        const auto box = [&] (float x, float y, float w, float h) { return juce::Rectangle<float> (at (x, y), at (x + w, y + h)); };
        const juce::PathStrokeType stroke (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path p;
        g.setColour (ink);

        switch (which)
        {
            case 0:   // a stomp box
                p.addRoundedRectangle (box (9.0f, 3.0f, 18.0f, 30.0f), 4.0f);
                g.strokePath (p, stroke);
                g.drawEllipse (box (14.5f, 8.0f, 7.0f, 7.0f), 2.0f);
                g.fillEllipse (box (15.5f, 23.0f, 5.0f, 5.0f));
                break;

            case 1:   // an amp head
                p.addRoundedRectangle (box (2.0f, 10.0f, 32.0f, 16.0f), 3.0f);
                g.strokePath (p, stroke);
                for (float x : { 9.0f, 18.0f, 27.0f })
                    g.fillEllipse (box (x - 2.0f, 16.0f, 4.0f, 4.0f));
                break;

            case 2:   // a speaker
                g.drawEllipse (box (3.0f, 3.0f, 30.0f, 30.0f), 2.0f);
                g.drawEllipse (box (12.0f, 12.0f, 12.0f, 12.0f), 2.0f);
                break;

            case 3:   // faders
                for (int i = 0; i < 3; ++i)
                {
                    const float x = 8.0f + (float) i * 10.0f, y = i == 1 ? 11.0f : i == 0 ? 21.0f : 16.0f;
                    g.drawLine (at (x, 3.0f).x, at (x, 3.0f).y, at (x, 33.0f).x, at (x, 33.0f).y, 2.0f);
                    g.setColour (juce::Colour (0xff2a2a2d));
                    g.fillEllipse (box (x - 4.0f, y - 4.0f, 8.0f, 8.0f));
                    g.setColour (ink);
                    g.drawEllipse (box (x - 4.0f, y - 4.0f, 8.0f, 8.0f), 2.0f);
                }
                break;

            default:  // an hourglass
                p.addRoundedRectangle (box (8.0f, 2.0f, 20.0f, 32.0f), 4.0f);
                g.strokePath (p, stroke);
                juce::Path glass;
                glass.startNewSubPath (at (13.0f, 9.0f));
                glass.lineTo (at (23.0f, 9.0f));
                glass.lineTo (at (13.0f, 27.0f));
                glass.lineTo (at (23.0f, 27.0f));
                glass.closeSubPath();
                g.strokePath (glass, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                break;
        }
    }

    int current = 1, hovered = -1;
};
}
