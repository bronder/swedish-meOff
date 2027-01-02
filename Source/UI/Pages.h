/*
    Pages.h -- the controls and the full-size page behind each block of the chain.
*/
#pragma once

#include "../PluginProcessor.h"
#include "Foundry.h"
#include "Look.h"
#include "PedalLook.h"
#include "../Tone3000.h"
#include "../NamLibrary.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace ui
{
/** A rotary knob with its label, tied to one parameter. The value reads 0..10 unless a formatter says otherwise. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& parameterId, const juce::String& labelText,
          juce::Colour accent, std::function<juce::String (double)> format = {});

    void resized() override;

    /** Draws it as a physical knob: a cap of this colour, with ticks, pointer, label and value in `ink`. */
    void setSkin (juce::Colour cap, juce::Colour ink);

    juce::Slider slider;
    juce::Label label;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** A titled panel: a row of knobs, and optionally a control in the title bar. */
class GroupPanel : public juce::Component
{
public:
    GroupPanel (const juce::String& title, juce::Colour accent);

    Knob& addKnob (juce::AudioProcessorValueTreeState&, const juce::String& parameterId, const juce::String& labelText,
                   std::function<juce::String (double)> format = {});

    /** A component shown at the right of the title bar (not owned). */
    void setHeaderComponent (juce::Component* component, float widthInTitleHeights = 4.0f);

    /** At least this many knob positions, so a panel with one or two knobs doesn't blow them up. */
    void setMinimumSlots (int slots) { minimumSlots = slots; resized(); }

    juce::Colour getAccent() const { return accent; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::String title;
    juce::Colour accent;
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::Component* header = nullptr;
    float headerWidth = 4.0f;
    int minimumSlots = 1;
};

void paintPanel (juce::Graphics&, juce::Rectangle<int> area, const juce::String& title, juce::Colour accent, float titleHeight);

/** The page of one block of the chain. */
/** What the checks can do to the NAM library window (the window itself is private to Pages.cpp). */
struct NamLibraryProbe
{
    virtual ~NamLibraryProbe() = default;
    virtual int numProfilesShown() const = 0;
    virtual int numGroupsShown() const = 0;
    virtual void setSearch (const juce::String&) = 0;
    virtual void setFavoritesOnly (bool) = 0;
    virtual void selectProfile (const juce::String& model) = 0;
    virtual void toggleFavoriteOfSelected() = 0;
    virtual void loadSelectedInto (int channel) = 0;
    virtual void trashSelectedProfiles() = 0;
    virtual void addAll (const juce::Array<juce::File>&) = 0;
    virtual int sidebarWidth() const = 0;
    virtual int numSidebarRows() const = 0;
    virtual juce::Point<int> sidebarRowCentre (const juce::String& label) const = 0;   // in the window's coordinates; (-1, -1) when there is no such row
    virtual juce::Point<int> dividerCentre() const = 0;
    virtual void clickSidebar (const juce::String& label) = 0;   // what a click on that row of the sidebar does
    virtual void showSection (int section, const juce::String& folder) = 0;   // 0 whole library, 1 amps, 2 pedals, 3 type not set
    // The preset manager (the Presets section). group: 0 mine, 1 factory, 2 favourites. action: 0 star, 1 load, 2 rename, 3 copy, 4 up, 5 down.
    virtual void presetsShow (int group) = 0;
    virtual int presetsShown() const = 0;
    virtual juce::String presetKeyAt (int row) const = 0;
    virtual void presetsDo (const juce::String& key, int action) = 0;
    virtual void presetsRename (const juce::String& key, const juce::String& to) = 0;
    virtual void presetsSearch (const juce::String& text, int gainId) = 0;   // gainId 1 is all, 2 the first gain level
};

/** The NAM library window: loadInto (channel, file) puts a profile on a channel; channelInUse () says which one a double-click should use. */
/** Brings the library window to the profile that is loaded in the channel in use (selected, in view, its group open, its details showing). */
void showLoadedInNamLibrary (juce::DocumentWindow&);

/** The same window on its Cabinets section, for a cab slot (0 or 1): a double-click loads into that slot and the IR it has now is selected. */
void showCabinetsInNamLibrary (juce::DocumentWindow&, int slot);

/** The same window on its Presets section (the preset manager). */
void showPresetsInNamLibrary (juce::DocumentWindow&);

std::unique_ptr<juce::DocumentWindow> makeNamLibraryWindow (AmpProcessor&, std::function<void (int, const juce::File&)> loadInto, std::function<int()> channelInUse,
                                                            std::function<void()> openRecommended = {});

/** The recommended packs: a list of the tones worth having, which are installed, and a Download button for each that is not (one pack at a time).
    download (tone id) starts the same TONE3000 flow as Browse TONE3000; status () is what that flow last said. */
std::unique_ptr<juce::DocumentWindow> makeRecommendedPacksWindow (AmpProcessor&, std::function<void (const juce::String&, bool)> download, std::function<juce::String()> status);

class Page : public juce::Component
{
public:
    virtual ~Page() = default;
};

/** The amp page: two channels, the tone stack and a live tone curve, on the faceplate. Laid out on the design grid (see Foundry.h). */
class AmpPage : public Page,
                public juce::FileDragAndDropTarget,
                private juce::Timer
{
public:
    /** headOnly: just the control plate (the two channels, the pads, the tone stack, a Built-in | NAM switch and the profile name per channel),
        for the stage screen; the rest of the page (curve, profile buttons) is then left to the screen around it. */
    explicit AmpPage (AmpProcessor&, bool headOnly = false);
    ~AmpPage() override;

    void browseTone3000 (const juce::String& wantToneId = {}, bool cabinet = false);   // with an id: that tone only (the recommended list); without: TONE3000's catalogue   // the Browse TONE3000 button's action (its progress shows on the full page)
    void openLibrary();
    void openLibraryOnCabinets (int slot);   // the cab page's Load button
    void openLibraryOnPresets();             // the header's preset name: the preset manager
    void openRecommended();
    bool browseRunning() const { return tone3000Session != nullptr && tone3000Session->running(); }
    juce::String browseStatusText() const { return browseStatus; }   // what the TONE3000 flow last said (the Stage's NAM unit shows it too)
    void toggleMatchLevels();
    void loadProfile (int channel, const juce::File& file) { chooseProfile (channel, file); }

    /** Head mode: show the NAM unit's controls (the channel's input trim and level, and the tone) instead of the built-in amp's eight. */
    void setNamMode (bool nam, int channel);
    bool isHead() const { return head; }

    /** What the profile controls show for a channel (0 or 1), for the checks. */
    static inline bool announceErrors = true;   // a load error opens a message box (switched off by the tests)
    juce::String getProfileText (int channel) const { return rows[(size_t) channel].name.getText(); }
    void chooseProfile (int channel, const juce::File& file) { processor.loadNamProfile (channel, file); setSource (channel, true); }
    juce::DocumentWindow* showLibrary() { openLibrary(); return libraryWindow.get(); }   // for the checks
    juce::DocumentWindow* getLibraryWindow() const { return libraryWindow.get(); }
    juce::String getGainLabel (int channel) const { return inKnobs[(size_t) channel]->isVisible() ? inKnobs[(size_t) channel]->getTitle() : knobs[(size_t) (channel == 0 ? 0 : 2)]->getTitle(); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class ChannelPad;
    class ChannelSwitch;
    class ColorType;
    class PowerLed;

    AmpProcessor& processor;
    bool head = false;
    std::vector<std::unique_ptr<fd::Knob>> knobs;   // gain1 volume1 | gain2 volume2 | bass mid treble presence
    std::unique_ptr<ChannelPad> pad1, pad2;
    std::unique_ptr<ChannelSwitch> channelSwitch;
    std::unique_ptr<fd::Knob> colorKnob;            // Color: next to the tone knobs; 0 is off (the sound is untouched)
    std::unique_ptr<ColorType> colorType;           // its type (Tape, Tube, Exciter), under the knob
    std::unique_ptr<PowerLed> colorLed, gateLed;    // the lamp-buttons above Color (its on/off) and above Threshold (the noise gate's)
    std::array<std::unique_ptr<fd::Knob>, 2> inKnobs;   // each channel's NAM Input trim, in dB (plus or minus 20), in the place of its Gain knob while a profile plays
    std::unique_ptr<fd::Knob> gateKnob;             // the noise gate's Threshold, in dB, on the NAM unit (the Gate pedal's own knob)
    std::array<std::function<juce::String (double)>, 2> levelText;   // the Volume knobs' own readouts, put back when the head goes back to the gold amp
    float colorCentreX = 0.0f;
    bool namMode = false;
    int namChannel = 0;
    juce::Rectangle<float> glass, plate, infoPanel;
    float dividerA = 0.0f, dividerB = 0.0f, dividerC = 0.0f;

    void timerCallback() override { refreshProfiles(); }

    // Profiles (Neural Amp Modeler): per channel a Built-in | NAM switch, the file, how the cab behaves; one switch for level matching.
    struct Row
    {
        juce::TextButton builtIn { "Built-in" }, profile { "NAM" }, load { "Load..." }, clear { "x" };
        juce::ComboBox cabMode;
        juce::Label name;
        std::unique_ptr<juce::ParameterAttachment> sourceAttachment;
        std::unique_ptr<juce::ComboBoxParameterAttachment> cabAttachment;
        juce::String lastText;
    };

    void setSource (int channel, bool profileOn);
    void refreshProfiles();
    void chooseFile (int channel);
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    std::array<Row, 2> rows;
    juce::TextButton matchButton { "Match levels" };
    juce::TextButton libraryButton { "Library..." };
    std::unique_ptr<juce::DocumentWindow> libraryWindow, recommendedWindow;
    juce::TextButton browseButton { "Browse TONE3000" };
    juce::ComboBox browseKind;   // which kinds of tone TONE3000 shows: all, amp + cab, amp, pedal
    juce::HyperlinkButton creditLink { "Powered by TONE3000", juce::URL ("https://www.tone3000.com") };
    std::unique_ptr<tone3000::Session> tone3000Session;
    std::unique_ptr<juce::Component> packChooser, packProgress;   // the pack chooser and the download progress windows (Tone3000Downloads.h)
    juce::String browseStatus;
    int browseStatusAge = 0;
    void showTone3000Setup();
    std::unique_ptr<juce::ParameterAttachment> matchAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String captionText;
    juce::Rectangle<float> rowArea;
    std::array<juce::String, 2> shownError;   // the last load error each row has already told the user about
    std::array<std::function<juce::String (double)>, 2> gainText;   // the Gain knobs' own readouts, put back when a channel goes back to built-in
};

/** A stomp box (comp, boost, drive, delay, reverb) in the Foundry design: the enclosure, its knobs, a lamp and a footswitch that
    bypasses it, a column of text on the left and a live picture of what it does on the right. Delay adds tempo controls. */
class PedalPage : public Page,
                  private juce::Timer
{
public:
    PedalPage (AmpProcessor&, int block);
    ~PedalPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    class FootSwitch;
    void paintDesigned (juce::Graphics&);
    void layoutDesigned();
    juce::Rectangle<float> modeSelector() const;
    const pedallook::PedalSpec* spec = nullptr;
    float pedalScale = 1.0f;
    std::vector<int> faceKnobs, extraKnobs;
    std::unique_ptr<FootSwitch> foot2;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> foot2Attachment;

    void setUpDelayControls();
    void setUpTremoloControls();
    void setUpModulationControls();
    void updateTremoloControls();
    void setUpAttackSwitch();
    void updateDelayControls();
    void tapTempo();
    void timerCallback() override;
    void paintSideText (juce::Graphics&, juce::Rectangle<float> column, bool right);
    void paintPicture (juce::Graphics&, juce::Rectangle<float> glass);
    double knobValue (int index) const;

    AmpProcessor& processor;
    int block;
    bool wide = false;
    juce::Rectangle<float> pedal, glass, echoGlass;
    float extraTop = 0.0f;
    std::vector<std::unique_ptr<fd::Knob>> knobs;
    std::unique_ptr<fd::Knob> tempoKnob;
    std::unique_ptr<FootSwitch> foot;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;

    juce::ComboBox delayModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayModeAttachment;
    juce::TextButton syncButton { "Tempo" }, hostButton { "Host" }, tapButton { "Tap" };
    juce::ComboBox divisionBox;
    juce::TextButton attackSlow { "Slow" }, attackFast { "Fast" };
    juce::Rectangle<float> attackLabel;
    juce::RangedAudioParameter* attackParam = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attackAttachment;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divisionAttachment;
    std::vector<double> taps;
    juce::String lastReadout, lastSide;

    // The gate's "Set threshold": two seconds of quiet, then the Threshold goes just above the noise heard. The words under the button say what it did.
    juce::TextButton gateSetButton { "Set threshold" };
    juce::Rectangle<float> gateNoteArea;
    juce::String gateNote;
    int gateNoteTicks = 0;
    void pollGateSet();

    // The gate's picture: the last few seconds of what goes in and what comes out, in dB.
    static constexpr int gateTrace = 150;
    std::array<float, gateTrace> gateIn {}, gateOut {};
    int gateHead = 0;

    // The compressor's meter: how far it is pulling the level down (dB, the bar) and the most in the last 1.2 s (the mark).
    float compShown = 0.0f, compPeak = 0.0f;
    int compPeakHold = 0;

public:
    /** One 30-a-second step of the compressor's meter, from the processor's reading (the bar rises at once and falls at 30 dB a second; the mark holds the most for 1.2 s, then falls the same way). */
    void stepCompMeter (float reductionDb);
    float shownCompReductionDb() const { return compShown; }
    float shownCompPeakDb() const { return compPeak; }
};

/** A block made of one panel of knobs and an on/off switch: the pedals, the delay and the reverb. */
class EffectPage : public Page
{
public:
    EffectPage (AmpProcessor&, int block);
    void resized() override;

private:
    GroupPanel panel;
    juce::ToggleButton onButton { "On" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
};

/** A power switch with a lamp: lit red and "ON" when the block is working, dark and "OFF" when it is bypassed. */
class PowerButton : public juce::TextButton
{
public:
    PowerButton() : juce::TextButton ("On") {}

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = getToggleState();
        g.setColour (juce::Colour (over ? 0xff18181a : 0xff101011));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (on ? fd::lampOn().withAlpha (0.6f) : juce::Colour (0xff343438));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        const auto c = juce::Point<float> (r.getX() + 22.0f, r.getCentreY());

        if (on)
        {
            g.setGradientFill (juce::ColourGradient (fd::lampOn().withAlpha (0.55f), c.x, c.y, fd::lampOn().withAlpha (0.0f), c.x + 20.0f, c.y, true));
            g.fillEllipse (c.x - 20.0f, c.y - 20.0f, 40.0f, 40.0f);
        }

        g.setColour (on ? fd::lampOn() : juce::Colour (0xff3a2a28));
        g.fillEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.55f : 0.12f));
        g.fillEllipse (c.x - 4.0f, c.y - 5.0f, 5.0f, 4.0f);
        g.setColour (on ? fd::cream() : fd::creamDim().withAlpha (0.7f));
        g.setFont (fd::font (fd::Face::Bold, 14.0f, 0.1f));
        g.drawText (on ? "ON" : "OFF", r.withTrimmedLeft (40.0f), juce::Justification::centredLeft, false);
    }
};

/** The ten-band equaliser: a fader a band with its level meter, the response curve above them, and an output level knob. */
class EqPage : public Page,
               private juce::Timer
{
public:
    explicit EqPage (AmpProcessor&);
    ~EqPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct FaderLook : public juce::LookAndFeel_V4   // the faders only take the mouse; the page draws them
    {
        void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override {}
        int getSliderThumbRadius (juce::Slider&) override { return 0; }
    };

    void timerCallback() override;
    juce::Rectangle<float> slotBounds (size_t band) const;
    static constexpr float unitX = 54.0f, unitY = 40.0f;   // where the unit stands on the page

    AmpProcessor& processor;
    FaderLook faderLook;
    juce::Rectangle<float> curveGlass;
    PowerButton onButton;
    juce::TextButton resetButton { "Reset" };
    std::array<juce::Slider, 10> faders;
    std::array<float, 10> bandLevel {};   // smoothed band peaks, 0..1 on a decibel scale
    std::unique_ptr<fd::Knob> level;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
};

/** The cabinet: two IR slots, their blend, and the voicing after them. */
/** One line of the preset list as the search shows it: a heading (Favourites, Yours, Factory) or a preset with the list id the bar loads it by. */
struct PresetRow
{
    juce::String text;
    int id = 0;
    bool heading = false;
};

/** The rows with a "Favourites" section on top holding the rows whose ids are given (in that order), and the whole list after an "All" heading;
    the rows unchanged when none of the ids is in the list. */
std::vector<PresetRow> withFavouriteSection (std::vector<PresetRow> rows, const std::vector<int>& favouriteIds);

/** A drop-down whose list opens as a PresetSearch instead of a plain menu. */
class SearchableCombo : public juce::ComboBox
{
public:
    void showPopup() override;
    void mouseDown (const juce::MouseEvent&) override;

    /** Optional: the ids of the entries to list first, under a "Favourites" heading (the whole list follows under "All"). */
    std::function<std::vector<int>()> favouriteIds;

    /** Optional: when set, a click on the box calls this instead of dropping the searchable list (the cab page uses it to open the library window). */
    std::function<void()> takeOver;

    /** What the empty search box says. */
    juce::String searchHint { "Type to find a preset" };

    /** True while this list's search box is on screen (the checks read it). */
    bool isSearchOpen() const { return openBox != nullptr; }
    void closeSearch() { if (auto* box = dynamic_cast<juce::CallOutBox*> (openBox.getComponent())) box->dismiss(); }

private:
    juce::Component::SafePointer<juce::Component> openBox;
    bool blockReopen = false;   // the click that closes the box (it is modal, so it is dismissed before the click arrives) must not open it again
};

class CabPage : public Page,
                public juce::FileDragAndDropTarget,
                private juce::ChangeListener,
                private juce::Timer
{
public:
    explicit CabPage (AmpProcessor&);
    ~CabPage() override;

    std::function<void (int)> openLibraryOnCabinets;   // set by the editor: the NAM library window on its Cabinets, for a slot

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void chooseIrFile (int slot);
    void addIrFiles (int slot);        // copies the chosen files into the IR folder, then uses the first
    void importIrFiles (const juce::Array<juce::File>&, int slot);   // the copying behind Add... and dropping files or folders
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint (front.toNearestInt()); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint (front.toNearestInt()); }
    bool dropping = false;
    void removeLoadedIr (int slot);    // moves the IR in this slot to the Recycle Bin and moves on to the next one
    void openManager();                // the library window: pick several IRs and recycle them
    void say (const juce::String&);    // a line under the IR lists, for a few seconds
    void showIrNames();
    void scanIrFolder();               // refills the lists when files have come or gone
    void irListChanged (int slot);
    void timerCallback() override
    {
        // Ten times a second the speakers follow the blend knob; every two seconds the IR folder is looked at again.
        const float blend = processor.apvts.getRawParameterValue ("cab.blend")->load();

        if (blend != shownBlend) { shownBlend = blend; repaint (front.toNearestInt()); }
        if (processor.cabBypassedByProfile() != shownBypassed) { shownBypassed = ! shownBypassed; useAnyway.setVisible (shownBypassed); repaint (front.toNearestInt()); }
        if (++ticks >= 20)       { ticks = 0; scanIrFolder(); }
        if (sayTicks > 0 && --sayTicks == 0) irStatus.setText ({}, juce::dontSendNotification);
    }
    float shownBlend = -1.0f;
    int ticks = 0, sayTicks = 0;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { scanIrFolder(); repaint (front.toNearestInt()); }

    AmpProcessor& processor;
    PowerButton onButton;
    juce::TextButton useAnyway { "Use the cab anyway" };   // shown while a profile that includes its own cab bypasses this block
    bool shownBypassed = false;
    juce::TextButton removeIr1 { "Remove" }, removeIr2 { "Remove" }, manageIr1 { "Manage..." }, manageIr2 { "Manage..." };
    juce::Label irStatus;
    std::unique_ptr<juce::DocumentWindow> manager;
    juce::TextButton loadIr1 { "Load..." }, builtinIr { "Built-in" }, loadIr2 { "Load..." }, clearIr2 { "Clear" }, addIr1 { "Add..." }, addIr2 { "Add..." };
    SearchableCombo irList1, irList2;   // type to find an impulse response by name
    std::vector<std::unique_ptr<fd::Knob>> knobs;
    std::unique_ptr<fd::Knob> spaceKnob;   // Space: a real stereo room after the cabinet (0 is off)
    juce::Rectangle<float> curveGlass;
    juce::Array<juce::File> irFiles;   // what the lists offer, in order; item ids are index + firstFileId
    bool updatingIrList = false;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
    juce::Rectangle<int> panelArea;
    juce::Rectangle<float> front;
    std::array<juce::Rectangle<float>, 2> slotPanel;
    juce::Rectangle<float> hintArea, statusArea;
    juce::TextButton prevIr[2], nextIr[2], moreIr[2];
    void stepIr (int slot, int direction);
    void showIrMenu (int slot);
};

