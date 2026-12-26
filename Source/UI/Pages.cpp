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

void Knob::setSkin (juce::Colour cap, juce::Colour ink)
{
    slider.getProperties().set ("cap", cap.toString());
    slider.getProperties().set ("ink", ink.toString());
    slider.setColour (juce::Slider::textBoxTextColourId, ink);
    label.setColour (juce::Label::textColourId, ink.withAlpha (0.85f));
    slider.repaint();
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
namespace
{
std::function<juce::String (double)> formatFor (const juce::String& id);
}

namespace
{
const juce::Colour brass (0xffc9a45a), cream (0xfff0e6cf), blackCap (0xff1b1c1f);

void paintJewel (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour colour, bool lit)
{
    const auto r = area.toFloat();
    const auto c = r.getCentre();
    const float radius = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;

    if (lit)
    {
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.55f), c.x, c.y, colour.withAlpha (0.0f), c.x + radius * 2.4f, c.y, true));
        g.fillEllipse (c.x - radius * 2.4f, c.y - radius * 2.4f, radius * 4.8f, radius * 4.8f);
    }

    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (r.expanded (1.5f));
    g.setGradientFill (juce::ColourGradient (lit ? colour.brighter (0.7f) : colour.darker (1.6f), c.x - radius * 0.3f, c.y - radius * 0.4f,
                                             lit ? colour.darker (0.3f) : colour.darker (2.6f), c.x + radius, c.y + radius, true));
    g.fillEllipse (r);
}

void paintScrew (juce::Graphics& g, juce::Point<float> c, float radius)
{
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillEllipse (c.x - radius, c.y - radius + 1.0f, radius * 2.0f, radius * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9ccd2), c.x, c.y - radius, juce::Colour (0xff7b7f87), c.x, c.y + radius, false));
    g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawLine (c.x - radius * 0.6f, c.y + radius * 0.2f, c.x + radius * 0.6f, c.y - radius * 0.2f, 1.2f);
}
}

//==============================================================================
// The channel pads: "1 Clean" and "2 Gain". The lit one is the channel in use.
class AmpPage::ChannelPad : public juce::Component
{
public:
    ChannelPad (juce::AudioProcessorValueTreeState& apvts, int channelIndex, const juce::String& number, const juce::String& name)
        : index (channelIndex), numberText (number), nameText (name),
          attachment (*apvts.getParameter ("channel"), [this] (float v) { selected = (v > 0.5f) == (index == 1); repaint(); })
    {
        setTitle ("Channel " + number);
        attachment.sendInitialUpdate();
    }

    void mouseDown (const juce::MouseEvent&) override { attachment.setValueAsCompleteGesture (index == 1 ? 1.0f : 0.0f); }
    void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        fd::drawNineSlice (g, selected ? "pad_selected" : "pad_normal", area);
        g.setColour (selected ? juce::Colour (0xffffe1d2) : juce::Colour (0xff8a8d95));
        g.setFont (fd::font (fd::Face::Bold, 20.0f));
        g.drawText (numberText, juce::Rectangle<float> (area.getX() + 16.0f, area.getY() + 10.0f, 60.0f, 26.0f), juce::Justification::centredLeft, false);
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.setColour ((selected ? juce::Colour (0xffffe1d2) : juce::Colour (0xff8a8d95)).withAlpha (0.8f));
        g.drawText (nameText, juce::Rectangle<float> (area.getX() + 16.0f, area.getY() + 36.0f, 100.0f, 18.0f), juce::Justification::centredLeft, false);

        const auto dot = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ area.getRight() - 18.5f, area.getY() + 18.5f });

        if (selected)
        {
            g.setColour (fd::ember().withAlpha (0.35f));
            g.fillEllipse (dot.expanded (5.0f));
        }

        g.setColour (selected ? fd::ember() : juce::Colour (0xff26292e));
        g.fillEllipse (dot);
    }

private:
    int index;
    juce::String numberText, nameText;
    bool selected = false;
    juce::ParameterAttachment attachment;
};

AmpPage::AmpPage (AmpProcessor& p)
    : processor (p)
{
    const struct { const char* id; const char* label; bool xl; } list[] = {
        { "gain1", "Gain", true }, { "volume1", "Volume", true }, { "gain2", "Gain", true }, { "volume2", "Volume", true },
        { "bass", "Bass", false }, { "mid", "Mid", false }, { "treble", "Treble", false }, { "presence", "Presence", false } };

    for (auto& item : list)
    {
        knobs.push_back (std::make_unique<fd::Knob> (p.apvts, item.id, item.label));
        knobs.back()->setXL (item.xl);
        knobs.back()->onValueChange = [this] { repaint (glass.toNearestInt()); };
        addAndMakeVisible (*knobs.back());
    }

    pad1 = std::make_unique<ChannelPad> (p.apvts, 0, "1", "Clean");
    pad2 = std::make_unique<ChannelPad> (p.apvts, 1, "2", "Gain");
    addAndMakeVisible (*pad1);
    addAndMakeVisible (*pad2);
}

namespace
{
// What the tone stack does, in dB, at a frequency: a low shelf, two bells and a high shelf, as in design/foundry/reference.html.
double bellShape (double f, double centre, double width)
{
    const double l = std::log (f / centre);
    return std::exp (-l * l / (2.0 * width * width));
}

void drawHeading (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title, const juce::String& small)
{
    g.setColour (juce::Colour (0xffe9e7e2));
    g.setFont (fd::font (fd::Face::Bold, 15.0f));
    const float w = fd::textWidth (fd::font (fd::Face::Bold, 15.0f), title);
    g.drawText (title, area.withWidth (w + 2.0f), juce::Justification::centredLeft, false);

    g.setColour (juce::Colour (0xff7b7e86));
    g.setFont (fd::font (fd::Face::Medium, 12.5f));
    const float w2 = fd::textWidth (fd::font (fd::Face::Medium, 12.5f), small);
    g.drawText (small, juce::Rectangle<float> (area.getX() + w + 10.0f, area.getY() + 1.0f, w2 + 2.0f, area.getHeight()), juce::Justification::centredLeft, false);

    const float x = area.getX() + w + 10.0f + w2 + 16.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.14f), x, area.getCentreY(), juce::Colours::transparentWhite, area.getRight(), area.getCentreY(), false));
    g.fillRect (x, area.getCentreY(), area.getRight() - x, 1.0f);
}
}

