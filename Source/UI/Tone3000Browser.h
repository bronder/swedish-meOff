/*
    Tone3000Browser.h -- the "Browse TONE3000" window, laid out as TONE3000's design requirements ask
    (https://www.tone3000.com/api#design-requirements):

      * after sign-in a tone list is the first thing the player sees, with the signed-in user's avatar and name, the full
        TONE3000 logo in the header, tabs for Favorites, Created and Downloaded (plus Trending and Latest), and a persistent
        "Browse TONE3000" button (with the T3K mark) that opens TONE3000's own catalogue through the Select flow;
      * every tone shows its picture, gear title, gear type, format and creator (avatar and name);
      * a partial list ends with a card inviting the player to discover more on TONE3000;
      * a tone's details view shows the picture, title, gear type, format, creator, the creator's description and a model selector.

    Header-only on purpose: nothing to add to the build files. The connection to TONE3000 is tone3000::Browser (Tone3000.h).
*/
#pragma once

#include "Foundry.h"
#include "Tone3000Brand.h"
#include "../Tone3000.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>

namespace tone3000::ui
{
namespace fd = ::ui::fd;   // the app's own type (Archivo) and colours

/** Text of the app's face: every word in this window is set in it, never the system font. */
inline juce::Font face (fd::Face f, float px) { return fd::font (f, px); }

/** Breaks `text` into lines that fit `width` (by words; a word longer than a line is cut). `maxLines` 0 keeps every line; otherwise
    the last line ends in "..." when the text goes on. Measured, so the height of what is drawn is known before it is drawn. */
inline juce::StringArray wrapText (const juce::Font& font, const juce::String& text, float width, int maxLines = 0, bool* cut = nullptr)
{
    juce::StringArray out;
    const auto fits = [&] (const juce::String& t) { return fd::textWidth (font, t) <= width; };

    for (auto paragraph : juce::StringArray::fromLines (text.replace ("\r\n", "\n").replace ("\r", "\n")))
    {
        paragraph = paragraph.trim();

        if (paragraph.isEmpty())
        {
            out.add ({});
            continue;
        }

        juce::String line;

        for (const auto& word : juce::StringArray::fromTokens (paragraph, " \t", ""))
        {
            const auto test = line.isEmpty() ? word : line + " " + word;

            if (fits (test)) { line = test; continue; }

            if (line.isNotEmpty())
                out.add (line);

            line = word;

            while (! fits (line) && line.length() > 1)   // one word wider than the line (an address): cut it
            {
                int n = line.length() - 1;

                while (n > 1 && ! fits (line.substring (0, n)))
                    --n;

                out.add (line.substring (0, n));
                line = line.substring (n);
            }
        }

        out.add (line);
    }

    while (out.size() > 0 && out[out.size() - 1].isEmpty())   // trailing blank lines
        out.remove (out.size() - 1);

    if (maxLines > 0 && out.size() > maxLines)
    {
        if (cut != nullptr)
            *cut = true;

        out.removeRange (maxLines, out.size() - maxLines);
        auto last = out[maxLines - 1];

        while (last.isNotEmpty() && ! fits (last + "..."))
            last = last.dropLastCharacters (1);

        out.set (maxLines - 1, last.trimEnd() + "...");
    }

    return out;
}

namespace colours
{
inline juce::Colour back()   { return juce::Colour (0xff12100c); }
inline juce::Colour panel()  { return juce::Colour (0xff1c1912); }
inline juce::Colour line()   { return juce::Colour (0xff3a2f17); }
inline juce::Colour gold()   { return juce::Colour (0xffd6b25e); }
inline juce::Colour ink()    { return juce::Colour (0xfff4ecd4); }
inline juce::Colour dim()    { return juce::Colour (0xffb3a67f); }
}

/** Pictures fetched for the window, keyed by address. Asks the connection for each one once. */
struct Pictures
{
    std::function<void (const juce::String&)> ask;
    std::map<juce::String, juce::Image> have;
    std::map<juce::String, bool> asked;

    const juce::Image* get (const juce::String& url)
    {
        if (url.isEmpty())
            return nullptr;

        if (auto it = have.find (url); it != have.end())
            return it->second.isValid() ? &it->second : nullptr;

        if (! asked[url] && ask)
        {
            asked[url] = true;
            ask (url);
        }

        return nullptr;
    }

