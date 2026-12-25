#include "Pages.h"

namespace ui
{
static float titleHeightFor (int panelHeight) { return juce::jlimit (16.0f, 24.0f, (float) panelHeight * 0.075f); }

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterId, const juce::String& labelText,
            juce::Colour accent, std::function<juce::String (double)> format)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setTitle (labelText);
    addAndMakeVisible (slider);

    label.setText (labelText.toUpperCase(), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, parameterId, slider);

    if (format)
    {
        slider.textFromValueFunction = std::move (format);
        slider.updateText();
    }
}

void Knob::resized()
{
    auto area = getLocalBounds();
    const int labelHeight = juce::jlimit (12, 22, area.getHeight() / 8);
    label.setFont (font ((float) labelHeight * 0.75f));
    label.setBounds (area.removeFromBottom (labelHeight));

    const int boxHeight = juce::jlimit (14, 24, area.getHeight() / 7);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmax (40, area.getWidth()), boxHeight);
    slider.setBounds (area);
}

//==============================================================================
void paintPanel (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title, juce::Colour accent, float titleHeight)
{
    const auto r = area.toFloat();
    g.setColour (panelColour());
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (edgeColour());
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (r.getX() + 8.0f, r.getY(), r.getWidth() - 16.0f, 3.0f, 1.5f);

    g.setColour (mutedColour());
    g.setFont (font (titleHeight * 0.55f, true));
    g.drawText (title.toUpperCase(), area.getX() + 12, area.getY() + 6, area.getWidth() - 24, (int) titleHeight, juce::Justification::centredLeft);
}

GroupPanel::GroupPanel (const juce::String& titleText, juce::Colour accentColour)
    : title (titleText), accent (accentColour)
{
}

Knob& GroupPanel::addKnob (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterId,
                           const juce::String& labelText, std::function<juce::String (double)> format)
{
    knobs.push_back (std::make_unique<Knob> (apvts, parameterId, labelText, accent, std::move (format)));
    addAndMakeVisible (*knobs.back());
    resized();
    return *knobs.back();
}

void GroupPanel::setHeaderComponent (juce::Component* component, float widthInTitleHeights)
{
    header = component;
    headerWidth = widthInTitleHeights;

    if (header != nullptr)
        addAndMakeVisible (header);

    resized();
}

void GroupPanel::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds(), title, accent, titleHeightFor (getHeight()));
}

void GroupPanel::resized()
{
    auto area = getLocalBounds().reduced (8, 6);
    const int titleHeight = (int) titleHeightFor (getHeight());
    auto titleRow = area.removeFromTop (titleHeight + 4);

    if (header != nullptr)
        header->setBounds (titleRow.removeFromRight ((int) ((float) titleHeight * headerWidth)).withTrimmedTop (2).withTrimmedBottom (2));

    area.removeFromTop (2);
    const int slots = juce::jmax (minimumSlots, (int) knobs.size());

    if (slots == 0)
        return;

    const int slotWidth = area.getWidth() / slots;
    const int size = juce::jmin (slotWidth - 6, (int) ((float) area.getHeight() * 0.92f));

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const auto slot = area.withTrimmedLeft ((int) i * slotWidth).withWidth (slotWidth);
        knobs[i]->setBounds (slot.withSizeKeepingCentre (size, area.getHeight()));
    }
}

//==============================================================================
AmpPage::AmpPage (AmpProcessor& p)
    : params (p.apvts)
{
    const auto k = [] (double v) { return juce::String (v, 1); };
    (void) k;

    channel1.addKnob (params, "gain1", "Gain");
    channel1.addKnob (params, "volume1", "Volume");
    channel2.addKnob (params, "gain2", "Gain");
    channel2.addKnob (params, "volume2", "Volume");
    tone.addKnob (params, "bass", "Bass");
    tone.addKnob (params, "mid", "Mid");
    tone.addKnob (params, "treble", "Treble");
    tone.addKnob (params, "presence", "Presence");

    for (auto* button : { &pick1, &pick2 })
    {
        button->setColour (juce::ToggleButton::tickColourId, accentFor (blocks::Amp));
        button->setButtonText ("Active");
    }

    pick1.onClick = [this] { channelAttachment->setValueAsCompleteGesture (0.0f); refreshChannelButtons(); };
    pick2.onClick = [this] { channelAttachment->setValueAsCompleteGesture (1.0f); refreshChannelButtons(); };

    channel1.setHeaderComponent (&pick1, 3.6f);
    channel2.setHeaderComponent (&pick2, 3.6f);

    for (auto* panel : { &channel1, &channel2, &tone })
        addAndMakeVisible (panel);

    channelAttachment = std::make_unique<juce::ParameterAttachment> (*params.getParameter ("channel"),
                                                                     [this] (float) { refreshChannelButtons(); });
    channelAttachment->sendInitialUpdate();
}

void AmpPage::refreshChannelButtons()
{
    const bool second = params.getRawParameterValue ("channel")->load() > 0.5f;
    pick1.setToggleState (! second, juce::dontSendNotification);
    pick2.setToggleState (second, juce::dontSendNotification);
    pick1.setButtonText (second ? "Select" : "Active");
    pick2.setButtonText (second ? "Active" : "Select");
}