void AmpPage::paint (juce::Graphics& g)
{
    fd::drawArt (g, "plate_bg", getLocalBounds().toFloat());

    const juce::Point<float> screws[] = { { 14.0f, 14.0f }, { (float) getWidth() - 29.0f, 14.0f }, { 14.0f, (float) getHeight() - 29.0f }, { (float) getWidth() - 29.0f, (float) getHeight() - 29.0f } };

    for (const auto& s : screws)
        fd::drawArt (g, "screw", juce::Rectangle<float> (s.x, s.y, 15.0f, 15.0f));

    drawHeading (g, { 44.0f, 28.0f, 406.0f, 18.0f }, "Channel 1", "clean");
    drawHeading (g, { 694.0f, 28.0f, 406.0f, 18.0f }, "Channel 2", "gain");
    drawHeading (g, { 552.0f, 357.0f, 548.0f, 18.0f }, "Tone", "shared by both channels");

    g.setColour (juce::Colour (0xff4a4d54));
    g.setFont (fd::font (fd::Face::Display, 11.0f, 0.34f));
    g.drawText (juce::String::fromUTF8 ("AMPSIM \xc2\xb7 TWO CHANNEL"), juce::Rectangle<float> ((float) getWidth() - 480.0f, (float) getHeight() - 36.0f, 446.0f, 20.0f), juce::Justification::centredRight, false);

    // The tone curve window.
    fd::drawNineSlice (g, "glass", glass);
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (glass.reduced (3.0f).toNearestInt());
    g.setOrigin (glass.getPosition().toInt());

    const float w = glass.getWidth(), h = glass.getHeight(), top = 34.0f, ph = h - top - 30.0f;
    g.setColour (juce::Colours::white.withAlpha (0.06f));

    for (int i = 1; i <= 5; ++i)
        g.drawHorizontalLine ((int) ((float) i * h / 6.0f), 0.0f, w);

    const double ln20 = std::log (20.0), ln20k = std::log (20000.0);

    for (double f : { 100.0, 1000.0, 10000.0 })
        g.drawVerticalLine ((int) ((std::log (f) - ln20) / (ln20k - ln20) * w), 0.0f, h);

    const auto v = [this] (int i) { return (double) knobs[(size_t) i]->getValue(); };
    const double bass = v (4), mid = v (5), treble = v (6), pres = v (7);
    const auto response = [&] (double f)
    {
        const double lo = 1.0 / (1.0 + (f / 120.0) * (f / 120.0)), hi = 1.0 - 1.0 / (1.0 + (f / 3500.0) * (f / 3500.0));
        return (bass - 5.0) * 3.0 * lo + (mid - 5.0) * 2.8 * bellShape (f, 700.0, 0.75) + (treble - 5.0) * 3.0 * hi + (pres - 5.0) * 2.4 * bellShape (f, 7000.0, 0.5);
    };

    // Faint bars behind the curve, as a spectrum would sit: a fixed shape that leans with the curve.
    {
        const int n = juce::roundToInt (w / 7.5f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));

        for (int i = 0; i < n; ++i)
        {
            const double x = (double) i / n, f = std::exp (ln20 + x * (ln20k - ln20)), lf = std::log (f);
            const double b = juce::jmax (0.04, (0.55 * std::exp (-std::pow (lf - std::log (140.0), 2.0) / 2.2) + 0.35 * std::exp (-std::pow (lf - std::log (1200.0), 2.0) / 1.2) + 0.18)
                                                * (0.7 + 0.3 * std::sin (i * 1.7 + 1.0) + 0.15 * std::sin (i * 4.1)) * std::pow (10.0, response (f) / 40.0));
            const float bh = (float) juce::jmin (0.95, b) * h;
            g.fillRoundedRectangle ((float) i * w / (float) n + 1.0f, h - bh, w / (float) n - 2.0f, bh, 1.5f);
        }
    }

    juce::Path line, fill;
    const int steps = 140;

    for (int i = 0; i <= steps; ++i)
    {
        const double x = (double) i / steps, f = std::exp (ln20 + x * (ln20k - ln20));
        const float y = top + juce::jlimit (2.0f, ph - 2.0f, ph * 0.5f - (float) (response (f) / 9.0) * ph * 0.5f);
        if (i == 0) line.startNewSubPath ((float) x * w, y); else line.lineTo ((float) x * w, y);
    }

    fill = line;
    fill.lineTo (w, top + ph);
    fill.lineTo (0.0f, top + ph);
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (fd::ember().withAlpha (0.45f), 0.0f, top, fd::ember().withAlpha (0.0f), 0.0f, top + ph, false));
    g.fillPath (fill);
    fd::strokeGlow (g, line, fd::ember(), 2.6f, 7.0f);

    g.setColour (juce::Colour (0xff7b7e86));
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText ("Tone response", juce::Rectangle<float> (16.0f, 8.0f, 200.0f, 20.0f), juce::Justification::centredLeft, false);
    g.setColour (juce::Colour (0xff6c6f77));
    g.setFont (fd::font (fd::Face::SemiBold, 11.5f));

    for (const auto& label : { std::pair<double, const char*> { 100.0, "100 Hz" }, { 1000.0, "1 kHz" }, { 10000.0, "10 kHz" } })
        g.drawText (label.second, juce::Rectangle<float> ((float) ((std::log (label.first) - ln20) / (ln20k - ln20)) * w + 6.0f, h - 24.0f, 80.0f, 16.0f), juce::Justification::centredLeft, false);
}

void AmpPage::resized()
{
    // Positions come from design/foundry/layout/amp.json, which is in window coordinates; this page starts at (28, 218).
    const auto at = [] (float x, float y, float w, float h) { return juce::Rectangle<float> (x - 28.0f, y - 218.0f, w, h); };
    const float xs[4] = { 93.5f, 296.5f, 743.5f, 946.5f }, tx[4] = { 588.5f, 725.5f, 862.5f, 999.5f };

    for (int i = 0; i < 4; ++i)
    {
        knobs[(size_t) i]->setBox (at (xs[i], 278.0f, 160.0f, 160.0f));
        knobs[(size_t) i + 4]->setBox (at (tx[i], 607.0f, 120.0f, 120.0f));
    }

    pad1->setBounds (at (512.0f, 287.5f, 176.0f, 74.0f).toNearestInt());
    pad2->setBounds (at (512.0f, 373.5f, 176.0f, 74.0f).toNearestInt());
    glass = at (72.0f, 552.0f, 470.0f, 220.0f);
}

//==============================================================================
//==============================================================================
// The footswitch: the big chrome button that bypasses the pedal. Its lamp is drawn by the page.
class PedalPage::FootSwitch : public juce::Button
{
public:
    FootSwitch() : juce::Button ({}) { setClickingTogglesState (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void paintButton (juce::Graphics& g, bool, bool) override   // the page draws it, so the art's shadow is not clipped
    {
        juce::ignoreUnused (g);
    }
};

PedalPage::~PedalPage() { stopTimer(); }

PedalPage::PedalPage (AmpProcessor& p, int blockId)
    : processor (p), block (blockId), wide (blockId == blocks::Delay)
{
    const auto& info = blocks::info (block);

    for (int i = 0; i < info.numKnobs; ++i)
    {
        knobs.push_back (std::make_unique<fd::Knob> (p.apvts, info.knobs[i].id, info.knobs[i].label, formatFor (info.knobs[i].id)));
        knobs.back()->onValueChange = [this] { repaint(); };
        addAndMakeVisible (*knobs.back());
    }

    if (block == blocks::Delay)
        setUpDelayControls();

    foot = std::make_unique<FootSwitch>();
    foot->setTitle (juce::String (info.name) + " on or off");
    foot->setTooltip ("Switch " + juce::String (info.name) + " on or off");
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, info.onId, *foot);
    foot->onStateChange = [this] { repaint(); };
    addAndMakeVisible (*foot);
}

void PedalPage::setUpDelayControls()
{
    auto& apvts = processor.apvts;

    tempoKnob = std::make_unique<fd::Knob> (apvts, "delay.tempo", "Tempo", [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; });
    addChildComponent (*tempoKnob);

    for (auto* button : { &pingButton, &syncButton, &hostButton })
    {
        button->setClickingTogglesState (true);
        button->getProperties().set ("chip", true);
        addAndMakeVisible (*button);
    }

    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "delay.pingpong", pingButton));
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "delay.sync", syncButton));
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "delay.host", hostButton));

    pingButton.setTooltip ("On: the repeats alternate left and right. Off: they are centred.");
    syncButton.setTooltip ("On: the delay time follows a tempo and a note, and the Time knob steps aside.");
    hostButton.setTooltip ("Follow the tempo of the program running the plugin (not available in the standalone app).");

    for (int i = 0; i < amp::fx::delayDivisionCount; ++i)
        divisionBox.addItem (amp::fx::delayDivisionNames[i], i + 1);

    divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, "delay.division", divisionBox);
    divisionBox.setTitle ("Delay note");
    addAndMakeVisible (divisionBox);

    tapButton.getProperties().set ("chip", true);
    tapButton.onClick = [this] { tapTempo(); };
    tapButton.setTooltip ("Tap the beat. Switches the delay to tempo mode.");
    addAndMakeVisible (tapButton);

    for (auto* b : { &pingButton, &syncButton, &hostButton })
        b->onStateChange = [this] { updateDelayControls(); };

    updateDelayControls();
    timerCallback();
    startTimerHz (8);
}

// In tempo mode the Time knob gives way to Tempo, and the note and tap controls apply.
void PedalPage::updateDelayControls()
{
    const bool sync = syncButton.getToggleState();
    knobs[0]->setVisible (! sync);
    tempoKnob->setVisible (sync);
    tempoKnob->setEnabled (! (hostButton.getToggleState() && processor.getHostBpm() > 0.0));
    divisionBox.setEnabled (sync);
    hostButton.setEnabled (sync);
}

void PedalPage::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();

    if (! taps.empty() && now - taps.back() > 2000.0)
        taps.clear();

    taps.push_back (now);

    if (taps.size() > 5)
        taps.erase (taps.begin());

    if (taps.size() < 2)
        return;

    const double interval = (taps.back() - taps.front()) / (double) (taps.size() - 1);
    const double bpm = juce::jlimit (40.0, 240.0, 60000.0 / interval);

    if (auto* tempo = processor.apvts.getParameter ("delay.tempo"))
        tempo->setValueNotifyingHost (tempo->convertTo0to1 ((float) bpm));

    if (auto* sync = processor.apvts.getParameter ("delay.sync"))
        sync->setValueNotifyingHost (1.0f);
}