    void take (const juce::String& url, const juce::MemoryBlock& bytes)
    {
        have[url] = juce::ImageFileFormat::loadFrom (bytes.getData(), bytes.getSize());   // an address that will not decode stays blank
    }
};

inline void drawRound (juce::Graphics& g, const juce::Image* image, juce::Rectangle<int> r, const juce::String& initial)
{
    juce::Path clip;
    clip.addEllipse (r.toFloat());
    g.saveState();
    g.reduceClipRegion (clip);

    if (image != nullptr)
        g.drawImage (*image, r.toFloat(), juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::centred);
    else
    {
        g.setColour (colours::line());
        g.fillRect (r);
        g.setColour (colours::gold());
        g.setFont (face (fd::Face::Bold, (float) r.getHeight() * 0.55f));
        g.drawText (initial.substring (0, 1).toUpperCase(), r, juce::Justification::centred);
    }

    g.restoreState();
    g.setColour (colours::line());
    g.drawEllipse (r.toFloat(), 1.0f);
}

inline void drawPill (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool strong)
{
    g.setColour (strong ? colours::gold() : colours::line());
    g.fillRoundedRectangle (r.toFloat(), (float) r.getHeight() * 0.5f);
    g.setColour (strong ? juce::Colour (0xff17100a) : colours::ink());
    g.setFont (face (fd::Face::Bold, 11.0f));
    g.drawText (text, r, juce::Justification::centred);
}

/** Our own drawn stand-in for a tone picture that has not arrived or cannot be decoded (JUCE reads PNG, JPEG and GIF, not WebP). */
inline void drawPlaceholder (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& gear, const juce::String& title)
{
    g.setColour (juce::Colour (0xff0b0a07));
    g.fillRect (r);
    g.setColour (colours::line());
    g.drawRect (r.reduced (6), 1);

    const auto c = r.getCentre().toFloat();
    const float u = (float) juce::jmin (r.getWidth(), r.getHeight()) / 10.0f;
    g.setColour (colours::gold().withAlpha (0.55f));

    if (gear == "pedal")
    {
        g.drawRoundedRectangle (c.x - 2 * u, c.y - 3 * u, 4 * u, 6 * u, u * 0.4f, 2.0f);
        g.drawEllipse (c.x - 0.6f * u, c.y - 2.2f * u, 1.2f * u, 1.2f * u, 2.0f);
        g.drawEllipse (c.x - 1.0f * u, c.y + 0.6f * u, 2.0f * u, 2.0f * u, 2.0f);
    }
    else if (gear == "cab" || gear == "ir")
    {
        g.drawRoundedRectangle (c.x - 3 * u, c.y - 3 * u, 6 * u, 6 * u, u * 0.3f, 2.0f);
        g.drawEllipse (c.x - 2 * u, c.y - 2 * u, 4 * u, 4 * u, 2.0f);
        g.drawEllipse (c.x - 0.6f * u, c.y - 0.6f * u, 1.2f * u, 1.2f * u, 2.0f);
    }
    else   // amp, amp + cab and the rest: a head with its knobs
    {
        g.drawRoundedRectangle (c.x - 4 * u, c.y - 2 * u, 8 * u, 4 * u, u * 0.3f, 2.0f);

        for (int i = 0; i < 5; ++i)
            g.drawEllipse (c.x - 3.2f * u + (float) i * 1.6f * u, c.y - 0.5f * u, u * 0.9f, u * 0.9f, 2.0f);
    }

    g.setColour (colours::dim());
    g.setFont (face (fd::Face::Medium, 11.0f));
    g.drawFittedText (title, r.reduced (10, 8), juce::Justification::centredBottom, 2);
}

inline int pillWidth (const juce::String& text) { return 20 + (int) fd::textWidth (face (fd::Face::Bold, 11.0f), text); }

/** One grid of tones: picture, gear title, gear type, format, creator. Ends with the "discover more" card.
    The cards share the width between them, so the grid fills the window whatever its size; long titles wrap to two lines and end in "...". */
class ToneGrid : public juce::Component
{
public:
    explicit ToneGrid (Pictures& p) : pictures (p) {}

    std::function<void (const Listed&)> onOpen;
    std::function<void()> onDiscover, onMore;

    void setTones (std::vector<Listed> list, bool more)
    {
        tones = std::move (list);
        hasMore = more;
        updateSize();
        repaint();
    }

    void setWidth (int w) { width = w; updateSize(); }
    void picturesChanged() { repaint(); }

    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < cardCount(); ++i)
        {
            const auto r = cardBounds (i);

            if (! r.intersects (g.getClipBounds()))
                continue;

            g.setColour (colours::panel());
            g.fillRoundedRectangle (r.toFloat(), 8.0f);
            g.setColour (i == hover ? colours::gold() : colours::line());
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);

            if (i >= (int) tones.size())
            {
                drawTail (g, r, i == (int) tones.size() && hasMore);
                continue;
            }

            const auto& t = tones[(size_t) i];
            const auto pic = r.withHeight (cardW * 2 / 3).reduced (1);

            if (const auto* image = pictures.get (t.imageUrl))
            {
                g.saveState();
                g.reduceClipRegion (pic);
                g.drawImage (*image, pic.toFloat(), juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::centred);
                g.restoreState();
            }
            else
                drawPlaceholder (g, pic, t.gear, {});

            auto text = r.withTrimmedTop (pic.getHeight() + 10).reduced (12, 0);
            g.setColour (colours::ink());
            g.setFont (face (fd::Face::Bold, 14.0f));

            auto titleArea = text.removeFromTop (titleHeight);
            const auto& lines = titleLines[(size_t) i];

            for (int n = 0; n < lines.size(); ++n)
                g.drawText (lines[n], titleArea.removeFromTop (19), juce::Justification::centredLeft, false);

            text.removeFromTop (6);
            auto pills = text.removeFromTop (20);
            const auto gear = gearLabel (t.gear), format = formatLabel (t.format);
            drawPill (g, pills.removeFromLeft (pillWidth (gear)), gear, false);
            pills.removeFromLeft (4);
            drawPill (g, pills.removeFromLeft (pillWidth (format)), format, true);

