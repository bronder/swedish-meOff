/*
    Tone3000Downloads.h -- what the player sees when a whole pack of TONE3000 captures is downloaded:

      * PackChooser: before anything is fetched, how many captures the pack holds and which of them the player already has
        (those start unticked), a filter, All / None / Only new, and a Download button that says how many;
      * DownloadWindow: pack name, "37 of 200", a moving bar, the file in hand, a note when TONE3000 asked us to slow down,
        the files that failed with Retry failed, and Cancel. Closing it does not stop the download;
      * LibraryNotifier: tells the library windows something arrived, at most once every two seconds, so a long download
        does not make them rescan the whole library for every file.

    Header-only, like the rest of the browser. The download itself is tone3000::Session (Tone3000.h).
*/
#pragma once

#include "Foundry.h"
#include "../Tone3000.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace tone3000::ui
{
namespace dl
{
namespace fd = ::ui::fd;

inline juce::Colour back()  { return juce::Colour (0xff12100c); }
inline juce::Colour line()  { return juce::Colour (0xff3a2f17); }

/** A window of its own, not modal: the rest of the app stays playable while it is open. Closing only hides the window's owner's reference. */
class Frame : public juce::DocumentWindow
{
public:
    Frame (const juce::String& title, juce::Component* content, int w, int h, int minW, int minH, bool resizable)
        : juce::DocumentWindow (title, back(), juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (content, false);
        setResizable (resizable, false);

        if (resizable)
            setResizeLimits (minW, minH, 4000, 3000);

        centreWithSize (w, h);
        setVisible (true);
        toFront (true);
    }

    std::function<void()> onClose;
    void closeButtonPressed() override { if (onClose) onClose(); else setVisible (false); }
};

/** Tells the library windows about new files, the first at once and the rest together every two seconds. */
class LibraryNotifier : private juce::Timer
{
public:
    explicit LibraryNotifier (std::function<void()> fireNow) : fire (std::move (fireNow)) {}
    ~LibraryNotifier() override { stopTimer(); }

    void poke()
    {
        if (isTimerRunning())
            pending = true;
        else
        {
            fire();
            startTimer (2000);
        }
    }

    void flush() { stopTimer(); pending = false; fire(); }

private:
    void timerCallback() override
    {
        if (pending) { pending = false; fire(); }
        else stopTimer();
    }

    std::function<void()> fire;
    bool pending = false;
};

inline juce::String durationText (int seconds)
{
    if (seconds < 90)
        return juce::String (juce::jmax (1, seconds)) + " seconds";

    return "about " + juce::String ((seconds + 30) / 60) + " minutes";
}

//==============================================================================
/** Which captures of a pack to download. */
class PackChooser : public juce::Component, private juce::ListBoxModel
{
public:
    /** `haveIt` says whether a capture is already in the library. `done` gets the indexes to download ({} for Cancel). */
    PackChooser (const Tone& t, std::function<bool (const Choice&)> haveIt, std::function<void (std::vector<int>)> done)
        : tone (t), finish (std::move (done))
    {
        for (const auto& m : tone.models)
        {
            names.add (m.modelName + (m.size.isNotEmpty() ? "  (" + m.size + ")" : juce::String()) + "  A" + juce::String (m.architecture));
            have.push_back (haveIt ? haveIt (m) : false);
            ticked.push_back (! have.back());
            owned += have.back() ? 1 : 0;
        }

        list.setModel (this);
        list.setRowHeight (28);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff0b0a07));
        list.setColour (juce::ListBox::outlineColourId, line());
        list.setOutlineThickness (1);
        addAndMakeVisible (list);

        filter.setTextToShowWhenEmpty ("Filter by name", fd::creamDim());
        filter.setFont (fd::font (fd::Face::Medium, 14.0f));
        filter.onTextChange = [this] { rebuildShown(); };
        addAndMakeVisible (filter);

        for (auto* b : { &allButton, &noneButton, &newButton })
            addAndMakeVisible (*b);

        allButton.onClick = [this] { for (int i : shown) ticked[(size_t) i] = true; refresh(); };
        noneButton.onClick = [this] { for (int i : shown) ticked[(size_t) i] = false; refresh(); };
        newButton.onClick = [this] { for (int i : shown) ticked[(size_t) i] = ! have[(size_t) i]; refresh(); };

        addAndMakeVisible (go);
        addAndMakeVisible (cancel);
        go.onClick = [this] { finishWith (true); };
        cancel.onClick = [this] { finishWith (false); };

        rebuildShown();
        setSize (700, 620);
    }

    /** Closing the window counts as Cancel. */
    void cancelled() { finishWith (false); }

    int tickedCount() const { int n = 0; for (bool t : ticked) n += t ? 1 : 0; return n; }
    std::vector<int> picks() const { std::vector<int> r; for (size_t i = 0; i < ticked.size(); ++i) if (ticked[i]) r.push_back ((int) i); return r; }
    void setTicked (size_t i, bool on) { ticked[i] = on; refresh(); }
    int modelCount() const { return (int) ticked.size(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (back());
        auto r = getLocalBounds().reduced (24, 20);

        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::Bold, 22.0f));
        g.drawText (tone.title, r.removeFromTop (30), juce::Justification::centredLeft, true);

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawText ("by " + tone.creator + "   -   " + licenceText (tone.licence), r.removeFromTop (22), juce::Justification::centredLeft, true);
        r.removeFromTop (10);

        const int n = modelCount(), pick = tickedCount();
        g.setColour (fd::gold());
        g.setFont (fd::font (fd::Face::SemiBold, 15.0f));
        g.drawText (juce::String (n) + (n == 1 ? " capture" : " captures") + " in this pack"
                        + (owned > 0 ? "   -   " + juce::String (owned) + " already in your library" : juce::String()),
                    r.removeFromTop (24), juce::Justification::centredLeft, true);

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        const int seconds = (int) (pick * 1.2);
        g.drawFittedText (pick == 0 ? juce::String ("Tick the captures you want.")
                                    : pick > 10 ? "Downloads go at about one a second to stay inside TONE3000's request limit, so " + juce::String (pick) + " take " + durationText (seconds)
                                                       + ". You can keep playing while they arrive."
                                                : juce::String ("They arrive in your NAM library.  The ones you already have are left as they are unless you tick them."),
                          r.removeFromTop (36), juce::Justification::topLeft, 2, 1.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 20);
        r.removeFromTop (30 + 22 + 10 + 24 + 36);
        r.removeFromTop (6);
        auto top = r.removeFromTop (32);
        newButton.setBounds (top.removeFromRight (104));
        top.removeFromRight (6);
        noneButton.setBounds (top.removeFromRight (64));
        top.removeFromRight (6);
        allButton.setBounds (top.removeFromRight (64));
        top.removeFromRight (10);
        filter.setBounds (top);
        r.removeFromTop (8);
        auto bottom = r.removeFromBottom (40);
        cancel.setBounds (bottom.removeFromRight (110));
        bottom.removeFromRight (10);
        go.setBounds (bottom.removeFromRight (220));
        r.removeFromBottom (10);
        list.setBounds (r);
    }

