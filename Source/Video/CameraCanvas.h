/*
    CameraCanvas.h -- where each camera sits on the recording canvas.

    The canvas is the picture the MP4 shows (16:9). Each camera is a Placement: its top-left corner and its width as fractions
    of the canvas, and the height follows from the camera's own picture shape, so a camera is never stretched. The list is in
    drawing order: the last one is in front. The window draws the preview from the same numbers the recorder composes with,
    so what you arrange is what is saved.
*/
#pragma once

#include <juce_graphics/juce_graphics.h>

#include <vector>

namespace shred
{
struct Placement
{
    int camera = 0;            // the camera's place in the system's camera list
    float x = 0.0f, y = 0.0f;  // top-left, as a fraction of the canvas width and height
    float w = 1.0f;            // width, as a fraction of the canvas width
    bool fit = true;           // true: as large as fits, centred (until the user moves or resizes it)
};

inline juce::Rectangle<float> placementRect (const Placement& p, float aspect, juce::Rectangle<float> canvas)
{
    aspect = juce::jmax (0.1f, aspect);

    if (p.fit)
    {
        const float canvasAspect = canvas.getWidth() / canvas.getHeight();
        const float width = aspect >= canvasAspect ? canvas.getWidth() : canvas.getHeight() * aspect;
        const float height = width / aspect;
        return { canvas.getX() + (canvas.getWidth() - width) * 0.5f, canvas.getY() + (canvas.getHeight() - height) * 0.5f, width, height };
    }

    const float width = p.w * canvas.getWidth();
    return { canvas.getX() + p.x * canvas.getWidth(), canvas.getY() + p.y * canvas.getHeight(), width, width / aspect };
}

/** Keeps a picture's rectangle on the canvas (not smaller than a thumbnail, not bigger than the canvas). */
inline void keepOnCanvas (Placement& p, float aspect, juce::Rectangle<float> canvas)
{
    aspect = juce::jmax (0.1f, aspect);
    const float maxW = juce::jmin (canvas.getWidth(), canvas.getHeight() * aspect);
    const float minW = juce::jmin (maxW, canvas.getWidth() * 0.08f);
    p.w = juce::jlimit (minW / canvas.getWidth(), maxW / canvas.getWidth(), p.w);
    const float hFrac = (p.w * canvas.getWidth() / aspect) / canvas.getHeight();
    p.x = juce::jlimit (0.0f, juce::jmax (0.0f, 1.0f - p.w), p.x);
    p.y = juce::jlimit (0.0f, juce::jmax (0.0f, 1.0f - hFrac), p.y);
}

/** A new second (third...) camera starts as a small picture in the bottom right corner. */
inline Placement cornerPlacement (int camera)
{
    Placement p;
    p.camera = camera;
    p.fit = false;
    p.w = 0.3f;
    p.x = 0.67f;
    p.y = 0.67f;   // 0.3 wide at 16:9 is 0.3 tall, so this leaves a margin of 0.03
    return p;
}

inline juce::String layoutToText (const std::vector<Placement>& list, const juce::StringArray& labels)
{
    juce::StringArray parts;

    for (const auto& p : list)
        if (p.camera >= 0 && p.camera < labels.size())
            parts.add (labels[p.camera] + "~" + juce::String (p.x, 4) + "~" + juce::String (p.y, 4) + "~" + juce::String (p.w, 4) + "~" + (p.fit ? "1" : "0"));

    return parts.joinIntoString (";");
}

inline std::vector<Placement> layoutFromText (const juce::String& text, const juce::StringArray& labels)
{
    std::vector<Placement> out;

    for (const auto& part : juce::StringArray::fromTokens (text, ";", ""))
    {
        const auto f = juce::StringArray::fromTokens (part, "~", "");
        const int index = f.size() == 5 ? labels.indexOf (f[0]) : -1;

        if (index < 0)
            continue;

        bool used = false;

        for (const auto& o : out)
            used = used || o.camera == index;

        if (used)
            continue;

        Placement p;
        p.camera = index;
        p.x = juce::jlimit (0.0f, 1.0f, f[1].getFloatValue());
        p.y = juce::jlimit (0.0f, 1.0f, f[2].getFloatValue());
        p.w = juce::jlimit (0.05f, 1.0f, f[3].getFloatValue());
        p.fit = f[4] == "1";
        out.push_back (p);
    }

    return out;
}
}
