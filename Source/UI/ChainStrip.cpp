#include "ChainStrip.h"
#include "Foundry.h"

namespace ui
{
namespace
{
constexpr float jackSize = 18.0f, jackX = 12.0f, groupTop = 14.0f, groupHeight = 98.0f, tileTop = 26.0f, tileHeight = 80.0f;
constexpr float plusWidth = 22.0f;
constexpr float tileMax = 68.0f, tileGap = 6.0f, groupPad = 12.0f, groupGapMin = 8.0f, ampExtra = 12.0f;

bool isBeforeKind (int b) { return blocks::isBeforeKind (b); }
bool isAfterKind (int b)  { return b == blocks::Trem || b == blocks::Chorus || b == blocks::Flanger || b == blocks::Mod || b == blocks::Delay || b == blocks::Reverb; }

juce::Colour tint (int b)
{
    switch (b)
    {
        case blocks::Gate:   return juce::Colour (0xff5b797d);
        case blocks::Comp:   return juce::Colour (0xff2a739d);
        case blocks::Boost:  return juce::Colour (0xffb73c27);
        case blocks::Drive:  return juce::Colour (0xfff1d300);
        case blocks::Jade:   return juce::Colour (0xff3f9a4a);
        case blocks::Lemon:  return juce::Colour (0xffe8d24a);
        case blocks::Gilt:   return juce::Colour (0xffc7a867);
        case blocks::Gnaw:   return juce::Colour (0xff6a6a70);
        case blocks::Fuzz:   return juce::Colour (0xff7a3fc0);
        case blocks::Octave: return juce::Colour (0xffd9cfa8);
        case blocks::Harmonizer: return juce::Colour (0xffc2375c);
        case blocks::Contour: return juce::Colour (0xff5a6b7c);
        case blocks::Wah:    return juce::Colour (0xffd9503c);
        case blocks::Sustain: return juce::Colour (0xffe0a33a);
        case blocks::Trem:   return juce::Colour (0xff9d2a50);
        case blocks::Mod:    return juce::Colour (0xff2a9d99);
        case blocks::Chorus: return juce::Colour (0xff2a7fa8);
        case blocks::Flanger: return juce::Colour (0xff6b5fb0);
        case blocks::Delay:  return juce::Colour (0xff2c875b);
        case blocks::Reverb: return juce::Colour (0xff7353b9);
        default:             return fd::gold();
    }
}

const char* sectionTitle (int s)
{
    static const char* names[] = { "Before the amp", "Amp", "Cab", "EQ", "After the cab" };
    return names[s];
}
}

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
    groups.clear();

    std::vector<int> order;

    for (int b : processor.getChainOrder())
        if (blocks::info (b).ready && isVisible (b))
            order.push_back (b);

    plusBounds = {};

    int ampAt = 0, cabAt = 0;

    for (int i = 0; i < (int) order.size(); ++i)
    {
        if (order[(size_t) i] == blocks::Amp) ampAt = i;
        if (order[(size_t) i] == blocks::Cab) cabAt = i;
    }

    // Which section each block is drawn in. Anything between the amp and the cabinet is drawn with the amp; the EQ gets a section of its own only
    // when it comes straight after the cabinet (where it normally is), otherwise it is drawn among the blocks it sits with.
    const bool eqSection = cabAt + 1 < (int) order.size() && order[(size_t) cabAt + 1] == blocks::Eq;
    std::vector<int> sectionOf (order.size());

    for (int i = 0; i < (int) order.size(); ++i)
    {
        const int b = order[(size_t) i];
        int s = Before;

        if (i == ampAt || (i > ampAt && i < cabAt)) s = Amp;
        else if (i == cabAt)                         s = Cab;
        else if (i > cabAt)                          s = (eqSection && b == blocks::Eq) ? Eq : After;

        sectionOf[(size_t) i] = s;
    }

    // Each tile as a section member; the jacks are items too, so the wire has ends.
    items.push_back ({ inputItem, {} });

    for (int i = 0; i < (int) order.size(); ++i)
    {
        const int b = order[(size_t) i];
        Item item { b, {} };
        item.section = sectionOf[(size_t) i];
        item.custom = (i < ampAt && ! isBeforeKind (b)) || (i > cabAt && isBeforeKind (b)) || (i > ampAt && i < cabAt);
        items.push_back (item);
    }

