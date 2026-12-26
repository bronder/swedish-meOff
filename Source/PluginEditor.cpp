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

const juce::Rectangle<int> pageArea { 28, 218, 1144, 588 };
}

void AmpEditor::Content::paint (juce::Graphics& g)
{
    // The dividers of the preset bar, over the bar the art draws.
    using namespace ui;
    fd::drawNineSlice (g, "preset_bar_bg", { 28.0f, 814.0f, 1144.0f, 50.0f });
    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.fillRect (532.0f, 824.0f, 1.0f, 30.0f);
}

AmpEditor::AmpEditor (AmpProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      topBar (p),
      strip (p),
      rigPresets (p, -1, "Whole rig"),
      blockPresets (p, blocks::Amp, "Amp"),
      tunerPanel (p),
      metronomePanel (p)
{
    setOpaque (true);
    addAndMakeVisible (content);
    content.setLookAndFeel (&foundryLook);

    for (int b = 0; b < blocks::Count; ++b)
    {
        if (! blocks::info (b).ready)
            continue;

        pages[(size_t) b] = ui::makePage (processor, b);

        if (b == blocks::Cab || b == blocks::Eq)
            pages[(size_t) b]->setLookAndFeel (&legacyLook);

        content.addChildComponent (*pages[(size_t) b]);
    }

    tunerPanel.setLookAndFeel (&legacyLook);
    metronomePanel.setLookAndFeel (&legacyLook);
    content.addChildComponent (tunerPanel);
    content.addChildComponent (metronomePanel);

    content.addAndMakeVisible (topBar);
    content.addAndMakeVisible (strip);
    content.addAndMakeVisible (rigPresets);
    content.addAndMakeVisible (blockPresets);

    topBar.recButton.onClick = [this] { toggleRecording(); };
    topBar.tunerButton.onClick = [this] { showTool (topBar.tunerButton.getToggleState() ? &tunerPanel : nullptr); };
    topBar.metroButton.onClick = [this] { showTool (topBar.metroButton.getToggleState() ? &metronomePanel : nullptr); };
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

    for (auto& page : pages)
        if (page != nullptr)
            page->setLookAndFeel (nullptr);

    tunerPanel.setLookAndFeel (nullptr);
    metronomePanel.setLookAndFeel (nullptr);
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
    topBar.tunerButton.setToggleState (panel == &tunerPanel, juce::dontSendNotification);
    topBar.metroButton.setToggleState (panel == &metronomePanel, juce::dontSendNotification);

    if (panel != nullptr)
        panel->toFront (false);
}

void AmpEditor::toggleRecording()
{
    if (! processor.isRecording())
    {
        if (processor.startRecording() == juce::File())
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("AmpSim").withMessage ("Couldn't start recording. Is there room to write in " + AmpProcessor::recordingFolder().getFullPathName() + "?").withButton ("OK", 0), [] (int) {});

        return;
    }

    processor.stopRecording();
    const auto file = processor.getLastRecording();
    topBar.recButton.setToggleState (false, juce::dontSendNotification);
    topBar.recButton.setButtonText ("Record");

    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle ("Recording saved")
                                      .withMessage (file.getFullPathName())
                                      .withButton ("Show in folder", 1)
                                      .withButton ("OK", 0),
                                  [file] (int result) { if (result == 1) file.revealToUser(); });
}

void AmpEditor::timerCallback()
{
    const bool recording = processor.isRecording();

    if (topBar.recButton.getToggleState() != recording)
        topBar.recButton.setToggleState (recording, juce::dontSendNotification);

    if (recording)
    {
        const int seconds = (int) processor.getRecordedSeconds();
        topBar.recButton.setButtonText (juce::String::formatted ("Rec %d:%02d", seconds / 60, seconds % 60));
    }
    else if (topBar.recButton.getButtonText() != "Record")
        topBar.recButton.setButtonText ("Record");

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
    strip.setBounds (28, 84, 1144, 118);

    // The preset bar's two halves: the block's presets on the left, the whole rig's on the right.
    blockPresets.setBounds (28, 822, 491, 34);
    rigPresets.setBounds (620, 822, 540, 34);

    for (auto& page : pages)
        if (page != nullptr)
            page->setBounds (pageArea);

    tunerPanel.setBounds (pageArea);
    metronomePanel.setBounds (pageArea);
}
