#include "PluginEditor.h"

namespace
{
constexpr int designWidth = ui::fd::gridWidth, designHeight = ui::fd::gridHeight;
constexpr int recorderPanelHeight = 664;   // taller than the other tools: the drums and keys strips sit above the four tracks
constexpr int minWidth = 1100, maxWidth = 3000;
constexpr int inset = ui::fd::gridInset;

constexpr float meterFallPerTick = 0.0150f;   // 0.9 dB a tick, about 27 dB a second

// Peak to a 0..1 position on a -60..0 dB scale.
float meterPosition (float peak)
{
    return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peak, -60.0f) + 60.0f) / 60.0f);
}

// The window's width is remembered between runs in a small file of its own (not in the rig state, so presets never
// change the window). The height follows from the fixed shape.
juce::File sizeFile()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("window_wide.txt");
}

// The window used to be a quarter narrower: a size saved by that version becomes the same height, wider.
juce::File oldSizeFile()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("window.txt");
}

// Where the window opens when there is no saved size: the design size, or smaller if the screen is.
int defaultWidth()
{
    int width = designWidth;

    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = display->userArea;
        width = juce::jmin (width, area.getWidth() - 40, (area.getHeight() - 90) * designWidth / designHeight);
    }

    return juce::jmax (minWidth, width);
}

int savedWidth()
{
    const int w = sizeFile().loadFileAsString().trim().getIntValue();

    if (w >= minWidth && w <= maxWidth)
        return w;

    const int old = oldSizeFile().loadFileAsString().trim().getIntValue() * designWidth / 1200;
    return old >= minWidth && old <= maxWidth ? old : defaultWidth();
}

void saveWidth (int width)
{
    const auto file = sizeFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::String (width));
}

const char* const defaultHint = "Double-click a knob to reset it  -  drag up and down to turn it, or use the mouse wheel  -  click a pedal's name to open all of its controls";
}

void AmpEditor::Content::paint (juce::Graphics& g)
{
    // Two hairlines: under the controls, and above the tools.
    g.setColour (juce::Colour (0xff2a2a2d));
    g.fillRect (24.0f, 156.0f, (float) designWidth - 48.0f, 1.0f);
    g.fillRect (24.0f, 814.0f, (float) designWidth - 48.0f, 1.0f);
}

AmpEditor::Overlay::Overlay()
{
    close.setTooltip ("Back to the stage (Esc)");
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (close);
}

void AmpEditor::Overlay::resized()
{
    close.setBounds (getWidth() - 28 - 92 - inset, 34, 92, 36);
}

void AmpEditor::Overlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);

    if (title.isNotEmpty())
    {
        g.setColour (ui::fd::goldHi());
        ui::fd::drawGrenze (g, title, { 30.0f + (float) inset, 28.0f, 360.0f, 44.0f }, 32.0f);
    }
}

void AmpEditor::Overlay::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.expanded (8).contains (e.getPosition()) && e.y > 76 && onClose)
        onClose();
}

