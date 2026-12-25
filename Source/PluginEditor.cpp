#include "PluginEditor.h"

namespace
{
constexpr int windowWidth  = 680;
constexpr int windowHeight = 420;

juce::Colour backgroundColour() { return juce::Colour (0xff1c1e22); }
juce::Colour panelColour()      { return juce::Colour (0xff26292f); }
juce::Colour edgeColour()       { return juce::Colour (0xff464b55); }

void makeKnob (juce::Slider& slider)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void makeTitle (juce::Label& label)
{
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
}
} // namespace

AmpEditor::AmpEditor (AmpProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      params (p.apvts)
{
    setOpaque (true);

    // The titles are what assistive technology reads out for each control.
    gain1.setTitle ("Ch 1 Gain");   volume1.setTitle ("Ch 1 Volume");
    gain2.setTitle ("Ch 2 Gain");   volume2.setTitle ("Ch 2 Volume");
    bass.setTitle ("Bass");         mid.setTitle ("Mid");
    treble.setTitle ("Treble");     presence.setTitle ("Presence");

    for (auto* slider : { &gain1, &volume1, &gain2, &volume2, &bass, &mid, &treble, &presence })
    {
        makeKnob (*slider);
        addAndMakeVisible (*slider);
    }

    for (auto* label : { &channel1Title, &channel2Title, &toneTitle })
    {
        makeTitle (*label);
        addAndMakeVisible (*label);
    }

    channel2.setButtonText ("CHANNEL 2");
    addAndMakeVisible (channel2);

    cabinet.setButtonText ("CABINET ON");
    addAndMakeVisible (cabinet);

    builtinIr.onClick = [this] { processor.requestBuiltinCab(); };
    addAndMakeVisible (builtinIr);

    loadIr.onClick = [this] { chooseIrFile(); };
    addAndMakeVisible (loadIr);

    irName.setJustificationType (juce::Justification::centredLeft);
    irName.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (irName);

    gain1Attachment     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "gain1", gain1);
    volume1Attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "volume1", volume1);
    gain2Attachment     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "gain2", gain2);
    volume2Attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "volume2", volume2);
    bassAttachment      = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "bass", bass);
    midAttachment       = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "mid", mid);
    trebleAttachment    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "treble", treble);
    presenceAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "presence", presence);

    channelAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (params, "channel", channel2);
    cabinetAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (params, "cab", cabinet);

    // The IR name follows the processor, which announces every change of IR on the message thread.
    processor.irBroadcaster.addChangeListener (this);
    showIrName();

    setSize (windowWidth, windowHeight);
}

AmpEditor::~AmpEditor()
{
    processor.irBroadcaster.removeChangeListener (this);
}

void AmpEditor::showIrName()
{
    const auto path = processor.apvts.state.getProperty (AmpProcessor::cabIrProperty, juce::var()).toString();

    irName.setText (path.isEmpty() ? "IR: built-in cabinet" : "IR: " + juce::File (path).getFileName(),
                    juce::dontSendNotification);
}

void AmpEditor::chooseIrFile()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load impulse response", juce::File {},
                                                        AmpProcessor::irFilePatterns());

    // The dialog is asynchronous, so don't touch this editor if it has been closed by the time it returns.
    juce::Component::SafePointer<AmpEditor> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis] (const juce::FileChooser& chooser)
                              {
                                  if (safeThis == nullptr)
                                      return;

                                  const auto result = chooser.getResult();

                                  // A file that can't be read leaves the cabinet as it was, so say what happened.
                                  if (result.existsAsFile() && ! safeThis->processor.requestIrFile (result))
                                      juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                                    .withTitle ("AmpSim")
                                                                    .withMessage ("Couldn't read \"" + result.getFileName()
                                                                                  + "\" as an impulse response.")
                                                                    .withButton ("OK", 0),
                                                                [] (int) {});
                              });
}

void AmpEditor::paint (juce::Graphics& g)
{
    g.fillAll (backgroundColour());

    for (const auto& area : { channel1Area, channel2Area, toneArea, cabinetArea })
    {
        g.setColour (panelColour());
        g.fillRoundedRectangle (area.toFloat(), 8.0f);

        g.setColour (edgeColour());
        g.drawRoundedRectangle (area.toFloat(), 8.0f, 1.0f);
    }
}

void AmpEditor::layoutChannel (juce::Rectangle<int> area, juce::Label& title, juce::Slider& gain, juce::Slider& volume)
{
    title.setBounds (area.removeFromTop (22));

    const int half = area.getWidth() / 2;
    gain.setBounds (area.removeFromLeft (half).withTrimmedLeft (24).withTrimmedRight (24));
    volume.setBounds (area.withTrimmedLeft (24).withTrimmedRight (24));
}

void AmpEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    channel2.setBounds (area.removeFromTop (28).removeFromRight (160));
    area.removeFromTop (6);

    // Two channel strips side by side, then the tone row and the cabinet across the full width underneath.
    auto strips = area.removeFromTop (150);
    channel1Area = strips.removeFromLeft (strips.getWidth() / 2).withTrimmedRight (5);
    channel2Area = strips.withTrimmedLeft (5);

    layoutChannel (channel1Area, channel1Title, gain1, volume1);
    layoutChannel (channel2Area, channel2Title, gain2, volume2);

    area.removeFromTop (10);
    toneTitle.setBounds (area.removeFromTop (22));
    toneArea = area.removeFromTop (100);

    auto tone = toneArea;
    const int slot = tone.getWidth() / 4;

    for (auto* slider : { &bass, &mid, &treble, &presence })
        slider->setBounds (tone.removeFromLeft (slot).withTrimmedLeft (24).withTrimmedRight (24)
                                .withTrimmedTop (8).withTrimmedBottom (8));

    area.removeFromTop (10);
    cabinetArea = area.removeFromTop (46);

    auto row = cabinetArea.reduced (12, 8);
    cabinet.setBounds (row.removeFromLeft (120));
    builtinIr.setBounds (row.removeFromRight (100));
    loadIr.setBounds (row.removeFromRight (100).withTrimmedRight (8));
    irName.setBounds (row.withTrimmedLeft (12).withTrimmedRight (12));
}