void PedalPage::timerCallback()
{
    const juce::String text = juce::String (juce::roundToInt (processor.getDelayMs())) + " ms";
    juce::String side;

    if (syncButton.getToggleState())
        side = hostButton.getToggleState() ? (processor.getHostBpm() > 0.0 ? juce::String (juce::roundToInt (processor.getHostBpm())) + " BPM (host)" : juce::String ("no host tempo"))
                                           : juce::String (juce::roundToInt (tempoKnob->getValue())) + " BPM";

    side += "|" + (syncButton.getToggleState() ? divisionBox.getText() : juce::String ("set by hand"));

    if (text != lastReadout || side != lastSide)
    {
        lastReadout = text;
        lastSide = side;
        repaint (echoGlass.toNearestInt());
    }

    updateDelayControls();
}

double PedalPage::knobValue (int index) const
{
    return index < (int) knobs.size() ? knobs[(size_t) index]->getValue() : 0.0;
}

namespace
{
const juce::Colour pedalTint[] = { juce::Colour (0xff2d7aa6), juce::Colour (0xffc2402a), juce::Colour (0xffe08a1e), juce::Colour (0xff000000),
                                   juce::Colour (0xff000000), juce::Colour (0xff000000), juce::Colour (0xff2f8f60), juce::Colour (0xff7a58c4) };

// Wraps text to a width and draws it; returns the y after the last line.
float drawWrapped (juce::Graphics& g, const juce::String& text, float x, float y, float maxW, const juce::Font& font, float lineH)
{
    g.setFont (font);
    juce::StringArray words;
    words.addTokens (text, " ", "");
    juce::String line;

    for (const auto& word : words)
    {
        const auto trial = line.isEmpty() ? word : line + " " + word;

        if (! line.isEmpty() && fd::textWidth (font, trial) > maxW)
        {
            g.drawText (line, juce::Rectangle<float> (x, y, maxW + 20.0f, lineH), juce::Justification::centredLeft, false);
            y += lineH;
            line = word;
        }
        else
            line = trial;
    }

    if (line.isNotEmpty())
    {
        g.drawText (line, juce::Rectangle<float> (x, y, maxW + 20.0f, lineH), juce::Justification::centredLeft, false);
        y += lineH;
    }

    return y;
}
}

void PedalPage::paintSideText (juce::Graphics& g, juce::Rectangle<float> column, bool right)
{
    const auto& info = blocks::info (block);
    const float x = column.getX(), maxW = wide ? 232.0f : 258.0f, lineH = 19.6f;
    const auto bodyFont = fd::font (fd::Face::Medium, 13.5f);
    const auto body = juce::Colour (0xff8d9097);

    if (! right)
    {
        static const char* blurb[blocks::Count] = {
            "Evens out the level before the amp. Sustain is how hard it squeezes; Blend mixes the dry signal back in.",
            "Adds clean level in front of the amp. Boost sets how much; Tone sets how bright.",
            "Sits before the amp, third in the chain. Drag its tile in the strip to move it.",
            "", "", "",
            "Echoes after the cabinet. Set the time by hand, by tapping, or by a note length at the tempo. Host follows your DAW.",
            "The small room after the cabinet. At 5 each it is the room the amp was voiced with; Room at 0 takes it out of the signal path." };

        float y = column.getY() + 6.0f;
        g.setColour (fd::ink());
        g.setFont (fd::font (fd::Face::Bold, 15.0f));
        g.drawText (info.shortName, juce::Rectangle<float> (x, y, 260.0f, 18.0f), juce::Justification::centredLeft, false);
        y += 28.0f;
        g.setColour (body);
        y = drawWrapped (g, blurb[block], x, y, maxW, bodyFont, lineH) + 14.0f - 3.0f;

        y += 22.0f - 7.0f;
        g.setColour (fd::ink());
        g.setFont (fd::font (fd::Face::Bold, 15.0f));
        g.drawText ("The pedal family", juce::Rectangle<float> (x, y, 260.0f, 18.0f), juce::Justification::centredLeft, false);
        y += 28.0f + 6.0f;

        // The five pedals, each in its own colour; this one outlined in ember.
        const int family[5] = { blocks::Comp, blocks::Boost, blocks::Drive, blocks::Delay, blocks::Reverb };

        for (int i = 0; i < 5; ++i)
        {
            const auto r = juce::Rectangle<float> (x + (float) i * 54.0f, y, 44.0f, 68.0f);
            const auto tint = pedalTint[family[i]];
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRoundedRectangle (r.translated (0.0f, 6.0f).expanded (1.0f, 0.0f), 10.0f);
            g.setGradientFill (juce::ColourGradient (tint, r.getX(), r.getY(), juce::Colour (0xff0c0d0f), r.getRight(), r.getBottom() + 14.0f, false));
            g.fillRoundedRectangle (r, 9.0f);
            g.setColour (juce::Colours::white.withAlpha (0.22f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 8.0f, r.getRight() - 8.0f);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
            const auto knob = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ r.getCentreX(), r.getY() + 18.0f });
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb0b0b0), knob.getX() + 5.0f, knob.getY() + 4.0f, juce::Colour (0xff222222), knob.getRight(), knob.getBottom(), true));
            g.fillEllipse (knob);

            if (family[i] == block)
            {
                g.setColour (fd::ember().withAlpha (0.25f));
                g.drawRoundedRectangle (r.expanded (5.0f), 12.0f, 4.0f);
                g.setColour (fd::ember());
                g.drawRoundedRectangle (r.expanded (3.0f), 11.0f, 1.5f);
            }
        }

        y += 68.0f + 18.0f;
        g.setColour (body);
        drawWrapped (g, "Each pedal has its own anodised colour. Knobs and the lamp stay ember.", x, y, maxW, bodyFont, lineH);
    }
    else
    {
        static const char* note[blocks::Count] = {
            "White is what you play. Orange is what comes out, evened out by Sustain and Blend.",
            "White is what you play. Orange is what comes out.",
            "White is what you play. Orange is what comes out. The shape follows the Drive and Level knobs.",
            "", "", "",
            "Each echo is quieter than the last. Repeats sets how fast they die away.",
            "How the room fades after a note. A longer Decay stretches the tail." };

        g.setColour (body);
        drawWrapped (g, note[block], x, glass.getBottom() + 14.0f - 3.0f, maxW, bodyFont, lineH);
    }
}

