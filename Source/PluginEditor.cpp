#include "PluginEditor.h"

namespace
{
constexpr int windowWidth  = 680;
constexpr int windowHeight = 436;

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
    room.setTitle ("Room");

    for (auto* slider : { &gain1, &volume1, &gain2, &volume2, &bass, &mid, &treble, &presence, &room })
    {
        makeKnob (*slider);
        addAndMakeVisible (*slider);
    }

    for (auto* label : { &channel1Title, &channel2Title, &toneTitle })
    {
        makeTitle (*label);
        addAndMakeVisible (*label);
    }

    for (auto* label : { &bassLabel, &midLabel, &trebleLabel, &presenceLabel, &roomLabel })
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

    irList.setTitle ("Cabinet IR");
    irList.setTooltip ("Audio files in " + AmpProcessor::irFolder().getFullPathName() + " are listed here");
    irList.onChange = [this] { irListChanged(); };
    addAndMakeVisible (irList);
    startTimer (2000);

    gain1Attachment     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "gain1", gain1);
    volume1Attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "volume1", volume1);
    gain2Attachment     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "gain2", gain2);
    volume2Attachment   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "volume2", volume2);
    bassAttachment      = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "bass", bass);
    midAttachment       = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "mid", mid);
    trebleAttachment    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "treble", treble);
    presenceAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "presence", presence);
    roomAttachment      = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (params, "room", room);

    channelAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (params, "channel", channel2);
    cabinetAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (params, "cab", cabinet);

    // The IR name follows the processor, which announces every change of IR on the message thread.
    processor.irBroadcaster.addChangeListener (this);
    scanIrFolder();

    setSize (windowWidth, windowHeight);
}

AmpEditor::~AmpEditor()
{
    stopTimer();
    processor.irBroadcaster.removeChangeListener (this);
}

namespace
{
constexpr int builtinId = 1, firstFileId = 2;

juce::String shortName (const juce::File& file)
{
    return file.getFileNameWithoutExtension().trimCharactersAtEnd (" ").replace (" MIX", "", true);
}
}

// Fills the list with the built-in cabinet, every audio file in the IR folder and,
// if the cabinet in use came from somewhere else, that file too. Called when the
// folder's contents or the chosen IR change.
void AmpEditor::scanIrFolder()
{
    auto folder = AmpProcessor::irFolder();
    folder.createDirectory();   // so there is somewhere to drop files

    juce::Array<juce::File> found;

    for (const auto& entry : juce::RangedDirectoryIterator (folder, false, AmpProcessor::irFilePatterns(), juce::File::findFiles))
        found.add (entry.getFile());

    struct ByName { static int compareElements (const juce::File& a, const juce::File& b)
                    { return a.getFileName().compareNatural (b.getFileName()); } } sorter;
    found.sort (sorter);

    const juce::File current (processor.apvts.state.getProperty (AmpProcessor::cabIrProperty, juce::var()).toString());
    const bool hasCurrent = current != juce::File {};

    if (hasCurrent && ! found.contains (current))
        found.add (current);   // a file chosen with Load IR... from elsewhere, or one that has since gone

    // Only rebuild what changed, and not under an open menu.
    const bool listChanged = found != irFiles;

    if (! listChanged || irList.isPopupActive())
    {
        if (! listChanged)
            showIrName();
        return;
    }

    irFiles = found;
    updatingIrList = true;
    irList.clear (juce::dontSendNotification);
    irList.addItem ("Built-in cabinet", builtinId);

    for (int i = 0; i < irFiles.size(); ++i)
        irList.addItem (shortName (irFiles[i]) + (irFiles[i].existsAsFile() ? "" : "  (missing)"), firstFileId + i);

    updatingIrList = false;
    showIrName();
}

void AmpEditor::showIrName()
{
    const juce::File current (processor.apvts.state.getProperty (AmpProcessor::cabIrProperty, juce::var()).toString());
    const int index = current == juce::File {} ? -1 : irFiles.indexOf (current);

    updatingIrList = true;
    irList.setSelectedId (index < 0 ? builtinId : firstFileId + index, juce::dontSendNotification);
    updatingIrList = false;
}

void AmpEditor::irListChanged()
{
    if (updatingIrList)
        return;

    const int id = irList.getSelectedId();

    if (id == builtinId)
    {
        processor.requestBuiltinCab();
        return;
    }

    const auto file = irFiles[id - firstFileId];

    // A file that has gone, or can't be read, leaves the cabinet as it was.
    if (! file.existsAsFile() || ! processor.requestIrFile (file))
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withTitle ("AmpSim")
                                      .withMessage ("Couldn't read \"" + file.getFileName() + "\" as an impulse response.")
                                      .withButton ("OK", 0),
                                      [] (int) {});
        showIrName();
    }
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
    toneArea = area.removeFromTop (116);

    auto tone = toneArea;
    const int slot = tone.getWidth() / 5;

    const std::pair<juce::Slider*, juce::Label*> knobs[] = { { &bass, &bassLabel }, { &mid, &midLabel }, { &treble, &trebleLabel },
                                                             { &presence, &presenceLabel }, { &room, &roomLabel } };

    for (const auto& [slider, label] : knobs)
    {
        auto cell = tone.removeFromLeft (slot);
        label->setBounds (cell.removeFromTop (22).withTrimmedTop (6));
        slider->setBounds (cell.withTrimmedLeft (16).withTrimmedRight (16).withTrimmedBottom (6));
    }

    area.removeFromTop (10);
    cabinetArea = area.removeFromTop (46);

    auto row = cabinetArea.reduced (12, 8);
    cabinet.setBounds (row.removeFromLeft (120));
    builtinIr.setBounds (row.removeFromRight (100));
    loadIr.setBounds (row.removeFromRight (100).withTrimmedRight (8));
    irList.setBounds (row.withTrimmedLeft (12).withTrimmedRight (12));
}