private:
    void finishWith (bool download)
    {
        if (finished)
            return;

        finished = true;

        if (finish)
            finish (download ? picks() : std::vector<int>());
    }

    void rebuildShown()
    {
        shown.clear();
        const auto text = filter.getText().trim();

        for (int i = 0; i < names.size(); ++i)
            if (text.isEmpty() || names[i].containsIgnoreCase (text))
                shown.push_back (i);

        list.updateContent();
        list.repaint();
        refresh();
    }

    void refresh()
    {
        const int pick = tickedCount();
        go.setButtonText (pick == 0 ? juce::String ("Download") : pick == 1 ? juce::String ("Download 1 capture") : "Download " + juce::String (pick) + " captures");
        go.setEnabled (pick > 0);
        list.repaint();
        repaint();
    }

    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) shown.size())
            return;

        const int i = shown[(size_t) row];
        g.setColour (line().withAlpha (0.6f));
        g.fillRect (0, h - 1, w, 1);

        const auto box = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ 22.0f, (float) h * 0.5f });
        g.setColour (juce::Colour (0xff1b1810));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (fd::creamDim());
        g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.2f);

        if (ticked[(size_t) i])
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 3.5f, box.getCentreY());
            tick.lineTo (box.getX() + 6.5f, box.getBottom() - 4.0f);
            tick.lineTo (box.getRight() - 3.0f, box.getY() + 4.0f);
            g.setColour (fd::gold());
            g.strokePath (tick, juce::PathStrokeType (2.0f));
        }

        int textRight = w - 12;

        if (have[(size_t) i])
        {
            const int bw = 86;
            auto badge = juce::Rectangle<int> (w - 12 - bw, (h - 18) / 2, bw, 18);
            g.setColour (line());
            g.fillRoundedRectangle (badge.toFloat(), 9.0f);
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::SemiBold, 10.5f));
            g.drawText ("IN LIBRARY", badge, juce::Justification::centred);
            textRight = badge.getX() - 10;
        }

        g.setColour (have[(size_t) i] ? fd::creamDim() : fd::cream());
        g.setFont (fd::font (fd::Face::Medium, 13.5f));
        g.drawText (names[i], 42, 0, textRight - 42, h, juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (row >= 0 && row < (int) shown.size())
            setTicked ((size_t) shown[(size_t) row], ! ticked[(size_t) shown[(size_t) row]]);
    }

    Tone tone;
    std::function<void (std::vector<int>)> finish;
    juce::StringArray names;
    std::vector<bool> have, ticked;
    std::vector<int> shown;
    int owned = 0;
    bool finished = false;
    juce::ListBox list;
    juce::TextEditor filter;
    juce::TextButton allButton { "All" }, noneButton { "None" }, newButton { "Only new" }, go { "Download" }, cancel { "Cancel" };
};