/** The tuner: the note being played and how far off it is. Opening it mutes the output; closing it restores it. */
class TunerPanel : public Page,
                   private juce::Timer
{
public:
    explicit TunerPanel (AmpProcessor&);
    ~TunerPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    void timerCallback() override;
    void setReference (float hz);

    AmpProcessor& processor;
    juce::TextButton lower { juce::String::fromUTF8 ("\xe2\x88\x92") }, higher { "+" };
    float referenceHz = 440.0f;
    amp::fx::TunerReading reading;
    float shownCents = 0.0f;
    int missed = 0;
    juce::Rectangle<float> glass, referenceArea;
};

/** A whole-number setting with a minus and a plus (they repeat when held) and its value in a readout window, bound to a parameter. */
class Stepper : public juce::Component,
                public juce::SettableTooltipClient
{
public:
    Stepper (juce::AudioProcessorValueTreeState&, const juce::String& parameterId, const juce::String& labelText,
             std::function<juce::String (int)> format);

    void paint (juce::Graphics&) override;
    void resized() override;
    void setDimmed (bool shouldDim) { if (dimmed != shouldDim) { dimmed = shouldDim; repaint(); } }
    int getValue() const { return value; }
    void nudge (int by);

private:
    juce::RangedAudioParameter* parameter = nullptr;
    juce::TextButton minus { juce::String::fromUTF8 ("\xe2\x88\x92") }, plus { "+" };
    juce::String labelText;
    std::function<juce::String (int)> format;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int value = 0;
    bool dimmed = false;
    juce::Rectangle<float> readout;
};

