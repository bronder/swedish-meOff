#include "PluginEditor.h"

namespace
{
constexpr int baseWidth  = 760;
constexpr int baseHeight = 560;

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
      blockPresets (p, blocks::Amp, "Amp")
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

    addAndMakeVisible (rigPresets);
    addAndMakeVisible (blockPresets);
    addAndMakeVisible (strip);
    strip.onSelect = [this] (int block) { selectBlock (block); };

    // The size can be changed by dragging the corner; the shape stays.
    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (baseWidth, baseHeight);

    selectBlock (blocks::Amp);
    startTimerHz (30);
}

AmpEditor::~AmpEditor()
{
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

void AmpEditor::timerCallback()
{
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


    area.removeFromTop ((int) (6 * s));

    strip.setBounds (area.removeFromTop ((int) (74 * s)));
    area.removeFromTop ((int) (10 * s));

    // Presets for the block on show, along the bottom.
    auto bottom = area.removeFromBottom ((int) (26 * s));
    area.removeFromBottom ((int) (8 * s));
    const int barWidth = (bottom.getWidth() - (int) (24 * s)) / 2;
    blockPresets.setBounds (bottom.removeFromLeft (barWidth));
    rigPresets.setBounds (bottom.removeFromRight (barWidth));

    for (auto& page : pages)
        if (page != nullptr)
            page->setBounds (area);
}