AmpEditor::AmpEditor (AmpProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      topBar (p),
      toolBar(),
      historyBar (p),
      rigPresets (p, -1, "Whole rig"),
      overlayPresets (p, blocks::Amp, "Amp"),
      ampHead (p, true),
      tabPresets (p, blocks::Amp, "Amp"),
      sourceBar (p),
      namFace (p, [this] (int channel, const juce::File& file) { largeAmp()->loadProfile (channel, file); }),
      boardPre (p, ui::PedalBoard::Mode::Pre),
      boardPost (p, ui::PedalBoard::Mode::Post),
      tunerPanel (p),
      metronomePanel (p),
      midiPanel (p),
      playAlongPanel (p),
      recorderPanel (p)
{
    setOpaque (true);
    addAndMakeVisible (content);
    content.setLookAndFeel (&foundryLook);
    juce::LookAndFeel::setDefaultLookAndFeel (&foundryLook);   // message boxes and name prompts are made without a parent, so they take the default look

    for (int b = 0; b < blocks::Count; ++b)
        if (blocks::info (b).ready)
            pages[(size_t) b] = ui::makePage (processor, b);

    content.addAndMakeVisible (tabs);
    content.addAndMakeVisible (topBar);
    content.addAndMakeVisible (historyBar);
    content.addAndMakeVisible (rigPresets);
    content.addChildComponent (ampBackdrop);
    content.addChildComponent (ampHead);
    content.addChildComponent (tabPresets);
    content.addChildComponent (sourceBar);
    content.addChildComponent (namFace);
    content.addChildComponent (boardPre);
    content.addChildComponent (boardPost);
    content.addAndMakeVisible (statusLine);
    content.addAndMakeVisible (toolBar);
    content.addAndMakeVisible (historyBar.copyButton);   // "Copy to B" sits in the bottom bar

    // The Cab and EQ pages fill their own tab; the pedals' pages (and the big Amp page, for TONE3000) open over the stage.
    for (int b = 0; b < blocks::Count; ++b)
        if (pages[(size_t) b] != nullptr)
        {
            if (b == blocks::Cab || b == blocks::Eq)
                content.addChildComponent (*pages[(size_t) b]);
            else
                overlay.addChildComponent (*pages[(size_t) b]);
        }

    content.addChildComponent (overlay);

    overlay.addChildComponent (tunerPanel);
    overlay.addChildComponent (metronomePanel);
    overlay.addChildComponent (midiPanel);
    overlay.addChildComponent (playAlongPanel);
    overlay.addChildComponent (recorderPanel);
    overlay.addChildComponent (overlayPresets);

    rigPresets.setShowCaption (false);
    statusLine.setFont (ui::fd::font (ui::fd::Face::Medium, 13.0f));
    statusLine.setColour (juce::Label::textColourId, ui::fd::cream().withAlpha (0.85f));
    statusLine.setJustificationType (juce::Justification::centredLeft);
    statusLine.setInterceptsMouseClicks (false, false);
    setStatus ({});
    setWantsKeyboardFocus (true);

    // Art with a soft shadow round it (buttons, drop-downs, the bars) must paint past its own bounds, or the shadow is cut off in squares under the rounded corners.
    std::function<void (juce::Component&)> unclip = [&unclip] (juce::Component& c)
    {
        if (dynamic_cast<juce::Button*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr || dynamic_cast<ui::PresetBar*> (&c) != nullptr || dynamic_cast<ui::ToolBar*> (&c) != nullptr
            || dynamic_cast<ui::Page*> (&c) != nullptr || dynamic_cast<ui::TunerPanel*> (&c) != nullptr || dynamic_cast<ui::MetronomePanel*> (&c) != nullptr || dynamic_cast<ui::RecorderPanel*> (&c) != nullptr || dynamic_cast<ui::PlayAlongPanel*> (&c) != nullptr)
            c.setPaintingIsUnclipped (true);

        // A button that was just clicked must not keep the keyboard: Space, Enter and the letters go to the window's own keys (the Recorder's and Play along's).
        if (dynamic_cast<juce::Button*> (&c) != nullptr)
            c.setWantsKeyboardFocus (false);

        for (auto* child : c.getChildren())
            unclip (*child);
    };
    unclip (content);

    tabs.onChange = [this] (int tab) { showTab (tab); };
    limitAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "limit.on", toolBar.limitButton);
    toolBar.recButton.onClick = [this] { toggleRecording(); };
    toolBar.tunerButton.onClick = [this] { showTool (toolBar.tunerButton.getToggleState() ? &tunerPanel : nullptr); };
    toolBar.metroButton.onClick = [this] { showTool (toolBar.metroButton.getToggleState() ? &metronomePanel : nullptr); };
    toolBar.midiButton.onClick = [this] { showTool (toolBar.midiButton.getToggleState() ? &midiPanel : nullptr); };
    toolBar.playAlongButton.onClick = [this] { showTool (toolBar.playAlongButton.getToggleState() ? &playAlongPanel : nullptr); };
    toolBar.recorderButton.onClick = [this] { showTool (toolBar.recorderButton.getToggleState() ? &recorderPanel : nullptr); };
    overlay.onClose = [this] { closeOverlay(); };

    for (auto* board : { &boardPre, &boardPost })
    {
        board->onOpen = [this] (int block) { selectBlock (block); };
        board->onStatus = [this] (const juce::String& text) { setStatus (text); };
    }

    namFace.onLibrary = [this] { largeAmp()->openLibrary(); };
    rigPresets.openManager = [this] { largeAmp()->openLibraryOnPresets(); };
    if (auto* cabPage = dynamic_cast<ui::CabPage*> (pages[(size_t) blocks::Cab].get()))
        cabPage->openLibraryOnCabinets = [this] (int slot) { largeAmp()->openLibraryOnCabinets (slot); };
    // Browsing TONE3000 stays on the Stage: the flow runs in the large Amp page, which stays hidden, and what it says is shown on the NAM unit.
    namFace.onBrowse = [this] { largeAmp()->browseTone3000(); };

    // The size can be changed by dragging the corner; the shape stays.
    showTab (1);
    setResizable (true, true);
    setResizeLimits (minWidth, minWidth * designHeight / designWidth, maxWidth, maxWidth * designHeight / designWidth);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / (double) designHeight);
    const int startWidth = savedWidth();
    setSize (startWidth, startWidth * designHeight / designWidth);

    startTimerHz (30);
}