/** The metronome: start and stop, tempo, beats in a bar, loudness, a light that follows the beat, subdivisions (quieter clicks
    between the beats), the speed trainer (the tempo steps up every few bars) and silent bars (play some bars, then leave some out),
    each with its readout. */
class MetronomePanel : public Page,
                       private juce::Timer
{
public:
    explicit MetronomePanel (AmpProcessor&);
    ~MetronomePanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void tap();
    juce::String trainerSummary (juce::String& second) const;
    juce::String dropoutSummary (juce::String& second) const;

    AmpProcessor& processor;
    juce::TextButton startButton { "Start" }, tapButton { "Tap" }, accentButton { "Accent beat 1" }, trainerButton { "Speed trainer" },
                     dropoutButton { "Silent bars" };
    std::unique_ptr<fd::Knob> bpmKnob, beatsKnob, levelKnob;
    std::unique_ptr<Stepper> stepStepper, everyStepper, topStepper, subdivStepper, playStepper, silentStepper;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> accentAttachment, trainerAttachment, dropoutAttachment;
    std::vector<double> taps;
    int beat = 0, beatsInBar = 4, trainerBar = 0, dropPos = 0, ticks = 0;
    float liveBpm = 0.0f;
    juce::Rectangle<float> glass, trainerBand, dropoutBand;
};

