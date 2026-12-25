#include "ChainStrip.h"

namespace ui
{
ChainStrip::ChainStrip (AmpProcessor& p)
    : processor (p)
{
    processor.chainBroadcaster.addChangeListener (this);
    startTimer (120);
}

ChainStrip::~ChainStrip()
{
    stopTimer();
    processor.chainBroadcaster.removeChangeListener (this);
}

void ChainStrip::layoutItems()
{
    items.clear();
    items.push_back ({ inputItem, {} });

    for (int b : processor.getChainOrder())
        if (blocks::info (b).ready)
            items.push_back ({ b, {} });

    items.push_back ({ outputItem, {} });

    const int count = (int) items.size();
    const int gap = juce::jmax (10, getWidth() / 60);
    const int pad = 8;
    const int width = juce::jmin (getWidth() / 7, (getWidth() - 2 * pad - gap * (count - 1)) / count);
    int x = pad + juce::jmax (0, (getWidth() - 2 * pad - (width * count + gap * (count - 1))) / 2);

    for (auto& item : items)
    {
        item.bounds = { x, pad, width, getHeight() - 2 * pad };
        x += width + gap;
    }
}

bool ChainStrip::isOn (int block) const
{
    const char* id = blocks::info (block).onId;
    return id == nullptr || processor.apvts.getRawParameterValue (id)->load() > 0.5f;
}

juce::String ChainStrip::subLabel (int block) const
{
    if (block == inputItem)  return "mono";
    if (block == outputItem) return "stereo";
    if (block == blocks::Amp)
        return processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? "ch 2" : "ch 1";

    return isOn (block) ? "on" : "off";
}

juce::Rectangle<int> ChainStrip::lightOf (const Item& item) const
{
    const int size = juce::jmax (12, item.bounds.getHeight() / 5);
    return juce::Rectangle<int> (item.bounds.getRight() - size - 4, item.bounds.getY() + 4, size, size).expanded (3);
}

int ChainStrip::itemAt (juce::Point<int> point) const
{
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].bounds.contains (point))
            return (int) i;

    return -1;
}

void ChainStrip::timerCallback()
{
    // Repaint when something the strip shows has changed (a switch, the channel, the order).
    juce::String signature;

    for (const auto& item : items)
        signature << item.block << (item.block >= 0 ? subLabel (item.block) : juce::String());

    if (signature != lastSignature)
    {
        lastSignature = signature;
        repaint();
    }
}

int ChainStrip::dropTarget (int& beforeBlock) const
{
    // Among the blocks other than the dragged one, count how many are left of the pointer.
    std::vector<const Item*> others;

    for (const auto& item : items)
        if (item.block >= 0 && item.block != pressed)
            others.push_back (&item);

    int slot = 0;

    while (slot < (int) others.size() && others[(size_t) slot]->bounds.getCentreX() < dragPoint.x)
        ++slot;

    beforeBlock = slot < (int) others.size() ? others[(size_t) slot]->block : -1;
    return slot;
}