void AmpPage::resized()
{
    auto area = getLocalBounds();
    const int gap = juce::jmax (6, area.getWidth() / 76);
    auto top = area.removeFromTop ((int) ((float) (area.getHeight() - gap) * 0.5f));
    area.removeFromTop (gap);

    channel1.setBounds (top.removeFromLeft ((top.getWidth() - gap) / 2));
    top.removeFromLeft (gap);
    channel2.setBounds (top);
    tone.setBounds (area);
}

//==============================================================================
EffectPage::EffectPage (AmpProcessor& p, int block)
    : panel (blocks::info (block).name, accentFor (block))
{
    const auto& info = blocks::info (block);

    for (int i = 0; i < info.numKnobs; ++i)
        panel.addKnob (p.apvts, info.knobs[i].id, info.knobs[i].label);

    // Few knobs sit left, at a sensible size. The reverb leaves room for the controls still to come.
    panel.setMinimumSlots (block == blocks::Reverb ? 4 : 3);

    onButton.setColour (juce::ToggleButton::tickColourId, accentFor (block));
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, info.onId, onButton);
    panel.setHeaderComponent (&onButton, 2.6f);
    addAndMakeVisible (panel);
}

void EffectPage::resized()
{
    panel.setBounds (getLocalBounds().withHeight (juce::jmin (getHeight(), (int) ((float) getWidth() * 0.42f))));
}

//==============================================================================
namespace
{
// A fader's 0..10 reads as -12..+12 dB around 5.
juce::String eqDecibels (double v)
{
    const double db = (v - 5.0) * 2.4;
    return (db > 0.05 ? "+" : "") + juce::String (db, 1);
}
}

EqPage::EqPage (AmpProcessor& p)
{
    const auto accent = accentFor (blocks::Eq);
    const auto& info = blocks::info (blocks::Eq);

    for (size_t i = 0; i < faders.size(); ++i)
    {
        auto& fader = faders[i];
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setColour (juce::Slider::thumbColourId, accent);
        fader.setColour (juce::Slider::trackColourId, accent.withAlpha (0.5f));
        fader.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff0c0d0f));
        fader.setColour (juce::Slider::textBoxTextColourId, textColour());
        fader.setTitle (juce::String (info.knobs[i].label) + " Hz");
        addAndMakeVisible (fader);

        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, info.knobs[i].id, fader));
        fader.textFromValueFunction = eqDecibels;
        fader.updateText();
        fader.onValueChange = [this] { repaint (curveArea); };

        auto& label = bandLabels[i];
        label.setText (info.knobs[i].label, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
    }

    level = std::make_unique<Knob> (p.apvts, info.knobs[10].id, "Level", accent, eqDecibels);
    addAndMakeVisible (*level);

    onButton.setColour (juce::ToggleButton::tickColourId, accent);
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "eq.on", onButton);
    addAndMakeVisible (onButton);
}

void EqPage::paint (juce::Graphics& g)
{
    paintPanel (g, panelArea, "Equaliser  31 Hz to 16 kHz", accentFor (blocks::Eq), 20.0f);

    // The curve: the faders' gains joined smoothly along a log frequency axis, with the flat line marked.
    const auto area = curveArea.toFloat();
    g.setColour (juce::Colour (0xff0f1114));
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (edgeColour());
    g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);

    const float zeroY = area.getCentreY();
    g.setColour (edgeColour());
    g.drawHorizontalLine ((int) zeroY, area.getX() + 4.0f, area.getRight() - 4.0f);

    const auto xOf = [&] (int band)
    {
        const auto first = faders.front().getBounds().getCentreX(), last = faders.back().getBounds().getCentreX();
        return (float) first + (float) (last - first) * (float) band / 9.0f;
    };

    const auto yOf = [&] (double value) { return zeroY - (float) ((value - 5.0) / 5.0) * (area.getHeight() * 0.44f); };

    juce::Path curve;
    const int steps = 120;

    for (int i = 0; i <= steps; ++i)
    {
        const float position = 9.0f * (float) i / (float) steps;
        const int band = juce::jmin (8, (int) position);
        const float t = position - (float) band;
        const float smooth = 0.5f - 0.5f * std::cos (t * juce::MathConstants<float>::pi);
        const double value = faders[(size_t) band].getValue() * (1.0 - smooth) + faders[(size_t) band + 1].getValue() * smooth;
        const float x = xOf (0) + (xOf (9) - xOf (0)) * (float) i / (float) steps;

        if (i == 0) curve.startNewSubPath (x, yOf (value));
        else        curve.lineTo (x, yOf (value));
    }

    const bool on = onButton.getToggleState();
    g.setColour (accentFor (blocks::Eq).withAlpha (on ? 1.0f : 0.4f));
    g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
}