    items.push_back ({ outputItem, {} });

    // Widths. The sections that are drawn, each with its tiles; an empty Before or After section still gets one tile's width, so a block can be dropped into it.
    std::array<int, numSections> count {};
    for (const auto& item : items)
        if (item.section >= 0)
            ++count[(size_t) item.section];

    const bool drawn[numSections] = { true, true, true, eqSection, true };
    const bool plus[numSections] = { ! hiddenFor (Before).empty(), false, false, false, ! hiddenFor (After).empty() };
    int groupsDrawn = 0, tiles = 0;
    float gaps = 0.0f;

    for (int s = 0; s < numSections; ++s)
        if (drawn[s])
        {
            ++groupsDrawn;
            const int n = (plus[s] && count[(size_t) s] == 0) ? 0 : juce::jmax (1, count[(size_t) s]);
            tiles += n;
            gaps += tileGap * (float) juce::jmax (0, n - 1) + (plus[s] ? (n > 0 ? tileGap : 0.0f) + plusWidth : 0.0f);
        }

    const float left = jackX + jackSize + 8.0f, right = (float) getWidth() - left;
    const float avail = right - left;
    const float fixed = groupPad * 2.0f * (float) groupsDrawn + groupGapMin * (float) (groupsDrawn - 1) + gaps + ampExtra;
    const float tw = juce::jlimit (40.0f, tileMax, (avail - fixed) / (float) juce::jmax (1, tiles));
    const float used = tw * (float) tiles + fixed;
    const float gap = groupGapMin + juce::jmax (0.0f, (avail - used) / (float) juce::jmax (1, groupsDrawn - 1));

    float x = left;
    const float mid = groupTop + groupHeight * 0.5f;

    for (int s = 0; s < numSections; ++s)
    {
        if (! drawn[s])
            continue;

        const int n = (plus[s] && count[(size_t) s] == 0) ? 0 : juce::jmax (1, count[(size_t) s]);
        const float extra = (s == Amp ? ampExtra : 0.0f) + (plus[s] ? (n > 0 ? tileGap : 0.0f) + plusWidth : 0.0f);
        const float w = groupPad * 2.0f + tw * (float) n + tileGap * (float) juce::jmax (0, n - 1) + extra;
        groups.push_back ({ s, juce::Rectangle<float> (x, groupTop, w, groupHeight).toNearestInt() });

        float tx = x + groupPad;

        for (auto& item : items)
            if (item.section == s)
            {
                const float width = item.block == blocks::Amp ? tw + ampExtra : tw;
                item.bounds = juce::Rectangle<float> (tx, tileTop, width, tileHeight).toNearestInt();
                tx += width + tileGap;
            }

        if (plus[s])   // tx is one gap past the last tile, or at the group's start when it has none
            plusBounds[(size_t) s] = juce::Rectangle<float> (tx, tileTop, plusWidth, tileHeight).toNearestInt();

        x += w + gap;
    }

    items.front().bounds = juce::Rectangle<float> (jackX, mid - jackSize * 0.5f, jackSize, jackSize).toNearestInt();
    items.back().bounds = juce::Rectangle<float> ((float) getWidth() - jackX - jackSize, mid - jackSize * 0.5f, jackSize, jackSize).toNearestInt();
}

juce::Rectangle<int> ChainStrip::getTileBounds (int block) const
{
    for (const auto& item : items)
        if (item.block == block)
            return item.bounds;

    return {};
}

int ChainStrip::getSectionOf (int block) const
{
    for (const auto& item : items)
        if (item.block == block)
            return item.section;

    return -1;
}

bool ChainStrip::isCustom (int block) const
{
    for (const auto& item : items)
        if (item.block == block)
            return item.custom;

    return false;
}

juce::Rectangle<int> ChainStrip::getSectionBounds (int section) const
{
    for (const auto& g : groups)
        if (g.section == section)
            return g.bounds;

    return {};
}

juce::Rectangle<int> ChainStrip::getLampBounds (int block) const
{
    const auto b = getTileBounds (block);
    return b.isEmpty() ? juce::Rectangle<int>() : juce::Rectangle<int> (b.getRight() - 24, b.getY() + 2, 22, 24);
}