AmpEditor::~AmpEditor()
{
    if (rememberSize && getWidth() != lastSavedWidth)
        saveWidth (getWidth());

    stopTimer();
    recordWindow.reset();

    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    content.setLookAndFeel (nullptr);
}

void AmpEditor::setStatus (const juce::String& text)
{
    statusLine.setText (text.isEmpty() ? juce::String (defaultHint) : text, juce::dontSendNotification);
}

void AmpEditor::showInOverlay (juce::Component* page, const juce::String& title, int block)
{
    for (int b = 0; b < blocks::Count; ++b)
        if (pages[(size_t) b] != nullptr && b != blocks::Cab && b != blocks::Eq)
            pages[(size_t) b]->setVisible (pages[(size_t) b].get() == page);

    tunerPanel.setVisible (page == &tunerPanel);
    metronomePanel.setVisible (page == &metronomePanel);
    midiPanel.setVisible (page == &midiPanel);
    playAlongPanel.setVisible (page == &playAlongPanel);
    recorderPanel.setVisible (page == &recorderPanel);
    toolBar.tunerButton.setToggleState (page == &tunerPanel, juce::dontSendNotification);
    toolBar.metroButton.setToggleState (page == &metronomePanel, juce::dontSendNotification);
    toolBar.midiButton.setToggleState (page == &midiPanel, juce::dontSendNotification);
    toolBar.recorderButton.setToggleState (page == &recorderPanel, juce::dontSendNotification);
    toolBar.playAlongButton.setToggleState (page == &playAlongPanel, juce::dontSendNotification);

    // A block's presets (a pedal's, the amp's, the cab's, the EQ's) sit at the top of its page; the tools have none.
    overlayPresets.setVisible (block >= 0);

    if (block >= 0)
        overlayPresets.setBlock (block, blocks::info (block).shortName);

    shownPage = page;
    selected = block;
    overlay.title = block >= 0 ? juce::String() : title;   // a block's page has its own heading
    page->setBounds (page == &recorderPanel ? Overlay::panel.withHeight (recorderPanelHeight) : Overlay::panel);
    overlay.setVisible (true);
    overlay.toFront (false);
    overlay.repaint();
    boardPre.setSelected (block);
    boardPost.setSelected (block);
    grabKeyboardFocus();
}