/** MIDI control: which channel to listen on, the fixed map of what each control does (see MidiControl.h), and a live line saying what
    the last message was and what it did, so a footswitch board can be checked without playing. */
class MidiPanel : public Page,
                  private juce::Timer
{
public:
    explicit MidiPanel (AmpProcessor&);
    ~MidiPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void chooseLearnTarget();

    AmpProcessor& processor;
    std::unique_ptr<Stepper> channelStepper;
    juce::TextButton learnButton { "Learn..." }, clearButton { "Clear mine" };   // teach a control on your own device to do one of the jobs below
    juce::Rectangle<float> glass, mapArea;
    juce::String shownMessage, shownResult;
    int shownCount = -1;
};

/** Play along: open a song or backing track (WAV, AIFF, FLAC, OGG, MP3 where the system can read it), slow it down without changing its pitch (25% to 100%), and loop a passage
    (drag across the picture of the track; a click moves the play position). It plays after the rig, so it is never in a take and the amp never hears it. */
class PlayAlongPanel : public Page,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer
{
public:
    explicit PlayAlongPanel (AmpProcessor&);
    ~PlayAlongPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override { if (files.size() > 0) load (juce::File (files[0])); }

    /** Loads a track (also from the test). Returns an empty string on success, or the reason it could not. */
    juce::String load (const juce::File&);
    void chooseSpeed (int percent);
    double timeAtX (float x) const;
    /** Space plays and stops, Left and Right skip 5 s (1 s with Shift), Home goes back to the start of the loop or track. Returns true when it used the key. */
    bool handleKey (const juce::KeyPress&);
    juce::TextButton& backButton() { return back5Button; }
    juce::TextButton& loopToggle() { return loopButton; }
    juce::TextButton& forwardButton() { return fwd5Button; }
    juce::TextButton& barTempoDownButton() { return barTempoDown; }
    juce::TextButton& barTempoUpButton() { return barTempoUp; }
    juce::TextButton& barMarkButton() { return barMark; }
    juce::TextButton& barBeatsButton() { return barBeats; }
    juce::TextButton& barTapButton() { return barTap; }
    juce::TextButton& barLoopButton (int index) { return barLoop[index]; }
    void removeButtonClick() { removeButton.onClick(); }

private:
    void timerCallback() override;
    void openChooser();
    void togglePlay();
    void setSpeedChip (int percent);