void EqPage::resized()
{
    panelArea = getLocalBounds().withHeight (juce::jmin (getHeight(), (int) ((float) getWidth() * 0.62f)));
    auto area = panelArea.reduced (12, 8);
    auto titleRow = area.removeFromTop (24);
    onButton.setBounds (titleRow.removeFromRight (60));
    area.removeFromTop (6);

    curveArea = area.removeFromTop ((int) ((float) area.getHeight() * 0.26f));
    area.removeFromTop (8);

    auto knobCell = area.removeFromRight (area.getWidth() / 11);
    level->setBounds (knobCell.withTrimmedLeft (6));

    const int slot = area.getWidth() / 10;
    auto labels = area.removeFromBottom (20);

    for (size_t i = 0; i < faders.size(); ++i)
    {
        faders[i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmax (40, slot - 4), 18);
        faders[i].setBounds (area.withTrimmedLeft ((int) i * slot).withWidth (slot));
        bandLabels[i].setBounds (labels.withTrimmedLeft ((int) i * slot).withWidth (slot));
        bandLabels[i].setFont (font (13.0f, true));
    }

    repaint();
}

//==============================================================================
namespace
{
constexpr int builtinId = 1, firstFileId = 2;

juce::String shortName (const juce::File& file)
{
    return file.getFileNameWithoutExtension().trimCharactersAtEnd (" ").replace (" MIX", "", true);
}

void showCouldntRead (const juce::File& file)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withTitle ("AmpSim")
                                      .withMessage ("Couldn't read \"" + file.getFileName() + "\" as an impulse response.")
                                      .withButton ("OK", 0),
                                  [] (int) {});
}
}

CabPage::CabPage (AmpProcessor& p)
    : processor (p)
{
    onButton.setColour (juce::ToggleButton::tickColourId, accentFor (blocks::Cab));
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "cab", onButton);
    addAndMakeVisible (onButton);

    builtinIr.onClick = [this] { processor.requestBuiltinCab(); };
    addAndMakeVisible (builtinIr);

    loadIr.onClick = [this] { chooseIrFile(); };
    addAndMakeVisible (loadIr);

    irList.setTitle ("Cabinet IR");
    irList.setTooltip ("Audio files in " + AmpProcessor::irFolder().getFullPathName() + " are listed here");
    irList.onChange = [this] { irListChanged(); };
    addAndMakeVisible (irList);

    startTimer (2000);

    // The IR name follows the processor, which announces every change of IR on the message thread.
    processor.irBroadcaster.addChangeListener (this);
    scanIrFolder();
}

CabPage::~CabPage()
{
    stopTimer();
    processor.irBroadcaster.removeChangeListener (this);
}

// Fills the list with the built-in cabinet, every audio file in the IR folder and,
// if the cabinet in use came from somewhere else, that file too. Called when the
// folder's contents or the chosen IR change.
void CabPage::scanIrFolder()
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

void CabPage::showIrName()
{
    const juce::File current (processor.apvts.state.getProperty (AmpProcessor::cabIrProperty, juce::var()).toString());
    const int index = current == juce::File {} ? -1 : irFiles.indexOf (current);

    updatingIrList = true;
    irList.setSelectedId (index < 0 ? builtinId : firstFileId + index, juce::dontSendNotification);
    updatingIrList = false;
}

void CabPage::irListChanged()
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
        showCouldntRead (file);
        showIrName();
    }
}

void CabPage::chooseIrFile()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load impulse response", juce::File {}, AmpProcessor::irFilePatterns());

    // The dialog is asynchronous, so don't touch this page if it has been closed by the time it returns.
    juce::Component::SafePointer<CabPage> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis] (const juce::FileChooser& chooser)
                              {
                                  if (safeThis == nullptr)
                                      return;

                                  const auto result = chooser.getResult();

                                  // A file that can't be read leaves the cabinet as it was, so say what happened.
                                  if (result.existsAsFile() && ! safeThis->processor.requestIrFile (result))
                                      showCouldntRead (result);
                              });
}

void CabPage::paint (juce::Graphics& g)
{
    paintPanel (g, panelArea, "Cabinet", accentFor (blocks::Cab), 20.0f);
}

void CabPage::resized()
{
    const int rowHeight = juce::jmax (30, getHeight() / 11);
    panelArea = getLocalBounds().withHeight (rowHeight * 2 + 26);

    auto area = panelArea.reduced (12, 8);
    auto titleRow = area.removeFromTop (24);
    onButton.setBounds (titleRow.removeFromRight (60));
    area.removeFromTop (8);

    auto row = area.removeFromTop (rowHeight);
    builtinIr.setBounds (row.removeFromRight (row.getWidth() / 6));
    row.removeFromRight (8);
    loadIr.setBounds (row.removeFromRight (row.getWidth() / 5));
    row.removeFromRight (8);
    irList.setBounds (row);
}

//==============================================================================
std::unique_ptr<Page> makePage (AmpProcessor& processor, int block)
{
    switch (block)
    {
        case blocks::Amp:  return std::make_unique<AmpPage> (processor);
        case blocks::Cab:  return std::make_unique<CabPage> (processor);
        case blocks::Eq:   return std::make_unique<EqPage> (processor);
        default:           return std::make_unique<EffectPage> (processor, block);
    }
}
}