void PedalPage::paintPicture (juce::Graphics& g, juce::Rectangle<float> area)
{
    fd::drawNineSlice (g, "glass", area);
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area.reduced (3.0f).toNearestInt());
    g.setOrigin (area.getPosition().toInt());

    static const char* caption[blocks::Count] = { "Input and output", "Input and output", "Input and output", "", "", "", "Repeats", "Decay" };
    g.setColour (juce::Colour (0xff7b7e86));
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText (caption[block], juce::Rectangle<float> (16.0f, 8.0f, 200.0f, 20.0f), juce::Justification::centredLeft, false);

    const float pw = area.getWidth() - 30.0f, ph = block == blocks::Delay ? 130.0f : 170.0f, px = 15.0f, py = block == blocks::Delay ? 52.0f : 46.0f;

    if (block == blocks::Delay)
    {
        // Seven echoes, each quieter than the one before.
        const double repeats = knobValue (1);

        for (int i = 0; i < 7; ++i)
        {
            const float a = (float) std::pow (0.2 + repeats / 10.0 * 0.65, (double) i);
            const auto bar = juce::Rectangle<float> (px + 12.0f + (float) i * (pw / 7.15f), py + 120.0f - a * 105.0f, 14.0f, juce::jmax (1.5f, a * 105.0f));
            g.setColour (fd::ember().withAlpha (0.12f + a * 0.2f));
            g.fillRoundedRectangle (bar.expanded (3.0f), 5.0f);
            g.setColour (fd::ember().withAlpha (0.35f + a * 0.65f));
            g.fillRoundedRectangle (bar, 3.0f);
        }

        return;
    }

    if (block == blocks::Reverb)
    {
        const double decay = knobValue (1);
        g.setColour (juce::Colours::white.withAlpha (0.05f));

        for (int i = 0; i < 40; ++i)
        {
            const double e = std::exp (-i / (5.0 + decay * 2.6)) * 130.0;
            const float h = (float) juce::jmax (4.0, e * (0.6 + 0.4 * std::sin (i * 2.3)));
            g.fillRoundedRectangle (px + (float) i * 7.4f, py + 150.0f - h, 5.0f, h, 1.5f);
        }

        juce::Path path;

        for (int i = 0; i < 60; ++i)
        {
            const float x = px + (float) i * 5.0f, y = py + 30.0f + (float) (140.0 * (1.0 - std::exp (-i / (6.0 + decay * 3.2))) * 0.9);
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }

        fd::strokeGlow (g, path, fd::ember(), 3.0f, 7.0f);
        return;
    }

    // Comp, boost and drive: the same sine in and what comes out of the pedal.
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) (py + ph * 0.5f), px, px + pw);

    const double sustain = knobValue (0), level = knobValue (block == blocks::Drive ? 2 : 1), tone = knobValue (1);
    juce::ignoreUnused (tone);
    juce::Path in, out;
    const int steps = 160;

    for (int i = 0; i <= steps; ++i)
    {
        const double t = (double) i / steps, x = px + t * pw;
        double s = std::sin (t * juce::MathConstants<double>::pi * 4.0) * 0.55, o;

        if (block == blocks::Drive)
            o = std::tanh ((1.0 + sustain * 1.7) * s * 1.5) * (level / 6.5 * 0.9);
        else if (block == blocks::Boost)
        {
            const double gain = 1.0 + sustain / 10.0 * 2.2;
            o = std::tanh (s * gain * 1.2) / std::tanh (1.2) * 0.75;
        }
        else   // comp: a note that dies away, and the same note evened out
        {
            const double envelope = std::exp (-2.4 * t);
            s = std::sin (t * juce::MathConstants<double>::pi * 9.0) * 0.92 * (0.12 + 0.88 * envelope);
            const double squeeze = sustain / 10.0 * 4.5;
            o = s / (1.0 + squeeze * envelope) * (1.0 + squeeze * 0.5);
        }

        const float yIn = py + (float) ph * 0.5f - (float) s * ph * 0.45f, yOut = py + (float) ph * 0.5f - (float) o * ph * 0.45f;
        if (i == 0) { in.startNewSubPath ((float) x, yIn); out.startNewSubPath ((float) x, yOut); }
        else        { in.lineTo ((float) x, yIn); out.lineTo ((float) x, yOut); }
    }

    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.strokePath (in, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
    fd::strokeGlow (g, out, fd::ember(), 3.0f, 7.0f);
}

void PedalPage::paint (juce::Graphics& g)
{
    const auto& info = blocks::info (block);

    // The side columns.
    paintSideText (g, juce::Rectangle<float> (0.0f, 6.0f, wide ? 285.0f : 330.0f, 300.0f), false);
    paintPicture (g, glass);
    paintSideText (g, glass.withHeight (0.0f), true);

    // The enclosure, its jacks and its etched title.
    static const char* art[blocks::Count] = { "pedal_comp", "pedal_boost", "pedal_drive", "", "", "", "pedal_delay", "pedal_reverb" };
    fd::drawArt (g, art[block], pedal);

    g.setColour (juce::Colour (0xffb9bcc3));
    g.setFont (fd::font (fd::Face::Display, 12.0f, 0.3f));
    g.drawText (juce::String (info.shortName).toUpperCase(), juce::Rectangle<float> (pedal.getX(), pedal.getY() + 26.0f, pedal.getWidth(), 16.0f), juce::Justification::centred, false);

    fd::drawArt (g, "footswitch", foot->getBounds().toFloat().reduced (foot->isDown() ? 1.5f : 0.0f));

    // The lamp above the footswitch.
    const bool on = foot->getToggleState();
    const auto led = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ pedal.getCentreX(), pedal.getBottom() - 150.0f + 8.0f });
    g.setColour (juce::Colour (0xff0a0a0b));
    g.fillEllipse (led.expanded (3.0f));

    if (on)
    {
        juce::ColourGradient glow (fd::ember().withAlpha (0.6f), led.getCentreX(), led.getCentreY(), fd::ember().withAlpha (0.0f), led.getCentreX() + 30.0f, led.getCentreY(), true);
        g.setGradientFill (glow);
        g.fillEllipse (led.expanded (30.0f));
    }

    g.setGradientFill (on ? juce::ColourGradient (juce::Colour (0xfffff1e8), led.getX() + 6.0f, led.getY() + 5.0f, juce::Colour (0xff9a2f0a), led.getRight(), led.getBottom(), true)
                          : juce::ColourGradient (juce::Colour (0xff555555), led.getX() + 6.0f, led.getY() + 5.0f, juce::Colour (0xff222222), led.getRight(), led.getBottom(), true));
    g.fillEllipse (led);

    if (on)
    {
        g.setColour (fd::ember().withAlpha (0.75f));
        g.fillEllipse (led.reduced (3.5f));
        g.setColour (juce::Colour (0xfffff1e8).withAlpha (0.9f));
        g.fillEllipse (led.reduced (5.5f).translated (-1.0f, -1.0f));
    }

    // The delay's echo-time window.
    if (block == blocks::Delay)
    {
        fd::drawNineSlice (g, "glass", echoGlass);
        g.setColour (juce::Colour (0xff7b7e86));
        g.setFont (fd::font (fd::Face::SemiBold, 12.0f));
        g.drawText ("Echo time", juce::Rectangle<float> (echoGlass.getX() + 22.0f, echoGlass.getY() + 10.0f, 200.0f, 16.0f), juce::Justification::centredLeft, false);

        const auto big = fd::font (fd::Face::Bold, 34.0f);
        g.setFont (big);
        g.setColour (fd::ember().withAlpha (0.3f));
        g.drawText (lastReadout, juce::Rectangle<float> (echoGlass.getX() + 22.0f, echoGlass.getY() + 25.0f, 240.0f, 40.0f).expanded (1.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colour (0xffffe1d2));
        g.drawText (lastReadout, juce::Rectangle<float> (echoGlass.getX() + 22.0f, echoGlass.getY() + 25.0f, 240.0f, 40.0f), juce::Justification::centredLeft, false);

        const auto parts = juce::StringArray::fromTokens (lastSide, "|", "");

        if (parts.size() == 2)
        {
            g.setColour (fd::emberText());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText (parts[0], juce::Rectangle<float> (echoGlass.getRight() - 222.0f, echoGlass.getY() + 12.0f, 200.0f, 17.0f), juce::Justification::centredRight, false);
            g.setColour (juce::Colour (0xff7b7e86));
            g.drawText (parts[1], juce::Rectangle<float> (echoGlass.getRight() - 222.0f, echoGlass.getY() + 29.0f, 200.0f, 17.0f), juce::Justification::centredRight, false);
        }
    }
}