void AmpEditor::selectBlock (int block)
{
    if (block < 0)
    {
        closeOverlay();
        return;
    }

    if (pages[(size_t) block] == nullptr)
        return;

    // The cab and the EQ have a tab each.
    if (block == blocks::Cab || block == blocks::Eq)
    {
        closeOverlay();
        showTab (block == blocks::Cab ? 2 : 3);
        return;
    }

    showInOverlay (pages[(size_t) block].get(), blocks::info (block).name, block);
}

void AmpEditor::showTool (juce::Component* panel)
{
    if (panel == nullptr)
    {
        closeOverlay();
        return;
    }

    showInOverlay (panel, panel == &tunerPanel ? "Tuner" : panel == &metronomePanel ? "Metronome" : panel == &recorderPanel ? "Recorder" : panel == &playAlongPanel ? "Play along" : "MIDI", -1);
}

void AmpEditor::closeOverlay()
{
    for (int b = 0; b < blocks::Count; ++b)
        if (pages[(size_t) b] != nullptr && b != blocks::Cab && b != blocks::Eq)
            pages[(size_t) b]->setVisible (false);

    tunerPanel.setVisible (false);
    metronomePanel.setVisible (false);
    midiPanel.setVisible (false);
    playAlongPanel.setVisible (false);
    recorderPanel.setVisible (false);
    toolBar.tunerButton.setToggleState (false, juce::dontSendNotification);
    toolBar.metroButton.setToggleState (false, juce::dontSendNotification);
    toolBar.midiButton.setToggleState (false, juce::dontSendNotification);
    toolBar.recorderButton.setToggleState (false, juce::dontSendNotification);
    toolBar.playAlongButton.setToggleState (false, juce::dontSendNotification);
    overlay.setVisible (false);
    shownPage = nullptr;
    selected = -1;
    boardPre.setSelected (-1);
    boardPost.setSelected (-1);
}

void AmpEditor::showTab (int tab)
{
    tab = juce::jlimit (0, ui::TabStrip::count - 1, tab);

    if (overlay.isVisible())
        closeOverlay();

    tabs.setCurrent (tab);
    boardPre.setVisible (tab == 0);
    ampBackdrop.setVisible (tab == 1);
    ampHead.setVisible (tab == 1);
    sourceBar.setVisible (tab == 1);
    namFace.setVisible (tab == 1 && ampNam);
    boardPost.setVisible (tab == 4);

    if (pages[(size_t) blocks::Cab] != nullptr)
        pages[(size_t) blocks::Cab]->setVisible (tab == 2);

    if (pages[(size_t) blocks::Eq] != nullptr)
        pages[(size_t) blocks::Eq]->setVisible (tab == 3);

    const int block = tab == 1 ? (int) blocks::Amp : tab == 2 ? (int) blocks::Cab : tab == 3 ? (int) blocks::Eq : -1;
    tabPresets.setVisible (block >= 0);
    tabPresets.setBounds (646 + inset, 780, 530, 32);   // a small menu at the bottom right of the Amp, Cab and EQ tabs

    if (block >= 0)
        tabPresets.setBlock (block, blocks::info (block).shortName);

    setStatus ({});
    repaint();
}

void AmpEditor::refreshAmpMode (int channel, bool nam)
{
    ampNam = nam;
    ampChannel = channel;
    ampModeKnown = true;
    ampBackdrop.setNam (nam);
    ampHead.setNamMode (nam, channel);
    namFace.setChannel (channel);
    namFace.setVisible (tabs.getCurrent() == 1 && nam);
}

void AmpEditor::toggleRecording()
{
    // The Record button opens the recording window; recording starts and stops there.
    if (recordWindow == nullptr)
        recordWindow = std::make_unique<ui::RecordWindow> (processor);

    recordWindow->bringUp (this);
}