            text.removeFromTop (8);
            auto by = text.removeFromTop (22);
            drawRound (g, pictures.get (t.creator.avatarUrl), by.removeFromLeft (22), t.creator.name);
            by.removeFromLeft (8);
            g.setColour (colours::dim());
            g.setFont (face (fd::Face::Medium, 12.5f));
            g.drawText ("@" + t.creator.name, by, juce::Justification::centredLeft, true);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (indexAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = indexAt (e.getPosition());

        if (i < 0)
            return;

        if (i < (int) tones.size()) { if (onOpen) onOpen (tones[(size_t) i]); }
        else if (i == (int) tones.size() && hasMore) { if (onMore) onMore(); }
        else if (onDiscover) onDiscover();
    }

    const std::vector<Listed>& listed() const { return tones; }
    juce::Rectangle<int> cardRect (int i) const { return cardBounds (i); }   // for the checks
    int cards() const { return cardCount(); }

private:
    static constexpr int gap = 14, minCard = 210, titleHeight = 2 * 19;

    int cardCount() const { return (int) tones.size() + (hasMore ? 1 : 0) + 1; }
    int columns() const { return juce::jmax (1, (width - gap) / (minCard + gap)); }

    juce::Rectangle<int> cardBounds (int i) const
    {
        const int c = columns();
        return { gap + (i % c) * (cardW + gap), gap + (i / c) * (cardH + gap), cardW, cardH };
    }

    int indexAt (juce::Point<int> p) const
    {
        for (int i = 0; i < cardCount(); ++i)
            if (cardBounds (i).contains (p))
                return i;

        return -1;
    }

    void setHover (int i) { if (i != hover) { hover = i; repaint(); } }

    void updateSize()
    {
        const int c = columns();
        cardW = juce::jmax (160, (width - gap * (c + 1)) / c);
        cardH = cardW * 2 / 3 + 10 + titleHeight + 6 + 20 + 8 + 22 + 12;
        titleLines.clear();
        const auto font = face (fd::Face::Bold, 14.0f);

        for (const auto& t : tones)
            titleLines.push_back (wrapText (font, t.title, (float) (cardW - 24), 2));

        titleLines.resize ((size_t) cardCount());   // the "show more" and "discover" cards draw their own text
        setSize (width, gap + ((cardCount() + c - 1) / c) * (cardH + gap));
    }

    void drawTail (juce::Graphics& g, juce::Rectangle<int> r, bool more)
    {
        g.setColour (colours::gold());
        g.setFont (face (fd::Face::Bold, 16.0f));
        const auto heading = more ? juce::String ("Show more") : juce::String ("Discover more on TONE3000");
        g.drawFittedText (heading, r.reduced (18, 24).removeFromTop (70), juce::Justification::centred, 3);

        if (! more)
        {
            g.setColour (colours::dim());
            g.setFont (face (fd::Face::Medium, 12.5f));
            const auto lines = wrapText (face (fd::Face::Medium, 12.5f), "Browse the whole library on TONE3000's own site", (float) (r.getWidth() - 36), 3);

            for (int i = 0; i < lines.size(); ++i)
                g.drawText (lines[i], r.getX() + 18, r.getBottom() - 18 - (lines.size() - i) * 18, r.getWidth() - 36, 18, juce::Justification::centred, false);
        }
    }

    Pictures& pictures;
    std::vector<Listed> tones;
    std::vector<juce::StringArray> titleLines;
    bool hasMore = false;
    int width = 600, hover = -1, cardW = 210, cardH = 260;
};

/** A tick box drawn in the app's own type. */
class TickRow : public juce::Component
{
public:
    explicit TickRow (const juce::String& t) : text (t) {}

    std::function<void()> onChange;
    bool on = false;

    void setOn (bool v) { on = v; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto box = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ 10.0f, (float) getHeight() * 0.5f });
        g.setColour (juce::Colour (0xff1b1810));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (isMouseOver() ? colours::gold() : colours::dim());
        g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.2f);

        if (on)
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 3.5f, box.getCentreY());
            tick.lineTo (box.getX() + 6.5f, box.getBottom() - 4.0f);
            tick.lineTo (box.getRight() - 3.0f, box.getY() + 4.0f);
            g.setColour (colours::gold());
            g.strokePath (tick, juce::PathStrokeType (2.0f));
        }

        g.setColour (colours::ink());
        g.setFont (face (fd::Face::Medium, 13.5f));
        g.drawText (text, 28, 0, getWidth() - 30, getHeight(), juce::Justification::centredLeft, true);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition())) { on = ! on; repaint(); if (onChange) onChange(); } }

private:
    juce::String text;
};

/** "Read more" / "Show less": a text link in the app's type. */
class TextLink : public juce::Component
{
public:
    std::function<void()> onClick;
    juce::String text;

    void paint (juce::Graphics& g) override
    {
        g.setColour (isMouseOver() ? colours::gold().brighter (0.3f) : colours::gold());
        g.setFont (face (fd::Face::SemiBold, 13.5f));
        g.drawText (text, getLocalBounds(), juce::Justification::centredLeft, false);
    }

    void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::PointingHandCursor); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition()) && onClick) onClick(); }
};

/** One tone in detail: picture, title, gear type, format, creator, description and the model selector.

    Laid out by measuring, never by guessing: the scrolling part (picture, title, creator, licence, description) is as tall as its text needs
    and scrolls; the part at the bottom (model selector, Download, the tick boxes, what it is doing) stays in view however long the description is.
    The description shows six lines, then "Read more". */