juce::Rectangle<int> ChainStrip::getPlusBounds (int section) const
{
    return section >= 0 && section < numSections ? plusBounds[(size_t) section] : juce::Rectangle<int>();
}

bool ChainStrip::isVisible (int block) const
{
    return (processor.getHiddenMask() & (1 << block)) == 0 || isOn (block);
}

std::vector<int> ChainStrip::hiddenFor (int section) const
{
    std::vector<int> result;

    for (int b = 0; b < blocks::Count; ++b)
        if (blocks::info (b).ready && blocks::info (b).movable && ! isVisible (b) && (section == Before) == isBeforeKind (b))
            result.push_back (b);

    return result;
}

bool ChainStrip::anyCustom() const
{
    for (const auto& item : items)
        if (item.custom)
            return true;

    return false;
}

void ChainStrip::hideBlock (int block)
{
    processor.setBlockHidden (block, true);

    if (selected == block)
        selected = blocks::Amp;
}

void ChainStrip::addBlock (int block, int section)
{
    processor.setBlockHidden (block, false);

    if (auto* parameter = processor.apvts.getParameter (blocks::info (block).onId))
        parameter->setValueNotifyingHost (1.0f);

    processor.setChainOrder (blocks::moved (processor.getChainOrder(), block, section == Before ? (int) blocks::Amp : -1));
    layoutItems();
    repaint();
}

void ChainStrip::setModMode (int mode)
{
    if (auto* parameter = processor.apvts.getParameter ("mod.mode"))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) mode));
        parameter->endChangeGesture();
    }
}

void ChainStrip::tidyUp()
{
    processor.setChainOrder (blocks::tidied (processor.getChainOrder()));
}

void ChainStrip::timerCallback()
{
    int signature = processor.getHiddenMask();

    for (int b = 0; b < blocks::Count; ++b)
        if (blocks::info (b).onId != nullptr && isOn (b))
            signature |= 1 << (b + 16);

    if (signature != layoutSignature)
    {
        layoutSignature = signature;
        layoutItems();
    }

    repaint();
}

void ChainStrip::showMenu (juce::Point<int> where, int section, int block)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());

    if ((section == Before || section == After) && ! hiddenFor (section).empty())
    {
        menu.addSectionHeader ("Add to " + juce::String (sectionTitle (section)));

        for (int b : hiddenFor (section))
            menu.addItem (100 + b, blocks::info (b).name);
    }

    if (block >= 0 && blocks::info (block).movable)
        menu.addItem (200 + block, "Take " + juce::String (blocks::info (block).name) + " off the strip");

    if (anyCustom())
        menu.addItem (300, "Tidy up (every block to its own side of the amp)");

    if (menu.getNumItems() == 0)
        return;

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (where, where).expanded (1))),
                        [safe = juce::Component::SafePointer<ChainStrip> (this), section] (int result)
                        {
                            if (safe == nullptr || result == 0)
                                return;

                            if (result >= 400)      safe->setModMode (result - 400);
                            else if (result >= 300) safe->tidyUp();
                            else if (result >= 200) safe->hideBlock (result - 200);
                            else                    safe->addBlock (result - 100, section);
                        });
}

bool ChainStrip::isOn (int block) const
{
    const char* id = blocks::info (block).onId;
    return id == nullptr || processor.apvts.getRawParameterValue (id)->load() > 0.5f;
}

juce::String ChainStrip::nameOf (int block) const
{
    return blocks::info (block).shortName;
}

juce::String ChainStrip::subLabel (int block) const
{
    if (block == blocks::Amp)
        return processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? "ch 2" : "ch 1";

    if (block == blocks::Cab && isOn (block) && processor.cabBypassedByProfile())
        return "NAM";   // the profile plays with its own cabinet, so this block is bypassed

    return isOn (block) ? "on" : "off";
}

int ChainStrip::itemAt (juce::Point<int> point) const
{
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].block >= 0 && items[i].bounds.contains (point))
            return (int) i;

    return -1;
}

