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

#include "Tone3000Brand.h"
#include "../Tone3000.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>

namespace tone3000::ui
{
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
        g.setFont (juce::FontOptions ((float) r.getHeight() * 0.55f, juce::Font::bold));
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
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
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
    g.setFont (juce::FontOptions (11.0f));
    g.drawFittedText (title, r.reduced (10, 8), juce::Justification::centredBottom, 2);
}

inline int pillWidth (const juce::String& text) { return 16 + (int) juce::GlyphArrangement::getStringWidth (juce::FontOptions (11.0f, juce::Font::bold), text); }

/** One grid of tones: picture, gear title, gear type, format, creator. Ends with the "discover more" card. */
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

            auto text = r.withTrimmedTop (pic.getHeight() + 8).reduced (10, 0);
            g.setColour (colours::ink());
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawFittedText (t.title, text.removeFromTop (34), juce::Justification::topLeft, 2);

            auto pills = text.removeFromTop (20);
            const auto gear = gearLabel (t.gear), format = formatLabel (t.format);
            drawPill (g, pills.removeFromLeft (pillWidth (gear)), gear, false);
            pills.removeFromLeft (4);
            drawPill (g, pills.removeFromLeft (pillWidth (format)), format, true);

            auto by = text.removeFromTop (30).withTrimmedTop (6);
            drawRound (g, pictures.get (t.creator.avatarUrl), by.removeFromLeft (20), t.creator.name);
            by.removeFromLeft (6);
            g.setColour (colours::dim());
            g.setFont (juce::FontOptions (12.0f));
            g.drawText ("@" + t.creator.name, by, juce::Justification::centredLeft);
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

private:
    static constexpr int cardW = 186, gap = 12, cardH = 124 + 8 + 34 + 20 + 30 + 12;

    int cardCount() const { return (int) tones.size() + (hasMore ? 1 : 0) + 1; }
    int columns() const { return juce::jmax (1, (width - gap) / (cardW + gap)); }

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
    void updateSize() { setSize (width, gap + ((cardCount() + columns() - 1) / columns()) * (cardH + gap)); }

    void drawTail (juce::Graphics& g, juce::Rectangle<int> r, bool more)
    {
        g.setColour (colours::gold());
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawFittedText (more ? "Show more" : "Discover more on TONE3000", r.reduced (16, 24).removeFromTop (60), juce::Justification::centred, 3);

        if (! more)
        {
            g.setColour (colours::dim());
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText ("Browse the whole library on TONE3000's own site", r.reduced (16), juce::Justification::centredBottom, 3);
        }
    }

    Pictures& pictures;
    std::vector<Listed> tones;
    bool hasMore = false;
    int width = 600, hover = -1;
};

/** One tone in detail: picture, title, gear type, format, creator, description and the model selector. */
class ToneDetails : public juce::Component
{
public:
    explicit ToneDetails (Pictures& p) : pictures (p)
    {
        addAndMakeVisible (back);
        addAndMakeVisible (models);
        addAndMakeVisible (download);
        addAndMakeVisible (readMore);
        addAndMakeVisible (tickView);
        addAndMakeVisible (allButton);
        addAndMakeVisible (noneButton);
        tickView.setViewedComponent (&tickBox, false);
        tickView.setScrollBarsShown (true, false);
        allButton.onClick = [this] { for (auto* t : ticks) t->setToggleState (true, juce::dontSendNotification); updateDownloadText(); };
        noneButton.onClick = [this] { for (auto* t : ticks) t->setToggleState (false, juce::dontSendNotification); updateDownloadText(); };
        models.onChange = [this] { updateDownloadText(); };
        back.onClick = [this] { if (onBack) onBack(); };
        download.onClick = [this]
        {
            if (! onDownload || models.getSelectedItemIndex() < 0)
                return;

            std::vector<int> picks { models.getSelectedItemIndex() };   // the one in the selector first: it is the one loaded into the channel

            for (int i = 0; i < ticks.size(); ++i)
                if (ticks[i]->getToggleState() && i != picks.front())
                    picks.push_back (i);

            onDownload (picks);
        };
        readMore.onClick = [this] { expanded = ! expanded; readMore.setButtonText (expanded ? "Show less" : "Read more"); repaint(); };
        readMore.setColour (juce::HyperlinkButton::textColourId, colours::gold());
        download.setEnabled (false);
        models.setTextWhenNothingSelected ("Loading models...");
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
        models.clear (juce::dontSendNotification);
        models.setTextWhenNothingSelected ("Loading models...");
        ticks.clear();
        download.setEnabled (false);
        expanded = false;
        readMore.setButtonText ("Read more");
        resized(); repaint();
    }