class ToneDetails : public juce::Component
{
public:
    explicit ToneDetails (Pictures& p) : pictures (p), body (*this), panel (*this)
    {
        addAndMakeVisible (back);
        addAndMakeVisible (scroller);
        addAndMakeVisible (panel);
        scroller.setViewedComponent (&body, false);
        scroller.setScrollBarsShown (true, false);
        scroller.setScrollBarThickness (10);
        back.onClick = [this] { if (onBack) onBack(); };
        mark = brand::t3kMark();
    }

    std::function<void()> onBack;
    std::function<void (std::vector<int>)> onDownload;   // the model to load first, then any others ticked to keep

    void showLoading (const Listed& l)
    {
        tone = {};
        tone.id = l.id; tone.title = l.title; tone.gear = l.gear; tone.format = l.format; tone.imageUrl = l.imageUrl;
        tone.creator = l.creator.name; tone.creatorAvatar = l.creator.avatarUrl;
        loading = true;
        expanded = false;
        panel.clearModels();
        resized(); repaint();
    }

    void show (const Tone& t)
    {
        tone = t;
        loading = false;
        expanded = false;
        panel.setModels (t);
        resized(); repaint();
    }

    void setStatus (const juce::String& text) { panel.setStatus (text); }
    const Tone& current() const { return tone; }

    void paint (juce::Graphics& g) override { g.fillAll (colours::back()); }

    void resized() override
    {
        back.setBounds (16, 10, 90, 30);
        const int top = 48;
        const int panelHeight = panel.heightFor (getWidth(), juce::jmax (190, (int) ((float) getHeight() * 0.42f)));
        panel.setBounds (0, getHeight() - panelHeight, getWidth(), panelHeight);
        panel.resized();   // the tick boxes follow the models, whether or not the size changed
        scroller.setBounds (0, top, getWidth(), juce::jmax (0, getHeight() - panelHeight - top));
        body.layout (scroller.getMaximumVisibleWidth());
    }

    // For the checks: how the parts sit.
    juce::Rectangle<int> bodyRectOf (const juce::String& what) const { return body.rectOf (what); }
    int bodyHeight() const { return body.getHeight(); }
    juce::Rectangle<int> panelBounds() const { return panel.getBounds(); }
    juce::Rectangle<int> scrollerBounds() const { return scroller.getBounds(); }
    bool descriptionExpanded() const { return expanded; }
    void toggleDescription() { body.toggle(); }
    bool hasReadMore() const { return body.hasReadMore(); }
    int tickCount() const { return panel.tickCount(); }

private:
    //==========================================================================
    /** The part that scrolls. */
    class Body : public juce::Component
    {
    public:
        explicit Body (ToneDetails& o) : owner (o)
        {
            addAndMakeVisible (more);
            more.onClick = [this] { toggle(); };
        }

        void toggle() { owner.expanded = ! owner.expanded; layout (lastWidth); owner.repaint(); }
        bool hasReadMore() const { return more.isVisible(); }

        juce::Rectangle<int> rectOf (const juce::String& what) const
        {
            if (what == "picture") return pic;
            if (what == "title") return titleRect;
            if (what == "creator") return creatorRect;
            if (what == "description") return descRect;
            if (what == "link") return more.getBounds();
            return {};
        }

