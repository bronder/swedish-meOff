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

// Everything below the strip sits stripExtra lower than when the strip was one row (118 high).
constexpr int stripExtra = ui::fd::stripHeight - 118;
const juce::Rectangle<int> pageArea { 28, 218 + stripExtra, 1144, 588 };
}

void AmpEditor::Content::paint (juce::Graphics& g)
{
    // The dividers of the preset bar, over the bar the art draws.
    using namespace ui;
    fd::drawNineSlice (g, "preset_bar_bg", { 28.0f, (float) (814 + stripExtra), 1144.0f, 50.0f });
    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.fillRect (532.0f, (float) (824 + stripExtra), 1.0f, 30.0f);
}

AmpEditor::AmpEditor (AmpProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      topBar (p),
      toolBar(),
      historyBar (p),
      strip (p),
      rigPresets (p, -1, "Whole rig"),
      blockPresets (p, blocks::Amp, "Amp"),
      tunerPanel (p),
      metronomePanel (p),
      midiPanel (p)
{
    setOpaque (true);
    addAndMakeVisible (content);
    content.setLookAndFeel (&foundryLook);

    for (int b = 0; b < blocks::Count; ++b)
    {
        if (! blocks::info (b).ready)
            continue;

        pages[(size_t) b] = ui::makePage (processor, b);

        content.addChildComponent (*pages[(size_t) b]);
    }

    content.addChildComponent (tunerPanel);
    content.addChildComponent (metronomePanel);
    content.addChildComponent (midiPanel);

    content.addAndMakeVisible (topBar);
    content.addAndMakeVisible (toolBar);
    content.addAndMakeVisible (historyBar);
    setWantsKeyboardFocus (true);
    content.addAndMakeVisible (strip);
    content.addAndMakeVisible (rigPresets);
    content.addAndMakeVisible (blockPresets);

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
    strip.onSelect = [this] (int block) { selectBlock (block); };

    // The size can be changed by dragging the corner; the shape stays.
    setResizable (true, true);
    setResizeLimits (minWidth, minWidth * designHeight / designWidth, maxWidth, maxWidth * designHeight / designWidth);
    getConstrainer()->setFixedAspectRatio ((double) designWidth / (double) designHeight);
    const int startWidth = savedWidth();
    setSize (startWidth, startWidth * designHeight / designWidth);

    selectBlock (blocks::Amp);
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

void AmpEditor::selectBlock (int block)
{
    if (pages[(size_t) block] == nullptr)
        return;

    selected = block;
    blockPresets.setBlock (block, blocks::info (block).shortName);

    for (int b = 0; b < blocks::Count; ++b)
        if (pages[(size_t) b] != nullptr)
            pages[(size_t) b]->setVisible (b == block);

    strip.setSelected (block);
    showTool (nullptr);
}

void AmpEditor::showTool (juce::Component* panel)
{
    tunerPanel.setVisible (panel == &tunerPanel);
    metronomePanel.setVisible (panel == &metronomePanel);
    midiPanel.setVisible (panel == &midiPanel);
    toolBar.tunerButton.setToggleState (panel == &tunerPanel, juce::dontSendNotification);
    toolBar.metroButton.setToggleState (panel == &metronomePanel, juce::dontSendNotification);
    toolBar.midiButton.setToggleState (panel == &midiPanel, juce::dontSendNotification);

    // The tuner and the metronome belong to no block, so the block presets step aside while one is open.
    blockPresets.setEnabled (panel == nullptr);
    blockPresets.setAlpha (panel == nullptr ? 1.0f : 0.4f);

    if (panel != nullptr)
        panel->toFront (false);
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

    topBar.setBounds (0, 0, designWidth, 84);
    toolBar.setBounds (28, 872 + stripExtra, 1144, 50);
    historyBar.setBounds (28 + 1144 - 380, 872 + stripExtra, 372, 50);   // over the right end of the tools bar
    strip.setBounds (28, 84, 1144, ui::fd::stripHeight);

    // The preset bar's two halves: the block's presets on the left, the whole rig's on the right.
    blockPresets.setBounds (28, 822 + stripExtra, 491, 34);
    rigPresets.setBounds (620, 822 + stripExtra, 540, 34);

    for (auto& page : pages)
        if (page != nullptr)
            page->setBounds (pageArea);

    tunerPanel.setBounds (pageArea);
    metronomePanel.setBounds (pageArea);
    midiPanel.setBounds (pageArea);
}