    AmpProcessor& processor;
    juce::TextButton openButton { "Open track..." }, removeButton { "Remove" }, playButton { "Play" }, rewindButton { "|<" }, back5Button { "-5 s" }, fwd5Button { "+5 s" }, loopButton { "Loop" }, clearLoopButton { "Whole track" };
    juce::TextButton speedChips[7];
    // The bar counter (right of the transport): the song's tempo, a Tap for it, the beat 1 mark and the beats in a bar.
    juce::TextButton barTempoDown { "-" }, barTempoUp { "+" }, barTap { "Tap" }, barMark { "Beat 1 here" }, barBeats { "4 beats" };
    juce::Rectangle<float> barArea, barTempoArea;
    midictl::TapTempo barTapper;
    juce::TextButton barLoop[4];                         // "1 bar" ... "8 bars": loop that many bars from the start of the bar the song is in
    static constexpr int barLoopCounts[4] = { 1, 2, 4, 8 };
    void loopBars (int bars);
    void restartBarCounter();
    void setBarTempo (double bpm);
    juce::Slider levelSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Rectangle<float> glass, waveArea;
    juce::String notice;
    std::unique_ptr<juce::FileChooser> chooser;
    double dragFrom = -1.0, dragTo = -1.0;
    bool dragging = false;
    float downX = 0.0f;
    int shownSpeed = 100;
    double shownPosition = -1.0;
    static constexpr int speedValues[7] = { 25, 50, 60, 70, 80, 90, 100 };
};