        void layout (int width)
        {
            lastWidth = width;
            const int pad = 28;
            const int ps = juce::jlimit (150, 260, (int) ((float) (width - 2 * pad) * 0.30f));
            pic = { pad, pad, ps, ps };
            const int colX = pad + ps + 28, colW = juce::jmax (120, width - colX - pad);

            int y = pad;
            const auto& t = owner.tone;
            titleLines = wrapText (face (fd::Face::Bold, 26.0f), t.title, (float) colW);
            titleRect = { colX, y, colW, titleLines.size() * 32 };
            y = titleRect.getBottom() + 10;
            pillRect = { colX, y, colW, 26 };
            y += 26 + 12;
            creatorRect = { colX, y, colW, 30 };
            y += 30 + 10;

            licence = owner.loading ? juce::String() : licenceText (t.licence);
            licenceLines = wrapText (face (fd::Face::Medium, 12.5f), licence, (float) colW);
            licenceRect = { colX, y, colW, licenceLines.size() * 18 };
            y = licenceRect.getBottom();

            y = juce::jmax (y, pic.getBottom()) + 30;
            ruleY = y;
            y += 22;
            headingRect = { pad, y, width - 2 * pad, 18 };
            y += 18 + 8;

            const auto text = owner.loading ? juce::String ("Loading...") : t.description.isNotEmpty() ? t.description : juce::String ("The creator has not written a description.");
            const auto font = face (fd::Face::Medium, 14.0f);
            bool cut = false;
            descLines = wrapText (font, text, (float) (width - 2 * pad), owner.expanded ? 0 : collapsedLines, &cut);
            const bool longText = cut || wrapText (font, text, (float) (width - 2 * pad)).size() > collapsedLines;
            descRect = { pad, y, width - 2 * pad, descLines.size() * 21 };
            y = descRect.getBottom();

            more.setVisible (longText);

            if (longText)
            {
                y += 6;
                more.text = owner.expanded ? "Show less" : "Read more";
                more.setBounds (pad, y, 120, 24);
                y += 24;
            }

            y += pad;
            setSize (width, juce::jmax (y, owner.scroller.getHeight()));
            owner.scroller.getVerticalScrollBar().setCurrentRangeStart (juce::jmin (owner.scroller.getVerticalScrollBar().getCurrentRangeStart(), (double) juce::jmax (0, getHeight() - owner.scroller.getHeight())));
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto& t = owner.tone;

            if (const auto* image = owner.pictures.get (t.imageUrl))
            {
                g.saveState();
                g.reduceClipRegion (pic);
                g.drawImage (*image, pic.toFloat(), juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::centred);
                g.restoreState();
            }
            else
                drawPlaceholder (g, pic, t.gear, t.title);

            g.setColour (colours::line());
            g.drawRect (pic, 1);

            if (owner.mark != nullptr)   // the tone's origin: TONE3000's T3K mark on its picture, after the full logo in the header
                owner.mark->drawWithin (g, juce::Rectangle<float> ((float) pic.getX() + 8.0f, (float) pic.getBottom() - 34.0f, 52.0f, 26.0f), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yBottom, 1.0f);

            g.setColour (colours::ink());
            g.setFont (face (fd::Face::Bold, 26.0f));

            for (int i = 0; i < titleLines.size(); ++i)
                g.drawText (titleLines[i], titleRect.getX(), titleRect.getY() + i * 32, titleRect.getWidth(), 32, juce::Justification::centredLeft, false);

            auto pills = pillRect;
            const auto gear = gearLabel (t.gear), format = formatLabel (t.format);
            drawPill (g, pills.removeFromLeft (pillWidth (gear)).withHeight (26), gear, false);
            pills.removeFromLeft (6);
            drawPill (g, pills.removeFromLeft (pillWidth (format)).withHeight (26), format, true);

            auto by = creatorRect;
            drawRound (g, owner.pictures.get (t.creatorAvatar), by.removeFromLeft (30), t.creator);
            by.removeFromLeft (10);
            g.setColour (colours::dim());
            g.setFont (face (fd::Face::Medium, 15.0f));
            g.drawText ("@" + t.creator, by, juce::Justification::centredLeft, true);

            g.setColour (colours::dim());
            g.setFont (face (fd::Face::Medium, 12.5f));

            for (int i = 0; i < licenceLines.size(); ++i)
                g.drawText (licenceLines[i], licenceRect.getX(), licenceRect.getY() + i * 18, licenceRect.getWidth(), 18, juce::Justification::centredLeft, false);

            g.setColour (colours::line());
            g.fillRect (28, ruleY, getWidth() - 56, 1);

            g.setColour (colours::gold());
            g.setFont (face (fd::Face::Bold, 11.5f, 0.1f));
            g.drawText ("DESCRIPTION", headingRect, juce::Justification::centredLeft, false);

            g.setColour (colours::ink());
            g.setFont (face (fd::Face::Medium, 14.0f));

            for (int i = 0; i < descLines.size(); ++i)
                g.drawText (descLines[i], descRect.getX(), descRect.getY() + i * 21, descRect.getWidth(), 21, juce::Justification::centredLeft, false);
        }

    private:
        static juce::Font face (fd::Face f, float px, float kern = 0.0f) { return fd::font (f, px, kern); }
        static constexpr int collapsedLines = 6;

        ToneDetails& owner;
        TextLink more;
        int lastWidth = 600, ruleY = 0;
        juce::Rectangle<int> pic, titleRect, pillRect, creatorRect, licenceRect, headingRect, descRect;
        juce::StringArray titleLines, licenceLines, descLines;
        juce::String licence;
    };

    //==========================================================================
    /** The part that stays in view: model selector, Download, the tick boxes, and what the download says. */
    class Panel : public juce::Component
    {
    public:
        explicit Panel (ToneDetails& o) : owner (o)
        {
            addAndMakeVisible (models);
            addAndMakeVisible (download);
            addAndMakeVisible (allButton);
            addAndMakeVisible (noneButton);
            addAndMakeVisible (tickView);
            tickView.setViewedComponent (&tickBox, false);
            tickView.setScrollBarsShown (true, false);
            tickView.setScrollBarThickness (10);
            allButton.onClick = [this] { for (auto* t : ticks) t->setOn (true); updateDownloadText(); };
            noneButton.onClick = [this] { for (auto* t : ticks) t->setOn (false); updateDownloadText(); };
            models.onChange = [this] { updateDownloadText(); };
            download.onClick = [this]
            {
                if (! owner.onDownload || models.getSelectedItemIndex() < 0)
                    return;

                std::vector<int> picks { models.getSelectedItemIndex() };   // the one in the selector first: it is the one loaded into the channel

                for (int i = 0; i < ticks.size(); ++i)
                    if (ticks[i]->on && i != picks.front())
                        picks.push_back (i);

                owner.onDownload (picks);
            };
            download.setEnabled (false);
            models.setTextWhenNothingSelected ("Loading models...");
        }

        void clearModels()
        {
            models.clear (juce::dontSendNotification);
            models.setTextWhenNothingSelected ("Loading models...");
            ticks.clear();
            download.setEnabled (false);
            updateDownloadText();
            status = {};
        }