int ChainStrip::dropTarget (int& beforeBlock) const
{
    // Among the blocks other than the dragged one, count how many are left of the pointer (by tile centre).
    std::vector<const Item*> others;

    for (const auto& item : items)
        if (item.block >= 0 && item.block != pressed)
            others.push_back (&item);

    int slot = 0;

    while (slot < (int) others.size() && others[(size_t) slot]->bounds.getCentreX() < dragPoint.x)
        ++slot;

    beforeBlock = slot < (int) others.size() ? others[(size_t) slot]->block : -1;

    // A drop in front of the cabinet, outside the amp's own section, means "right after the cabinet" (a block sits between the two only when dropped inside the amp section).
    if (beforeBlock == blocks::Cab && ! getSectionBounds (Amp).contains (dragPoint))
    {
        ++slot;
        beforeBlock = slot < (int) others.size() ? others[(size_t) slot]->block : -1;
    }

    return slot;
}

void ChainStrip::paint (juce::Graphics& g)
{
    fd::drawNineSlice (g, "chain_bg", getLocalBounds().toFloat());

    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto active = [this] (const Item& item) { return item.block < 0 || isOn (item.block); };

    // The sections: a dark frame with a thin gold edge and its name on a plate over the top edge.
    for (const auto& group : groups)
    {
        const auto r = group.bounds.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.38f));
        g.fillRoundedRectangle (r, 11.0f);
        g.setColour (fd::gold().withAlpha (0.38f));
        g.drawRoundedRectangle (r.reduced (0.5f), 11.0f, 1.0f);

        const juce::String title (sectionTitle (group.section));
        const auto font = fd::font (fd::Face::Grenze, 15.0f, 0.06f);
        const float w = fd::textWidth (font, title) + 14.0f;
        const auto plate = juce::Rectangle<float> (r.getX() + 12.0f, r.getY() - 10.0f, w, 19.0f);
        g.setColour (juce::Colour (0xff1a130c));
        g.fillRoundedRectangle (plate, 4.0f);
        g.setColour (fd::goldHi());
        fd::drawGrenze (g, title, plate, 15.0f, juce::Justification::centred);

        // An empty Before or After section shows where a dragged block would go.
        int inside = 0;
        for (const auto& item : items)
            inside += item.section == group.section ? 1 : 0;

        if (inside == 0 && plusBounds[(size_t) group.section].isEmpty())
        {
            g.setColour (fd::gold().withAlpha (0.45f));
            const float dashes[] = { 4.0f, 4.0f };
            juce::Path outline;
            outline.addRoundedRectangle (r.reduced (10.0f, 14.0f), 8.0f);
            juce::Path dashed;
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
            g.fillPath (dashed);
        }
    }

    // One wire from the In jack to the Out jack, with a pulse running along each stretch; every stretch starts a little after the one before.
    const auto pulseAlong = [&] (juce::Point<float> a, juce::Point<float> b, size_t index, bool on)
    {
        g.setColour (juce::Colour (0xff8a6a2a).withAlpha (0.9f));
        g.drawLine (a.x, a.y, b.x, b.y, 3.0f);
        g.setColour (fd::gold().withAlpha (0.55f));
        g.drawLine (a.x, a.y - 0.5f, b.x, b.y - 0.5f, 1.2f);

        const float total = a.getDistanceFrom (b);

        if (! on || total < 1.0f)
            return;

        const double phase = std::fmod (now - (double) index * 0.32, 3.2) / 3.2;

        if (phase < 0.0)
            return;

        const float w = juce::jmin (total * 0.4f, 40.0f);
        const float head = (float) phase * (total + w);
        const float from = juce::jmax (head - w, 0.0f), to = juce::jmin (head, total);

        if (to > from)
        {
            const auto direction = (b - a) / total;
            const float mid = 0.5f * ((from + to) - 2.0f * (head - w)) / w;
            g.setColour (fd::goldHi().withAlpha (juce::jlimit (0.0f, 1.0f, 1.0f - std::abs (2.0f * mid - 1.0f))));
            const auto p = a + direction * from, q = a + direction * to;
            g.drawLine (p.x, p.y, q.x, q.y, 3.0f);
        }
    };

    for (size_t i = 0; i + 1 < items.size(); ++i)
    {
        const float y = (float) items[i].bounds.getCentreY();
        pulseAlong ({ (float) items[i].bounds.getRight(), y }, { (float) items[i + 1].bounds.getX(), y }, i, active (items[i]) && active (items[i + 1]));
    }

    // The jacks.
    for (int k = 0; k < 2; ++k)
    {
        const auto& item = k == 0 ? items.front() : items.back();
        const auto r = item.bounds.toFloat();
        g.setColour (juce::Colour (0xff6a6d72));
        g.fillEllipse (r);
        g.setColour (juce::Colour (0xffc8cacd));
        g.fillEllipse (r.reduced (2.0f));
        g.setColour (juce::Colour (0xff050505));
        g.fillEllipse (r.reduced (6.0f));
        g.setColour (fd::gold());
        g.setFont (fd::font (fd::Face::Bold, 8.0f, 0.08f));
        g.drawText (k == 0 ? "IN" : "OUT", r.expanded (6.0f, 0.0f).withY (r.getBottom() + 3.0f).withHeight (10.0f), juce::Justification::centred, false);
    }

    // The "+" slots: a dashed tile with a plus, one per side while some block of that kind is off the strip.
    for (int s = 0; s < numSections; ++s)
        if (! plusBounds[(size_t) s].isEmpty())
        {
            const auto r = plusBounds[(size_t) s].toFloat();
            g.setColour (fd::gold().withAlpha (0.5f));
            const float dashes[] = { 4.0f, 4.0f };
            juce::Path outline, dashed;
            outline.addRoundedRectangle (r.reduced (1.0f), 9.0f);
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
            g.fillPath (dashed);
            g.setColour (fd::goldHi());
            const auto c = r.getCentre();
            g.fillRect (c.x - 6.0f, c.y - 1.0f, 12.0f, 2.0f);
            g.fillRect (c.x - 1.0f, c.y - 6.0f, 2.0f, 12.0f);
        }

    int beforeBlock = -1;
    const int slot = dragging ? dropTarget (beforeBlock) : -1;

    for (const auto& item : items)
    {
        if (item.block < 0)
            continue;

        const bool on = isOn (item.block);
        const bool sel = item.block == selected;
        const bool beingDragged = dragging && item.block == pressed;
        auto r = item.bounds.toFloat();

        juce::Graphics::ScopedSaveState state (g);
        g.beginTransparencyLayer (beingDragged ? 0.35f : 1.0f);

        if (sel)
            r = r.translated (0.0f, -3.0f);

        // The body: a dark gradient, a thin edge (gold and glowing when selected), a coloured band along the top.
        const auto body = juce::ColourGradient (on ? juce::Colour (0xff2e2a25) : juce::Colour (0xff171512), r.getX(), r.getY(),
                                                on ? juce::Colour (0xff14110e) : juce::Colour (0xff0c0b09), r.getX(), r.getBottom(), false);

        if (sel)
        {
            g.setColour (fd::goldHi().withAlpha (0.25f));
            g.fillRoundedRectangle (r.expanded (4.0f), 12.0f);
        }

        g.setGradientFill (body);
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (sel ? fd::goldHi() : (on ? juce::Colour (0xff5a4c34) : juce::Colour (0xff2c261c)));
        g.drawRoundedRectangle (r.reduced (sel ? 1.0f : 0.5f), 9.0f, sel ? 2.0f : 1.0f);

        {
            juce::Graphics::ScopedSaveState clip (g);
            juce::Path shape;
            shape.addRoundedRectangle (r.reduced (1.0f), 8.0f);
            g.reduceClipRegion (shape);
            g.setColour (tint (item.block).withAlpha (on ? 1.0f : 0.28f));
            g.fillRect (r.withHeight (5.0f));
        }

        const auto ink = on ? fd::cream() : juce::Colour (0xff5e5748);
        fd::drawIcon (g, juce::String (blocks::info (item.block).key), { r.getCentreX(), r.getY() + 26.0f }, item.block == blocks::Amp ? 28.0f : 25.0f,
                      on ? (sel ? fd::goldHi() : fd::gold()) : juce::Colour (0xff5e5748));

        const auto name = nameOf (item.block);
        const auto nameArea = juce::Rectangle<float> (r.getX() + 2.0f, r.getY() + 38.0f, r.getWidth() - 4.0f, 18.0f);
        g.setColour (ink);
        fd::drawGrenze (g, name, nameArea, 16.0f, juce::Justification::centred);

        if (! on)
        {
            const float tw = juce::jmin (nameArea.getWidth(), fd::textWidth (fd::font (fd::Face::Grenze, 16.0f), name));
            g.setColour (juce::Colour (0xff5e5748));
            g.drawLine (nameArea.getCentreX() - tw * 0.5f, nameArea.getCentreY() + 1.0f, nameArea.getCentreX() + tw * 0.5f, nameArea.getCentreY() + 1.0f, 1.2f);
        }

        g.setColour (on ? fd::creamDim() : juce::Colour (0xff6c6454));
        g.setFont (fd::font (fd::Face::Medium, 10.5f));
        g.drawText (subLabel (item.block), juce::Rectangle<float> (r.getX() + 2.0f, r.getY() + 55.0f, r.getWidth() - 4.0f, 12.0f), juce::Justification::centred, false);

        if (item.custom)
        {
            const auto tag = juce::Rectangle<float> (r.getX() + 1.0f, r.getBottom() - 14.0f, r.getWidth() - 2.0f, 13.0f);
            juce::Graphics::ScopedSaveState clip (g);
            juce::Path shape;
            shape.addRoundedRectangle (r.reduced (1.0f), 8.0f);
            g.reduceClipRegion (shape);
            g.setColour (fd::emberText());
            g.fillRect (tag.withBottom (r.getBottom()));
            g.setColour (fd::panelInk());
            g.setFont (fd::font (fd::Face::Bold, 8.5f, 0.1f));
            g.drawText ("CUSTOM", tag, juce::Justification::centred, false);
        }

        // The lamp: click to switch the block on or off (the amp's just shows).
        const auto lamp = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getRight() - 12.0f, r.getY() + 16.0f });

        if (on)
        {
            g.setColour (fd::lampOn().withAlpha (0.3f));
            g.fillEllipse (lamp.expanded (4.0f));
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffd0c0), lamp.getX() + 4.0f, lamp.getY() + 3.0f, juce::Colour (0xff8a1a08), lamp.getRight(), lamp.getBottom(), true));
        }
        else
            g.setColour (juce::Colour (0xff14100c));

        g.fillEllipse (lamp);
        g.setColour (on ? juce::Colour (0xffff9a80) : juce::Colour (0xff4a4030));
        g.drawEllipse (lamp.reduced (0.75f), 1.5f);

        // A grip on blocks that can be moved.
        if (blocks::info (item.block).movable)
        {
            g.setColour (juce::Colour (0xff6c6454));

            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 2; ++col)
                    g.fillEllipse (r.getX() + 7.0f + (float) col * 5.0f, r.getY() + 10.0f + (float) row * 5.0f, 2.2f, 2.2f);
        }

        g.endTransparencyLayer();
    }

    if (dragging)
    {
        // Where the block will land, and the block itself following the pointer.
        std::vector<const Item*> others;

        for (const auto& item : items)
            if (item.block >= 0 && item.block != pressed)
                others.push_back (&item);

        juce::Rectangle<int> beside;
        bool after = false;

        if (slot < (int) others.size())       beside = others[(size_t) slot]->bounds;
        else if (! others.empty())            { beside = others.back()->bounds; after = true; }

        const float markerX = after ? (float) beside.getRight() + 5.0f : (float) beside.getX() - 5.0f;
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
                g.setColour (juce::Colour (0xff2e2a25));
                g.fillRoundedRectangle (ghost, 9.0f);
                g.setColour (fd::goldHi());
                g.drawRoundedRectangle (ghost.reduced (1.0f), 9.0f, 2.0f);
                g.setColour (fd::cream());
                fd::drawGrenze (g, nameOf (pressed), ghost, 16.0f, juce::Justification::centred);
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

    for (int s : { (int) Before, (int) After })
        if (plusBounds[(size_t) s].contains (event.getPosition()))
        {
            showMenu (event.getPosition(), s, -1);
            return;
        }

    if (event.mods.isPopupMenu())
    {
        int section = index >= 0 ? items[(size_t) index].section : -1;

        for (const auto& group : groups)
            if (group.bounds.contains (event.getPosition()))
                section = group.section;

        showMenu (event.getPosition(), section, index >= 0 ? items[(size_t) index].block : -1);
        return;
    }

    if (index < 0)
        return;

    const auto& item = items[(size_t) index];

    if (blocks::info (item.block).onId != nullptr && getLampBounds (item.block).contains (event.getPosition()))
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