/** A preset picker: a list, Save and Delete. For the whole rig (block -1) or one block (setBlock changes which). */
/** The rows whose text holds every word of the query (any case, any order); a heading stays only if something under it does. An empty query keeps everything. */
std::vector<PresetRow> filterPresetRows (const std::vector<PresetRow>& rows, const juce::String& query);

/** The search box and the list under it, as they appear when the preset list is clicked: typing narrows the list, Up and Down move, Enter (or a click) loads, Escape closes. */
class PresetSearch : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::TextEditor::Listener
{
public:
    PresetSearch (std::vector<PresetRow> allRows, int selectedId, std::function<void (int)> onPick);

    void resized() override;
    void paint (juce::Graphics&) override;
    void parentHierarchyChanged() override;

    int shownRows() const { return (int) rows.size(); }
    void type (const juce::String& query);       // what the user typing does (the checks use it)
    void pickSelected();                          // Enter
    void setHint (const juce::String& text);      // what the empty search box says

private:
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void textEditorTextChanged (juce::TextEditor&) override;
    void textEditorReturnKeyPressed (juce::TextEditor&) override;
    void textEditorEscapeKeyPressed (juce::TextEditor&) override;
    void move (int by);
    void choose (int row);

    struct Editor : public juce::TextEditor
    {
        std::function<void (int)> onMove;
        bool keyPressed (const juce::KeyPress&) override;
    };