void AmpEditor::timerCallback()
{
    // Windows the app did not draw itself (JUCE's audio settings, the library windows) get the dark title bar and wording as soon as they open.
    if (++dressTick % 10 == 0)
        if (auto* main = getTopLevelComponent())
            for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                if (auto* w = juce::Desktop::getInstance().getComponent (i); w != nullptr && w != main && w->isVisible() && dynamic_cast<juce::ResizableWindow*> (w) != nullptr)
                    ui::fd::dressWindow (*w);

    if (auto* amp = largeAmp())
        namFace.setBrowseStatus (amp->browseStatusText(), amp->browseRunning());

    const bool recording = processor.isRecording();

    if (toolBar.recButton.getToggleState() != recording)
        toolBar.recButton.setToggleState (recording, juce::dontSendNotification);

    if (recording)
    {
        const int seconds = (int) processor.getRecordedSeconds();
        toolBar.recButton.setButtonText (juce::String::formatted ("Rec %d:%02d", seconds / 60, seconds % 60));
    }
    else if (toolBar.recButton.getButtonText() != "Record")
        toolBar.recButton.setButtonText ("Record");

    // The size is written a moment after the dragging stops, so a crash or a killed process doesn't lose it.
    if (rememberSize && getWidth() != lastSavedWidth && getWidth() == lastSeenWidth && ++sizeStillTicks > 15)
    {
        saveWidth (getWidth());
        lastSavedWidth = getWidth();
    }
    else if (getWidth() != lastSeenWidth)
    {
        lastSeenWidth = getWidth();
        sizeStillTicks = 0;
    }

    // The stage follows the channel in use: the gold head for the built-in amp, the black and steel unit for a NAM profile.
    {
        const int channel = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0;
        const bool nam = processor.apvts.getRawParameterValue (channel == 0 ? "amp.source1" : "amp.source2")->load() > 0.5f;

        if (nam != ampNam || channel != ampChannel || ! ampModeKnown)
            refreshAmpMode (channel, nam);
    }

    // Meters rise at once and fall at about 27 dB a second (the timer runs 30 times a second).
    const float fall = meterFallPerTick;
    const float outputPeakNow = processor.takeOutputPeak();
    inputLevel  = juce::jmax (meterPosition (processor.takeInputPeak()),  inputLevel  - fall);
    outputLevel = juce::jmax (meterPosition (outputPeakNow), outputLevel - fall);
    topBar.setLevels (inputLevel, outputLevel);
    topBar.setClipPeaks (processor.takeRawInputPeak(), outputPeakNow);
    toolBar.setCpu (processor.getCpuLoad());
    toolBar.setLimiterGain (processor.takeLimiterGain());

    // "Set level": the countdown while it listens, then what it decided, on the status line under the board (for a few seconds).
    {
        amp::fx::InputLevel::Result found;

        if (processor.pollInputLevel (found))
        {
            using O = amp::fx::InputLevel::Outcome;
            const auto peak = juce::String (found.peakDb, 1) + " dB";
            const juce::String text = found.outcome == O::NoSignal ? "Set level: no guitar heard (peak " + peak + "), Input left alone"
                                    : found.outcome == O::Set      ? "Set level: peak " + peak + ", Input set to " + juce::String (found.levelDb, 1) + " dB"
                                                                   : "Set level: peak " + peak + ", Input at its limit, " + juce::String (found.levelDb, 1) + " dB";
            topBar.setLevelListening (false);
            setStatus (text);
            levelStatusUp = true;
            levelShowTicks = 30 * 7;
        }
        else if (processor.isListeningForLevel())
        {
            setStatus ("Set level: play your loudest chord or hardest notes now, " + juce::String ((int) std::ceil (processor.inputLevelSecondsLeft())) + " s left");
            levelStatusUp = true;
            levelShowTicks = 0;
        }
        else if (levelStatusUp)
        {
            topBar.setLevelListening (false);

            if (levelShowTicks == 0 || --levelShowTicks == 0)
            {
                setStatus ({});
                levelStatusUp = false;
            }
        }
    }

    if (recordWindow != nullptr)
        recordWindow->setLevel (outputLevel);
}