void PedalPage::resized()
{
    // Positions come from design/foundry/layout/<page>.json, in window coordinates; this page starts at (28, 218).
    const auto at = [] (float x, float y, float w, float h) { return juce::Rectangle<float> (x - 28.0f, y - 218.0f, w, h); };

    pedal = at (wide ? 340.0f : 400.0f, 220.0f, wide ? 520.0f : 400.0f, 578.0f);
    glass = wide ? at (887.0f, 224.0f, 285.0f, 200.0f) : at (842.0f, 224.0f, 330.0f, 236.0f);

    switch (block)
    {
        case blocks::Comp:
            knobs[0]->setBox (at (446.0f, 276.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (622.0f, 276.0f, 132.0f, 132.0f));
            knobs[2]->setBox (at (446.0f, 484.0f, 132.0f, 132.0f));
            knobs[3]->setBox (at (622.0f, 484.0f, 132.0f, 132.0f));
            break;

        case blocks::Boost:
            knobs[0]->setXL (true);
            // The design's boost layout put the Tone label under the footswitch, so the knobs are a little smaller and higher.
            knobs[0]->setBox (at (525.0f, 268.0f, 150.0f, 150.0f));
            knobs[1]->setBox (at (554.0f, 488.0f, 92.0f, 92.0f));
            break;

        case blocks::Drive:
            knobs[0]->setXL (true);
            knobs[0]->setBox (at (502.0f, 274.0f, 196.0f, 196.0f));
            knobs[1]->setBox (at (436.0f, 532.0f, 112.0f, 112.0f));
            knobs[2]->setBox (at (652.0f, 532.0f, 112.0f, 112.0f));
            break;

        case blocks::Reverb:
            knobs[0]->setXL (true);
            knobs[0]->setBox (at (522.0f, 264.0f, 156.0f, 156.0f));
            knobs[1]->setBox (at (440.0f, 488.0f, 92.0f, 92.0f));
            knobs[2]->setBox (at (554.0f, 488.0f, 92.0f, 92.0f));
            knobs[3]->setBox (at (668.0f, 488.0f, 92.0f, 92.0f));
            break;

        case blocks::Delay:
        {
            echoGlass = at (380.0f, 282.0f, 440.0f, 70.0f);
            knobs[0]->setBox (at (378.0f, 372.0f, 132.0f, 132.0f));
            tempoKnob->setBox (at (378.0f, 372.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (524.0f, 382.0f, 96.0f, 96.0f));
            knobs[2]->setBox (at (622.0f, 382.0f, 96.0f, 96.0f));
            knobs[3]->setBox (at (720.0f, 382.0f, 96.0f, 96.0f));
            pingButton.setBounds (at (373.5f, 596.0f, 108.5f, 34.0f).toNearestInt());
            syncButton.setBounds (at (490.0f, 596.0f, 85.5f, 34.0f).toNearestInt());
            hostButton.setBounds (at (583.5f, 596.0f, 73.0f, 34.0f).toNearestInt());
            tapButton.setBounds (at (664.5f, 596.0f, 50.0f, 34.0f).toNearestInt());
            divisionBox.setBounds (at (722.5f, 596.0f, 104.0f, 34.0f).toNearestInt());
            break;
        }

        default: break;
    }

    foot->setBounds (at (551.0f, 670.0f, 98.0f, 98.0f).toNearestInt());
}

//==============================================================================
namespace
{
// What a knob reads in real units, where the effect has some. Returns an empty function for a plain 0..10 knob.
std::function<juce::String (double)> formatFor (const juce::String& id)
{
    const auto spread = [] (double v) { return std::pow (4.0, 2.0 * (v / 10.0 - 0.5)); };

    if (id == "delay.time")
        return [] (double v) { const double ms = 40.0 * std::pow (25.0, v / 10.0);
                               return ms >= 995.0 ? juce::String ("1.0 s") : juce::String (juce::roundToInt (ms)) + " ms"; };

    if (id == "reverb.decay")
        return [spread] (double v) { return juce::String (0.9 * spread (v), 2) + " s"; };

    if (id == "reverb.size")
        return [spread] (double v) { return juce::String (juce::roundToInt (12.0 * spread (v))) + " ms"; };

    if (id == "reverb.tone")
        return [spread] (double v) { return juce::String (5.0 * spread (v), 1) + " kHz"; };

    return {};
}
}

EffectPage::EffectPage (AmpProcessor& p, int block)
    : panel (blocks::info (block).name, accentFor (block))
{
    const auto& info = blocks::info (block);

    for (int i = 0; i < info.numKnobs; ++i)
        panel.addKnob (p.apvts, info.knobs[i].id, info.knobs[i].label, formatFor (info.knobs[i].id));

    // Few knobs sit left, at a sensible size.
    panel.setMinimumSlots (3);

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
    : processor (p)
{
    const auto accent = accentFor (blocks::Eq);
    const auto& info = blocks::info (blocks::Eq);

    for (size_t i = 0; i < faders.size(); ++i)
    {
        auto& fader = faders[i];
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setColour (juce::Slider::thumbColourId, brass);
        fader.setColour (juce::Slider::trackColourId, brass.withAlpha (0.5f));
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

    // Reset puts every band and the level back to flat. Double-clicking a fader does the same for that band.
    resetButton.setTooltip ("Flatten all ten bands and the level");
    resetButton.onClick = [this]
    {
        const auto& eqInfo = blocks::info (blocks::Eq);

        for (int i = 0; i < eqInfo.numKnobs; ++i)
            if (auto* parameter = processor.apvts.getParameter (eqInfo.knobs[i].id))
            {
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (parameter->getDefaultValue());
                parameter->endChangeGesture();
            }
    };
    addAndMakeVisible (resetButton);

    for (auto& fader : faders)
        fader.setDoubleClickReturnValue (true, 5.0);

    startTimerHz (30);
}

// The slot beside each fader where its band's level shows.
juce::Rectangle<float> EqPage::meterBounds (size_t band) const
{
    const auto b = faders[band].getBounds();
    return { (float) b.getCentreX() + 16.0f, (float) b.getY() + 10.0f, 6.0f, (float) b.getHeight() - 10.0f - 26.0f };
}

void EqPage::timerCallback()
{
    float peaks[amp::fx::eqBands];
    processor.takeEqBandPeaks (peaks);

    // Rise at once, fall at about 40 dB a second, on a -60..0 dB scale.
    const float fall = 0.022f;
    bool changed = false;

    for (size_t i = 0; i < bandLevel.size(); ++i)
    {
        const float position = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peaks[i], -60.0f) + 60.0f) / 60.0f);
        const float next = juce::jmax (position, bandLevel[i] - fall);

        if (next != bandLevel[i])
        {
            bandLevel[i] = next;
            changed = true;
        }
    }

    if (changed)
        for (size_t i = 0; i < bandLevel.size(); ++i)
            repaint (meterBounds (i).expanded (1.0f).toNearestInt());
}

void EqPage::paint (juce::Graphics& g)
{
    // A rack-style panel: brushed metal, brass trim, screws.
    {
        const auto pnl = panelArea.toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff35373c), pnl.getX(), pnl.getY(), juce::Colour (0xff222327), pnl.getX(), pnl.getBottom(), false));
        g.fillRoundedRectangle (pnl, 8.0f);
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (panelArea);
            g.setColour (juce::Colours::white.withAlpha (0.025f));
            for (float yy = pnl.getY(); yy < pnl.getBottom(); yy += 2.0f) g.drawHorizontalLine ((int) yy, pnl.getX(), pnl.getRight());
        }
        g.setColour (brass.withAlpha (0.8f));
        g.drawRoundedRectangle (pnl.reduced (0.5f), 8.0f, 1.5f);
        paintScrew (g, { pnl.getX() + 9.0f, pnl.getY() + 9.0f }, 3.5f);
        paintScrew (g, { pnl.getRight() - 9.0f, pnl.getY() + 9.0f }, 3.5f);
        paintScrew (g, { pnl.getX() + 9.0f, pnl.getBottom() - 9.0f }, 3.5f);
        paintScrew (g, { pnl.getRight() - 9.0f, pnl.getBottom() - 9.0f }, 3.5f);
        g.setColour (cream.withAlpha (0.85f));
        g.setFont (font (12.0f, true));
        g.drawText ("GRAPHIC EQUALISER   31 HZ TO 16 KHZ", panelArea.getX() + 22, panelArea.getY() + 8, 300, 24, juce::Justification::centredLeft);
    }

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

    // Band meters: the level of the signal in each band, as it reaches the EQ.
    for (size_t i = 0; i < bandLevel.size(); ++i)
    {
        const auto m = meterBounds (i);
        g.setColour (juce::Colour (0xff0c0d0f));
        g.fillRoundedRectangle (m, 2.0f);

        const auto lit = m.withTop (m.getBottom() - m.getHeight() * bandLevel[i]);
        g.saveState();
        g.reduceClipRegion (lit.toNearestInt());
        g.setColour (juce::Colour (0xff5cc3b2));
        g.fillRoundedRectangle (m, 2.0f);
        g.setColour (juce::Colour (0xffe0a63c));
        g.fillRect (m.withBottom (m.getY() + m.getHeight() * 0.25f));
        g.setColour (juce::Colour (0xffe0654f));
        g.fillRect (m.withBottom (m.getY() + m.getHeight() * 0.1f));
        g.restoreState();
    }
}