    void show (const Tone& t)
    {
        tone = t;
        loading = false;
        models.clear (juce::dontSendNotification);

        for (size_t i = 0; i < t.models.size(); ++i)
            models.addItem (t.models[i].modelName + (t.models[i].size.isNotEmpty() ? "  (" + t.models[i].size + ")" : juce::String()) + "  A" + juce::String (t.models[i].architecture), (int) i + 1);

        models.setSelectedItemIndex (0, juce::dontSendNotification);
        ticks.clear();

        for (size_t i = 0; i < t.models.size(); ++i)   // more than one model of a tone can be kept in one go
        {
            auto* box = ticks.add (new juce::ToggleButton (t.models[i].modelName + (t.models[i].size.isNotEmpty() ? "  (" + t.models[i].size + ")" : juce::String()) + "  A" + juce::String (t.models[i].architecture)));
            box->setColour (juce::ToggleButton::textColourId, colours::ink());
            box->setColour (juce::ToggleButton::tickColourId, colours::gold());
            box->onClick = [this] { updateDownloadText(); };
            tickBox.addAndMakeVisible (box);
        }

        updateDownloadText();
        const bool nam = t.format.isEmpty() || t.format == "nam";
        download.setEnabled (nam && ! t.models.empty());
        models.setTextWhenNothingSelected (t.models.empty() ? "No models to download" : juce::String());
        resized(); repaint();
    }

    void updateDownloadText()
    {
        int extra = 0;

        for (int i = 0; i < ticks.size(); ++i)
            if (ticks[i]->getToggleState() && i != models.getSelectedItemIndex())
                ++extra;

        download.setButtonText (extra == 0 ? juce::String ("Download and load") : "Download " + juce::String (extra + 1) + " models");
    }

    void setStatus (const juce::String& text) { status = text; repaint (statusArea); }
    const Tone& current() const { return tone; }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::back());
        const auto pic = juce::Rectangle<int> (20, 56, 240, 240);

        if (const auto* image = pictures.get (tone.imageUrl))
        {
            g.saveState();
            g.reduceClipRegion (pic);
            g.drawImage (*image, pic.toFloat(), juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::centred);
            g.restoreState();
        }
        else
            drawPlaceholder (g, pic, tone.gear, tone.title);

        g.setColour (colours::line());
        g.drawRect (pic, 1);

        if (mark != nullptr)   // the tone's origin: TONE3000's T3K mark on its picture, after the full logo in the header
            mark->drawWithin (g, juce::Rectangle<float> ((float) pic.getX() + 8.0f, (float) pic.getBottom() - 34.0f, 52.0f, 26.0f), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yBottom, 1.0f);

        auto right = juce::Rectangle<int> (284, 56, getWidth() - 284 - 24, 240);
        g.setColour (colours::ink());
        g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
        g.drawFittedText (tone.title, right.removeFromTop (60), juce::Justification::topLeft, 2);

        auto pills = right.removeFromTop (24);
        const auto gear = gearLabel (tone.gear), format = formatLabel (tone.format);
        drawPill (g, pills.removeFromLeft (pillWidth (gear)), gear, false);
        pills.removeFromLeft (6);
        drawPill (g, pills.removeFromLeft (pillWidth (format)), format, true);

        auto by = right.removeFromTop (40).withTrimmedTop (10);
        drawRound (g, pictures.get (tone.creatorAvatar), by.removeFromLeft (26), tone.creator);
        by.removeFromLeft (8);
        g.setColour (colours::dim());
        g.setFont (juce::FontOptions (14.0f));
        g.drawText ("@" + tone.creator, by, juce::Justification::centredLeft);

        right.removeFromTop (6);
        g.setColour (colours::gold());
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("DESCRIPTION", right.removeFromTop (16), juce::Justification::centredLeft);
        g.setColour (colours::ink());
        g.setFont (juce::FontOptions (13.0f));
        const auto text = loading ? juce::String ("Loading...") : tone.description.isNotEmpty() ? tone.description : juce::String ("The creator has not written a description.");
        g.drawFittedText (text, right.withHeight (expanded ? 150 : 56), juce::Justification::topLeft, expanded ? 9 : 3, 1.0f);

        g.setColour (colours::gold());
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("MODEL", 20, modelLabelY(), 200, 16, juce::Justification::centredLeft);

        g.setColour (colours::gold());
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("ALSO KEEP THESE IN YOUR LIBRARY (tick as many as you like)", 20, modelLabelY() + 58, getWidth() - 40, 16, juce::Justification::centredLeft);

        g.setColour (colours::dim());
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (loading ? juce::String() : licenceText (tone.licence), 20, modelLabelY() + 78 + 84, getWidth() - 40, 16, juce::Justification::topLeft, 1);

        g.setColour (juce::Colour (0xff8fd0ff));
        g.drawFittedText (status, statusArea, juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        back.setBounds (16, 14, 90, 28);
        readMore.setBounds (284, 56 + 60 + 24 + 40 + 6 + 16 + (expanded ? 150 : 56), 90, 20);
        models.setBounds (20, modelLabelY() + 20, juce::jmin (getWidth() - 200, 460), 30);
        download.setBounds (models.getRight() + 10, models.getY(), 150, 30);
        allButton.setBounds (getWidth() - 20 - 120, modelLabelY() + 56, 56, 20);
        noneButton.setBounds (getWidth() - 20 - 58, modelLabelY() + 56, 56, 20);
        tickView.setBounds (20, modelLabelY() + 78, getWidth() - 40, 80);
        const int columnWidth = juce::jmax (200, (tickView.getMaximumVisibleWidth()) / 2);

        for (int i = 0; i < ticks.size(); ++i)
            ticks[i]->setBounds ((i % 2) * columnWidth, (i / 2) * 26, columnWidth - 6, 24);

        tickBox.setSize (tickView.getMaximumVisibleWidth(), juce::jmax (80, ((ticks.size() + 1) / 2) * 26));
        statusArea = { 20, getHeight() - 32, getWidth() - 40, 28 };
    }

