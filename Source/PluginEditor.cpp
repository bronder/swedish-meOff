#include "PluginEditor.h"

namespace
{
constexpr int designWidth = ui::fd::gridWidth, designHeight = ui::fd::gridHeight;
constexpr int minWidth = 900, maxWidth = 2400;

// Peak to a 0..1 position on a -60..0 dB scale.
float meterPosition (float peak)
{
    return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peak, -60.0f) + 60.0f) / 60.0f);
}

// The window's width is remembered between runs in a small file of its own (not in the rig state, so presets never
// change the window). The height follows from the fixed shape.
juce::File sizeFile()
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
    return w >= minWidth && w <= maxWidth ? w : defaultWidth();
}

void saveWidth (int width)
{
    const auto file = sizeFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::String (width));
}

const char* const defaultHint = "Double-click a knob to reset it  -  drag up and down to turn it, or use the mouse wheel  -  click a pedal's name to open it large";
}

void AmpEditor::Content::paint (juce::Graphics& g)
{
    // A dark plate behind the status line, so its words read against the flames.
    g.setColour (juce::Colours::black.withAlpha (0.78f));
    g.fillRoundedRectangle (24.0f, 818.0f, 1152.0f, 18.0f, 8.0f);
}

AmpEditor::Overlay::Overlay()
{
    close.setTooltip ("Back to the stage (Esc)");
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (close);
}

void AmpEditor::Overlay::resized()
{
    close.setBounds (getWidth() - 28 - 92, 34, 92, 36);
}

void AmpEditor::Overlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.93f));

    if (title.isNotEmpty())
    {
        g.setColour (ui::fd::goldHi());
        ui::fd::drawGrenze (g, title, { 30.0f, 28.0f, 360.0f, 44.0f }, 32.0f);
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
      blockPresets (p, blocks::Amp, "Amp presets"),
      overlayPresets (p, blocks::Amp, "Amp"),
      ampHead (p, true),
      cabPanel (p),
      profilesPanel (p, [this] (int channel, const juce::File& file) { largeAmp()->loadProfile (channel, file); }),
      eqPanel (p),
      board (p),
      tunerPanel (p),
      metronomePanel (p),
      midiPanel (p)
{
    setOpaque (true);
    addAndMakeVisible (content);
    content.setLookAndFeel (&foundryLook);

    for (int b = 0; b < blocks::Count; ++b)
        if (blocks::info (b).ready)
            pages[(size_t) b] = ui::makePage (processor, b);

    content.addAndMakeVisible (topBar);
    content.addAndMakeVisible (historyBar);
    content.addAndMakeVisible (rigPresets);
    content.addAndMakeVisible (ampHead);
    content.addAndMakeVisible (cabPanel);
    content.addAndMakeVisible (profilesPanel);
    content.addAndMakeVisible (eqPanel);
    content.addAndMakeVisible (board);
    content.addAndMakeVisible (statusLine);
    content.addAndMakeVisible (toolBar);
    content.addAndMakeVisible (blockPresets);
    content.addAndMakeVisible (libraryButton);
    content.addAndMakeVisible (historyBar.copyButton);   // "Copy to B" sits in the bottom bar
    content.addChildComponent (overlay);

    for (auto& page : pages)
        if (page != nullptr)
            overlay.addChildComponent (*page);

    overlay.addChildComponent (tunerPanel);
    overlay.addChildComponent (metronomePanel);
    overlay.addChildComponent (midiPanel);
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
            || dynamic_cast<ui::Page*> (&c) != nullptr || dynamic_cast<ui::TunerPanel*> (&c) != nullptr || dynamic_cast<ui::MetronomePanel*> (&c) != nullptr)
            c.setPaintingIsUnclipped (true);

        for (auto* child : c.getChildren())
            unclip (*child);
    };
    unclip (content);

    toolBar.recButton.onClick = [this] { toggleRecording(); };
    toolBar.tunerButton.onClick = [this] { showTool (toolBar.tunerButton.getToggleState() ? &tunerPanel : nullptr); };
    toolBar.metroButton.onClick = [this] { showTool (toolBar.metroButton.getToggleState() ? &metronomePanel : nullptr); };
    toolBar.midiButton.onClick = [this] { showTool (toolBar.midiButton.getToggleState() ? &midiPanel : nullptr); };
    libraryButton.setTooltip ("Every NAM profile you have downloaded or loaded: search, favourites, one click to load");
    libraryButton.onClick = [this] { largeAmp()->openLibrary(); };
    overlay.onClose = [this] { closeOverlay(); };

    board.onOpen = [this] (int block) { selectBlock (block); };
    board.onStatus = [this] (const juce::String& text) { setStatus (text); };
    cabPanel.onOpen = [this] { selectBlock (blocks::Cab); };
    eqPanel.onOpen = [this] { selectBlock (blocks::Eq); };
    profilesPanel.onLibrary = [this] { largeAmp()->openLibrary(); };
    profilesPanel.onBrowse = [this] { selectBlock (blocks::Amp); largeAmp()->browseTone3000(); };

    // The size can be changed by dragging the corner; the shape stays.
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

    content.setLookAndFeel (nullptr);
}