bool AmpEditor::keyPressed (const juce::KeyPress& key)
{
    // Ctrl+Z undoes, Ctrl+Y or Ctrl+Shift+Z redoes (Cmd on a Mac).
    const auto mods = key.getModifiers();

    if (key == juce::KeyPress::escapeKey && overlay.isVisible())
    {
        closeOverlay();
        return true;
    }

    // The Recorder page: Space, R, Escape, Home, the arrows, L, C, I, 1 to 4, M, S and Ctrl+Z (which undoes its last take) work while it is open.
    if (recorderPanel.isShowing() && recorderPanel.handleKey (key))
        return true;

    if (mods.isCommandDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z'))
    {
        if (mods.isShiftDown()) processor.redoRig(); else processor.undoRig();
        return true;
    }

    // The Play along page: Space, the arrows and Home work while it is open.
    if (playAlongPanel.isShowing() && playAlongPanel.handleKey (key))
        return true;

    // T taps the tempo (the Metronome and the Delay follow; it needs two taps, and is forgotten after two seconds of quiet).
    if (! mods.isAnyModifierKeyDown() && (key.getKeyCode() == 'T' || key.getKeyCode() == 't'))
    {
        processor.tapTempoFromKeyboard();
        return true;
    }

    if (mods.isCommandDown() && (key.getKeyCode() == 'Y' || key.getKeyCode() == 'y'))
    {
        processor.redoRig();
        return true;
    }

    return false;
}

void AmpEditor::paint (juce::Graphics& g)
{
    // Plain and dark: the gear is what stands out.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff161617), 0.0f, 0.0f, juce::Colour (0xff0f0f10), 0.0f, (float) getHeight(), false));
    g.fillAll();
}

void AmpEditor::resized()
{
    // One scale for the whole interface, centred in the window.
    const float s = juce::jmin ((float) getWidth() / (float) designWidth, (float) getHeight() / (float) designHeight);
    content.setBounds (0, 0, designWidth, designHeight);
    content.setTransform (juce::AffineTransform::scale (s).translated (((float) getWidth() - s * (float) designWidth) * 0.5f,
                                                                        ((float) getHeight() - s * (float) designHeight) * 0.5f));

    tabs.setBounds (0, 0, designWidth, 68);
    topBar.setBounds (0, 68, designWidth, 84);
    rigPresets.setBounds (186, 89, 400, 42);   // wide enough for the step arrows and Fav as well as the list
    historyBar.setBounds (594, 79, 314, 62);

    // The tabs' content fills y 158 to 812.
    sourceBar.setBounds (24 + inset, 164, 1152, 46);
    ampBackdrop.setBounds (inset, 214, ui::AmpBackdrop::width, ui::AmpBackdrop::height);
    ampHead.setBounds (ui::AmpBackdrop::facePlate.translated (inset, 214));
    namFace.setBounds (ui::AmpBackdrop::display.translated (inset, 214));
    boardPre.setBounds (0, 158, designWidth, 654);
    boardPost.setBounds (0, 158, designWidth, 654);
    statusLine.setBounds (30, 816, designWidth - 60, 18);
    toolBar.setBounds (24, 838, designWidth - 48, 36);
    historyBar.copyButton.setBounds (designWidth - 24 - 6 - 104, 840, 104, 32);

    overlay.setBounds (0, 68, designWidth, 768);
    overlayPresets.setBounds (400 + inset, 30, 560, 44);

    for (int b = 0; b < blocks::Count; ++b)
        if (pages[(size_t) b] != nullptr)
            pages[(size_t) b]->setBounds (b == blocks::Cab || b == blocks::Eq ? juce::Rectangle<int> (inset, 160, 1200, 620) : Overlay::panel);

    tunerPanel.setBounds (Overlay::panel);
    metronomePanel.setBounds (Overlay::panel);
    midiPanel.setBounds (Overlay::panel);
    playAlongPanel.setBounds (Overlay::panel);
    recorderPanel.setBounds (Overlay::panel.withHeight (recorderPanelHeight));   // taller than the other tools: the drums and keys strips sit above the four tracks
}
