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
/** The amp itself, drawn behind the amp head's faceplate: black tolex with gold piping, a handle, feet and a grille cloth. The faceplate (AmpPage in
    head mode) is placed at `facePlate` in this component's coordinates. */
class AmpBackdrop : public juce::Component
{
public:
    static constexpr int width = 1200, height = 516;
    static inline const juce::Rectangle<int> facePlate { 0, 236, 1200, 140 };

    void paint (juce::Graphics&) override;
    void resized() override;

    /** The black and steel unit (a channel playing a NAM profile) instead of the gold head. */
    void setNam (bool on) { if (nam != on) { nam = on; repaint(); } }

    /** Where the NAM unit's glass display is, in this component's coordinates. */
    static inline const juce::Rectangle<int> display { 110, 64, 980, 166 };

private:
    bool nam = false;
};

/** The first thing on the Amp tab: per channel, which amp it plays (the built-in preamp or a NAM profile). The channel in use is lit; clicking
    a card picks that channel (the same thing as the amp's lever), clicking a half of its switch sets the source and picks the channel too. */
class SourceBar : public juce::Component,
                  public juce::SettableTooltipClient,
                  private juce::Timer
{
public:
    explicit SourceBar (AmpProcessor&);
    ~SourceBar() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

private:
    void timerCallback() override;
    juce::Rectangle<float> card (int i) const;
    juce::Rectangle<float> half (int i, int side) const;   // side 0 = built-in, 1 = NAM

    AmpProcessor& processor;
    int channel = 0;
    bool nam[2] = { false, false }, loaded[2] = { false, false };
};

/** What the NAM unit's display shows and does: the profile on the channel in use, previous and next, the library, TONE3000, the cab choice and the level match. */
class NamFace : public juce::Component,
                public juce::SettableTooltipClient,
                private juce::Timer
{
public:
    NamFace (AmpProcessor&, std::function<void (int, const juce::File&)> load);
    ~NamFace() override;

    std::function<void()> onLibrary, onBrowse;

    void paint (juce::Graphics&) override;
    void resized() override;
    void setChannel (int c);
    void setBrowseStatus (const juce::String& text, bool busy);   // what the TONE3000 flow says; shown on the display, and the button becomes Cancel while it runs

private:
    void timerCallback() override;
    void step (int direction);
    void layoutFor (bool hasProfile);

    AmpProcessor& processor;
    std::function<void (int, const juce::File&)> loadInto;
    int channel = 0;
    bool hasProfile = false, loading = false;
    juce::String path, error, browseText;
    bool browsing = false;
    juce::Image toneImage;      // the picture of the tone when the profile came from TONE3000 (kept beside the model when it was downloaded)
    bool fromTone3000 = false;   // shows TONE3000's T3K mark
    juce::TextButton prev { "<" }, next { ">" }, library { "My profiles..." }, browse { "TONE3000" };
    juce::TextButton match { "Match levels" };
    juce::TextButton calib { "Calibrate" };
    juce::Slider calibRef;   // the interface's full-scale level, dBu
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> calibAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> calibRefAttachment;
    bool calibUnknown = false;
    juce::String calibText;   // what the display says about calibration for the profile on this channel
    juce::TextButton gateOn { "Noise gate" }, clearButton { "X" };
    juce::Slider gateThreshold;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> gateAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gateThresholdAttachment;
    juce::ComboBox cab;
    std::unique_ptr<juce::ComboBoxParameterAttachment> cabAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> matchAttachment;
};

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
                      public juce::TooltipClient,
                      private juce::Timer
{
public:
    juce::String getTooltip() override;   // the whole name of the profile under the mouse
    ProfilesPanel (AmpProcessor&, std::function<void (int, const juce::File&)> loadInto);
    ~ProfilesPanel() override;

    std::function<void()> onLibrary, onBrowse;

    /** Strip: a slim wide bar under the amp head (the favourites as chips, what is loaded, the buttons) instead of the boxed panel. */
    void setStrip (bool on) { strip = on; resized(); repaint(); }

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
    juce::TextButton source[2] { juce::TextButton ("NAM"), juce::TextButton ("NAM") };   // strip: per channel, the built-in preamp (off) or the loaded profile (on)
    std::unique_ptr<juce::ParameterAttachment> sourceAttachment[2];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> matchAttachment;
    juce::Array<namlib::Entry> favourites;
    juce::Rectangle<int> listArea;
    int firstRow = 0, rescanTicks = 0;
    juce::String loadedNames[2];
    bool followChannel = true, strip = false;
    juce::Rectangle<int> chipRect (int i) const;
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
    /** Both: the old single row, jacks and the amp gap. Pre / Post: one side of the amp only, large, for its own tab. */
    enum class Mode { Both, Pre, Post };
    explicit PedalBoard (AmpProcessor&, Mode = Mode::Both);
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

    void showAddMenu (bool beforeAmp);   // the lists of pedals to add and the right-click menu of one pedal (public so the picture tool can open them)
    void showCardMenu (int block);

private:
    class Card;
    friend class Card;

    void changeListenerCallback (juce::ChangeBroadcaster*) override { layoutCards(); }
    void timerCallback() override;
    void layoutCards();
    void say (const juce::String&);
    bool visibleOnBoard (int block) const;
    int dropBefore (juce::Point<int> where, int dragged) const;   // the block the dragged one would go in front of (the amp for the end of the front group, -1 for the very end)
    void dropAt (int block, juce::Point<int> where);

    AmpProcessor& processor;
    Mode mode;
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
