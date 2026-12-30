#include "ChainStrip.h"
#include "Foundry.h"

namespace ui
{
ChainStrip::ChainStrip (AmpProcessor& p)
    : processor (p)
{
    processor.chainBroadcaster.addChangeListener (this);
    startTimerHz (30);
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

    // Two rows: the input and everything up to the amp on top, everything after it and the output beneath. One tile width for both rows
    // (so the columns line up), as wide as fits the longer row, 112 at most; the rows start at the same left edge.
    int ampIndex = 0;

    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].block == blocks::Amp)
            ampIndex = (int) i;

    const int count = (int) items.size(), topCount = ampIndex + 1, bottomCount = count - topCount;
    const int longest = juce::jmax (1, juce::jmax (topCount, bottomCount));
    const float tileW = juce::jmin (tileMax, (((float) getWidth() - 2.0f * margin) - gapMin * (float) (longest - 1)) / (float) longest);
    const float gap = longest > 1 ? juce::jmin (36.0f, (((float) getWidth() - 2.0f * margin) - tileW * (float) longest) / (float) (longest - 1)) : 0.0f;

    for (int i = 0; i < count; ++i)
    {
        auto& item = items[(size_t) i];
        item.row = i < topCount ? 0 : 1;
        const int column = item.row == 0 ? i : i - topCount;
        item.bounds = juce::Rectangle<float> (margin + (tileW + gap) * (float) column, rowTop[item.row], tileW, rowHeight).toNearestInt();
    }
}

// From the right edge of the amp, out a little, down between the rows, back to the left edge, down and into the first block of the bottom row.
juce::Array<juce::Point<float>> ChainStrip::wrapWire() const
{
    juce::Array<juce::Point<float>> points;
    const Item* first = nullptr;
    const Item* last = nullptr;

    for (const auto& item : items)
    {
        if (item.row == 0)
            last = &item;
        else if (first == nullptr)
            first = &item;
    }

    if (first == nullptr || last == nullptr)
        return points;

    const float y0 = (float) last->bounds.getCentreY(), y1 = (float) first->bounds.getCentreY();
    const float mid = (float) last->bounds.getBottom() + 7.0f;
    points.add ({ (float) last->bounds.getRight(), y0 });
    points.add ({ (float) last->bounds.getRight() + 12.0f, y0 });
    points.add ({ (float) last->bounds.getRight() + 12.0f, mid });
    points.add ({ margin - 12.0f, mid });
    points.add ({ margin - 12.0f, y1 });
    points.add ({ (float) first->bounds.getX(), y1 });
    return points;
}

juce::Rectangle<int> ChainStrip::getTileBounds (int block) const
{
    for (const auto& item : items)
        if (item.block == block)
            return item.bounds;

    return {};
}

int ChainStrip::getRowOf (int block) const
{
    for (const auto& item : items)
        if (item.block == block)
            return item.row;

    return -1;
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
    return juce::Rectangle<int> (item.bounds.getRight() - 24, item.bounds.getY() + 2, 22, 22);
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

    lastSignature = signature;
    repaint();   // the wires carry a moving pulse
}

int ChainStrip::dropTarget (int& beforeBlock) const
{
    // The row the pointer is in, then among the blocks other than the dragged one, count how many come before it:
    // every block of an earlier row, and in its own row those left of the pointer.
    const int dragRow = dragPoint.y < getHeight() / 2 ? 0 : 1;
    std::vector<const Item*> others;

    for (const auto& item : items)
        if (item.block >= 0 && item.block != pressed)
            others.push_back (&item);

    int slot = 0;

    while (slot < (int) others.size()
           && (others[(size_t) slot]->row < dragRow || (others[(size_t) slot]->row == dragRow && others[(size_t) slot]->bounds.getCentreX() < dragPoint.x)))
        ++slot;

    beforeBlock = slot < (int) others.size() ? others[(size_t) slot]->block : -1;
    return slot;
}