    std::vector<PresetRow> all, rows;
    int current = 0;
    std::function<void (int)> pick;
    Editor editor;
    juce::ListBox listBox { {}, this };
};

class PresetBar : public juce::Component,
                  private juce::Timer
{
public:
    PresetBar (AmpProcessor&, int block, const juce::String& caption);

    void setBlock (int newBlock, const juce::String& caption);
    void setShowCaption (bool show) { showCaption = show; resized(); repaint(); }
    /** The whole-rig bar's name box opens the preset manager (set by the editor) instead of a list; Fav and Delete live in the manager. */
    std::function<void()> openManager;
    juce::Rectangle<int> nameBoxBounds() const { return list.getBounds(); }
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    void showRigState();
    void refill (const juce::String& select = {});
    void load (const juce::String& name);
    void loadFactory (const juce::String& name);
    void askNameAndSave();
    void save (const juce::String& name);
    void confirmDelete();
    juce::String currentName() const;     // the preset the list is on, as the favourites file knows it ("" when none); a factory one has the "factory:" prefix
    void updateFavouriteButton();
    void toggleFavourite();
    void step (int direction);

    AmpProcessor& processor;
    int block;
    juce::String captionText;
    SearchableCombo list;
    juce::TextButton saveButton { "Save" }, deleteButton { "Delete" }, favButton { "Fav" }, prevButton { "<" }, nextButton { ">" };
    juce::StringArray shownFavourites;     // what the Favourites section of the list holds, by list id - favouriteIdBase
    bool filling = false;
    bool showCaption = true;
    static constexpr int favouriteIdBase = 2000;   // list ids from here are the Favourites section (a second way to reach a preset that is also in the list below)
    static constexpr int factoryIdBase = 1000;   // list ids from here are the factory presets (the whole-rig list only)
    juce::Rectangle<int> captionArea;
};

std::unique_ptr<Page> makePage (AmpProcessor&, int block);

/** How a block's knob reads ("4.0", "-3.0 dB", "250 ms"...), by parameter id; the stage screen's pedals use the same text as their pages. */
std::function<juce::String (double)> knobFormatFor (const juce::String& parameterId);
}