        void setModels (const Tone& t)
        {
            models.clear (juce::dontSendNotification);
            ticks.clear();

            for (size_t i = 0; i < t.models.size(); ++i)
            {
                const auto name = t.models[i].modelName + (t.models[i].size.isNotEmpty() ? "  (" + t.models[i].size + ")" : juce::String()) + "  A" + juce::String (t.models[i].architecture);
                models.addItem (name, (int) i + 1);
                auto* row = ticks.add (new TickRow (name));   // more than one model of a tone can be kept in one go
                row->onChange = [this] { updateDownloadText(); };
                tickBox.addAndMakeVisible (row);
            }

            models.setSelectedItemIndex (0, juce::dontSendNotification);
            updateDownloadText();
            const bool nam = t.format.isEmpty() || t.format == "nam";
            download.setEnabled (nam && ! t.models.empty());
            models.setTextWhenNothingSelected (t.models.empty() ? "No models to download" : juce::String());
            status = {};
        }

        void updateDownloadText()
        {
            int extra = 0;

            for (int i = 0; i < ticks.size(); ++i)
                if (ticks[i]->on && i != models.getSelectedItemIndex())
                    ++extra;

            download.setButtonText (extra == 0 ? juce::String ("Download and load") : "Download " + juce::String (extra + 1) + " models");
        }

        void setStatus (const juce::String& text) { status = text; repaint(); }
        int tickCount() const { return ticks.size(); }

        /** The height this part needs at `width`, given the most it may take. */
        int heightFor (int width, int most)
        {
            const bool several = ticks.size() > 1;
            const int fixed = 12 + 16 + 4 + 34 + 10 + (several ? 16 + 6 : 0) + statusHeight + 10;
            const int cols = columnsFor (width);
            const int rows = (ticks.size() + cols - 1) / cols;
            tickHeight = several ? juce::jlimit (28, juce::jmax (56, most - fixed), juce::jmax (1, rows) * 28) : 0;
            return fixed + tickHeight;
        }

        void resized() override
        {
            const int pad = 28, w = getWidth();
            int y = 12;
            labelY = y;
            y += 16 + 4;
            download.setBounds (w - pad - 200, y, 200, 34);
            models.setBounds (pad, y, juce::jmax (200, w - 2 * pad - 200 - 12), 34);
            y += 34 + 10;

            const bool several = ticks.size() > 1;
            tickLabelY = y;
            allButton.setVisible (several);
            noneButton.setVisible (several);
            tickView.setVisible (several);

            if (several)
            {
                noneButton.setBounds (w - pad - 58, y - 4, 58, 24);
                allButton.setBounds (w - pad - 58 - 6 - 58, y - 4, 58, 24);
                y += 16 + 6;
                tickView.setBounds (pad, y, w - 2 * pad, tickHeight);
                const int cols = columnsFor (w);
                const int colW = juce::jmax (180, tickView.getMaximumVisibleWidth() / cols);

                for (int i = 0; i < ticks.size(); ++i)
                    ticks[i]->setBounds ((i % cols) * colW, (i / cols) * 28, colW - 8, 28);

                tickBox.setSize (tickView.getMaximumVisibleWidth(), ((ticks.size() + cols - 1) / cols) * 28);
                y += tickHeight;
            }

            statusRect = { pad, getHeight() - statusHeight - 8, w - 2 * pad, statusHeight };
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff15120d));
            g.setColour (colours::line());
            g.fillRect (0, 0, getWidth(), 1);

            g.setColour (colours::gold());
            g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.1f));
            g.drawText ("MODEL", 28, labelY, 300, 16, juce::Justification::centredLeft, false);

            if (ticks.size() > 1)
                g.drawText ("ALSO KEEP THESE IN YOUR LIBRARY  (tick as many as you like)", 28, tickLabelY, getWidth() - 56 - 140, 16, juce::Justification::centredLeft, true);

            g.setColour (juce::Colour (0xff8fd0ff));
            g.setFont (fd::font (fd::Face::Medium, 12.5f));
            g.drawText (status, statusRect, juce::Justification::centredLeft, true);
        }

    private:
        static int columnsFor (int width) { return width >= 900 ? 2 : 1; }
        static constexpr int statusHeight = 22;

        ToneDetails& owner;
        juce::String status;
        juce::Rectangle<int> statusRect;
        int labelY = 0, tickLabelY = 0, tickHeight = 0;
        juce::TextButton download { "Download and load" }, allButton { "All" }, noneButton { "None" };
        juce::OwnedArray<TickRow> ticks;
        juce::Viewport tickView;
        juce::Component tickBox;
        juce::ComboBox models;
    };

    Pictures& pictures;
    Tone tone;
    bool loading = false, expanded = false;
    juce::TextButton back { "< Back" };
    juce::Viewport scroller;
    Body body;
    Panel panel;
    std::unique_ptr<juce::Drawable> mark;
};

/** The window. Signs in (browser), shows the tone lists, and opens a tone's details. */
class BrowseWindow : public juce::Component, private juce::Timer
{
public:
    /** `loaded` is told about every model that arrives on disk; `intoChannel` is true for the first model of each download (the one picked in the selector). */
    BrowseWindow (const Settings& settings, std::function<void (const juce::File&, const Tone&, const Choice&, bool intoChannel)> loaded, bool connect = true)
        : grid (pictures), details (pictures)
    {
        logo = brand::fullLogo();
        mark = brand::t3kMark();

        pictures.ask = [this] (const juce::String& url) { browser.requestPicture (url); };

        for (int i = 0; i < 5; ++i)
        {
            static const char* names[] = { "Favorites", "Created", "Downloaded", "Trending", "Latest" };
            auto& b = tabs[i];
            b.setButtonText (names[i]);
            b.setClickingTogglesState (true);
            b.setRadioGroupId (771);
            b.onClick = [this, i] { openTab ((ListKind) i); };
            addAndMakeVisible (b);
        }

        addAndMakeVisible (browse);
        browse.onClick = [this] { status ("Opening TONE3000 in your browser..."); browser.requestSelect(); };
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&grid, false);
        viewport.setScrollBarsShown (true, false);
        addChildComponent (details);