void EqPage::resized()
{
    panelArea = getLocalBounds().withHeight (juce::jmin (getHeight(), (int) ((float) getWidth() * 0.62f)));
    auto area = panelArea.reduced (12, 8);
    auto titleRow = area.removeFromTop (24);
    onButton.setBounds (titleRow.removeFromRight (60));
    resetButton.setBounds (titleRow.removeFromRight (64).reduced (0, 1));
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

namespace
{
juce::String decibelsText (double v)    { const double db = (v - 5.0) * 2.4; return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB"; }
juce::String alignText (double v)       { const double ms = (v - 5.0) * 0.2; return (ms > 0.005 ? "+" : "") + juce::String (ms, 2) + " ms"; }
juce::String blendText (double v)       { return juce::String (juce::roundToInt (v * 10.0)) + "%"; }
juce::String lowCutText (double v)      { return v <= 0.0 ? "off" : juce::String (juce::roundToInt (20.0 * std::pow (25.0, v / 10.0))) + " Hz"; }
juce::String highCutText (double v)     { return v >= 10.0 ? "off" : juce::String (juce::roundToInt (20000.0 * std::pow (0.05, 1.0 - v / 10.0))) + " Hz"; }
}

CabPage::CabPage (AmpProcessor& p)
    : processor (p)
{
    onButton.setColour (juce::ToggleButton::tickColourId, accentFor (blocks::Cab));
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "cab", onButton);
    addAndMakeVisible (onButton);

    builtinIr.onClick = [this] { processor.requestBuiltinCab(); };
    loadIr1.onClick = [this] { chooseIrFile (0); };
    loadIr2.onClick = [this] { chooseIrFile (1); };
    clearIr2.onClick = [this] { processor.clearSecondIr(); };

    for (auto* button : { &builtinIr, &loadIr1, &loadIr2, &clearIr2 })
        addAndMakeVisible (button);

    irList1.setTitle ("Cabinet IR 1");
    irList2.setTitle ("Cabinet IR 2");

    for (auto* list : { &irList1, &irList2 })
    {
        list->setTooltip ("Audio files in " + AmpProcessor::irFolder().getFullPathName() + " are listed here");
        addAndMakeVisible (list);
    }

    irList1.onChange = [this] { irListChanged (0); };
    irList2.onChange = [this] { irListChanged (1); };

    const auto& info = blocks::info (blocks::Cab);
    const std::function<juce::String (double)> formats[] = { blendText, decibelsText, alignText, {}, {}, lowCutText, highCutText };

    // Position and Distance only shape the tone (see CabSim.h). To drop them from the page, set this to false;
    // the parameters stay, so saved settings still load.
    constexpr bool showMicVoicing = true;

    for (int i = 0; i < info.numKnobs; ++i)
        if (showMicVoicing || (i != 3 && i != 4))
            mix.addKnob (p.apvts, info.knobs[i].id, info.knobs[i].label, formats[i]);

    addAndMakeVisible (mix);
    startTimerHz (10);

    // The IR names follow the processor, which announces every change of IR on the message thread.
    processor.irBroadcaster.addChangeListener (this);
    scanIrFolder();
}

CabPage::~CabPage()
{
    stopTimer();
    processor.irBroadcaster.removeChangeListener (this);
}

// Fills the lists with the built-in cabinet (or "empty", for slot 2), every audio file in the IR folder and,
// if a cabinet in use came from somewhere else, that file too. Called when the folder's contents or the chosen IRs change.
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

    for (const auto* property : { &AmpProcessor::cabIrProperty, &AmpProcessor::cabIr2Property })
    {
        const juce::File current (processor.apvts.state.getProperty (*property, juce::var()).toString());

        if (current != juce::File {} && ! found.contains (current))
            found.add (current);   // a file chosen with Load... from elsewhere, or one that has since gone
    }

    // Only rebuild what changed, and not under an open menu.
    const bool listChanged = found != irFiles;

    if (! listChanged || irList1.isPopupActive() || irList2.isPopupActive())
    {
        if (! listChanged)
            showIrNames();
        return;
    }

    irFiles = found;
    updatingIrList = true;
    irList1.clear (juce::dontSendNotification);
    irList2.clear (juce::dontSendNotification);
    irList1.addItem ("Built-in cabinet", builtinId);
    irList2.addItem ("Empty", builtinId);

    for (int i = 0; i < irFiles.size(); ++i)
    {
        const auto name = shortName (irFiles[i]) + (irFiles[i].existsAsFile() ? "" : "  (missing)");
        irList1.addItem (name, firstFileId + i);
        irList2.addItem (name, firstFileId + i);
    }

    updatingIrList = false;
    showIrNames();
}

void CabPage::showIrNames()
{
    updatingIrList = true;

    const juce::Identifier* properties[] = { &AmpProcessor::cabIrProperty, &AmpProcessor::cabIr2Property };
    juce::ComboBox* lists[] = { &irList1, &irList2 };

    for (int slot = 0; slot < 2; ++slot)
    {
        const juce::File current (processor.apvts.state.getProperty (*properties[slot], juce::var()).toString());
        const int index = current == juce::File {} ? -1 : irFiles.indexOf (current);
        lists[slot]->setSelectedId (index < 0 ? builtinId : firstFileId + index, juce::dontSendNotification);
    }

    updatingIrList = false;
}

void CabPage::irListChanged (int slot)
{
    if (updatingIrList)
        return;

    const int id = (slot == 0 ? irList1 : irList2).getSelectedId();

    if (id == builtinId)
    {
        if (slot == 0)
            processor.requestBuiltinCab();
        else
            processor.clearSecondIr();

        return;
    }

    const auto file = irFiles[id - firstFileId];

    // A file that has gone, or can't be read, leaves the cabinet as it was.
    if (! file.existsAsFile() || ! processor.requestIrFile (file, slot))
    {
        showCouldntRead (file);
        showIrNames();
    }
}

void CabPage::chooseIrFile (int slot)
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load impulse response", juce::File {}, AmpProcessor::irFilePatterns());

    // The dialog is asynchronous, so don't touch this page if it has been closed by the time it returns.
    juce::Component::SafePointer<CabPage> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis, slot] (const juce::FileChooser& chooser)
                              {
                                  if (safeThis == nullptr)
                                      return;

                                  const auto result = chooser.getResult();

                                  // A file that can't be read leaves the cabinet as it was, so say what happened.
                                  if (result.existsAsFile() && ! safeThis->processor.requestIrFile (result, slot))
                                      showCouldntRead (result);
                              });
}

namespace
{
// A speaker seen from the front: a basket ring, the cone's ridges and a dust cap.
void paintSpeaker (juce::Graphics& g, juce::Point<float> c, float r, float alpha)
{
    g.setColour (juce::Colour (0xff050505).withAlpha (alpha));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    for (int i = 0; i < 6; ++i)
    {
        const float rr = r * (0.92f - 0.11f * (float) i);
        g.setColour (juce::Colour (i % 2 == 0 ? 0xff2b2723 : 0xff191613).withAlpha (alpha));
        g.fillEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f);
    }

    g.setColour (juce::Colour (0xff8a7a5a).withAlpha (alpha * 0.8f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.5f);

    const float cap = r * 0.3f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4640).withAlpha (alpha), c.x - cap, c.y - cap,
                                             juce::Colour (0xff12100e).withAlpha (alpha), c.x + cap, c.y + cap, false));
    g.fillEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f);
}
}

void CabPage::paint (juce::Graphics& g)
{
    // The cabinet front: a trimmed case, grille cloth, and a speaker for each IR slot.
    const auto f = front.toFloat();
    g.setColour (juce::Colour (0xff0b0b0c));
    g.fillRoundedRectangle (f, 12.0f);
    g.setColour (juce::Colour (0xff2a2b2e));
    g.drawRoundedRectangle (f.reduced (0.5f), 12.0f, 1.5f);

    const auto cloth = f.reduced (10.0f);
    g.setColour (juce::Colour (0xff1c1712));
    g.fillRoundedRectangle (cloth, 6.0f);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (cloth.toNearestInt());
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        for (float xx = cloth.getX(); xx < cloth.getRight(); xx += 4.0f) g.drawVerticalLine ((int) xx, cloth.getY(), cloth.getBottom());
        for (float yy = cloth.getY(); yy < cloth.getBottom(); yy += 4.0f) g.drawHorizontalLine ((int) yy, cloth.getX(), cloth.getRight());
    }
    g.setColour (brass.withAlpha (0.8f));
    g.drawRoundedRectangle (cloth.reduced (0.5f), 6.0f, 1.5f);

    const bool cabOn = onButton.getToggleState();
    const bool second = processor.apvts.state.getProperty (AmpProcessor::cabIr2Property).toString().isNotEmpty();
    const float blend = processor.apvts.getRawParameterValue ("cab.blend")->load() * 0.1f;
    const float r = cloth.getHeight() * 0.42f;
    const float base = cabOn ? 1.0f : 0.4f;

    paintSpeaker (g, { cloth.getWidth() * 0.27f + cloth.getX(), cloth.getCentreY() }, r, base);
    paintSpeaker (g, { cloth.getWidth() * 0.73f + cloth.getX(), cloth.getCentreY() }, r, base * (second ? 0.35f + 0.65f * blend : 0.2f));

    g.setColour (cream.withAlpha (0.8f));
    g.setFont (font (12.0f, true));
    g.drawText ("IR 1", juce::Rectangle<float> (cloth.getWidth() * 0.27f + cloth.getX() + r + 6.0f, cloth.getCentreY() - 8.0f, 40.0f, 16.0f), juce::Justification::centredLeft);
    g.drawText (second ? "IR 2" : "IR 2  empty", juce::Rectangle<float> (cloth.getWidth() * 0.73f + cloth.getX() + r + 6.0f, cloth.getCentreY() - 8.0f, 70.0f, 16.0f), juce::Justification::centredLeft);

    // The IR panel: brushed metal with brass trim.
    const auto pnl = panelArea.toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff35373c), pnl.getX(), pnl.getY(), juce::Colour (0xff222327), pnl.getX(), pnl.getBottom(), false));
    g.fillRoundedRectangle (pnl, 6.0f);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (panelArea);
        g.setColour (juce::Colours::white.withAlpha (0.025f));
        for (float yy = pnl.getY(); yy < pnl.getBottom(); yy += 2.0f) g.drawHorizontalLine ((int) yy, pnl.getX(), pnl.getRight());
    }
    g.setColour (brass.withAlpha (0.8f));
    g.drawRoundedRectangle (pnl.reduced (0.5f), 6.0f, 1.5f);

    g.setColour (cream.withAlpha (0.85f));
    g.setFont (font (13.0f, true));
    g.drawText ("IR 1", irList1.getBounds().translated (-44, 0).withWidth (40), juce::Justification::centredRight);
    g.drawText ("IR 2", irList2.getBounds().translated (-44, 0).withWidth (40), juce::Justification::centredRight);
}