//==============================================================================
class DownloadWindow : public juce::Component, private juce::Timer, private juce::ListBoxModel
{
public:
    DownloadWindow (std::function<void()> cancelDownload, std::function<void()> retry)
        : onCancel (std::move (cancelDownload)), onRetry (std::move (retry))
    {
        failedList.setModel (this);
        failedList.setRowHeight (24);
        failedList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff0b0a07));
        failedList.setColour (juce::ListBox::outlineColourId, line());
        failedList.setOutlineThickness (1);
        addChildComponent (failedList);
        addAndMakeVisible (cancelButton);
        addChildComponent (retryButton);
        cancelButton.onClick = [this]
        {
            if (p.finished || p.total == 0)
            {
                if (! p.failures.empty() && onCancel)   // done with the failures: the download stops waiting for a retry
                    onCancel();

                if (onClosed) onClosed();
            }
            else if (onCancel)
                onCancel();
        };
        retryButton.onClick = [this] { if (onRetry) onRetry(); };
        setSize (600, 420);
        startTimerHz (30);
    }

    std::function<void()> onClosed;   // the Close button: the owner hides or deletes the window

    void update (const Progress& progress)
    {
        p = progress;
        cancelButton.setButtonText (p.finished ? (p.failed > 0 ? "Done" : "Close") : "Cancel download");
        retryButton.setVisible (p.finished && ! p.cancelled && p.failed > 0);
        retryButton.setButtonText ("Retry " + juce::String (p.failed) + " failed");
        failedList.setVisible (! p.failures.empty());
        failedList.updateContent();
        resized();
        repaint();
    }

    const Progress& shown() const { return p; }
    float barFill() const { return p.total > 0 ? (float) p.handled() / (float) p.total : 0.0f; }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (back());
        auto r = getLocalBounds().reduced (28, 22);

        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::Bold, 22.0f));
        g.drawText (p.pack.isEmpty() ? juce::String ("TONE3000 download") : p.pack, r.removeFromTop (30), juce::Justification::centredLeft, true);

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawText (p.creator.isNotEmpty() ? "by " + p.creator : juce::String(), r.removeFromTop (20), juce::Justification::centredLeft, true);
        r.removeFromTop (14);

        auto count = r.removeFromTop (46);
        g.setColour (fd::gold());
        g.setFont (fd::font (fd::Face::Bold, 36.0f));
        g.drawText (juce::String (p.handled()) + " of " + juce::String (p.total), count.removeFromLeft (count.getWidth() - 90), juce::Justification::centredLeft, false);
        g.setFont (fd::font (fd::Face::SemiBold, 20.0f));
        g.setColour (fd::creamDim());
        g.drawText (juce::String (juce::roundToInt (barFill() * 100.0f)) + "%", count, juce::Justification::centredRight, false);

        r.removeFromTop (6);
        drawBar (g, r.removeFromTop (16).toFloat());
        r.removeFromTop (12);

        g.setFont (fd::font (fd::Face::Medium, 13.5f));

        if (p.waiting.isNotEmpty())
        {
            g.setColour (fd::emberText());
            g.drawText (p.waiting, r.removeFromTop (22), juce::Justification::centredLeft, true);
        }
        else if (p.finished)
        {
            g.setColour (p.failed > 0 ? fd::emberText() : fd::cream());
            g.drawText (p.cancelled ? "Cancelled. What arrived is in your library." : p.failed > 0 ? "Finished, but some files did not come down." : "Finished.", r.removeFromTop (22), juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour (fd::cream());
            g.drawText (p.current.isNotEmpty() ? "Now: " + p.current : juce::String ("Starting..."), r.removeFromTop (22), juce::Justification::centredLeft, true);
        }

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.drawText (juce::String (p.done) + " downloaded   -   " + juce::String (p.skipped) + " already had   -   " + juce::String (p.failed) + " failed",
                    r.removeFromTop (20), juce::Justification::centredLeft, true);

        if (p.failures.empty() && ! p.finished)
        {
            r.removeFromTop (10);
            g.drawFittedText ("You can close this window: the download carries on in the background while you play. Captures you already have are not fetched again.",
                              r.removeFromTop (40), juce::Justification::topLeft, 2, 1.0f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (28, 22);
        auto bottom = r.removeFromBottom (40);
        cancelButton.setBounds (bottom.removeFromRight (150));
        bottom.removeFromRight (10);
        retryButton.setBounds (bottom.removeFromRight (170));
        r.removeFromBottom (10);

        if (failedList.isVisible())
            failedList.setBounds (r.removeFromBottom (juce::jmin (r.getHeight() - 150, 130)));
    }

private:
    void drawBar (juce::Graphics& g, juce::Rectangle<float> bar)
    {
        g.setColour (juce::Colour (0xff0b0a07));
        g.fillRoundedRectangle (bar, bar.getHeight() * 0.5f);
        g.setColour (line());
        g.drawRoundedRectangle (bar.reduced (0.5f), bar.getHeight() * 0.5f, 1.0f);

        const float filled = juce::jmax (p.total > 0 && ! p.finished ? bar.getHeight() : 0.0f, bar.getWidth() * barFill());

        if (filled <= 0.0f)
            return;

        auto fill = bar.withWidth (filled).reduced (2.0f);
        juce::Path clip;
        clip.addRoundedRectangle (fill, fill.getHeight() * 0.5f);
        g.saveState();
        g.reduceClipRegion (clip);
        g.setGradientFill (juce::ColourGradient (fd::goldHi(), fill.getX(), fill.getY(), fd::goldLo(), fill.getX(), fill.getBottom(), false));
        g.fillRect (fill);

        if (! p.finished)   // stripes that keep moving while the download does: it is plainly not frozen
        {
            g.setColour (juce::Colours::black.withAlpha (0.18f));

            for (float x = fill.getX() - 24.0f + std::fmod (phase, 24.0f); x < fill.getRight(); x += 24.0f)
                g.drawLine (x, fill.getBottom(), x + 10.0f, fill.getY(), 6.0f);
        }

        g.restoreState();
    }

    void timerCallback() override
    {
        if (! p.finished)
        {
            phase += 0.6f;
            repaint();
        }
    }

    int getNumRows() override { return (int) p.failures.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) p.failures.size())
            return;

        g.setColour (fd::emberText());
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.drawText (p.failures[(size_t) row].second, 10, 0, w - 20, h, juce::Justification::centredLeft, true);
    }

    std::function<void()> onCancel, onRetry;
    Progress p;
    float phase = 0.0f;
    juce::ListBox failedList;
    juce::TextButton cancelButton { "Cancel download" }, retryButton { "Retry failed" };
};

/** The progress window in its own non-modal frame. */
class DownloadFrame : public Frame
{
public:
    DownloadFrame (std::function<void()> cancel, std::function<void()> retry)
        : Frame ("TONE3000 download", new DownloadWindow (std::move (cancel), std::move (retry)), 600, 420, 520, 360, true)
    {
        view = dynamic_cast<DownloadWindow*> (getContentComponent());
        view->onClosed = [this] { setVisible (false); };
        onClose = [this] { setVisible (false); };   // closing the window does not stop the download
    }

    void update (const Progress& p) { view->update (p); }
    void show() { setVisible (true); toFront (true); }
    DownloadWindow* content() const { return view; }

private:
    DownloadWindow* view = nullptr;
};
}
}