void AmpEditor::setStatus (const juce::String& text)
{
    statusLine.setText (text.isEmpty() ? juce::String (defaultHint) : text, juce::dontSendNotification);
}

void AmpEditor::showInOverlay (juce::Component* page, const juce::String& title, int block)
{
    for (auto& p : pages)
        if (p != nullptr)
            p->setVisible (p.get() == page);

    tunerPanel.setVisible (page == &tunerPanel);
    metronomePanel.setVisible (page == &metronomePanel);
    midiPanel.setVisible (page == &midiPanel);
    toolBar.tunerButton.setToggleState (page == &tunerPanel, juce::dontSendNotification);
    toolBar.metroButton.setToggleState (page == &metronomePanel, juce::dontSendNotification);
    toolBar.midiButton.setToggleState (page == &midiPanel, juce::dontSendNotification);

    // A block's presets (a pedal's, the amp's, the cab's, the EQ's) sit at the top of its page; the tools have none.
    overlayPresets.setVisible (block >= 0);

    if (block >= 0)
        overlayPresets.setBlock (block, blocks::info (block).shortName);

    shownPage = page;
    selected = block;
    overlay.title = block >= 0 ? juce::String() : title;   // a block's page has its own heading
    page->setBounds (Overlay::panel);
    overlay.setVisible (true);
    overlay.toFront (false);
    overlay.repaint();
    board.setSelected (block);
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

    showInOverlay (pages[(size_t) block].get(), blocks::info (block).name, block);
}

void AmpEditor::showTool (juce::Component* panel)
{
    if (panel == nullptr)
    {
        closeOverlay();
        return;
    }

    showInOverlay (panel, panel == &tunerPanel ? "Tuner" : panel == &metronomePanel ? "Metronome" : "MIDI", -1);
}

void AmpEditor::closeOverlay()
{
    for (auto& p : pages)
        if (p != nullptr)
            p->setVisible (false);

    tunerPanel.setVisible (false);
    metronomePanel.setVisible (false);
    midiPanel.setVisible (false);
    toolBar.tunerButton.setToggleState (false, juce::dontSendNotification);
    toolBar.metroButton.setToggleState (false, juce::dontSendNotification);
    toolBar.midiButton.setToggleState (false, juce::dontSendNotification);
    overlay.setVisible (false);
    shownPage = nullptr;
    selected = -1;
    board.setSelected (-1);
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

    // Meters rise at once and fall at about 20 dB a second.
    const float fall = 0.034f;
    inputLevel  = juce::jmax (meterPosition (processor.takeInputPeak()),  inputLevel  - fall);
    outputLevel = juce::jmax (meterPosition (processor.takeOutputPeak()), outputLevel - fall);
    topBar.setLevels (inputLevel, outputLevel);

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

    if (mods.isCommandDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z'))
    {
        if (mods.isShiftDown()) processor.redoRig(); else processor.undoRig();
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
    g.fillAll (juce::Colour (0xff060708));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    ui::fd::drawArt (g, "window_bg", getLocalBounds().toFloat());
}

void AmpEditor::resized()
{
    // One scale for the whole interface, centred in the window.
    const float s = juce::jmin ((float) getWidth() / (float) designWidth, (float) getHeight() / (float) designHeight);
    content.setBounds (0, 0, designWidth, designHeight);
    content.setTransform (juce::AffineTransform::scale (s).translated (((float) getWidth() - s * (float) designWidth) * 0.5f,
                                                                        ((float) getHeight() - s * (float) designHeight) * 0.5f));

    topBar.setBounds (0, 0, designWidth, 62);
    rigPresets.setBounds (186, 10, 340, 42);
    historyBar.setBounds (534, 0, 232, 62);
    ampHead.setBounds (24, 62, 1152, 224);
    cabPanel.setBounds (24, 294, 372, 162);
    profilesPanel.setBounds (408, 294, 440, 162);
    eqPanel.setBounds (860, 294, 316, 162);
    board.setBounds (24, 464, 1152, 352);
    statusLine.setBounds (30, 818, 1140, 18);
    toolBar.setBounds (24, 838, 1152, 36);
    historyBar.copyButton.setBounds (1176 - 6 - 104, 840, 104, 32);
    libraryButton.setBounds (1176 - 6 - 104 - 6 - 88, 840, 88, 32);
    blockPresets.setBounds (1176 - 6 - 104 - 6 - 88 - 8 - 480, 837, 480, 38);

    overlay.setBounds (0, 62, designWidth, 774);
    overlayPresets.setBounds (400, 30, 560, 44);

    for (auto& page : pages)
        if (page != nullptr)
            page->setBounds (Overlay::panel);

    tunerPanel.setBounds (Overlay::panel);
    metronomePanel.setBounds (Overlay::panel);
    midiPanel.setBounds (Overlay::panel);
}