        grid.onOpen = [this] (const Listed& l) { openDetails (l); };
        grid.onDiscover = [this] { browse.onClick(); };
        grid.onMore = [this] { browser.requestList (kind, pageOf[(int) kind] + 1); };
        details.onBack = [this] { showList(); };
        details.onDownload = [this] (std::vector<int> picks)
        {
            details.setStatus (picks.size() > 1 ? "Downloading " + juce::String ((int) picks.size()) + " models..." : juce::String ("Downloading..."));
            loadNext = true;   // the first model of this download goes into the channel in use, the rest are kept in the library

            for (int i : picks)
                browser.requestDownload (details.current(), i);
        };

        browser.onUser = [safe = SafePointer (this)] (const Person& me)
        {
            if (safe == nullptr) return;
            safe->user = me;
            safe->signedIn = true;
            safe->repaint();
            safe->openTab (ListKind::favorites);
            safe->tabs[0].setToggleState (true, juce::dontSendNotification);
        };
        browser.onList = [safe = SafePointer (this)] (ListKind k, const Page& page) { if (safe != nullptr) safe->gotList (k, page); };
        browser.onTone = [safe = SafePointer (this)] (const Tone& t)
        {
            if (safe == nullptr) return;
            safe->details.show (t);
            safe->showDetails();
            safe->details.setStatus ({});
            safe->status ({});
        };
        browser.onFailed = [safe = SafePointer (this)] (const juce::String&) { if (safe != nullptr) safe->details.setStatus ("Could not read that tone."); };
        browser.onPicture = [safe = SafePointer (this)] (const juce::String& url, const juce::MemoryBlock& bytes)
        {
            if (safe == nullptr) return;
            safe->pictures.take (url, bytes);
            safe->grid.picturesChanged();
            safe->details.repaint();
            safe->repaint();
        };
        browser.onStatus = [safe = SafePointer (this)] (const juce::String& text) { if (safe != nullptr) safe->status (text); };
        browser.onDownloaded = [safe = SafePointer (this), loaded] (const juce::File& file, const Tone& tone, const Choice& choice)
        {
            const bool intoChannel = safe != nullptr && safe->loadNext;

            if (safe != nullptr)
                safe->loadNext = false;

            if (loaded) loaded (file, tone, choice, intoChannel);
            if (safe != nullptr) safe->details.setStatus ("Downloaded " + choice.modelName + " by " + tone.creator + ". It is in your NAM library, and loaded into the channel in use.");
        };

        rememberSize = connect;   // only the real window keeps its size; the checks must not write the player's settings
        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea : juce::Rectangle<int> (0, 0, 1600, 1000);
        const auto saved = rememberSize ? loadSize() : juce::Rectangle<int>();
        setSize (juce::jlimit (minWidth, juce::jmax (minWidth, area.getWidth() - 60), saved.isEmpty() ? 1120 : saved.getWidth()),
                 juce::jlimit (minHeight, juce::jmax (minHeight, area.getHeight() - 90), saved.isEmpty() ? 820 : saved.getHeight()));

        if (connect)
        {
            status ("Sign in on TONE3000 in your browser...");
            browser.start (settings);
        }
    }

    // For the checks: show sample data without touching the network.
    Pictures& samplePictures() { return pictures; }
    juce::Rectangle<int> tabBounds (int i) const { return tabs[i].getBounds(); }   // for the checks
    juce::String tabText (int i) const { return tabs[i].getButtonText(); }
    const ToneGrid& gridView() const { return grid; }
    const ToneDetails& detailsView() const { return details; }

    void showSample (const Person& me, ListKind k, std::vector<Listed> list, const Tone* openTone = nullptr)
    {
        user = me; signedIn = true; kind = k; tones[(int) k] = std::move (list); loaded[(int) k] = true; totalPages[(int) k] = 2; pageOf[(int) k] = 1;
        tabs[(int) k].setToggleState (true, juce::dontSendNotification);
        refreshGrid();

        if (openTone != nullptr) { details.show (*openTone); showDetails(); }
    }

    ~BrowseWindow() override { if (rememberSize && sizeChanged) saveSize(); }

    static constexpr int minWidth = 820, minHeight = 660;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::back());
        g.setColour (colours::line());
        g.drawLine (0.0f, 64.0f, (float) getWidth(), 64.0f);

        if (logo != nullptr)   // the full logo first, in the header of every list
            logo->drawWithin (g, juce::Rectangle<float> (20.0f, 16.0f, 190.0f, 32.0f), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid, 1.0f);

        if (signedIn)
        {
            auto r = juce::Rectangle<int> (getWidth() - 20 - 190, 16, 190, 32);
            drawRound (g, pictures.get (user.avatarUrl), r.removeFromRight (32), user.name);
            r.removeFromRight (8);
            g.setColour (colours::ink());
            g.setFont (face (fd::Face::Bold, 14.5f));
            g.drawText ("@" + user.name, r, juce::Justification::centredRight, true);
        }

        g.setColour (colours::dim());
        g.setFont (face (fd::Face::Medium, 12.5f));
        g.drawText (statusText, 20, getHeight() - 28, getWidth() - 40, 22, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        int x = 20;

        for (auto& b : tabs)   // wide enough for the name and the round marker before it (a tab that is too narrow loses its marker)
        {
            const int w = (int) fd::textWidth (fd::font (fd::Face::SemiBold, 13.0f, 0.02f), b.getButtonText()) + 28 + 18;
            b.setBounds (x, 76, w, 32);
            x += w + 6;
        }

        browse.setBounds (getWidth() - 20 - 190, 76, 190, 32);
        const auto body = juce::Rectangle<int> (0, 120, getWidth(), getHeight() - 120 - 32);
        viewport.setBounds (body);
        grid.setWidth (viewport.getMaximumVisibleWidth());
        details.setBounds (body);

        if (rememberSize && getWidth() > 0)
        {
            sizeChanged = true;
            startTimer (600);
        }
    }

    void parentHierarchyChanged() override
    {
        if (madeResizable || getParentComponent() == nullptr)
            return;

        madeResizable = true;
        juce::MessageManager::callAsync ([safe = SafePointer (this)]   // after the window around this has finished opening
        {
            if (safe == nullptr)
                return;

            if (auto* window = safe->findParentComponentOfClass<juce::ResizableWindow>())
            {
                window->setResizable (true, false);
                window->setResizeLimits (minWidth, minHeight, 4000, 3000);
            }
        });
    }

