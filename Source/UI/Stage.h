/*
    Stage.h -- the main screen's own parts, in the order they sit on it:

      the amp head (AmpPage in head-only mode, see Pages.h), then a row of three black panels (the cab, the profiles, the EQ), then
      the pedalboard: eight stomp boxes, four before the amp and four after the cab, joined by cables.

    The pedalboard is a view over the chain order (blocks::Order) like the old strip was, so saved rigs and orders load exactly as before.
    Click a pedal's name to open it large, click its footswitch to switch it on or off, drag it to move it (within its group or into the other),
    right-click for more. The "+" after each group brings a pedal that was taken off the board back.
*/
#pragma once

#include "Foundry.h"
#include "Pages.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace ui
{
/** The cab: the speakers, which IRs are loaded, how the cab behaves under a NAM profile, the IR blend. "Open" opens the full cab page. */
class CabPanel : public juce::Component,
                 private juce::Timer
{
public:
    explicit CabPanel (AmpProcessor&);
    ~CabPanel() override;

    std::function<void()> onOpen;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void bindCabMode();

    AmpProcessor& processor;
    juce::TextButton onButton { "On" }, openButton { "IR files" };
    juce::ComboBox cabMode;
    fd::Knob mix;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
    std::unique_ptr<juce::ComboBoxParameterAttachment> cabModeAttachment;
    int boundChannel = -1;
    juce::String ir1, ir2;
    float blend = 0.0f;
    juce::Rectangle<int> chip1, chip2, speakers;
};

/** The profiles: your favourites (a click loads one into the channel chosen with the Load into switch), the library, level matching, TONE3000. */
class ProfilesPanel : public juce::Component,
                      private juce::Timer
{
public:
    ProfilesPanel (AmpProcessor&, std::function<void (int, const juce::File&)> loadInto);
    ~ProfilesPanel() override;

    std::function<void()> onLibrary, onBrowse;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void timerCallback() override;
    void rescan();
    int rowAt (juce::Point<int>) const;
    int targetChannel() const;

    AmpProcessor& processor;
    std::function<void (int, const juce::File&)> loadInto;
    juce::TextButton library { "My profiles..." }, browse { "TONE3000" }, match { "Match levels" }, ch1 { "Ch 1" }, ch2 { "Ch 2" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> matchAttachment;
    juce::Array<namlib::Entry> favourites;
    juce::Rectangle<int> listArea;
    int firstRow = 0, rescanTicks = 0;
    juce::String loadedNames[2];
    bool followChannel = true;
};

/** The ten-band EQ in miniature: a fader a band, the output level, on and reset. "Open" (the heading) opens the full page. */
class EqPanel : public juce::Component
{
public:
    explicit EqPanel (AmpProcessor&);
    ~EqPanel() override;

    std::function<void()> onOpen;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    class Fader;

    AmpProcessor& processor;
    juce::TextButton onButton { "On" }, resetButton { "Reset" };
    std::array<std::unique_ptr<Fader>, 10> faders;
    fd::Knob level;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
    juce::Rectangle<int> headingArea;
};

/** The pedalboard. */
class PedalBoard : public juce::Component,
                   private juce::ChangeListener,
                   private juce::Timer
{
public:
    explicit PedalBoard (AmpProcessor&);
    ~PedalBoard() override;

    std::function<void (int block)> onOpen;                 // a pedal's name was clicked
    std::function<void (const juce::String&)> onStatus;     // what the status line under the board should say ("" = its default)

    void setSelected (int block) { selected = block; repaint(); }
    int getSelected() const { return selected; }

    /** For the checks: where a pedal is (empty if it is off the board), which side of the amp it is on, and the menus' actions. */
    juce::Rectangle<int> getCardBounds (int block) const;
    bool isBeforeAmp (int block) const;
    bool isOnBoard (int block) const;
    void takeOff (int block);
    void putBack (int block, bool beforeAmp);
    juce::Rectangle<int> getPlusBounds (bool beforeAmp) const { return plus[beforeAmp ? 0 : 1]; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override { layoutCards(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { if (onStatus) onStatus ({}); }

private:
    class Card;
    friend class Card;

    void changeListenerCallback (juce::ChangeBroadcaster*) override { layoutCards(); }
    void timerCallback() override;
    void layoutCards();
    void say (const juce::String&);
    bool visibleOnBoard (int block) const;
    void showAddMenu (bool beforeAmp);
    void showCardMenu (int block);
    int dropBefore (juce::Point<int> where, int dragged) const;   // the block the dragged one would go in front of (the amp for the end of the front group, -1 for the very end)
    void dropAt (int block, juce::Point<int> where);

    AmpProcessor& processor;
    std::array<std::unique_ptr<Card>, blocks::Count> cards;
    std::vector<int> pre, post;                     // the blocks on the board, in order, before the amp and after the cab
    juce::Rectangle<int> plus[2], inJack, outJack, gap;
    int selected = -1;
    int signature = -1;

    // dragging
    int dragged = -1;
    juce::Point<int> dragPoint;
    int dropMarkX = -1;
};
}
