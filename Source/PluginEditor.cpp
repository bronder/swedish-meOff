#include "PluginEditor.h"

namespace
{
constexpr int baseWidth  = 760;
constexpr int baseHeight = 560;

// The window's width is remembered between runs in a small file of its own (not in the rig state, so presets never
// change the window). The height follows from the fixed shape.
juce::File sizeFile()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("window.txt");
}

int savedWidth()
{
    const int w = sizeFile().loadFileAsString().trim().getIntValue();
    return w >= baseWidth * 3 / 4 && w <= baseWidth * 2 ? w : baseWidth;
}

void saveWidth (int width)
{
    const auto file = sizeFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::String (width));
}

// Peak to a 0..1 position on a -60..0 dB scale.
float meterPosition (float peak)
{
    return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peak, -60.0f) + 60.0f) / 60.0f);
}
}

AmpEditor::AmpEditor (AmpProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      strip (p),
      rigPresets (p, -1, "Whole rig"),
      blockPresets (p, blocks::Amp, "Amp"),
      tunerPanel (p),
      metronomePanel (p)
{
    setOpaque (true);
    setLookAndFeel (&look);

    for (int b = 0; b < blocks::Count; ++b)
    {
        if (! blocks::info (b).ready)
            continue;

        pages[(size_t) b] = ui::makePage (processor, b);
        addChildComponent (*pages[(size_t) b]);
    }

    const auto setUpLevelKnob = [this] (juce::Slider& knob, const char* title)
    {
        knob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        knob.setColour (juce::Slider::rotarySliderFillColourId, ui::accentFor (blocks::Amp));
        knob.setTitle (title);
        knob.setTooltip (juce::String (title) + " (double-click for 0 dB)");
        knob.setDoubleClickReturnValue (true, 0.0);
        knob.textFromValueFunction = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; };
        addAndMakeVisible (knob);
    };

    setUpLevelKnob (inputKnob, "Input level");
    setUpLevelKnob (outputKnob, "Output level");
    inputAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "input.level", inputKnob);
    outputAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "output.level", outputKnob);
    inputKnob.updateText();
    outputKnob.updateText();

    addChildComponent (tunerPanel);
    addChildComponent (metronomePanel);

    for (auto* button : { &recButton, &tunerButton, &metroButton })
    {
        button->setClickingTogglesState (button != &recButton ? true : false);
        addAndMakeVisible (*button);
    }

    recButton.setTooltip ("Record the mixed output to a WAV file in AmpSim/Recordings");
    recButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffb5472f));
    recButton.onClick = [this] { toggleRecording(); };
    tunerButton.setTooltip ("Tuner (mutes the output while open)");
    tunerButton.onClick = [this] { showTool (tunerButton.getToggleState() ? &tunerPanel : nullptr); };
    metroButton.setTooltip ("Metronome");
    metroButton.onClick = [this] { showTool (metroButton.getToggleState() ? &metronomePanel : nullptr); };

    addAndMakeVisible (rigPresets);
    addAndMakeVisible (blockPresets);
    addAndMakeVisible (strip);
    strip.onSelect = [this] (int block) { selectBlock (block); };

    // The size can be changed by dragging the corner; the shape stays.
    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    const int startWidth = savedWidth();
    setSize (startWidth, startWidth * baseHeight / baseWidth);

    selectBlock (blocks::Amp);
    startTimerHz (30);
}

AmpEditor::~AmpEditor()
{
    if (rememberSize && getWidth() != lastSavedWidth)
        saveWidth (getWidth());

    stopTimer();
    setLookAndFeel (nullptr);
}

void AmpEditor::selectBlock (int block)
{
    if (pages[(size_t) block] == nullptr)
        return;

    selected = block;
    blockPresets.setBlock (block, blocks::info (block).name);

    for (int b = 0; b < blocks::Count; ++b)
        if (pages[(size_t) b] != nullptr)
            pages[(size_t) b]->setVisible (b == block);

    strip.setSelected (block);
    resized();
}

void AmpEditor::showTool (juce::Component* panel)
{
    tunerPanel.setVisible (panel == &tunerPanel);
    metronomePanel.setVisible (panel == &metronomePanel);
    tunerButton.setToggleState (panel == &tunerPanel, juce::dontSendNotification);
    metroButton.setToggleState (panel == &metronomePanel, juce::dontSendNotification);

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
    recButton.setToggleState (false, juce::dontSendNotification);
    recButton.setButtonText ("Rec");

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

    const bool recording = processor.isRecording();

    if (recButton.getToggleState() != recording)
        recButton.setToggleState (recording, juce::dontSendNotification);

    if (recording)
    {
        const int seconds = (int) processor.getRecordedSeconds();
        recButton.setButtonText (juce::String::formatted ("Rec %d:%02d", seconds / 60, seconds % 60));
    }
    else if (recButton.getButtonText() != "Rec")
        recButton.setButtonText ("Rec");

    // Meters rise at once and fall at about 20 dB a second.
    const float fall = 0.034f;
    inputLevel  = juce::jmax (meterPosition (processor.takeInputPeak()),  inputLevel  - fall);
    outputLevel = juce::jmax (meterPosition (processor.takeOutputPeak()), outputLevel - fall);
    repaint (headerArea);
}

void AmpEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::bgColour());

    const float s = scale();
    g.setColour (ui::textColour());
    g.setFont (ui::font (20.0f * s, true));
    g.drawText ("AMPSIM", headerArea.withTrimmedLeft ((int) (4 * s)), juce::Justification::centredLeft);

    const auto drawMeter = [&] (juce::Rectangle<int> area, float level, const juce::String& name)
    {
        g.setColour (ui::mutedColour());
        g.setFont (ui::font (12.0f * s, true));
        g.drawText (name, area.withX (area.getX() - (int) (30 * s)).withWidth ((int) (26 * s)), juce::Justification::centredRight);

        const auto bar = area.toFloat().withSizeKeepingCentre ((float) area.getWidth(), 8.0f * s);
        g.setColour (juce::Colour (0xff0c0d0f));
        g.fillRoundedRectangle (bar, 4.0f * s);
        g.setColour (ui::edgeColour());
        g.drawRoundedRectangle (bar, 4.0f * s, 1.0f);

        const auto lit = bar.withWidth (bar.getWidth() * level);
        const float high = bar.getWidth() * 0.9f;      // -6 dB and above
        const float mid  = bar.getWidth() * 0.75f;     // -15 dB and above

        g.saveState();
        g.reduceClipRegion (lit.toNearestInt());
        g.setColour (juce::Colour (0xff5cc3b2));
        g.fillRoundedRectangle (bar, 4.0f * s);
        g.setColour (juce::Colour (0xffe0a63c));
        g.fillRect (bar.withLeft (bar.getX() + mid).withRight (bar.getX() + high));
        g.setColour (juce::Colour (0xffe0654f));
        g.fillRect (bar.withLeft (bar.getX() + high));
        g.restoreState();
    };

    drawMeter (inputMeter, inputLevel, "IN");
    drawMeter (outputMeter, outputLevel, "OUT");
}

void AmpEditor::resized()
{
    const float s = scale();
    const int margin = (int) (14 * s);
    auto area = getLocalBounds().reduced (margin);

    headerArea = area.removeFromTop ((int) (36 * s));

    // Right to left: out meter, out knob, a gap, in meter, in knob. The meter's label sits left of its bar.
    auto row = headerArea;
    const auto place = [&] (juce::Rectangle<int>& meter, juce::Slider& knob)
    {
        meter = row.removeFromRight ((int) (96 * s));
        meter.removeFromLeft ((int) (30 * s));
        knob.setTextBoxStyle (juce::Slider::TextBoxRight, false, (int) (58 * s), (int) (16 * s));
        knob.setBounds (row.removeFromRight ((int) (36 * s) + (int) (58 * s)));
    };

    place (outputMeter, outputKnob);
    row.removeFromRight ((int) (14 * s));
    place (inputMeter, inputKnob);


    // Rec, Tuner and Metro sit between the title and the level controls.
    {
        auto tools = headerArea.withTrimmedLeft ((int) (104 * s)).withTrimmedRight ((int) (404 * s)).withSizeKeepingCentre ((int) (230 * s), (int) (24 * s));
        recButton.setBounds (tools.removeFromLeft ((int) (88 * s)));
        tools.removeFromLeft ((int) (6 * s));
        tunerButton.setBounds (tools.removeFromLeft ((int) (62 * s)));
        tools.removeFromLeft ((int) (6 * s));
        metroButton.setBounds (tools.removeFromLeft ((int) (62 * s)));
    }

    area.removeFromTop ((int) (6 * s));

    strip.setBounds (area.removeFromTop ((int) (74 * s)));
    area.removeFromTop ((int) (10 * s));

    // Presets for the block on show, along the bottom.
    auto bottom = area.removeFromBottom ((int) (26 * s));
    area.removeFromBottom ((int) (8 * s));
    const int barWidth = (bottom.getWidth() - (int) (24 * s)) / 2;
    blockPresets.setBounds (bottom.removeFromLeft (barWidth));
    rigPresets.setBounds (bottom.removeFromRight (barWidth));

    pageArea = area;
    tunerPanel.setBounds (area);
    metronomePanel.setBounds (area);

    for (auto& page : pages)
        if (page != nullptr)
            page->setBounds (area);
}