private:
    using SafePointer = juce::Component::SafePointer<BrowseWindow>;

    struct BrowseButton : juce::TextButton
    {
        BrowseButton() : juce::TextButton ("Browse TONE3000") { mark = brand::t3kMark(); }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (down ? colours::gold().darker (0.3f) : over ? colours::gold().brighter (0.15f) : colours::gold());
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (juce::Colour (0xff17100a));
            g.setFont (fd::font (fd::Face::Bold, 14.0f));
            auto inner = getLocalBounds().reduced (10, 0);

            if (mark != nullptr)   // the compact T3K mark: the full logo is already in the header of this window
                mark->drawWithin (g, inner.removeFromLeft (40).toFloat().reduced (0, 7), juce::RectanglePlacement::centred, 1.0f);

            g.drawText ("Browse TONE3000", inner, juce::Justification::centred);
        }

        std::unique_ptr<juce::Drawable> mark;
    };

    void timerCallback() override { stopTimer(); if (sizeChanged) saveSize(); }

    static juce::File sizeFile() { return Settings::file().getSiblingFile ("tone3000-window.txt"); }

    static juce::Rectangle<int> loadSize()
    {
        const auto parts = juce::StringArray::fromTokens (sizeFile().loadFileAsString(), " ", "");
        return parts.size() == 2 && parts[0].getIntValue() >= minWidth && parts[1].getIntValue() >= minHeight ? juce::Rectangle<int> (parts[0].getIntValue(), parts[1].getIntValue()) : juce::Rectangle<int>();
    }

    void saveSize()
    {
        sizeChanged = false;
        sizeFile().getParentDirectory().createDirectory();
        sizeFile().replaceWithText (juce::String (getWidth()) + " " + juce::String (getHeight()));
    }

    void status (const juce::String& text) { statusText = text; repaint (0, getHeight() - 30, getWidth(), 30); }

    void openTab (ListKind k)
    {
        kind = k;
        showList();

        if (loaded[(int) k])
        {
            refreshGrid();
            return;
        }

        status ("Loading " + juce::String (tabs[(int) k].getButtonText()).toLowerCase() + "...");
        pageOf[(int) k] = 0;
        browser.requestList (k, 1);
    }

    void gotList (ListKind k, const Page& page)
    {
        auto& all = tones[(int) k];

        if (page.page <= 1)
            all.clear();

        all.insert (all.end(), page.tones.begin(), page.tones.end());
        pageOf[(int) k] = page.page;
        totalPages[(int) k] = page.totalPages;
        loaded[(int) k] = true;

        if (k == kind)
        {
            status (all.empty() ? "Nothing here yet. Use Browse TONE3000 to find tones." : juce::String());
            refreshGrid();
        }
    }

    void refreshGrid()
    {
        grid.setWidth (viewport.getMaximumVisibleWidth());
        grid.setTones (tones[(int) kind], pageOf[(int) kind] < totalPages[(int) kind]);
    }

    void openDetails (const Listed& l)
    {
        details.showLoading (l);
        showDetails();
        details.setStatus ({});
        browser.requestTone (l.id);
    }

    void showDetails() { viewport.setVisible (false); details.setVisible (true); }
    void showList() { details.setVisible (false); viewport.setVisible (true); }

    Pictures pictures;
    tone3000::Browser browser;
    std::unique_ptr<juce::Drawable> logo, mark;
    juce::TextButton tabs[5];
    BrowseButton browse;
    juce::Viewport viewport;
    ToneGrid grid;
    ToneDetails details;
    Person user;
    bool signedIn = false, loadNext = false, rememberSize = false, sizeChanged = false, madeResizable = false;
    ListKind kind = ListKind::favorites;
    std::vector<Listed> tones[5];
    int pageOf[5] = {}, totalPages[5] = { 1, 1, 1, 1, 1 };
    bool loaded[5] = {};
    juce::String statusText;
};
}
