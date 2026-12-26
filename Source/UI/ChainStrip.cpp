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

    // Tiles 98 x 92 on the rail, the first 16 px from its left edge and the last 16 px from its right, the rest even.
    const int count = (int) items.size();
    const float tileW = 98.0f, tileH = 92.0f, margin = 16.0f;
    const float gap = ((float) getWidth() - 2.0f * margin - tileW * (float) count) / (float) juce::jmax (1, count - 1);
    const float y = ((float) getHeight() - tileH) * 0.5f;

    for (int i = 0; i < count; ++i)
        items[(size_t) i].bounds = juce::Rectangle<float> (margin + (tileW + gap) * (float) i, y, tileW, tileH).toNearestInt();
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
    fd::drawArt (g, "chain_bg", getLocalBounds().toFloat());

    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;

    // Wires, with a pulse of ember running along each; every wire starts a little after the one before.
    for (size_t i = 0; i + 1 < items.size(); ++i)
    {
        const float y = (float) items[i].bounds.getCentreY();
        const float x0 = (float) items[i].bounds.getRight(), x1 = (float) items[i + 1].bounds.getX();
        g.setColour (juce::Colour (0xff2a2c31));
        g.fillRect (x0, y - 1.0f, x1 - x0, 2.0f);

        const auto active = [this] (const Item& item) { return item.block < 0 || isOn (item.block); };

        if (active (items[i]) && active (items[i + 1]))
        {
            const double phase = std::fmod (now - (double) i * 0.32, 3.2) / 3.2;

            if (phase >= 0.0)
            {
                const float w = (x1 - x0) * 0.4f, px = x0 - w + (float) phase * ((x1 - x0) + w);
                g.saveState();
                g.reduceClipRegion (juce::Rectangle<float> (x0, y - 6.0f, x1 - x0, 12.0f).toNearestInt());
                juce::ColourGradient pulse (fd::ember().withAlpha (0.0f), px, y, fd::ember().withAlpha (0.0f), px + w, y, false);
                pulse.addColour (0.5, fd::ember());
                g.setGradientFill (pulse);
                g.fillRect (juce::Rectangle<float> (px, y - 1.0f, w, 2.0f));
                g.restoreState();
            }
        }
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
        const auto accent = isBlock ? accentFor (item.block) : juce::Colour (0xff666b74);

        g.setOpacity (1.0f);
        {
            juce::Graphics::ScopedSaveState state (g);
            g.beginTransparencyLayer (beingDragged ? 0.35f : (on ? 1.0f : 0.55f));

            if (sel)
                r = r.translated (0.0f, -3.0f);

            fd::drawArt (g, sel ? "tile_selected" : "tile", r);

            const juce::String iconName = ! isBlock ? (item.block == inputItem ? "in" : "out") : juce::String (blocks::info (item.block).key);
            const auto iconColour = sel ? fd::ember() : (on ? juce::Colour (0xffc9ccd2) : juce::Colour (0xff6d7078));
            fd::drawIcon (g, iconName, { r.getCentreX(), r.getY() + 22.0f }, 21.0f, iconColour);

            const juce::String name = isBlock ? juce::String (blocks::info (item.block).shortName) : (item.block == inputItem ? "Input" : "Output");
            g.setColour (sel ? juce::Colour (0xffffd6c2) : fd::ink());
            g.setFont (fd::font (fd::Face::SemiBold, 15.0f));
            g.drawText (name, juce::Rectangle<float> (r.getX() + 2.0f, r.getY() + 42.0f, r.getWidth() - 4.0f, 18.0f), juce::Justification::centred, false);
            g.setColour (juce::Colour (0xff7e818a));
            g.setFont (fd::font (fd::Face::Medium, 11.5f));
            g.drawText (subLabel (item.block), juce::Rectangle<float> (r.getX() + 2.0f, r.getY() + 61.0f, r.getWidth() - 4.0f, 14.0f), juce::Justification::centred, false);

            // The lamp: click to switch the block on or off. The amp and the ends have none to click; theirs just shows.
            const auto lamp = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ r.getRight() - 12.5f, r.getY() + 12.5f });

            if (on)
            {
                g.setColour (accent.withAlpha (0.3f));
                g.fillEllipse (lamp.expanded (4.0f));
            }

            g.setColour (on ? accent : juce::Colour (0xff2a2d33));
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

        float markerX;
        if (slot < (int) others.size())       markerX = (float) others[(size_t) slot]->bounds.getX() - 7.0f;
        else if (! others.empty())            markerX = (float) others.back()->bounds.getRight() + 7.0f;
        else                                  markerX = (float) getWidth() / 2.0f;

        g.setColour (fd::ember().withAlpha (0.3f));
        g.fillRoundedRectangle (markerX - 4.0f, 10.0f, 8.0f, (float) getHeight() - 20.0f, 4.0f);
        g.setColour (fd::ember());
        g.fillRoundedRectangle (markerX - 1.5f, 12.0f, 3.0f, (float) getHeight() - 24.0f, 1.5f);

        for (const auto& item : items)
            if (item.block == pressed)
            {
                auto ghost = item.bounds.toFloat().withCentre (juce::Point<float> ((float) dragPoint.x, (float) item.bounds.getCentreY()));
                juce::Graphics::ScopedSaveState state (g);
                g.beginTransparencyLayer (0.85f);
                fd::drawArt (g, "tile_selected", ghost);
                g.setColour (juce::Colour (0xffffd6c2));
                g.setFont (fd::font (fd::Face::SemiBold, 15.0f));
                g.drawText (blocks::info (pressed).shortName, ghost.toNearestInt(), juce::Justification::centred);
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