void ChainStrip::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0f1114));
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (edgeColour());
    g.drawRoundedRectangle (area.reduced (0.5f), 8.0f, 1.0f);

    // Wires with arrow heads.
    for (size_t i = 0; i + 1 < items.size(); ++i)
    {
        const float y = (float) items[i].bounds.getCentreY();
        const float x0 = (float) items[i].bounds.getRight() + 1.0f, x1 = (float) items[i + 1].bounds.getX() - 1.0f;
        g.setColour (edgeColour());
        g.drawLine (x0, y, x1, y, 2.0f);
        juce::Path arrow;
        arrow.addTriangle (x1, y, x1 - 5.0f, y - 4.0f, x1 - 5.0f, y + 4.0f);
        g.fillPath (arrow);
    }

    int beforeBlock = -1;
    const int slot = dragging ? dropTarget (beforeBlock) : -1;

    for (const auto& item : items)
    {
        const auto r = item.bounds.toFloat();
        const bool isBlock = item.block >= 0;
        const bool on = ! isBlock || isOn (item.block);
        const auto accent = isBlock ? accentFor (item.block) : juce::Colour (0xff666b74);
        const bool beingDragged = dragging && item.block == pressed;

        g.setColour (panel2Colour().withAlpha (beingDragged ? 0.4f : 1.0f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (accent.withAlpha (on ? 1.0f : 0.35f));
        g.fillRoundedRectangle (r.getX() + 4.0f, r.getBottom() - 4.0f, r.getWidth() - 8.0f, 3.0f, 1.5f);

        if (isBlock && item.block == selected)
        {
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (r.expanded (1.0f), 7.0f, 2.0f);
        }
        else
        {
            g.setColour (edgeColour());
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        }

        const float textAlpha = on ? 1.0f : 0.45f;
        const juce::String name = isBlock ? juce::String (blocks::info (item.block).shortName) : (item.block == inputItem ? "In" : "Out");
        auto text = item.bounds.reduced (3, 0);
        g.setColour (textColour().withAlpha (textAlpha));
        {
            // Shrink the name to fit the block, so "Reverb" never loses letters.
            auto nameFont = font (r.getHeight() * 0.27f, true);
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (nameFont, name.toUpperCase(), 0.0f, 0.0f);
            const float wide = glyphs.getBoundingBox (0, -1, true).getWidth();

            if (wide > (float) text.getWidth() - 4.0f)
                nameFont = font (nameFont.getHeight() * ((float) text.getWidth() - 4.0f) / wide, true);

            g.setFont (nameFont);
            g.drawText (name.toUpperCase(), text.withTrimmedBottom ((int) (r.getHeight() * 0.2f)), juce::Justification::centred, false);
        }
        g.setColour (mutedColour().withAlpha (textAlpha));
        g.setFont (font (r.getHeight() * 0.18f));
        g.drawText (subLabel (item.block), text.withTrimmedTop ((int) (r.getHeight() * 0.58f)).withTrimmedBottom (5), juce::Justification::centred);

        // The light: click to switch the block on or off. The amp has none.
        if (isBlock && blocks::info (item.block).onId != nullptr)
        {
            const auto light = lightOf (item).reduced (3).toFloat();
            g.setColour (on ? accent : juce::Colour (0xff3a2b12));
            g.fillEllipse (light);
            g.setColour (on ? accent.brighter (0.3f) : juce::Colour (0xff6b5420));
            g.drawEllipse (light, 1.0f);
        }

        // A grip on blocks that can be moved.
        if (isBlock && blocks::info (item.block).movable)
        {
            g.setColour (mutedColour().withAlpha (0.7f));
            const float gx = r.getX() + 6.0f, gy = r.getY() + 6.0f;
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 2; ++col)
                    g.fillEllipse (gx + (float) col * 4.0f, gy + (float) row * 4.0f, 2.0f, 2.0f);
        }
    }

    if (dragging)
    {
        // Where the block will land, and the block itself following the pointer.
        std::vector<const Item*> others;

        for (const auto& item : items)
            if (item.block >= 0 && item.block != pressed)
                others.push_back (&item);

        float markerX;
        if (slot < (int) others.size())       markerX = (float) others[(size_t) slot]->bounds.getX() - 5.0f;
        else if (! others.empty())            markerX = (float) others.back()->bounds.getRight() + 5.0f;
        else                                  markerX = (float) getWidth() / 2.0f;

        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (markerX - 1.5f, 6.0f, 3.0f, (float) getHeight() - 12.0f, 1.5f);

        for (const auto& item : items)
            if (item.block == pressed)
            {
                auto ghost = item.bounds.toFloat().withCentre (juce::Point<float> ((float) dragPoint.x, (float) item.bounds.getCentreY()));
                g.setColour (accentFor (pressed).withAlpha (0.85f));
                g.fillRoundedRectangle (ghost, 6.0f);
                g.setColour (juce::Colour (0xff16130a));
                g.setFont (font (ghost.getHeight() * 0.27f, true));
                g.drawText (juce::String (blocks::info (pressed).shortName).toUpperCase(), ghost.toNearestInt(), juce::Justification::centred);
            }
    }
}

void ChainStrip::toggle (int block)
{
    if (auto* parameter = processor.apvts.getParameter (blocks::info (block).onId))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->getValue() > 0.5f ? 0.0f : 1.0f);
        parameter->endChangeGesture();
    }
}

void ChainStrip::mouseDown (const juce::MouseEvent& event)
{
    const int index = itemAt (event.getPosition());
    pressed = -3;
    dragging = false;

    if (index < 0 || items[(size_t) index].block < 0)
        return;

    const auto& item = items[(size_t) index];

    if (blocks::info (item.block).onId != nullptr && lightOf (item).contains (event.getPosition()))
    {
        toggle (item.block);
        return;
    }

    pressed = item.block;
    downPoint = event.getPosition();
    selected = item.block;

    if (onSelect != nullptr)
        onSelect (item.block);

    repaint();
}

void ChainStrip::mouseDrag (const juce::MouseEvent& event)
{
    if (pressed < 0 || ! blocks::info (pressed).movable)
        return;

    dragPoint = event.getPosition();

    if (! dragging && downPoint.getDistanceFrom (dragPoint) > 8)
    {
        dragging = true;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }

    if (dragging)
        repaint();
}

void ChainStrip::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
    {
        int beforeBlock = -1;
        dropTarget (beforeBlock);
        const auto order = processor.getChainOrder();
        const auto next = blocks::moved (order, pressed, beforeBlock);

        if (next != order)
            processor.setChainOrder (next);
    }

    dragging = false;
    pressed = -3;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}
}