void CabPage::resized()
{
    const int rowHeight = juce::jmax (28, getHeight() / 13);
    front = getLocalBounds().withHeight (juce::jmax (64, getHeight() / 5));
    onButton.setBounds (front.reduced (18).removeFromRight (56).removeFromTop (24));
    panelArea = getLocalBounds().withTop (front.getBottom() + 8).withHeight (rowHeight * 2 + 34);

    auto area = panelArea.reduced (12, 10);
    area.removeFromLeft (46);   // the row names, drawn in paint()

    auto row1 = area.removeFromTop (rowHeight);
    builtinIr.setBounds (row1.removeFromRight (row1.getWidth() / 7));
    row1.removeFromRight (8);
    loadIr1.setBounds (row1.removeFromRight (row1.getWidth() / 6));
    row1.removeFromRight (8);
    irList1.setBounds (row1);

    area.removeFromTop (8);
    auto row2 = area.removeFromTop (rowHeight);
    clearIr2.setBounds (row2.removeFromRight (row2.getWidth() / 7));
    row2.removeFromRight (8);
    loadIr2.setBounds (row2.removeFromRight (row2.getWidth() / 6));
    row2.removeFromRight (8);
    irList2.setBounds (row2);

    mix.setBounds (getLocalBounds().withTrimmedTop (panelArea.getBottom() + 10));
}

//==============================================================================
std::unique_ptr<Page> makePage (AmpProcessor& processor, int block)
{
    switch (block)
    {
        case blocks::Amp:  return std::make_unique<AmpPage> (processor);
        case blocks::Cab:  return std::make_unique<CabPage> (processor);
        case blocks::Eq:   return std::make_unique<EqPage> (processor);
        default:           return std::make_unique<PedalPage> (processor, block);
    }
}

//==============================================================================
TunerPanel::TunerPanel (AmpProcessor& p) : processor (p)
{
    lower.onClick = [this] { setReference (referenceHz - 1.0f); };
    higher.onClick = [this] { setReference (referenceHz + 1.0f); };
    lower.setTooltip ("Concert pitch down 1 Hz");
    higher.setTooltip ("Concert pitch up 1 Hz");
    addAndMakeVisible (lower);
    addAndMakeVisible (higher);
    startTimerHz (30);
}

TunerPanel::~TunerPanel()
{
    stopTimer();
    processor.setTunerOpen (false);
}

void TunerPanel::visibilityChanged()
{
    processor.setTunerOpen (isVisible());
    reading = {};
    missed = 0;
}

void TunerPanel::setReference (float hz)
{
    referenceHz = juce::jlimit (415.0f, 466.0f, hz);
    processor.setTunerReferenceHz (referenceHz);
    repaint (referenceArea);
}

void TunerPanel::timerCallback()
{
    if (! isVisible())
        return;

    const auto now = processor.getTuner();

    // A note is held on screen for a moment after it fades, so the display doesn't flicker between strings.
    if (now.valid)
    {
        reading = now;
        missed = 0;
        shownCents += (now.cents - shownCents) * 0.5f;
    }
    else if (++missed > 15)
    {
        reading.valid = false;
        reading.level = now.level;
    }

    repaint();
}

void TunerPanel::paint (juce::Graphics& g)
{
    const auto accent = juce::Colour (0xffe0a63c);
    paintPanel (g, panelArea, "Tuner   the output is muted while this is open", accent, 20.0f);

    auto area = panelArea.reduced (20, 40);
    auto meterRow = area.removeFromBottom (area.getHeight() / 3).reduced (10, 0);
    const bool inTune = reading.valid && std::abs (reading.cents) < 5.0f;

    g.setFont (font ((float) area.getHeight() * 0.62f, true));
    g.setColour (reading.valid ? (inTune ? juce::Colour (0xff5cc3b2) : textColour()) : mutedColour());
    g.drawText (reading.valid ? juce::String (amp::fx::Tuner::noteName (reading.midiNote)) : juce::String(), area, juce::Justification::centred);

    g.setFont (font (16.0f));
    g.setColour (mutedColour());
    g.drawText (reading.valid ? juce::String (reading.frequencyHz, 1) + " Hz   " + (reading.cents < -0.5f ? "flat" : reading.cents > 0.5f ? "sharp" : "")
                              : juce::String ("Play a string"),
                area.removeFromBottom (24), juce::Justification::centred);

    // The cents scale: -50 to +50, a needle, and a green zone in the middle.
    const auto bar = meterRow.withSizeKeepingCentre (meterRow.getWidth(), 14).toFloat();
    g.setColour (juce::Colour (0xff0c0d0f));
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (juce::Colour (0xff5cc3b2).withAlpha (0.3f));
    g.fillRect (bar.withSizeKeepingCentre (bar.getWidth() * 0.1f, bar.getHeight()));

    g.setColour (edgeColour());

    for (int c = -50; c <= 50; c += 10)
    {
        const float x = bar.getCentreX() + bar.getWidth() * (float) c / 100.0f;
        g.drawVerticalLine ((int) x, bar.getY() - (c == 0 ? 8.0f : 4.0f), bar.getBottom() + (c == 0 ? 8.0f : 4.0f));
    }

    if (reading.valid)
    {
        const float x = bar.getCentreX() + bar.getWidth() * juce::jlimit (-50.0f, 50.0f, shownCents) / 100.0f;
        g.setColour (inTune ? juce::Colour (0xff5cc3b2) : accent);
        g.fillRoundedRectangle (x - 3.0f, bar.getY() - 10.0f, 6.0f, bar.getHeight() + 20.0f, 3.0f);
    }

    g.setColour (mutedColour());
    g.setFont (font (13.0f, true));
    g.drawText ("FLAT", meterRow.withY (meterRow.getBottom() - 6).withHeight (20), juce::Justification::centredLeft);
    g.drawText ("SHARP", meterRow.withY (meterRow.getBottom() - 6).withHeight (20), juce::Justification::centredRight);
    g.drawText ("A = " + juce::String (juce::roundToInt (referenceHz)) + " Hz", referenceArea, juce::Justification::centredRight);
}

void TunerPanel::resized()
{
    panelArea = getLocalBounds().withHeight (juce::jmin (getHeight(), (int) ((float) getWidth() * 0.62f)));
    auto title = panelArea.reduced (12, 8).removeFromTop (24);
    higher.setBounds (title.removeFromRight (28));
    title.removeFromRight (4);
    referenceArea = title.removeFromRight (80);
    title.removeFromRight (4);
    lower.setBounds (title.removeFromRight (28));
}