private:
    int modelLabelY() const { return 316; }

    Pictures& pictures;
    Tone tone;
    bool loading = false, expanded = false;
    juce::String status;
    juce::Rectangle<int> statusArea;
    juce::TextButton back { "< Back" }, download { "Download and load" }, allButton { "All" }, noneButton { "None" };
    juce::OwnedArray<juce::ToggleButton> ticks;
    juce::Viewport tickView;
    juce::Component tickBox;
    juce::ComboBox models;
    juce::HyperlinkButton readMore { "Read more", juce::URL() };
    std::unique_ptr<juce::Drawable> mark;
};

/** The window. Signs in (browser), shows the tone lists, and opens a tone's details. */
class BrowseWindow : public juce::Component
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

        setSize (860, 660);

        if (connect)
        {
            status ("Sign in on TONE3000 in your browser...");
            browser.start (settings);
        }
    }

    // For the checks: show sample data without touching the network.
    Pictures& samplePictures() { return pictures; }

    void showSample (const Person& me, ListKind k, std::vector<Listed> list, const Tone* openTone = nullptr)
    {
        user = me; signedIn = true; kind = k; tones[(int) k] = std::move (list); loaded[(int) k] = true; totalPages[(int) k] = 2; pageOf[(int) k] = 1;
        tabs[(int) k].setToggleState (true, juce::dontSendNotification);
        refreshGrid();

        if (openTone != nullptr) { details.show (*openTone); showDetails(); }
    }

    ~BrowseWindow() override = default;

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
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText ("@" + user.name, r, juce::Justification::centredRight);
        }

        g.setColour (colours::dim());
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (statusText, 20, getHeight() - 26, getWidth() - 40, 20, juce::Justification::centredLeft, 1);
    }

    void resized() override
    {
        int x = 20;

        for (auto& b : tabs)
        {
            b.setBounds (x, 76, 104, 30);
            x += 110;
        }

        browse.setBounds (getWidth() - 20 - 200, 76, 200, 30);
        const auto body = juce::Rectangle<int> (0, 116, getWidth(), getHeight() - 116 - 30);
        viewport.setBounds (body);
        grid.setWidth (viewport.getMaximumVisibleWidth());
        details.setBounds (body);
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
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            auto inner = getLocalBounds().reduced (10, 0);

            if (mark != nullptr)   // the compact T3K mark: the full logo is already in the header of this window
                mark->drawWithin (g, inner.removeFromLeft (40).toFloat().reduced (0, 7), juce::RectanglePlacement::centred, 1.0f);

            g.drawText ("Browse TONE3000", inner, juce::Justification::centred);
        }

        std::unique_ptr<juce::Drawable> mark;
    };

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
    bool signedIn = false, loadNext = false;
    ListKind kind = ListKind::favorites;
    std::vector<Listed> tones[5];
    int pageOf[5] = {}, totalPages[5] = { 1, 1, 1, 1, 1 };
    bool loaded[5] = {};
    juce::String statusText;
};
}