void ChainStrip::paint (juce::Graphics& g)
{
    fd::drawNineSlice (g, "chain_bg", getLocalBounds().toFloat());

    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto active = [this] (const Item& item) { return item.block < 0 || isOn (item.block); };

    // The row labels.
    g.setColour (fd::gold().withAlpha (0.75f));
    g.setFont (fd::font (fd::Face::Bold, 10.5f, 0.12f));
    g.drawText ("BEFORE THE AMP", juce::Rectangle<float> (margin, rowTop[0] - 15.0f, 200.0f, 13.0f), juce::Justification::centredLeft, false);
    g.drawText ("AFTER THE AMP", juce::Rectangle<float> (margin, rowTop[1] - 15.0f, 200.0f, 13.0f), juce::Justification::centredLeft, false);

    // Wires, with a pulse of ember running along each; every wire starts a little after the one before.
    const auto pulseAlong = [&] (const juce::Array<juce::Point<float>>& line, size_t index, bool on)
    {
        float total = 0.0f;

        for (int k = 0; k + 1 < line.size(); ++k)
            total += line[k].getDistanceFrom (line[k + 1]);

        juce::Path wire;
        wire.startNewSubPath (line[0]);

        for (int k = 1; k < line.size(); ++k)
            wire.lineTo (line[k]);

        g.setColour (juce::Colour (0xff0c0905));
        g.strokePath (wire, juce::PathStrokeType (2.0f));

        if (! on || total < 1.0f)
            return;

        const double phase = std::fmod (now - (double) index * 0.32, 3.2) / 3.2;

        if (phase < 0.0)
            return;

        const float w = juce::jmin (total * 0.4f, 40.0f);
        const float head = (float) phase * (total + w);   // distance along the wire of the pulse's leading end
        float walked = 0.0f;

        for (int k = 0; k + 1 < line.size(); ++k)
        {
            const float length = line[k].getDistanceFrom (line[k + 1]);
            const float from = juce::jmax (head - w, walked), to = juce::jmin (head, walked + length);

            if (to > from)
            {
                const auto direction = (line[k + 1] - line[k]) / length;
                const auto a = line[k] + direction * (from - walked), b = line[k] + direction * (to - walked);
                const float mid = 0.5f * ((from + to) - 2.0f * (head - w)) / w;   // 0 at the tail of the pulse, 1 at the head
                g.setColour (fd::goldHi().withAlpha (juce::jlimit (0.0f, 1.0f, 1.0f - std::abs (2.0f * mid - 1.0f))));
                g.drawLine (a.x, a.y, b.x, b.y, 2.0f);
            }

            walked += length;
        }
    };

    for (size_t i = 0; i + 1 < items.size(); ++i)
    {
        juce::Array<juce::Point<float>> line;

        if (items[i].row == items[i + 1].row)
        {
            const float y = (float) items[i].bounds.getCentreY();
            line.add ({ (float) items[i].bounds.getRight(), y });
            line.add ({ (float) items[i + 1].bounds.getX(), y });
        }
        else
            line = wrapWire();

        if (! line.isEmpty())
            pulseAlong (line, i, active (items[i]) && active (items[i + 1]));
    }

    int beforeBlock = -1;
    const int slot = dragging ? dropTarget (beforeBlock) : -1;

    for (const auto& item : items)
    {
        const bool isBlock = item.block >= 0;
        const bool on = ! isBlock || isOn (item.block);
        const bool sel = isBlock && item.block == selected;
        const bool beingDragged = dragging && item.block == pressed;
        auto r = item.bounds.toFloat();

        g.setOpacity (1.0f);
        {
            juce::Graphics::ScopedSaveState state (g);
            g.beginTransparencyLayer (beingDragged ? 0.35f : (on ? 1.0f : 0.55f));

            if (sel)
                r = r.translated (0.0f, -2.0f);

            fd::drawNineSlice (g, sel ? "tile_selected" : "tile", r);

            const juce::String iconName = ! isBlock ? (item.block == inputItem ? "in" : "out") : juce::String (blocks::info (item.block).key);
            const auto iconColour = sel ? fd::goldHi() : (on ? fd::gold() : juce::Colour (0xff6d6350));
            fd::drawIcon (g, iconName, { r.getCentreX(), r.getY() + 16.0f }, 18.0f, iconColour);

            const juce::String name = isBlock ? juce::String (blocks::info (item.block).shortName) : (item.block == inputItem ? "Input" : "Output");
            g.setColour (sel ? juce::Colour (0xfffff0c8) : fd::cream());
            fd::drawGrenze (g, name, juce::Rectangle<float> (r.getX() + 2.0f, r.getY() + 27.0f, r.getWidth() - 4.0f, 18.0f), 16.0f, juce::Justification::centred);
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::Medium, 11.0f));
            g.drawText (subLabel (item.block), juce::Rectangle<float> (r.getX() + 2.0f, r.getY() + 45.0f, r.getWidth() - 4.0f, 13.0f), juce::Justification::centred, false);

            // The lamp: click to switch the block on or off. The amp and the ends have none to click; theirs just shows.
            const auto lamp = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getRight() - 12.5f, r.getY() + 12.5f });

            if (on)
            {
                g.setColour (fd::lampOn().withAlpha (0.3f));
                g.fillEllipse (lamp.expanded (4.0f));
            }

            g.setColour (on ? fd::lampOn() : juce::Colour (0xff2a2d33));
            g.fillEllipse (lamp);

            // A grip on blocks that can be moved.
            if (isBlock && blocks::info (item.block).movable)
            {
                g.setColour (juce::Colour (0xff555961));

                for (int row = 0; row < 3; ++row)
                    for (int col = 0; col < 2; ++col)
                        g.fillEllipse (r.getX() + 9.0f + (float) col * 4.0f, r.getY() + 9.0f + (float) row * 4.0f, 2.0f, 2.0f);
            }

            g.endTransparencyLayer();
        }
    }

    if (dragging)
    {
        // Where the block will land, and the block itself following the pointer.
        std::vector<const Item*> others;

        for (const auto& item : items)
            if (item.block >= 0 && item.block != pressed)
                others.push_back (&item);

        // The marker stands in the row the block would land in: before the block that would follow it, or after the last one.
        juce::Rectangle<int> beside;
        bool after = false;

        if (slot < (int) others.size())       beside = others[(size_t) slot]->bounds;
        else if (! others.empty())            { beside = others.back()->bounds; after = true; }

        const float markerX = after ? (float) beside.getRight() + 8.0f : (float) beside.getX() - 8.0f;
        const float top = (float) beside.getY() - 4.0f, height = (float) beside.getHeight() + 8.0f;
        g.setColour (fd::goldHi().withAlpha (0.3f));
        g.fillRoundedRectangle (markerX - 4.0f, top, 8.0f, height, 4.0f);
        g.setColour (fd::goldHi());
        g.fillRoundedRectangle (markerX - 1.5f, top + 2.0f, 3.0f, height - 4.0f, 1.5f);

        for (const auto& item : items)
            if (item.block == pressed)
            {
                auto ghost = item.bounds.toFloat().withCentre (dragPoint.toFloat());
                juce::Graphics::ScopedSaveState state (g);
                g.beginTransparencyLayer (0.85f);
                fd::drawNineSlice (g, "tile_selected", ghost);
                g.setColour (juce::Colour (0xffffd6c2));
                fd::drawGrenze (g, blocks::info (pressed).shortName, ghost, 16.0f, juce::Justification::centred);
                g.endTransparencyLayer();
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