//==============================================================================
MetronomePanel::MetronomePanel (AmpProcessor& p) : processor (p)
{
    const auto accent = juce::Colour (0xff5cc3b2);
    bpmKnob = std::make_unique<Knob> (p.apvts, "metro.bpm", "Tempo", accent, [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; });
    beatsKnob = std::make_unique<Knob> (p.apvts, "metro.beats", "Beats in a bar", accent, [] (double v) { return juce::String (juce::roundToInt (v)); });
    levelKnob = std::make_unique<Knob> (p.apvts, "metro.level", "Click level", accent);

    for (auto* knob : { bpmKnob.get(), beatsKnob.get(), levelKnob.get() })
        addAndMakeVisible (*knob);

    bpmKnob->slider.setDoubleClickReturnValue (true, 100.0);
    beatsKnob->slider.setDoubleClickReturnValue (true, 4.0);

    startButton.setClickingTogglesState (true);
    startButton.onClick = [this] { processor.setMetronomeRunning (startButton.getToggleState()); startButton.setButtonText (startButton.getToggleState() ? "Stop" : "Start"); };
    startButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffb5472f));
    addAndMakeVisible (startButton);

    tapButton.onClick = [this] { tap(); };
    tapButton.setTooltip ("Tap the beat to set the tempo");
    addAndMakeVisible (tapButton);

    accentButton.setColour (juce::ToggleButton::tickColourId, accent);
    accentAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "metro.accent", accentButton);
    addAndMakeVisible (accentButton);

    startButton.setToggleState (processor.isMetronomeRunning(), juce::dontSendNotification);
    startButton.setButtonText (processor.isMetronomeRunning() ? "Stop" : "Start");
    startTimerHz (30);
}

MetronomePanel::~MetronomePanel() { stopTimer(); }

void MetronomePanel::tap()
{
    const double now = juce::Time::getMillisecondCounterHiRes();

    if (! taps.empty() && now - taps.back() > 2000.0)
        taps.clear();

    taps.push_back (now);

    if (taps.size() > 6)
        taps.erase (taps.begin());

    if (taps.size() < 2)
        return;

    const double interval = (taps.back() - taps.front()) / (double) (taps.size() - 1);

    if (auto* tempo = processor.apvts.getParameter ("metro.bpm"))
        tempo->setValueNotifyingHost (tempo->convertTo0to1 ((float) juce::jlimit (30.0, 300.0, 60000.0 / interval)));
}

void MetronomePanel::timerCallback()
{
    const int b = processor.isMetronomeRunning() ? processor.getMetronomeBeat() : 0;
    const int inBar = juce::roundToInt (processor.apvts.getRawParameterValue ("metro.beats")->load());

    if (b != beat || inBar != beatsInBar)
    {
        beat = b;
        beatsInBar = inBar;
        repaint (lights);
    }

    if (startButton.getToggleState() != processor.isMetronomeRunning())
    {
        startButton.setToggleState (processor.isMetronomeRunning(), juce::dontSendNotification);
        startButton.setButtonText (processor.isMetronomeRunning() ? "Stop" : "Start");
    }
}

void MetronomePanel::paint (juce::Graphics& g)
{
    const auto accent = juce::Colour (0xff5cc3b2);
    paintPanel (g, panelArea, "Metronome   the click bypasses the amp and effects", accent, 20.0f);

    const int count = juce::jmax (1, beatsInBar);
    const float d = juce::jmin (26.0f, (float) lights.getWidth() / (float) count - 8.0f);
    const float total = (d + 8.0f) * (float) count - 8.0f;
    float x = (float) lights.getCentreX() - total * 0.5f;

    for (int i = 1; i <= count; ++i, x += d + 8.0f)
    {
        const bool lit = beat == i;
        const auto colour = i == 1 ? juce::Colour (0xffe0a63c) : accent;
        g.setColour (lit ? colour : juce::Colour (0xff0c0d0f));
        g.fillEllipse (x, (float) lights.getCentreY() - d * 0.5f, d, d);
        g.setColour (lit ? colour.brighter (0.4f) : edgeColour());
        g.drawEllipse (x, (float) lights.getCentreY() - d * 0.5f, d, d, 1.5f);
    }
}

void MetronomePanel::resized()
{
    panelArea = getLocalBounds().withHeight (juce::jmin (getHeight(), (int) ((float) getWidth() * 0.62f)));
    auto area = panelArea.reduced (20, 40);
    lights = area.removeFromTop (50);
    area.removeFromTop (10);

    auto row = area.removeFromTop (area.getHeight() - 60);
    const int w = row.getWidth() / 3;
    bpmKnob->setBounds (row.removeFromLeft (w));
    beatsKnob->setBounds (row.removeFromLeft (w));
    levelKnob->setBounds (row);

    area.removeFromTop (10);
    startButton.setBounds (area.removeFromLeft (140).reduced (0, 6));
    area.removeFromLeft (10);
    tapButton.setBounds (area.removeFromLeft (90).reduced (0, 6));
    area.removeFromLeft (16);
    accentButton.setBounds (area.removeFromLeft (170).reduced (0, 10));
}

//==============================================================================
namespace
{
void showMessage (const juce::String& text)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("AmpSim").withMessage (text).withButton ("OK", 0), [] (int) {});
}
}

PresetBar::PresetBar (AmpProcessor& p, int blockId, const juce::String& caption)
    : processor (p), block (blockId), captionText (caption)
{
    list.setJustificationType (juce::Justification::centredLeft);
    list.setTextWhenNothingSelected ("Presets");
    list.setTextWhenNoChoicesAvailable ("No presets yet");
    list.setTitle ("Presets");
    list.onChange = [this]
    {
        if (! filling && list.getSelectedId() > 0)
            load (list.getText());
    };
    addAndMakeVisible (list);

    saveButton.setTooltip ("Save the current settings as a preset");
    saveButton.onClick = [this] { askNameAndSave(); };
    addAndMakeVisible (saveButton);

    deleteButton.setTooltip ("Delete the selected preset");
    deleteButton.onClick = [this] { confirmDelete(); };
    addAndMakeVisible (deleteButton);

    refill();
}

void PresetBar::setBlock (int newBlock, const juce::String& caption)
{
    block = newBlock;
    captionText = caption;
    refill();
    resized();
    repaint();
}

void PresetBar::refill (const juce::String& select)
{
    filling = true;
    list.clear (juce::dontSendNotification);

    const auto names = processor.listPresets (block);

    for (int i = 0; i < names.size(); ++i)
        list.addItem (names[i], i + 1);

    const int index = names.indexOf (select);
    list.setSelectedId (index >= 0 ? index + 1 : 0, juce::dontSendNotification);
    deleteButton.setEnabled (index >= 0);
    filling = false;
}

void PresetBar::load (const juce::String& name)
{
    const auto result = processor.loadPreset (block, name);
    deleteButton.setEnabled (true);

    if (! result.ok)
        showMessage (result.message);
    else if (result.message.isNotEmpty())
        showMessage (result.message);
}

void PresetBar::askNameAndSave()
{
    auto* window = new juce::AlertWindow ("Save preset", "Name for the preset (an existing name is replaced):", juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", list.getText(), {});
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<PresetBar> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
    {
        const auto name = window->getTextEditorContents ("name");

        if (result == 1 && safe != nullptr)
            safe->save (name);
    }), true);
}

void PresetBar::save (const juce::String& name)
{
    const auto result = processor.savePreset (block, name);

    if (! result.ok)
    {
        showMessage (result.message);
        return;
    }

    refill (juce::File::createLegalFileName (name.trim()));
}

void PresetBar::confirmDelete()
{
    const auto name = list.getText();

    if (list.getSelectedId() <= 0)
        return;

    juce::Component::SafePointer<PresetBar> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Delete preset")
                                      .withMessage ("Delete the preset \"" + name + "\"? This can't be undone.")
                                      .withButton ("Delete", 1)
                                      .withButton ("Keep", 0),
                                  [safe, name] (int result)
                                  {
                                      if (result == 1 && safe != nullptr)
                                      {
                                          safe->processor.deletePreset (safe->block, name);
                                          safe->refill();
                                      }
                                  });
}

void PresetBar::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff8a8d95));
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText (captionText, captionArea, juce::Justification::centredRight, false);
}

// Laid out from the right, as in the design: Delete, Save, the 280 px list, then the caption.
void PresetBar::resized()
{
    auto area = getLocalBounds();
    const auto centred = [&] (juce::Rectangle<int> r, int h) { return r.withSizeKeepingCentre (r.getWidth(), h); };

    deleteButton.setBounds (centred (area.removeFromRight (67), 32));
    area.removeFromRight (10);
    saveButton.setBounds (centred (area.removeFromRight (59), 32));
    area.removeFromRight (10);
    list.setBounds (centred (area.removeFromRight (280), 34));
    area.removeFromRight (10);
    captionArea = area;
}
}
