#include "Pages.h"
#include "../NamLibrary.h"
#include "../RecommendedPacks.h"
#include <map>
#include <set>
#include "Tone3000Brand.h"
#include "Tone3000Browser.h"
#include "Tone3000Downloads.h"

// What the file manager calls the place deleted files go.
#if JUCE_MAC
 #define SHRED_BIN_NAME "Trash"
 #define SHRED_BIN_VERB "Trash"      // the multi-IR button: "Trash 3 IRs"
#else
 #define SHRED_BIN_NAME "Recycle Bin"
 #define SHRED_BIN_VERB "Recycle"    // "Recycle 3 IRs"
#endif

namespace ui
{
// The back plate of a page: plain and dark, no frame, screws or flames.
static void flatPlate (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::ignoreUnused (g, area);   // the pages stand on the stage without a frame
}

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
        g.setColour (selected ? fd::panelInk() : fd::cream());
        fd::drawGrenze (g, numberText, juce::Rectangle<float> (area.getX() + 16.0f, area.getY() + 8.0f, 60.0f, 30.0f), 28.0f);
        g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
        g.setColour ((selected ? fd::panelInk() : fd::creamDim()).withAlpha (0.9f));
        g.drawText (nameText, juce::Rectangle<float> (area.getX() + 16.0f, area.getY() + 36.0f, 100.0f, 18.0f), juce::Justification::centredLeft, false);

        const auto dot = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ area.getRight() - 18.5f, area.getY() + 18.5f });

        if (selected)
        {
            g.setColour (fd::lampOn().withAlpha (0.35f));
            g.fillEllipse (dot.expanded (5.0f));
        }

        g.setColour (selected ? fd::lampOn() : juce::Colour (0xff26292e));
        g.fillEllipse (dot);
    }

private:
    int index;
    juce::String numberText, nameText;
    bool selected = false;
    juce::ParameterAttachment attachment;
};

// The channel switch on the amp head: a toggle lever, up for channel 1 and down for channel 2.
class AmpPage::ChannelSwitch : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ChannelSwitch (juce::AudioProcessorValueTreeState& apvts)
        : attachment (*apvts.getParameter ("channel"), [this] (float v) { second = v > 0.5f; repaint(); })
    {
        setTitle ("Channel switch");
        setTooltip ("Channel: up is channel 1 (clean), down is channel 2 (gain)");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attachment.sendInitialUpdate();
    }

    void mouseDown (const juce::MouseEvent&) override { attachment.setValueAsCompleteGesture (second ? 0.0f : 1.0f); }
    void paint (juce::Graphics& g) override
    {
        // The lever sits at 198 on the plate and the bounds start at 160; a lamp beside each channel number shows which one is playing.
        fd::drawArt (g, second ? "amp_toggle_down" : "amp_toggle_up", juce::Rectangle<float> (110.0f, 110.0f).withCentre ({ 38.0f, 48.0f }));

        for (int i = 0; i < 2; ++i)
        {
            const bool lit = (i == 1) == second;
            const auto lamp = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ 82.0f, i == 0 ? 32.0f : 66.0f });

            if (lit)
            {
                g.setColour (fd::lampOn().withAlpha (0.35f));
                g.fillEllipse (lamp.expanded (6.0f));
            }

            g.setColour (juce::Colour (0xff201008));
            g.fillEllipse (lamp.expanded (1.5f));
            g.setColour (lit ? fd::lampOn() : juce::Colour (0xff4a3a30));
            g.fillEllipse (lamp);
        }
    }

private:
    bool second = false;
    juce::ParameterAttachment attachment;
};

// A small lamp that is also a switch (Color's on/off, the noise gate's): click it to turn the thing on or off; the lamp is lit while it is on.
class AmpPage::PowerLed : public juce::Component, public juce::SettableTooltipClient
{
public:
    PowerLed (juce::AudioProcessorValueTreeState& apvts, const char* parameterId, const juce::String& title, const juce::String& tip)
        : attachment (*apvts.getParameter (parameterId), [this] (float v) { on = v > 0.5f; repaint(); if (onChange) onChange (on); })
    {
        setTitle (title);
        setTooltip (tip);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attachment.sendInitialUpdate();
    }

    bool isOn() const { return on; }
    void setOn (bool v) { attachment.setValueAsCompleteGesture (v ? 1.0f : 0.0f); }
    std::function<void (bool)> onChange;

    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition())) setOn (! on); }

    void paint (juce::Graphics& g) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float r = 6.0f;

        if (on)   // a soft glow, then the lamp
        {
            g.setColour (fd::lampOn().withAlpha (0.22f));
            g.fillEllipse (c.x - r - 4.0f, c.y - r - 4.0f, 2.0f * (r + 4.0f), 2.0f * (r + 4.0f));
        }

        g.setColour (juce::Colour (0xff0d0b09));
        g.fillEllipse (c.x - r - 2.2f, c.y - r - 2.2f, 2.0f * (r + 2.2f), 2.0f * (r + 2.2f));
        g.setColour (over ? juce::Colour (0xffe6e0d2) : juce::Colour (0xffa59f92));
        g.drawEllipse (c.x - r - 2.2f, c.y - r - 2.2f, 2.0f * (r + 2.2f), 2.0f * (r + 2.2f), 1.4f);
        g.setColour (on ? fd::lampOn() : juce::Colour (0xff3a1a16));
        g.fillEllipse (c.x - r, c.y - r, 2.0f * r, 2.0f * r);

        if (on)
        {
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.fillEllipse (c.x - r * 0.5f, c.y - r * 0.7f, r * 0.7f, r * 0.5f);
        }
    }

private:
    bool on = false, over = false;
    juce::ParameterAttachment attachment;
};

// The name of Color's type under its knob (Tape, Tube or Exciter): click for a menu, or turn the wheel over it. Drawn in ink on the plate.
class AmpPage::ColorType : public juce::Component, public juce::SettableTooltipClient
{
public:
    ColorType (juce::AudioProcessorValueTreeState& apvts, juce::Colour inkColour)
        : ink (inkColour), attachment (*apvts.getParameter ("color.mode"), [this] (float v) { type = juce::jlimit (0, 2, juce::roundToInt (v)); repaint(); })
    {
        setTitle ("Color type");
        setTooltip ("Color type: Tape (warm and thick), Tube (even, breathing overtones) or Exciter (air on the top). Click to change, or turn the wheel.");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attachment.sendInitialUpdate();
    }

    void setInk (juce::Colour c) { ink = c; repaint(); }
    int getType() const { return type; }

    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition()))
            return;

        juce::PopupMenu menu;

        for (int i = 0; i < 3; ++i)
            menu.addItem (i + 1, names[i], true, i == type);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<ColorType> (this)] (int result)
        {
            if (safe != nullptr && result > 0)
                safe->attachment.setValueAsCompleteGesture ((float) (result - 1));
        });
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        const int next = juce::jlimit (0, 2, type + (wheel.deltaY > 0.0f ? -1 : wheel.deltaY < 0.0f ? 1 : 0));

        if (next != type)
            attachment.setValueAsCompleteGesture ((float) next);
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour (ink.withAlpha (over ? 0.22f : 0.10f));
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (ink.withAlpha (over ? 0.75f : 0.45f));
        g.drawRoundedRectangle (area.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (ink);
        g.setFont (fd::font (fd::Face::Bold, 9.5f, 0.08f));
        g.drawText (juce::String (names[type]).toUpperCase(), area.withTrimmedRight (9.0f), juce::Justification::centred, false);
        juce::Path arrow;   // a little triangle on the right: it opens a menu
        const float cx = area.getRight() - 8.0f, cy = area.getCentreY();
        arrow.addTriangle (cx - 3.0f, cy - 1.5f, cx + 3.0f, cy - 1.5f, cx, cy + 2.0f);
        g.fillPath (arrow);
    }

private:
    static constexpr const char* names[3] = { "Tape", "Tube", "Exciter" };
    juce::Colour ink;
    int type = 0;
    bool over = false;
    juce::ParameterAttachment attachment;
};

AmpPage::AmpPage (AmpProcessor& p, bool headOnly)
    : processor (p), head (headOnly)
{
    const struct { const char* id; const char* label; bool xl; } list[] = {
        { "gain1", "Gain", true }, { "volume1", "Volume", true }, { "gain2", "Gain", true }, { "volume2", "Volume", true },
        { "bass", "Bass", false }, { "mid", "Mid", false }, { "treble", "Treble", false }, { "presence", "Presence", false } };

    for (auto& item : list)
    {
        knobs.push_back (std::make_unique<fd::Knob> (p.apvts, item.id, item.label));
        knobs.back()->setXL (false);

        if (head)
        {
            knobs.back()->setSkin (fd::Skin::Amp);
            knobs.back()->setShowText (false, false);
            knobs.back()->setNumDecimalPlacesToDisplay (1);
        }

        knobs.back()->onValueChange = [this] { repaint(); };
        addAndMakeVisible (*knobs.back());
    }

    for (int i = 0; i < 2; ++i)
    {
        auto& k = inKnobs[(size_t) i];
        k = std::make_unique<fd::Knob> (p.apvts, i == 0 ? "nam.in1" : "nam.in2", "Input");
        k->setShowText (true, false);
        k->textFromValueFunction = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; };
        k->updateText();
        k->setTooltip ("Input: how hard your guitar hits the profile, in dB (0 dB in the middle, plus or minus 20 dB)");
        k->setVisible (false);
        addChildComponent (*k);
    }

    // Color (head only: the big page has no room): a ninth knob that belongs with the tone knobs, and the name of its type under it.
    if (head)
    {
        colorKnob = std::make_unique<fd::Knob> (p.apvts, "color.amount", "Color");
        colorKnob->setXL (false);
        colorKnob->setNumDecimalPlacesToDisplay (1);
        colorKnob->setTooltip ("Color: a touch of tape, tube or exciter character after the amp and the cabinet. 0 is off: the sound is untouched. The name under the knob picks the type.");
        colorKnob->setSkin (fd::Skin::Amp);
        colorKnob->setShowText (false, false);
        colorKnob->onValueChange = [this]
        {
            repaint();

            if (colorLed != nullptr && ! colorLed->isOn() && colorKnob->isMouseOverOrDragging())   // turning an off Color knob switches it on, so it never seems dead
                colorLed->setOn (true);
        };
        addAndMakeVisible (*colorKnob);
        colorType = std::make_unique<ColorType> (p.apvts, juce::Colour (0xff2b2418));
        addAndMakeVisible (*colorType);
        colorLed = std::make_unique<PowerLed> (p.apvts, "color.on", "Color on or off",
                                               "Color on or off. Off leaves the sound untouched and keeps the knob where it is. Turning the knob switches it on.");
        colorLed->onChange = [this] (bool on) { colorKnob->setAlpha (on ? 1.0f : 0.5f); colorType->setAlpha (on ? 1.0f : 0.5f); };
        colorLed->onChange (colorLed->isOn());
        addAndMakeVisible (*colorLed);

        // The noise gate's Threshold, for the NAM unit: the Gate pedal's own knob, read in dB as Gateway does. Its lamp is the gate's switch.
        gateKnob = std::make_unique<fd::Knob> (p.apvts, "gate.threshold", "Threshold");
        gateKnob->setXL (false);
        gateKnob->setSkin (fd::Skin::Nam);
        gateKnob->setShowText (false, false);
        gateKnob->textFromValueFunction = [] (double v) { return juce::String (-100.0 + 10.0 * v, 1) + " dB"; };   // the Gate pedal's range: -100 dB at 0 to 0 dB at 10
        gateKnob->updateText();
        gateKnob->setAlwaysValue (true);
        gateKnob->setTooltip ("Noise gate threshold: how quiet the playing has to get before the gate closes. It is the Gate pedal's Threshold. The lamp above turns the gate on or off.");
        gateKnob->onValueChange = [this] { repaint(); };
        gateKnob->setVisible (false);
        addChildComponent (*gateKnob);
        gateLed = std::make_unique<PowerLed> (p.apvts, "gate.on", "Noise gate on or off", "Noise gate on or off (the same gate as the Gate pedal). Threshold sets where it closes.");
        gateLed->onChange = [this] (bool on) { gateKnob->setAlpha (on ? 1.0f : 0.45f); };
        gateLed->onChange (gateLed->isOn());
        gateLed->setVisible (false);
        addChildComponent (*gateLed);
    }

    pad1 = std::make_unique<ChannelPad> (p.apvts, 0, "1", "Clean");
    pad2 = std::make_unique<ChannelPad> (p.apvts, 1, "2", "Gain");

    if (head)
    {
        channelSwitch = std::make_unique<ChannelSwitch> (p.apvts);
        addAndMakeVisible (*channelSwitch);
    }
    else
    {
        addAndMakeVisible (*pad1);
        addAndMakeVisible (*pad2);
    }

    // Profiles.
    for (int i = 0; i < 2; ++i)
    {
        gainText[(size_t) i] = knobs[(size_t) (i == 0 ? 0 : 2)]->textFromValueFunction;
        levelText[(size_t) i] = knobs[(size_t) (i == 0 ? 1 : 3)]->textFromValueFunction;
        auto& row = rows[(size_t) i];
        row.builtIn.setClickingTogglesState (false);
        row.profile.setClickingTogglesState (false);
        row.builtIn.onClick = [this, i] { setSource (i, false); };
        row.profile.onClick = [this, i] { setSource (i, true); if (! processor.nam.status (i).loaded) chooseFile (i); };
        row.load.onClick = [this, i] { chooseFile (i); };
        row.clear.setTooltip ("Forget this profile");
        row.clear.onClick = [this, i] { processor.clearNamProfile (i); };
        row.cabMode.addItemList (juce::StringArray { "Cab: automatic", "Cab: use it", "Cab: bypass" }, 1);
        row.cabMode.setTooltip ("What the Cab block does while this channel plays a profile. Automatic: bypassed when the profile says it includes a cabinet.");
        row.cabAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*p.apvts.getParameter (i == 0 ? "amp.cabmode1" : "amp.cabmode2"), row.cabMode);
        row.name.setFont (fd::font (fd::Face::SemiBold, 13.5f));
        row.name.setJustificationType (juce::Justification::centredLeft);
        row.name.setMinimumHorizontalScale (0.8f);
        row.name.setInterceptsMouseClicks (false, false);
        row.sourceAttachment = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter (i == 0 ? "amp.source1" : "amp.source2"),
                                                                             [this, i] (float v) { rows[(size_t) i].profile.setToggleState (v > 0.5f, juce::dontSendNotification); rows[(size_t) i].builtIn.setToggleState (v < 0.5f, juce::dontSendNotification); refreshProfiles(); });
        row.sourceAttachment->sendInitialUpdate();

        for (juce::Component* c : { (juce::Component*) &row.builtIn, (juce::Component*) &row.profile, (juce::Component*) &row.load, (juce::Component*) &row.clear, (juce::Component*) &row.cabMode, (juce::Component*) &row.name })
            if (! head)
                addAndMakeVisible (*c);   // on the head the source switch and the profile name live in the NAM strip under it
    }

    matchButton.setTooltip ("Brings every profile to the same loudness, so switching between them or to the built-in preamp does not jump");
    matchButton.onClick = [this] { toggleMatchLevels(); };
    if (! head) addAndMakeVisible (matchButton);
    browseButton.setTooltip ("Pick a tone on tone3000.com in your browser; the app downloads the model you choose");
    libraryButton.onClick = [this] { openLibrary(); };
    libraryButton.setTooltip ("Every profile you have downloaded or loaded, grouped by amp: search, favourites, one click to load");
    if (! head) addAndMakeVisible (libraryButton);
    browseButton.onClick = [this] { browseTone3000(); };
    if (! head) addAndMakeVisible (browseButton);
    {
        browseKind.addItemList (juce::StringArray { "All types", "Amp + cab", "Amp", "Pedal" }, 1);
        browseKind.setTooltip ("Which kinds of tone TONE3000 shows when you browse: everything, whole amps with their cabinet, amps alone, or pedals");
        const auto gears = tone3000::Settings::load().gears;
        browseKind.setSelectedId (gears == "amp-cab" ? 2 : gears == "amp" ? 3 : gears == "pedal" ? 4 : 1, juce::dontSendNotification);
        browseKind.onChange = [this]
        {
            auto settings = tone3000::Settings::load();
            const int id = browseKind.getSelectedId();
            settings.gears = id == 2 ? "amp-cab" : id == 3 ? "amp" : id == 4 ? "pedal" : "amp_amp-cab_pedal";
            settings.save();
        };
        if (! head) addAndMakeVisible (browseKind);
    }
    creditLink.setFont (fd::font (fd::Face::SemiBold, 12.0f), false, juce::Justification::centredRight);
    creditLink.setColour (juce::HyperlinkButton::textColourId, fd::panelInk());
    if (! head) addAndMakeVisible (creditLink);
    refreshProfiles();
    startTimerHz (10);
}

void AmpPage::toggleMatchLevels()
{
    if (auto* parameter = processor.apvts.getParameter ("amp.match"))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->getValue() > 0.5f ? 0.0f : 1.0f);
        parameter->endChangeGesture();
    }
}

void AmpPage::showTone3000Setup()
{
    auto settings = tone3000::Settings::load();
    auto* box = new juce::AlertWindow ("Browse TONE3000: one-time setup",
                                       "TONE3000 asks every app to use its own free key.\n\n"
                                       "1. Sign in at tone3000.com and open Settings, then the API section.\n"
                                       "2. Create a Publishable key (the public one; never paste a Secret key here).\n"
                                       "3. Add this redirect address to the key if the page asks for one:\n    " + settings.redirectUri() + "\n"
                                       "4. Paste the Publishable key below.\n\n"
                                       "It is kept on this computer only, never in a preset or a saved rig.",
                                       juce::MessageBoxIconType::QuestionIcon, this);
    box->setLookAndFeel (&getLookAndFeel());
    box->addTextEditor ("key", settings.clientId, "Publishable key");
    box->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    box->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    box->enterModalState (true, juce::ModalCallbackFunction::create ([box, safe = juce::Component::SafePointer<AmpPage> (this)] (int result)
    {
        if (result == 1)
        {
            auto s = tone3000::Settings::load();
            s.clientId = box->getTextEditorContents ("key").trim();
            s.save();

            if (safe != nullptr && s.clientId.isNotEmpty())
                safe->browseTone3000();
        }
    }), true);
}

namespace
{
// The models of a TONE3000 tone as a list of tick boxes (a tone often holds several captures), with All / None.
class ModelTickList : public juce::Component
{
public:
    explicit ModelTickList (const juce::StringArray& names)
    {
        const int rows = names.size();
        const int rowH = 26, width = 520;

        for (int i = 0; i < rows; ++i)
        {
            auto* b = boxes.add (new juce::ToggleButton (names[i]));
            b->setToggleState (rows == 1, juce::dontSendNotification);   // a single model starts ticked
            content.addAndMakeVisible (b);
            b->setBounds (4, i * rowH, width - 28, rowH);
        }

        content.setSize (width - 8, juce::jmax (rowH, rows * rowH));
        view.setViewedComponent (&content, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);

        allButton.setButtonText ("Tick all");
        noneButton.setButtonText ("Clear");
        allButton.onClick = [this] { setAll (true); };
        noneButton.onClick = [this] { setAll (false); };
        addAndMakeVisible (allButton);
        addAndMakeVisible (noneButton);

        setSize (width, juce::jmin (rows, 9) * rowH + 8 + 34);
    }

    std::vector<int> ticked() const
    {
        std::vector<int> out;

        for (int i = 0; i < boxes.size(); ++i)
            if (boxes[i]->getToggleState())
                out.push_back (i);

        return out;
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromBottom (30);
        allButton.setBounds (bar.removeFromLeft (90).reduced (2));
        noneButton.setBounds (bar.removeFromLeft (90).reduced (2));
        view.setBounds (r.reduced (0, 2));
    }

private:
    void setAll (bool on) { for (auto* b : boxes) b->setToggleState (on, juce::dontSendNotification); }

    juce::OwnedArray<juce::ToggleButton> boxes;
    juce::Component content;
    juce::Viewport view;
    juce::TextButton allButton, noneButton;
};
}

void AmpPage::browseTone3000 (const juce::String& wantToneId, bool cabinet)
{
    if (tone3000Session != nullptr && tone3000Session->running())
    {
        tone3000Session->cancel();
        browseStatus = "Cancelled.";
        browseStatusAge = 0;
        browseButton.setButtonText ("Browse TONE3000");
        return;
    }

    auto settings = tone3000::Settings::load();
    settings.loadToneId = wantToneId;
    settings.loadToneIsCabinet = cabinet;

    if (settings.clientId.isEmpty())
    {
        showTone3000Setup();
        return;
    }

    if (! settings.splashSeen)   // TONE3000's design requirements: introduce the partnership before the first sign-in
    {
        auto* splash = new tone3000::brand::Splash();
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (splash);
        options.dialogTitle = "TONE3000";
        options.dialogBackgroundColour = juce::Colour (0xff12100c);
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = false;
        options.resizable = false;
        auto* window = options.launchAsync();
        splash->onDone = [window, wantToneId, cabinet, safe = juce::Component::SafePointer<AmpPage> (this)] (bool carryOn)
        {
            if (carryOn)
            {
                auto s = tone3000::Settings::load();
                s.splashSeen = true;
                s.save();
            }

            juce::MessageManager::callAsync ([win = juce::Component::SafePointer<juce::DialogWindow> (window), safe, carryOn, wantToneId, cabinet]
            {
                if (win != nullptr) win->exitModalState (0);
                if (carryOn && safe != nullptr) safe->browseTone3000 (wantToneId, cabinet);
            });
        };
        return;
    }

    if (wantToneId.isEmpty())
    {   // the browse window: tone lists, tone details and the way into TONE3000's whole catalogue (TONE3000's design requirements)
        static juce::Component::SafePointer<juce::DialogWindow> openWindow;

        if (openWindow != nullptr)
        {
            openWindow->toFront (true);
            return;
        }

        juce::Component::SafePointer<AmpPage> safeThis (this);
        auto* content = new tone3000::ui::BrowseWindow (settings, [safeThis] (const juce::File& file, const tone3000::Tone&, const tone3000::Choice&, bool intoChannel)
        {
            if (safeThis == nullptr) return;

            if (intoChannel)   // the model picked in the selector is loaded into the channel in use; every model downloaded is kept in the library
                safeThis->chooseProfile (safeThis->processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0, file);
            else
                safeThis->processor.namLibraryBroadcaster.sendChangeMessage();
        });
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (content);
        options.dialogTitle = "Browse TONE3000";
        options.dialogBackgroundColour = juce::Colour (0xff12100c);
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;
        openWindow = options.launchAsync();
        return;
    }

    tone3000Session = std::make_unique<tone3000::Session>();
    juce::Component::SafePointer<AmpPage> safe (this);
    auto loadedFirst = std::make_shared<bool> (wantToneId.isNotEmpty());   // a pack asked for from the recommended list is only kept in the library; nothing is loaded into a channel
    tone3000Session->onStatus =[safe] (const juce::String& text)
    {
        if (safe == nullptr) return;
        safe->browseStatus = text;
        safe->browseStatusAge = 0;
        safe->browseButton.setButtonText ("Browse TONE3000");
    };
    auto notifier = std::make_shared<tone3000::ui::dl::LibraryNotifier> ([safe] { if (safe != nullptr) safe->processor.namLibraryBroadcaster.sendChangeMessage(); });
    auto packRun = std::make_shared<bool> (false);   // a download of several models is running: the progress window tells how it goes, not the last file
    tone3000Session->onChoose = [safe, loadedFirst, packRun] (const tone3000::Tone& tone, std::function<void (std::vector<int>)> pick)
    {
        if (safe == nullptr) { pick ({}); return; }
        *loadedFirst = false;

        // A window of its own, not a pop-up menu: a menu closes by itself when the app was not the front program a moment ago (the browser was), and that counted as "nothing chosen".
        // It says how many captures the pack holds and which of them are already here, and lets the player choose.
        juce::Process::makeForegroundProcess();
        std::set<juce::String> owned;

        for (const auto& e : namlib::scan())
            if (e.toneId == tone.id)
                owned.insert (e.model);

        auto* chooser = new tone3000::ui::dl::PackChooser (tone, [owned] (const tone3000::Choice& c) { return owned.count (c.modelName) > 0; },
                                                           [safe, pick, packRun] (std::vector<int> picks)
                                                           {
                                                               pick (picks);

                                                               if (safe == nullptr)
                                                                   return;

                                                               *packRun = picks.size() > 1;
                                                               juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->packChooser.reset(); });
                                                           });
        auto frame = std::make_unique<tone3000::ui::dl::Frame> (tone.title, chooser, 700, 620, 560, 460, true);
        frame->onClose = [chooser] { chooser->cancelled(); };
        safe->packChooser = std::move (frame);
    };
    tone3000Session->onProgress = [safe, packRun, notifier] (const tone3000::Progress& p)
    {
        if (safe == nullptr)
            return;

        if (p.total > 1)
        {
            if (safe->packProgress == nullptr)
            {
                auto frame = std::make_unique<tone3000::ui::dl::DownloadFrame> ([safe] { if (safe != nullptr && safe->tone3000Session != nullptr) safe->tone3000Session->cancel(); },
                                                                                  [safe] { if (safe != nullptr && safe->tone3000Session != nullptr) safe->tone3000Session->retryFailed(); });
                safe->packProgress = std::move (frame);
            }

            auto* window = static_cast<tone3000::ui::dl::DownloadFrame*> (safe->packProgress.get());
            window->update (p);

            if (p.handled() == 0 && ! p.finished)
                window->show();   // a new download: the window comes back even if the last one was closed

            if (p.finished && p.failed > 0 && ! p.cancelled)
                window->show();   // something needs the player: bring the window back if it was closed

            if (! p.finished)
            {
                safe->browseStatus = p.pack + ": " + juce::String (p.handled()) + " of " + juce::String (p.total) + (p.current.isNotEmpty() ? "  -  " + p.current : juce::String());
                safe->browseStatusAge = 0;
            }
            else
            {
                notifier->flush();   // the library windows look once more now that the files have stopped arriving
                safe->browseStatus = p.cancelled ? "Cancelled: " + juce::String (p.done) + " of " + juce::String (p.total) + " from " + p.pack + " are in your library."
                                                 : p.pack + ": " + juce::String (p.done) + " downloaded" + (p.failed > 0 ? ", " + juce::String (p.failed) + " failed (Retry failed in the download window)" : juce::String()) + ".";
            }
        }
    };
    tone3000Session->onDownloaded = [safe, loadedFirst, notifier, packRun] (const juce::File& file, const tone3000::Tone& tone, const tone3000::Choice& choice)
    {
        if (safe == nullptr) return;

        if (file.hasFileExtension ("wav"))   // a cabinet impulse response: kept in the library's Cabinets
            notifier->poke();
        else if (! *loadedFirst)   // several models in one go: all are kept in the library, the first is loaded into the channel in use
        {
            *loadedFirst = true;
            safe->chooseProfile (safe->processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0, file);
        }
        else
            notifier->poke();   // already in the library: let the Library window show it (at most every two seconds, so a big pack does not make it rescan for every file)

        if (! *packRun)
        {
            safe->browseStatus = "Downloaded " + choice.modelName + " by " + tone.creator + " (" + tone3000::licenceText (tone.licence) + ")";
            safe->browseStatusAge = 0;
            safe->browseButton.setButtonText ("Browse TONE3000");
        }
    };

    if (tone3000Session->start (settings))
    {
        browseButton.setButtonText ("Cancel");
        browseStatus = "Opening TONE3000 in your browser...";
        browseStatusAge = 0;
    }
}

void AmpPage::setSource (int channel, bool profileOn)
{
    if (auto* parameter = processor.apvts.getParameter (channel == 0 ? "amp.source1" : "amp.source2"))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (profileOn ? 1.0f : 0.0f);
        parameter->endChangeGesture();
    }
}

bool AmpPage::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".nam"))
            return true;

    return false;
}

void AmpPage::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".nam"))
        {
            chooseProfile (processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0, juce::File (f));   // into the channel in use
            return;
        }
}

void AmpPage::openLibrary()
{
    if (libraryWindow == nullptr)
        libraryWindow = makeNamLibraryWindow (processor,
                                              [this] (int channel, const juce::File& file) { chooseProfile (channel, file); },
                                              [this] { return processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0; },
                                              [this] { openRecommended(); });
    else
    {
        libraryWindow->setVisible (true);
        libraryWindow->toFront (true);
        showLoadedInNamLibrary (*libraryWindow);
    }
}

void AmpPage::openLibraryOnPresets()
{
    if (libraryWindow == nullptr)
        libraryWindow = makeNamLibraryWindow (processor,
                                              [this] (int channel, const juce::File& file) { chooseProfile (channel, file); },
                                              [this] { return processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0; },
                                              [this] { openRecommended(); });

    libraryWindow->setVisible (true);
    libraryWindow->toFront (true);
    showPresetsInNamLibrary (*libraryWindow);
}

void AmpPage::openRecommended()
{
    if (recommendedWindow == nullptr)
        recommendedWindow = makeRecommendedPacksWindow (processor,
                                                        [this] (const juce::String& id, bool cabinet) { browseTone3000 (id, cabinet); },
                                                        [this] { return browseStatus; });
    else
    {
        recommendedWindow->setVisible (true);
        recommendedWindow->toFront (true);
    }
}

void AmpPage::openLibraryOnCabinets (int slot)
{
    if (libraryWindow == nullptr)
        libraryWindow = makeNamLibraryWindow (processor,
                                              [this] (int channel, const juce::File& file) { chooseProfile (channel, file); },
                                              [this] { return processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0; },
                                              [this] { openRecommended(); });

    libraryWindow->setVisible (true);
    libraryWindow->toFront (true);
    showCabinetsInNamLibrary (*libraryWindow, slot);
}

void AmpPage::chooseFile (int channel)
{
    static juce::File lastFolder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Choose a Neural Amp Modeler profile for channel " + juce::String (channel + 1), lastFolder, "*.nam");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, channel] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();

                              if (file.existsAsFile())
                              {
                                  lastFolder = file.getParentDirectory();
                                  chooseProfile (channel, file);
                              }
                          });
}

// What the profile controls say: the file in each channel's row, the Gain knobs turning into Input trims, and a line about the channel in use.
void AmpPage::refreshProfiles()
{
    for (int i = 0; i < 2; ++i)
    {
        const auto status = processor.nam.status (i);
        const bool on = processor.apvts.getRawParameterValue (i == 0 ? "amp.source1" : "amp.source2")->load() > 0.5f;
        auto& row = rows[(size_t) i];
        juce::String text;
        bool bad = false;

        if (status.loading)                text = "Loading...";
        else if (status.error.isNotEmpty())
        {
            text = "Load failed";   // the whole reason does not fit in the row: it is the tooltip, and a message box says it once
            bad = true;

            const auto key = status.path + "|" + status.error;

            if (announceErrors && ! head && shownError[(size_t) i] != key)
            {
                shownError[(size_t) i] = key;
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not load the profile",
                                                        juce::File (status.path).getFileName() + "\n\n" + status.error + "\n\n" + status.path);
            }
        }
        else if (status.loaded)            text = status.name;
        else                               text = "no profile";

        if (text != row.lastText || (row.name.findColour (juce::Label::textColourId) == fd::lampOn()) != bad)
        {
            row.lastText = text;
            row.name.setText (text, juce::dontSendNotification);
            row.name.setColour (juce::Label::textColourId, bad ? fd::lampOn() : (status.loaded ? fd::panelInk() : fd::panelInk().withAlpha (0.55f)));
            row.name.setTooltip (status.error.isNotEmpty() ? status.error + "  (" + status.path + ")" : text);
        }

        row.clear.setEnabled (status.loaded || status.error.isNotEmpty() || processor.apvts.state.getProperty (i == 0 ? AmpProcessor::namPathProperty1 : AmpProcessor::namPathProperty2).toString().isNotEmpty());

        if (! head)   // the full page: while a profile plays, the channel's Gain knob gives way to its NAM Input (in dB) in the same place
        {
            auto& gain = *knobs[(size_t) (i == 0 ? 0 : 2)];
            auto& trim = *inKnobs[(size_t) i];
            const bool active = on && status.loaded;

            if (trim.getBounds() != gain.getBounds())
                trim.setBounds (gain.getBounds());

            trim.matchLook (gain);
            trim.setVisible (active);
            gain.setVisible (! active);
        }
    }

    const int channel = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0;
    const auto status = processor.nam.status (channel);
    const bool on = processor.apvts.getRawParameterValue (channel == 0 ? "amp.source1" : "amp.source2")->load() > 0.5f;
    juce::String caption;

    if (on && ! status.loaded)           caption = "Channel " + juce::String (channel + 1) + " is set to NAM but has no profile: it plays the built-in preamp.";
    else if (on)
    {
        caption = "Channel " + juce::String (channel + 1) + " plays " + status.name;

        if (status.resampled)            caption << ", converted from " << juce::String (status.modelRate / 1000.0, 1) << " kHz";
        if (processor.cabBypassedByProfile()) caption << ". The Cab block is bypassed.";
        else if (status.includesCab)     caption << ". It includes a cab, but the Cab block is on.";
    }
    else
        caption = "Pick NAM and load a .nam profile, or drop one on this page.";

    if (browseStatus.isNotEmpty())
    {
        const bool busy = tone3000Session != nullptr && tone3000Session->running();

        if (! busy && ++browseStatusAge > 200)
            browseStatus.clear();
        else
            caption = browseStatus;
    }
    else if (on && status.loaded)
    {
        const auto by = tone3000::attributionFor (juce::File (status.path));

        if (by.isNotEmpty())
            caption << "  -  " << by;
    }

    if (caption != captionText)
    {
        captionText = caption;
        repaint (rowArea.toNearestInt());
    }

    matchButton.setToggleState (processor.apvts.getRawParameterValue ("amp.match")->load() > 0.5f, juce::dontSendNotification);
}

AmpPage::~AmpPage() { stopTimer(); }

namespace
{
// What the tone stack does, in dB, at a frequency: a low shelf, two bells and a high shelf, as in design/foundry/reference.html.
double bellShape (double f, double centre, double width)
{
    const double l = std::log (f / centre);
    return std::exp (-l * l / (2.0 * width * width));
}
}

void AmpPage::paint (juce::Graphics& g)
{
    if (head)
    {
        // The head is a rendered picture (AmpBackdrop); only the knobs and the switch are live. Color is not in the picture, so its name and marks are drawn here in the same ink.
        if (namMode)
            return;   // the NAM unit's picture has Color's name and its marks (and Threshold's) on it

        const auto ink = juce::Colour (0xff2b2418);
        const juce::Point<float> centre { colorCentreX, 80.0f };
        g.setColour (ink);
        g.setFont (fd::font (fd::Face::Bold, 9.5f, 0.16f));
        g.drawText ("COLOR", juce::Rectangle<float> (60.0f, 14.0f).withCentre ({ centre.x, 37.0f }), juce::Justification::centred, false);

        for (int i = 0; i <= 10; ++i)   // the marks round the knob, 0 to 10 over the same sweep as the other knobs
        {
            const float angle = juce::degreesToRadians (-135.0f + 27.0f * (float) i);
            const float r0 = i % 5 == 0 ? 27.0f : 28.5f, r1 = 31.5f;
            g.drawLine (centre.x + std::sin (angle) * r0, centre.y - std::cos (angle) * r0, centre.x + std::sin (angle) * r1, centre.y - std::cos (angle) * r1, i % 5 == 0 ? 1.3f : 0.9f);
        }

        return;
    }

    flatPlate (g, getLocalBounds().toFloat());

    // One long gold control plate, like a real head: channel 1, the channel switch, channel 2, and the tone controls.
    fd::drawNineSlice (g, "gold_panel", plate);
    g.setColour (fd::panelInk().withAlpha (0.35f));

    for (float x : { dividerA, dividerB, dividerC })
        g.fillRect (x - 0.5f, plate.getY() + 18.0f, 1.0f, plate.getHeight() - 36.0f);

    fd::drawHeading (g, { plate.getX() + 20.0f, plate.getY() + 14.0f, dividerA - plate.getX() - 40.0f, 18.0f }, "Channel 1", "clean", true);
    fd::drawHeading (g, { dividerB + 20.0f, plate.getY() + 14.0f, dividerC - dividerB - 40.0f, 18.0f }, "Channel 2", "gain", true);
    fd::drawHeading (g, { dividerC + 20.0f, plate.getY() + 14.0f, plate.getRight() - dividerC - 40.0f, 18.0f }, "Tone", "both channels", true);

    // The tone curve window and the panel to its right.
    g.setColour (juce::Colour (0xff0b0907));   // the gold art is see-through; this keeps the flames from showing through the larger panel
    g.fillRoundedRectangle (infoPanel.reduced (6.0f), 14.0f);
    fd::drawNineSlice (g, "gold_panel", infoPanel);
    fd::drawHeading (g, infoPanel.reduced (20.0f, 14.0f).withHeight (18.0f).withTrimmedRight (160.0f), "Profiles", "Neural Amp Modeler (.nam)", true);
    g.setColour (fd::panelInk());
    g.setFont (fd::font (fd::Face::Bold, 12.0f, 0.08f));
    g.drawText ("CH 1", juce::Rectangle<float> (infoPanel.getX() + 20.0f, rows[0].builtIn.getY(), 40.0f, 30.0f), juce::Justification::centredLeft, false);
    g.drawText ("CH 2", juce::Rectangle<float> (infoPanel.getX() + 20.0f, rows[1].builtIn.getY(), 40.0f, 30.0f), juce::Justification::centredLeft, false);
    g.setFont (fd::font (fd::Face::Medium, 11.5f));
    g.drawFittedText (captionText, juce::Rectangle<float> (infoPanel.getX() + 20.0f, rows[1].name.getBottom() + 8.0f, infoPanel.getWidth() - 40.0f, infoPanel.getBottom() - 24.0f - 34.0f - 8.0f - (rows[1].name.getBottom() + 8.0f)).toNearestInt(), juce::Justification::centredLeft, 3);

    const auto v = [this] (int i) { return (double) knobs[(size_t) i]->getValue(); };
    const double bass = v (4), mid = v (5), treble = v (6), pres = v (7);
    fd::drawCurveGlass (g, glass, "Tone response", [&] (double f)
    {
        const double lo = 1.0 / (1.0 + (f / 120.0) * (f / 120.0)), hi = 1.0 - 1.0 / (1.0 + (f / 3500.0) * (f / 3500.0));
        return (bass - 5.0) * 3.0 * lo + (mid - 5.0) * 2.8 * bellShape (f, 700.0, 0.75) + (treble - 5.0) * 3.0 * hi + (pres - 5.0) * 2.4 * bellShape (f, 7000.0, 0.5);
    }, 9.0, 1);
}

void AmpPage::setNamMode (bool nam, int channel)
{
    namMode = nam;
    namChannel = channel;
    resized();
    repaint();
}

void AmpPage::resized()
{
    if (head)
    {
        if (namMode)
        {
            // The NAM unit: this channel's trim and level, then the tone (the amp's tone stack still shapes a profile).
            // Input, Threshold, Level, Color, then the tone: the same order as Gateway, with Color after the profile's own knobs. All the same size (the picture has a ring for each).
            const int trim = namChannel == 0 ? 0 : 2, level = trim + 1;
            const float xs[8] = { 304.0f, 396.0f, 488.0f, 580.0f, 698.0f, 790.0f, 882.0f, 974.0f };

            for (int i = 0; i < 8; ++i)
            {
                const bool shown = i == level || i >= 4;   // the trim is the channel's NAM Input knob, not its Gain knob
                knobs[(size_t) i]->setVisible (shown);
                knobs[(size_t) i]->setSkin (fd::Skin::Nam);
                knobs[(size_t) i]->setAlwaysValue (i == level);
            }

            for (int i = 0; i < 2; ++i)
            {
                inKnobs[(size_t) i]->setVisible (i == namChannel);
                inKnobs[(size_t) i]->setSkin (fd::Skin::Nam);
                inKnobs[(size_t) i]->setAlwaysValue (true);
                inKnobs[(size_t) i]->setShowText (false, false);
            }

            for (int i : { 1, 3 })   // Level reads in dB: the volume is a squared taper, 10 is 0 dB
                knobs[(size_t) i]->textFromValueFunction = i == level ? std::function<juce::String (double)> ([] (double v) { return v <= 0.0 ? juce::String ("-inf dB") : juce::String (40.0 * std::log10 (v / 10.0), 1) + " dB"; })
                                                                      : levelText[(size_t) (i == 1 ? 0 : 1)];

            knobs[(size_t) level]->updateText();
            inKnobs[(size_t) namChannel]->setBox (juce::Rectangle<float> (58.0f, 58.0f).withCentre ({ xs[0], 80.0f }));
            gateKnob->setBox (juce::Rectangle<float> (58.0f, 58.0f).withCentre ({ xs[1], 80.0f }));
            knobs[(size_t) level]->setBox (juce::Rectangle<float> (58.0f, 58.0f).withCentre ({ xs[2], 80.0f }));
            colorCentreX = xs[3];
            colorKnob->setSkin (fd::Skin::Nam);
            colorKnob->setBox (juce::Rectangle<float> (58.0f, 58.0f).withCentre ({ colorCentreX, 80.0f }));

            for (int k = 4; k < 8; ++k)
                knobs[(size_t) k]->setBox (juce::Rectangle<float> (58.0f, 58.0f).withCentre ({ xs[k], 80.0f }));

            gateKnob->setVisible (true);
            gateLed->setVisible (true);
            gateLed->setBounds (juce::Rectangle<int> (30, 24).withCentre ({ (int) xs[1], 13 }));
            colorLed->setBounds (juce::Rectangle<int> (30, 24).withCentre ({ (int) colorCentreX, 13 }));
            colorType->setInk (juce::Colour (0xff26292c));
            colorType->setBounds (juce::Rectangle<int> (72, 15).withCentre ({ (int) colorCentreX, 120 }));

            knobs[(size_t) level]->setTooltip ("Level: this channel's output level, in dB (10 is 0 dB)");
            channelSwitch->setBounds (160, 28, 102, 96);
            return;
        }

        for (auto& k : knobs)
        {
            k->setVisible (true);
            k->setSkin (fd::Skin::Amp);
            k->setTooltip ({});
            k->setAlwaysValue (false);
        }

        knobs[1]->textFromValueFunction = levelText[0];
        knobs[3]->textFromValueFunction = levelText[1];
        inKnobs[0]->setVisible (false);
        inKnobs[1]->setVisible (false);
        gateKnob->setVisible (false);
        gateLed->setVisible (false);
        colorLed->setBounds (juce::Rectangle<int> (30, 24).withCentre ({ 641, 17 }));

        // The knobs sit on the rendered plate (tools/amp_art/render_amp.py, KNOBS and TOGGLE): this component starts 236 px down the picture.
        const float xs[8] = { 300.0f, 392.0f, 484.0f, 576.0f, 706.0f, 800.0f, 894.0f, 988.0f };

        for (int i = 0; i < 8; ++i)
            knobs[(size_t) i]->setBox (juce::Rectangle<float> (58.0f, 58.0f).withCentre ({ xs[i], 80.0f }));

        // Color sits in the gap between channel 2's knobs and the tone knobs, a little smaller than they are.
        colorCentreX = 641.0f;
        colorKnob->setSkin (fd::Skin::Amp);
        colorKnob->setBox (juce::Rectangle<float> (46.0f, 46.0f).withCentre ({ colorCentreX, 80.0f }));
        colorType->setInk (juce::Colour (0xff2b2418));
        colorType->setBounds (juce::Rectangle<int> (72, 15).withCentre ({ (int) colorCentreX, 118 }));
        channelSwitch->setBounds (160, 28, 102, 96);
        return;
    }

    const auto w = (float) getWidth();
    const float h = (float) getHeight();
    plate = { 24.0f, 24.0f, w - 48.0f, 226.0f };                          // the controls sit at the top; everything under them is room for the tone curve and the profiles
    const float lowerTop = plate.getBottom() + 18.0f, lowerH = h - lowerTop - 24.0f;
    glass = { 24.0f, lowerTop, 420.0f, lowerH };
    infoPanel = { glass.getRight() + 18.0f, lowerTop, w - 24.0f - (glass.getRight() + 18.0f), lowerH };

    // The profile rows inside the Voicing panel.
    rowArea = infoPanel;
    const float rx = infoPanel.getX() + 20.0f, rw = infoPanel.getWidth() - 40.0f;

    // Each channel is two lines: the controls, and under them its profile name with the whole width to itself.
    const float right = rx + rw;

    for (int i = 0; i < 2; ++i)
    {
        auto& row = rows[(size_t) i];
        const float y = infoPanel.getY() + 46.0f + (float) i * 62.0f, rh = 30.0f;
        const float x = rx + 40.0f;
        row.builtIn.setBounds (juce::Rectangle<float> (x, y, 70.0f, rh).toNearestInt());
        row.profile.setBounds (juce::Rectangle<float> (x + 74.0f, y, 56.0f, rh).toNearestInt());
        row.clear.setBounds (juce::Rectangle<float> (right - 30.0f, y, 30.0f, rh).toNearestInt());
        row.load.setBounds (juce::Rectangle<float> (right - 30.0f - 74.0f, y, 70.0f, rh).toNearestInt());
        row.cabMode.setBounds (juce::Rectangle<float> (right - 30.0f - 74.0f - 160.0f, y, 156.0f, rh).toNearestInt());
        row.name.setBounds (juce::Rectangle<float> (rx + 40.0f, y + rh + 2.0f, rw - 40.0f, 22.0f).toNearestInt());
    }

    const float bottom = infoPanel.getBottom();
    matchButton.setBounds (juce::Rectangle<float> (rx, bottom - 24.0f - 34.0f, 116.0f, 34.0f).toNearestInt());
    libraryButton.setBounds (juce::Rectangle<float> (rx + 124.0f, bottom - 24.0f - 34.0f, 116.0f, 34.0f).toNearestInt());
    browseButton.setBounds (juce::Rectangle<float> (right - 150.0f, bottom - 24.0f - 34.0f, 150.0f, 34.0f).toNearestInt());
    browseKind.setBounds (juce::Rectangle<float> (right - 150.0f - 8.0f - 120.0f, bottom - 24.0f - 34.0f, 120.0f, 34.0f).toNearestInt());
    creditLink.setBounds (juce::Rectangle<float> (infoPanel.getRight() - 20.0f - 150.0f, infoPanel.getY() + 14.0f, 150.0f, 20.0f).toNearestInt());

    // Across the plate: two knobs for channel 1, the channel pads, two for channel 2, four for the tone; a rule between the groups.
    const float slot = 106.0f, padW = 130.0f, box = 98.0f, knobTop = plate.getY() + 46.0f;
    float x = plate.getX() + 18.0f;
    const auto place = [&] (std::initializer_list<int> list)
    {
        for (int i : list)
        {
            knobs[(size_t) i]->setBox ({ x + (slot - box) * 0.5f, knobTop, box, box });
            x += slot;
        }
    };

    place ({ 0, 1 });
    dividerA = x + 12.0f;
    x = dividerA + 12.0f;
    pad1->setBounds (juce::Rectangle<float> (x, plate.getY() + 64.0f, padW, 66.0f).toNearestInt());
    pad2->setBounds (juce::Rectangle<float> (x, plate.getY() + 142.0f, padW, 66.0f).toNearestInt());
    x += padW + 12.0f;
    dividerB = x;
    x += 12.0f;
    place ({ 2, 3 });
    dividerC = x + 12.0f;
    x = dividerC + 12.0f;
    place ({ 4, 5, 6, 7 });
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

    spec = pedallook::specFor (block);

    if (spec != nullptr)
    {
        faceKnobs = pedallook::shownKnobs (block);

        for (int i = 0; i < info.numKnobs; ++i)
            if (std::find (faceKnobs.begin(), faceKnobs.end(), i) == faceKnobs.end() && ! (block == blocks::Comp && i >= 2))
                extraKnobs.push_back (i);
    }

    for (int i = 0; i < info.numKnobs; ++i)
    {
        knobs.push_back (std::make_unique<fd::Knob> (p.apvts, info.knobs[i].id, spec != nullptr && std::find (faceKnobs.begin(), faceKnobs.end(), i) != faceKnobs.end() ? pedallook::faceLabel (block, i, info.knobs[i].label) : info.knobs[i].label, formatFor (info.knobs[i].id)));

        if (spec != nullptr && spec->knobArt < 4)
        {
            knobs.back()->setSprite (pedallook::knobSprite (spec->knobArt), spec->pointer, juce::Colour (spec->pointerInk));
            const bool onFace = std::find (faceKnobs.begin(), faceKnobs.end(), i) != faceKnobs.end();
            knobs.back()->setLabelColour (onFace ? juce::Colour (spec->labelInk) : fd::cream());

            if (block == blocks::Contour)
                knobs.back()->setFader (juce::Colour (0xffd8dade));   // sliders, not knobs
        }
        else
            knobs.back()->setSkin (block == blocks::Drive ? fd::Skin::PedalYellow : fd::Skin::Pedal);

        knobs.back()->onValueChange = [this] { repaint(); };

        // On the pedal's face the value shows on hover, as on the board.
        if (spec != nullptr && std::find (faceKnobs.begin(), faceKnobs.end(), i) != faceKnobs.end())
            knobs.back()->setShowText (true, false);
        addAndMakeVisible (*knobs.back());
    }

    if (block == blocks::Delay)
        setUpDelayControls();

    if (block == blocks::Comp)
        setUpAttackSwitch();

    if (block == blocks::Trem)
        setUpTremoloControls();

    if (blocks::isModulation (block))
        setUpModulationControls();

    if (block == blocks::Reverb)
    {
        // The reverb's type: room, plate, hall, cathedral or spring.
        for (int i = 0; i < amp::roomTypeCount; ++i)
            divisionBox.addItem (amp::roomTypeNames[i], i + 1);

        divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "reverb.type", divisionBox);
        divisionBox.setTitle ("Reverb type");
        divisionBox.setTooltip ("Reverb type: Room is the small room, Plate a bright metal sheet, Hall a concert hall, Cathedral a huge stone space, Spring the drip of a spring tank. Decay, Size and Tone work on all of them.");
        addAndMakeVisible (divisionBox);
    }

    if (block == blocks::Wah || block == blocks::Sustain || block == blocks::Comp)
        startTimerHz (30);   // the page draws where the filter is now, which moves with Auto and with MIDI

    if (block == blocks::Gate)
    {
        gateIn.fill (-120.0f);
        gateOut.fill (-120.0f);
        startTimerHz (30);

        gateSetButton.setTooltip ("Mute the strings, then press: the gate listens for two seconds and sets Threshold just above the hiss and hum it hears. Press again to cancel.");
        gateSetButton.onClick = [this]
        {
            if (processor.isListeningForGate())
            {
                processor.cancelGateListen();
                gateSetButton.setButtonText ("Set threshold");
                gateNote = "Cancelled, Threshold left alone";
                gateNoteTicks = 30 * 6;
            }
            else
            {
                processor.startGateListen();
                gateSetButton.setButtonText ("Cancel");
                gateNote = {};
            }

            repaint();
        };
        gateSetButton.setComponentID ("gateSetThreshold");
        addAndMakeVisible (gateSetButton);
    }

    foot = std::make_unique<FootSwitch>();
    foot->setTitle (juce::String (info.name) + " on or off");
    foot->setTooltip ("Switch " + juce::String (info.name) + " on or off");
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, info.onId, *foot);
    foot->onStateChange = [this] { repaint(); };
    addAndMakeVisible (*foot);

    if (spec != nullptr && spec->foot2X >= 0.0f)
    {
        // The delay's second switch, on the pedal's face: tempo mode.
        foot2 = std::make_unique<FootSwitch>();
        foot2->setTitle ("Delay tempo mode");
        foot2Attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "delay.sync", *foot2);
        foot2->onStateChange = [this] { repaint(); };
        addAndMakeVisible (*foot2);
    }
}

// The compressor's attack is a two-way switch, slow or fast, kept in the old Attack knob's parameter (0 fast, 10 slow; a saved
// in-between value shows as the nearer end and keeps sounding as saved until the switch is touched). Blend has no control any more.
void PedalPage::setUpAttackSwitch()
{
    knobs[2]->setVisible (false);   // attack
    knobs[3]->setVisible (false);   // blend

    attackParam = processor.apvts.getParameter ("comp.attack");

    for (auto* button : { &attackSlow, &attackFast })
    {
        button->setClickingTogglesState (false);
        button->setRadioGroupId (4711);
        button->getProperties().set ("chip", true);
        addAndMakeVisible (*button);
    }

    const auto set = [this] (float knobValue)
    {
        attackParam->beginChangeGesture();
        attackParam->setValueNotifyingHost (attackParam->convertTo0to1 (knobValue));
        attackParam->endChangeGesture();
    };

    attackSlow.onClick = [set] { set (10.0f); };
    attackFast.onClick = [set] { set (0.0f); };
    attackSlow.setTooltip ("Slow attack: the pick comes through before the squeeze.");
    attackFast.setTooltip ("Fast attack: the squeeze takes hold at once.");

    attackAttachment = std::make_unique<juce::ParameterAttachment> (*attackParam, [this] (float v)
    {
        attackSlow.setToggleState (v >= 5.0f, juce::dontSendNotification);
        attackFast.setToggleState (v < 5.0f, juce::dontSendNotification);
    });
    attackAttachment->sendInitialUpdate();
}

void PedalPage::setUpDelayControls()
{
    auto& apvts = processor.apvts;

    tempoKnob = std::make_unique<fd::Knob> (apvts, "delay.tempo", "Tempo", [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; });
    tempoKnob->setSkin (fd::Skin::Pedal);
    addChildComponent (*tempoKnob);

    for (auto* button : { &syncButton, &hostButton })
    {
        button->setClickingTogglesState (true);
        button->getProperties().set ("chip", true);
        addAndMakeVisible (*button);
    }

    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "delay.sync", syncButton));
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "delay.host", hostButton));

    for (int i = 0; i < 3; ++i)
        delayModeBox.addItem (juce::StringArray { "Stereo", "Analog", "Ping Pong" }[i], i + 1);

    delayModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, "delay.mode", delayModeBox);
    delayModeBox.setTitle ("Delay type");
    delayModeBox.setTooltip ("Stereo: each side repeats itself. Analog: a tape-style delay, darker and softer, with a slight wobble. Ping Pong: the repeats alternate left and right.");
    addAndMakeVisible (delayModeBox);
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

    for (auto* b : { &syncButton, &hostButton })
        b->onStateChange = [this] { updateDelayControls(); };

    updateDelayControls();
    timerCallback();
    startTimerHz (8);
}

// The tremolo's tempo mode: one cycle is one note, at the host's tempo (Host) or the Metronome page's tempo. In tempo mode the Rate knob steps aside.
void PedalPage::setUpTremoloControls()
{
    auto& apvts = processor.apvts;

    for (auto* button : { &syncButton, &hostButton })
    {
        button->setClickingTogglesState (true);
        button->getProperties().set ("chip", true);
        addAndMakeVisible (*button);
    }

    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "trem.sync", syncButton));
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, "trem.host", hostButton));
    syncButton.setTooltip ("On: one cycle is one note at a tempo, and the Rate knob steps aside. The tempo is the Metronome page's, or your DAW's with Host.");
    hostButton.setTooltip ("Follow the tempo of the program running the plugin (not available in the standalone app, which uses the Metronome tempo).");

    for (int i = 0; i < amp::fx::tremoloDivisionCount; ++i)
        divisionBox.addItem (amp::fx::tremoloDivisionNames[i], i + 1);

    divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, "trem.division", divisionBox);
    divisionBox.setTitle ("Tremolo note");
    addAndMakeVisible (divisionBox);

    for (auto* b : { &syncButton, &hostButton })
        b->onStateChange = [this] { updateTremoloControls(); };

    updateTremoloControls();
    startTimerHz (30);
}

// The chorus, flanger and phaser pages redraw the response while it sweeps.
// In tempo mode one sweep is one length of time (two bars down to an eighth note) at the host's tempo (Host) or the Metronome page's tempo, and the Rate knob steps aside.
void PedalPage::setUpModulationControls()
{
    auto& apvts = processor.apvts;
    const juce::String key = blocks::info (block).key;

    for (auto* button : { &syncButton, &hostButton })
    {
        button->setClickingTogglesState (true);
        button->getProperties().set ("chip", true);
        addAndMakeVisible (*button);
    }

    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, key + ".sync", syncButton));
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, key + ".host", hostButton));
    syncButton.setTooltip ("On: one sweep lasts a bar, a beat or so (you choose), at a tempo, and the Rate knob steps aside. The tempo is the Metronome page's, or your DAW's with Host.");
    hostButton.setTooltip ("Follow the tempo of the program running the plugin (not available in the standalone app, which uses the Metronome tempo).");

    for (int i = 0; i < amp::fx::modDivisionCount; ++i)
        divisionBox.addItem (amp::fx::modDivisionNames[i], i + 1);

    divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, key + ".division", divisionBox);
    divisionBox.setTitle ("Sweep length");
    divisionBox.setTooltip ("How long one sweep lasts in tempo mode.");
    addAndMakeVisible (divisionBox);

    if (block == blocks::Chorus)
    {
        // The chorus's type: Classic (the chorus it always was), or Single, Triple, Warm or Wide.
        for (int i = 0; i < amp::fx::chorusTypeCount; ++i)
            delayModeBox.addItem (amp::fx::chorusTypeNames[i], i + 1);

        delayModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, "chorus.type", delayModeBox);
        delayModeBox.setTitle ("Chorus type");
        delayModeBox.setTooltip ("Chorus type: Classic is the chorus it always was. Single is one dark, smooth voice. Triple is three voices, lusher. Warm is two voices panned left and right. Wide is three voices with a slow random drift. Width, tempo mode, Low cut and Tone work on all of them.");
        addAndMakeVisible (delayModeBox);
    }

    for (auto* b : { &syncButton, &hostButton })
        b->onStateChange = [this] { updateTremoloControls(); };

    updateTremoloControls();
    startTimerHz (30);
}

void PedalPage::updateTremoloControls()
{
    const bool sync = syncButton.getToggleState();
    knobs[0]->setEnabled (! sync);
    knobs[0]->setAlpha (sync ? 0.35f : 1.0f);
    divisionBox.setEnabled (sync);
    hostButton.setEnabled (sync);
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

void PedalPage::stepCompMeter (float reductionDb)
{
    const float fall = 30.0f / 30.0f;   // dB per tick
    reductionDb = juce::jmax (0.0f, reductionDb);
    compShown = juce::jmax (reductionDb, compShown - fall);

    if (reductionDb >= compPeak)
    {
        compPeak = reductionDb;
        compPeakHold = 36;
    }
    else if (compPeakHold > 0)
        --compPeakHold;
    else
        compPeak = juce::jmax (reductionDb, compPeak - fall);
}

void PedalPage::timerCallback()
{
    if (block == blocks::Comp)
    {
        stepCompMeter (foot->getToggleState() ? processor.getCompReductionDb() : 0.0f);
        repaint (glass.toNearestInt());
        return;
    }

    if (block == blocks::Trem)
    {
        updateTremoloControls();
        repaint (glass.toNearestInt());
        return;
    }

    if (blocks::isModulation (block) || block == blocks::Wah || block == blocks::Sustain)
    {
        if (blocks::isModulation (block))
            updateTremoloControls();

        repaint (glass.toNearestInt());
        return;
    }

    if (block == blocks::Gate)
    {
        const bool on = foot->getToggleState();
        const float in = on ? processor.getGateInputDb() : -120.0f;
        gateIn[(size_t) gateHead] = in;
        gateOut[(size_t) gateHead] = on ? in + processor.getGateGainDb() : -120.0f;
        gateHead = (gateHead + 1) % gateTrace;
        pollGateSet();
        repaint (glass.toNearestInt());
        return;
    }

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
        // the designed page draws its display somewhere else than the old echo window: redraw all of it, or the new digits land on half of the old ones
        if (spec != nullptr && spec->disp[2] > 0.0f)
            repaint();
        else
            repaint (echoGlass.toNearestInt());
    }

    updateDelayControls();
}

// "Set threshold": the countdown while it listens, then what it decided (kept for a few seconds).
void PedalPage::pollGateSet()
{
    amp::fx::GateSet::Result found;

    if (processor.pollGateListen (found))
    {
        using O = amp::fx::GateSet::Outcome;
        const auto heard = juce::String (juce::roundToInt (found.peakDb)) + " dB";
        gateNote = found.outcome == O::Set     ? "Heard noise up to " + heard + ", so Threshold is now " + juce::String (juce::roundToInt (found.thresholdDb)) + " dB"
                 : found.outcome == O::TooLoud ? "Heard " + heard + ": that is playing, not hiss. Mute the strings and try again; Threshold left alone"
                                               : "Heard nothing at all: is the guitar plugged in? Threshold left alone";
        gateNoteTicks = 30 * 8;
        gateSetButton.setButtonText ("Set threshold");
        repaint (gateNoteArea.toNearestInt());
    }
    else if (processor.isListeningForGate())
    {
        gateNote = "Listening: keep the strings quiet, " + juce::String ((int) std::ceil (processor.gateListenSecondsLeft())) + " s left";
        gateNoteTicks = 0;
        repaint (gateNoteArea.toNearestInt());
    }
    else if (gateNoteTicks > 0 && --gateNoteTicks == 0)
    {
        gateNote = {};
        repaint (gateNoteArea.toNearestInt());
    }
}

double PedalPage::knobValue (int index) const
{
    return index < (int) knobs.size() ? knobs[(size_t) index]->getValue() : 0.0;
}

namespace
{
const juce::Colour pedalTint[] = { juce::Colour (0xff2d7aa6), juce::Colour (0xffc2402a), juce::Colour (0xffffdf00), juce::Colour (0xff000000),
                                   juce::Colour (0xff000000), juce::Colour (0xff000000), juce::Colour (0xff2f8f60), juce::Colour (0xff7a58c4), juce::Colour (0xff4b6a73), juce::Colour (0xffa84a6a), juce::Colour (0xff33a7a0) };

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
    const auto body = juce::Colour (0xffc6b98c);

    if (! right)
    {
        static const char* blurb[blocks::Count] = {
            "Evens out the level before the amp. Comp is how hard it squeezes; Attack Slow lets the pick through first, Fast clamps down at once.",
            "Adds clean level in front of the amp. Gain sets how much, Bass and Treble shape it, Level sets what comes out.",
            "Sits before the amp. Drag it on the pedalboard to move it in the chain.",
            "", "", "",
            "Echoes after the cabinet. Set the time by hand, by tapping, or by a note length at the tempo. Host follows your DAW. Duck lowers the echoes while you play and lets them swell back when you stop; Return sets how slowly. Wobble is how far the Analog type's echo drifts, like worn tape. Low cut thins the low end out of each repeat more than the last (60 Hz is how it always was).",
            "The small room after the cabinet. Mix is how much room you hear (0 takes it out of the signal path), Decay how long it rings, Size how big the room is, Tone how dark or bright. Type picks the kind of space: Room, Plate, Hall, Cathedral or Spring (the same Decay, Size and Tone work on each). The SHIMMER row feeds an octave up back into the room so the tail blooms: Amount is how much (0 is off), Delay waits before it starts, Swell is how slowly it builds, Tone how bright it is, Low how much octave-down joins it. Pre-delay (under More controls) makes the room wait before it answers, up to 120 ms. Low cut (also under More controls) stops the room hearing the low end, so the tail stays clear.",
            "Shuts the sound off between notes, so the hiss and hum in front of a high-gain amp are not turned up. Threshold is how loud a note must be to open it, Release how slowly it fades, Depth how far it closes. It opens fast enough to keep the pick. Hold is how long it waits once you are quiet before it starts to close, so a long note that rings down is not chopped.",
            "The level rising and falling, like the tremolo in an old amp. Rate is how fast, Depth how far the level falls (the top is always full level, so it never gets louder), Shape goes from a smooth sine through a triangle to a soft square chop. Pan (under More controls) swings the right side half a cycle behind the left, so the sound moves from side to side. Tempo makes one cycle one note.",
            "Sweeps two notches through your sound. Rate is how fast they travel, Depth how far, Feedback how sharp and ringing they get (turn it up for a more vocal, stronger sweep), Mix how much of the effect is added. Low cut (under More controls) takes the low end out of the effect only, so the low strings stay solid. Width (under More controls) is how far the right side's sweep runs behind the left's: mono puts them together (no width), 90 degrees is as it always was, 180 degrees sweeps them opposite, the widest. Tempo makes one sweep a set length at the tempo (2 bars down to an eighth note).",
            "Thickens the note by mixing in a copy that is a little late and a little detuned, drifting slowly. Pick a type (Classic, Single, Triple, Warm, Wide); Tone softens the highs of the effect. Rate is how fast it drifts, Depth how far, Mix how much of the copy you hear. No feedback, so it stays smooth and never rings. Low cut (under More controls) takes the low end out of the copy only, so the low strings stay solid while the top swirls. Width (under More controls) is how far the right side's sweep runs behind the left's: mono puts them together (no width), 90 degrees is as it always was, 180 degrees sweeps them opposite, the widest. Tempo makes one sweep a set length at the tempo (2 bars down to an eighth note).",
            "A very short echo that sweeps, so the sound whooshes like a jet. Manual is where the sweep starts (low is metallic and bright, high is hollow), Rate how fast, Depth how far, Feedback how hard it rings (past 7 it gets very vocal), Mix how much is added. Low cut (under More controls) takes the low end out of the effect only, so the low strings stay solid. Width (under More controls) is how far the right side's sweep runs behind the left's: mono puts them together (no width), 90 degrees is as it always was, 180 degrees sweeps them opposite, the widest. Tempo makes one sweep a set length at the tempo (2 bars down to an eighth note).",
            "A mid-hump overdrive in the green-pedal style: it rounds off the lows and the fizz and pushes the middle, which lets a lead sing and keeps chords clear. Drive is how hard, Tone how bright, Level how loud (matched, so 5 is as loud as with it off).",
            "A plain two-knob overdrive built round an old op-amp: bare, a little rough, and it gets thicker and louder at the top. Gain is how hard, Level how loud (matched at 5). No tone control, as on the pedals it follows.",
            "A transparent overdrive: your clean signal stays in the mix while a smoother, germanium-style gain path is added, so the attack and the dynamics stay. Gain is how much is added (and the clean part comes down as it goes up), Treble lifts or cuts the top, Level how loud.",
            "A hard-clipping distortion in the style of the classic black-box pedal: a lot of gain, a fast hard clip and a slow op-amp, so the top end falls as Distortion goes up. Filter closes the highs (all the way left is open, right is dark), Volume is the level (matched at 5).",
            "A thick, woolly two-transistor fuzz. Two stages each squash one side of the wave harder than the other, so it is fat and fizzy together. Fuzz is how hard it is driven (it cleans up when you turn your guitar down), Tone closes the top from fizzy to woolly, Level is how loud (matched at 5).",
            "One voice an octave below and one an octave above, made without following a single note: a bank of narrow filters splits what you play and each piece is played at half (or double) its frequency, so a chord comes out as the chord an octave lower, a bend is followed at once and nothing locks onto the wrong note. Down and Up mix each in, Dry is your own note, Tone darkens the two octaves. About 2 ms of delay, which Dry shares so that they stay in step.",
            "A second voice in your key, for twin-guitar leads on single notes. Key and Scale say which notes are in, Interval how far from your note (a third above is a major or a minor third as the key needs, so it always fits). Harmony is how loud (5 is as loud as you), Tone how bright. It needs 5 to 30 ms to hear a new note (the lowest strings slowest), then follows bends and vibrato. On chords it falls silent, unless you turn up Chords (under More controls): then a chord is moved up or down by the key's own interval as a whole, 32 ms behind you.",
            "A seven-band equaliser with real sliders: 100, 200, 400 and 800 Hz, 1.6 and 3.2 kHz, and a shelf at 6.4 kHz that lifts or cuts everything above it. Each slider moves its band up or down by as much as 15 dB (the middle is flat), and Level is how loud the whole pedal is. Put it in front of the amp to shape what the amp hears, or after the cabinet to shape what comes out. With every slider in the middle it passes your sound through unchanged.",
            "A wah: a narrow filter that sweeps up and down your sound, heel to toe. Pedal is where the treadle sits (turn it, or send MIDI control change 11 from an expression pedal). Peak is how sharp the filter is, from a broad quack to a vocal cry. Auto lets how hard you pick open the filter by itself, from the Pedal setting up toward the toe; 0 leaves it to the pedal. Level is how loud (5 is as loud as with it off). Put it before the drives.",
            "A sustainer: it keeps a note at one level as it dies away, so it sings, without the gain of a distortion. Sustain is how hard it holds (0 does nothing; at 10 a note that would fall 30 dB falls about 5), Tone darkens the top the gentle saturation adds, Bloom is how slowly the gain comes back up (short is a plain compressor, long lets the note swell), and Level is how loud it is (5 is as loud as with it off on a played phrase). The first 8 ms of a note get through before it clamps down, so the pick stays clear. Swell (under More controls) makes each picked note fade in, like a bowed one, over the time it shows; it is 3 ms behind you for that. Put it before the amp, after the compressor." };

        float y = column.getY() + 6.0f;
        g.setColour (juce::Colour (0xfff6dc8d));
        fd::drawGrenze (g, info.shortName, juce::Rectangle<float> (x, y - 4.0f, 260.0f, 26.0f), 23.0f);
        y += 28.0f;
        g.setColour (body);
        y = drawWrapped (g, blurb[block], x, y, maxW, bodyFont, lineH) + 14.0f - 3.0f;

    }
    else
    {
        static const char* note[blocks::Count] = {
            "White is what you play. Orange is what comes out, evened out by the Comp knob.",
            "White is what you play. Orange is what comes out.",
            "White is what you play. Orange is what comes out. The shape follows the Drive and Level knobs.",
            "", "", "",
            "Each echo is quieter than the last. Repeats sets how fast they die away.",
            "How the room fades after a note. A longer Decay stretches the tail.",
            "White is what you play, in the last few seconds. Orange is what comes out. The gold line is where the gate opens.",
            "The level over two cycles, down to where Depth takes it. Gold dots: where it is now. Blue: the right side (Pan).",
            "Gain by pitch, with the sweep where it is now. The dips are the notches it sweeps.",
            "Gain by pitch, with the sweep where it is now. The ripples are the copy's comb.",
            "Gain by pitch, with the sweep where it is now. The sharp teeth are the flanger's comb.",
            "White is what you play. Orange is what comes out of the real model, at these knob settings.",
            "White is what you play. Orange is what comes out of the real model, at these knob settings.",
            "White is what you play. Orange is what comes out of the real model, at these knob settings.",
            "White is what you play. Orange is what comes out of the real model, at these knob settings.",
            "White is what you play. Orange is what comes out of the real model, at these knob settings.",
            "How loud each voice is: the note an octave below, your own note, and the note an octave above.",
            "White dots: the notes of your key and scale. Orange dot below each: the note the harmony plays against it.",
            "How the pedal changes the sound across the pitches, low on the left to high on the right, at the slider settings now. The line is the sum of all seven sliders.",
            "The filter's gain by pitch, low on the left to high on the right, with the peak where the treadle is now (the gold dot). The faint lines are the heel and the toe.",
            "Gain added at each loudness (across). Gold dot: your note now. Below -60 dB it falls, so hiss is not lifted." };

        g.setColour (body);
        drawWrapped (g, note[block], x, glass.getBottom() + 14.0f - 3.0f, maxW, bodyFont, lineH);
    }
}

namespace
{
/** Two cycles of a 0.1 peak sine through the real model of a drive pedal at the page's knob settings (knob values 0..10), sampled at `steps`+1 points,
    drawn at 5.5 times the input (a 0.1 peak input is drawn at 0.55 of the half height). */
std::vector<float> drivePedalWave (int block, const std::function<double (int)>& knob, int steps)
{
    constexpr double rate = 48000.0;
    const int cycle = 480, warm = 12, total = (warm + 2) * cycle;
    std::vector<float> wave ((size_t) total);

    for (int i = 0; i < total; ++i)
        wave[(size_t) i] = 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 100.0 * i / rate);

    float* channel = wave.data();
    const auto k = [&] (int i) { return (float) (knob (i) * 0.1); };


    if (block == blocks::Jade)       { amp::fx::Jade p;  p.prepare (rate, 512, 1); p.setParams ({ k (0), k (1), k (2) });  for (int i = 0; i < total; i += 64) { float* c = channel + i; p.process (&c, 1, std::min (64, total - i)); } }
    else if (block == blocks::Lemon) { amp::fx::Lemon p; p.prepare (rate, 512, 1); p.setParams ({ k (0), k (1) });        for (int i = 0; i < total; i += 64) { float* c = channel + i; p.process (&c, 1, std::min (64, total - i)); } }
    else if (block == blocks::Gilt)  { amp::fx::Gilt p;  p.prepare (rate, 512, 1); p.setParams ({ k (0), k (1), k (2) });  for (int i = 0; i < total; i += 64) { float* c = channel + i; p.process (&c, 1, std::min (64, total - i)); } }
    else if (block == blocks::Fuzz)  { amp::fx::Fuzz p;  p.prepare (rate, 512, 1); p.setParams ({ k (0), k (1), k (2) });  for (int i = 0; i < total; i += 64) { float* c = channel + i; p.process (&c, 1, std::min (64, total - i)); } }
    else                             { amp::fx::Gnaw p;  p.prepare (rate, 512, 1); p.setParams ({ k (0), k (1), k (2) });  for (int i = 0; i < total; i += 64) { float* c = channel + i; p.process (&c, 1, std::min (64, total - i)); } }

    std::vector<float> out ((size_t) steps + 1);

    for (int i = 0; i <= steps; ++i)
        out[(size_t) i] = juce::jlimit (-1.0f, 1.0f, wave[(size_t) (warm * cycle + i * 2 * cycle / steps)] * 5.5f);

    return out;
}
}

void PedalPage::paintPicture (juce::Graphics& g, juce::Rectangle<float> area)
{
    fd::drawGlass (g, area);
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area.reduced (3.0f).toNearestInt());
    g.setOrigin (area.getPosition().toInt());

    static const char* caption[blocks::Count] = { "Input and output", "Input and output", "Input and output", "", "", "", "Repeats", "Decay", "Level, last 5 seconds", "Level over two cycles", "Gain by pitch, now", "Gain by pitch, now", "Gain by pitch, now", "Input and output", "Input and output", "Input and output", "Input and output", "Input and output", "Voices by pitch", "Your notes and the harmony", "Gain by pitch, now", "Gain by pitch, now", "Gain against level" };
    g.setColour (fd::creamDim());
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
        g.setColour (juce::Colours::white.withAlpha (0.08f));

        for (int i = 0; i < 40; ++i)
        {
            const double e = std::exp (-i / (5.0 + decay * 2.6)) * 130.0;
            const float h = (float) juce::jmax (4.0, e * (0.6 + 0.4 * std::sin (i * 2.3)));
            g.fillRoundedRectangle (px + (float) i * 7.4f + 1.5f, py + 150.0f - h, 2.0f, h, 1.0f);
        }

        juce::Path path;

        for (int i = 0; i < 60; ++i)
        {
            const float x = px + (float) i * 5.0f, y = py + 30.0f + (float) (140.0 * (1.0 - std::exp (-i / (6.0 + decay * 3.2))) * 0.9);
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }

        fd::strokeGlow (g, path, fd::ember(), 2.5f, 6.0f);
        return;
    }

    if (block == blocks::Gate)
    {
        // Level against time, newest on the right: the input (white), what comes out (orange), and the opening threshold (gold).
        const float top = py, bottom = py + ph, left = px, width = pw;
        const auto yOf = [=] (float db) { return bottom - juce::jlimit (0.0f, 1.0f, (db + 90.0f) / 80.0f) * (bottom - top); };   // -90 dB at the bottom, -10 dB at the top
        g.setColour (juce::Colours::white.withAlpha (0.07f));

        for (float db = -80.0f; db <= -20.0f; db += 20.0f)
            g.drawHorizontalLine ((int) yOf (db), left, left + width);

        const auto trace = [&] (const std::array<float, gateTrace>& values)
        {
            juce::Path path;

            for (int i = 0; i < gateTrace; ++i)
            {
                const float x = left + width * (float) i / (float) (gateTrace - 1), y = yOf (values[(size_t) ((gateHead + i) % gateTrace)]);
                if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }

            return path;
        };

        const float openDb = -100.0f + 10.0f * (float) knobValue (0);   // the Threshold knob: -100 dB at 0, 0 dB at 10 (as its readout)
        g.setColour (fd::gold().withAlpha (0.85f));
        g.drawHorizontalLine ((int) yOf (openDb), left, left + width);
        g.setColour (fd::gold().withAlpha (0.12f));
        g.fillRect (left, yOf (openDb) - 1.0f, width, 3.0f);
        g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
        g.setColour (fd::gold());
        g.drawText (juce::String (juce::roundToInt (openDb)) + " dB", juce::Rectangle<float> (left + width - 70.0f, yOf (openDb) - 17.0f, 66.0f, 15.0f), juce::Justification::centredRight, false);

        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.strokePath (trace (gateIn), juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        fd::strokeGlow (g, trace (gateOut), fd::ember(), 2.5f, 6.0f);

        if (! foot->getToggleState())
        {
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText ("Gate is off", juce::Rectangle<float> (left, top + 60.0f, width, 20.0f), juce::Justification::centred, false);
        }

        return;
    }

    if (block == blocks::Trem)
    {
        // The level over two cycles: full at the top, "1 - depth" at the bottom, with a dot where the oscillator is now.
        const float top = py + 14.0f, bottom = py + ph - 8.0f, left = px, width = pw;
        const float depth = (float) knobValue (1) / 10.0f, shape = (float) knobValue (2) / 10.0f;
        const bool on = foot->getToggleState();
        const auto levelOf = [=] (float phase) { return 1.0f - depth * (1.0f - amp::fx::tremoloWave (phase, shape)); };
        const auto yOf = [=] (float level) { return bottom - level * (bottom - top); };

        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine ((int) yOf (1.0f), left, left + width);
        g.drawHorizontalLine ((int) yOf (0.5f), left, left + width);
        g.drawHorizontalLine ((int) yOf (0.0f), left, left + width);

        juce::Path curve;
        const int steps = 240;

        for (int i = 0; i <= steps; ++i)
        {
            const float t = (float) i / (float) steps;   // 0..1 over two cycles; the wave starts at its top, as it does when switched on
            const float x = left + width * t, y = yOf (levelOf (std::fmod (t * 2.0f + 0.5f, 1.0f)));
            if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
        }

        juce::Path fill (curve);
        fill.lineTo (left + width, bottom);
        fill.lineTo (left, bottom);
        fill.closeSubPath();
        g.setColour (fd::ember().withAlpha (on ? 0.10f : 0.04f));
        g.fillPath (fill);

        const float pan = (float) knobValue (3) / 10.0f;

        if (pan > 0.0f)
        {
            // The right side runs behind the left by pan * half a cycle: the second, cooler line.
            juce::Path right;

            for (int i = 0; i <= steps; ++i)
            {
                const float t = (float) i / (float) steps;
                const float x = left + width * t, y = yOf (levelOf (std::fmod (t * 2.0f + 0.5f - 0.5f * pan + 1.0f, 1.0f)));
                if (i == 0) right.startNewSubPath (x, y); else right.lineTo (x, y);
            }

            g.setColour (juce::Colour (0xff6fb7d6).withAlpha (on ? 0.85f : 0.35f));
            g.strokePath (right, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
            g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
            g.drawText ("right side", juce::Rectangle<float> (left + width - 104.0f, yOf (1.0f) - 17.0f, 100.0f, 15.0f), juce::Justification::centredRight, false);
        }

        if (on)
            fd::strokeGlow (g, curve, fd::ember(), 2.5f, 6.0f);
        else
        {
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.strokePath (curve, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        }

        const float lowDb = depth >= 0.999f ? -100.0f : 20.0f * std::log10 (1.0f - depth);
        g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
        g.setColour (fd::creamDim());
        g.drawText ("full level", juce::Rectangle<float> (left + 4.0f, yOf (1.0f) - 17.0f, 100.0f, 15.0f), juce::Justification::centredLeft, false);
        g.drawText (depth >= 0.999f ? juce::String ("silence") : juce::String (juce::roundToInt (lowDb)) + " dB", juce::Rectangle<float> (left + 4.0f, yOf (1.0f - depth) + 2.0f, 100.0f, 15.0f), juce::Justification::centredLeft, false);

        if (on)
        {
            const float phase = processor.getTremoloPhase();
            const float shifted = std::fmod (phase + 0.5f, 1.0f);   // the drawing starts at the top (phase 0.5); the dot is that far into the cycle
            g.setColour (fd::gold());

            for (int cycle = 0; cycle < 2; ++cycle)
            {
                const float t = ((float) cycle + shifted) * 0.5f;
                const juce::Point<float> dot (left + width * t, yOf (levelOf (phase)));
                g.setColour (fd::gold().withAlpha (0.3f));
                g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (dot));
                g.setColour (fd::goldHi());
                g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (dot));
            }

            g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
            g.setColour (fd::goldHi());
            const float hz = processor.getTremoloHz();
            g.drawText (juce::String (hz, hz < 10.0f ? 2 : 1) + " Hz", juce::Rectangle<float> (left + width - 90.0f, py - 38.0f, 86.0f, 18.0f), juce::Justification::centredRight, false);
        }
        else
        {
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText ("Tremolo is off", juce::Rectangle<float> (left, top + ph * 0.5f - 10.0f, width, 20.0f), juce::Justification::centred, false);
        }

        return;
    }

    if (blocks::isModulation (block))
    {
        // The block's gain by pitch (100 Hz to 10 kHz, log), with the sweep where it is now: the dips are what the effect sweeps.
        const float top = py + 14.0f, bottom = py + ph - 8.0f, left = px, width = pw;
        const bool on = foot->getToggleState();
        const int mode = block == blocks::Chorus ? (int) amp::fx::ModMode::Chorus : block == blocks::Flanger ? (int) amp::fx::ModMode::Flanger : (int) amp::fx::ModMode::Phaser;
        const float depth = (float) knobValue (1) / 10.0f, mix = block == blocks::Chorus ? amp::fx::chorusMixAmount ((float) knobValue (2) / 10.0f) : (float) knobValue (2) / 10.0f;
        const float feedback = block == blocks::Flanger ? (float) knobValue (4) / 10.0f : block == blocks::Mod ? (float) knobValue (3) / 10.0f : -1.0f;
        const float manual = block == blocks::Flanger ? (float) knobValue (3) / 10.0f : 0.0f;
        const float lfo = on ? std::sin (6.2831853f * processor.getModulationPhase (block)) : 0.0f;
        const double fs = 48000.0;
        const auto yOf = [=] (double db) { return top + (float) (juce::jlimit (0.0, 1.0, (6.0 - db) / 36.0)) * (bottom - top); };   // +6 dB at the top, -30 dB at the bottom

        g.setColour (juce::Colours::white.withAlpha (0.07f));
        for (double db : { 0.0, -12.0, -24.0 })
            g.drawHorizontalLine ((int) yOf (db), left, left + width);

        const float phaseNow = on ? processor.getModulationPhase (block) : 0.0f;
        const int chorusType = block == blocks::Chorus ? (int) (processor.apvts.getRawParameterValue ("chorus.type")->load() + 0.5f) : 0;
        const float chorusTone = block == blocks::Chorus ? (float) knobValue (5) : 10.0f;

        const auto curveFor = [&] (float sweep, float phase = 0.0f)
        {
            juce::Path p;
            const int steps = 200;

            for (int i = 0; i <= steps; ++i)
            {
                const double t = (double) i / (double) steps, hz = 100.0 * std::pow (100.0, t);
                const double gain = block == blocks::Chorus ? amp::fx::chorusResponse (chorusType, mix, depth, phase, hz, fs, chorusTone)   // the chorus: its type's voices and the Tone
                                                            : amp::fx::modulationResponse (mode, mix, depth, sweep, hz, fs, feedback, manual);
                const double db = 20.0 * std::log10 (std::max (1.0e-4, gain));
                const float x = left + width * (float) t, y = yOf (db);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }

            return p;
        };

        if (on)
        {
            // The range the sweep covers, faintly, then the curve now.
            g.setColour (fd::ember().withAlpha (0.18f));

            if (mode != 0)   // the chorus's comb is too fine to show the range as well
                for (float s : { -1.0f, -0.5f, 0.5f, 1.0f })
                    g.strokePath (curveFor (s), juce::PathStrokeType (1.0f));

            fd::strokeGlow (g, curveFor (lfo, phaseNow), fd::ember(), 2.5f, 6.0f);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.strokePath (curveFor (0.0f), juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        }

        g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
        g.setColour (fd::creamDim());
        g.drawText ("0 dB", juce::Rectangle<float> (left + 4.0f, yOf (0.0) - 16.0f, 60.0f, 15.0f), juce::Justification::centredLeft, false);
        g.drawText ("100 Hz", juce::Rectangle<float> (left + 4.0f, bottom - 15.0f, 60.0f, 15.0f), juce::Justification::centredLeft, false);
        g.drawText ("10 kHz", juce::Rectangle<float> (left + width - 64.0f, bottom - 15.0f, 60.0f, 15.0f), juce::Justification::centredRight, false);

        if (on)
        {
            g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
            g.setColour (fd::goldHi());
            const float hz = syncButton.getToggleState() ? processor.getModulationHz (block) : amp::fx::modulationRateHz ((float) knobValue (0) / 10.0f);
            g.drawText (juce::String (hz, hz < 10.0f ? 2 : 1) + " Hz", juce::Rectangle<float> (left + width - 90.0f, py - 38.0f, 86.0f, 18.0f), juce::Justification::centredRight, false);
        }
        else
        {
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText (juce::String (blocks::info (block).name) + " is off", juce::Rectangle<float> (left, top + ph * 0.5f - 10.0f, width, 20.0f), juce::Justification::centred, false);
        }

        return;
    }

    if (block == blocks::Octave)
    {
        // How loud each voice is: an octave below, your note, an octave above (the height of each bar is its gain, 1.0 = as loud as the input).
        const double gains[3] = { knobValue (0) / 10.0 * 1.6, knobValue (2) / 10.0 / 0.7, knobValue (1) / 10.0 * 1.6 };
        static const char* names[3] = { "Octave down", "Your note", "Octave up" };
        const float base = py + ph - 26.0f, top = py + 16.0f;

        for (int i = 0; i < 3; ++i)
        {
            const float a = (float) juce::jlimit (0.0, 1.0, gains[i] / 1.6), h = juce::jmax (2.0f, a * (base - top));
            const auto bar = juce::Rectangle<float> (34.0f, h).withCentre ({ px + pw * (0.2f + 0.3f * (float) i), base - h * 0.5f });
            const auto colour = i == 1 ? juce::Colours::white : fd::ember();
            g.setColour (colour.withAlpha (0.14f));
            g.fillRoundedRectangle (bar.expanded (4.0f), 6.0f);
            g.setColour (colour.withAlpha (0.5f + a * 0.5f));
            g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
            g.drawText (names[i], juce::Rectangle<float> (110.0f, 16.0f).withCentre (juce::Point<float> (bar.getCentreX(), base + 14.0f)), juce::Justification::centred, false);
        }

        return;
    }

    if (block == blocks::Sustain)
    {
        // The gain the pedal adds against the level of what you play (-70 to 0 dBFS across, -20 to +36 dB up), from the curve the pedal runs, with a dot for what it is doing now.
        const bool on = foot->getToggleState();
        const float sustain = (float) knobValue (0) / 10.0f;
        const float left = px + 34.0f, width = pw - 48.0f, top = py + 22.0f, bottom = py + ph - 30.0f;
        const auto yOf = [&] (double db) { return top + (float) juce::jlimit (0.0, 1.0, (36.0 - db) / 56.0) * (bottom - top); };
        const auto xOf = [&] (double dbfs) { return left + (float) juce::jlimit (0.0, 1.0, (dbfs + 70.0) / 70.0) * width; };

        g.setFont (fd::font (fd::Face::SemiBold, 11.0f));

        for (double d : { 30.0, 20.0, 10.0, 0.0, -10.0, -20.0 })
        {
            g.setColour (juce::Colours::white.withAlpha (d == 0.0 ? 0.22f : 0.07f));
            g.drawHorizontalLine ((int) yOf (d), left, left + width);
            g.setColour (fd::creamDim());
            g.drawText ((d > 0.0 ? "+" : "") + juce::String (juce::roundToInt (d)), juce::Rectangle<float> (28.0f, 14.0f).withCentre (juce::Point<float> (left - 17.0f, yOf (d))), juce::Justification::centredRight, false);
        }

        for (double l : { -60.0, -40.0, -20.0, 0.0 })
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawVerticalLine ((int) xOf (l), top, bottom);
            g.setColour (fd::creamDim());
            g.drawText (juce::String (juce::roundToInt (l)), juce::Rectangle<float> (36.0f, 14.0f).withCentre (juce::Point<float> (xOf (l), bottom + 14.0f)), juce::Justification::centred, false);
        }

        const auto curveFor = [&] (float amount)
        {
            juce::Path curve;

            for (int i = 0; i <= 140; ++i)
            {
                const double lvl = -70.0 + 70.0 * (double) i / 140.0;
                const float x = xOf (lvl), y = yOf (amp::fx::sustainGainDb ((float) lvl, amount) + amp::fx::Sustain::matchDb (amount));

                if (i == 0) curve.startNewSubPath (x, y);
                else        curve.lineTo (x, y);
            }

            return curve;
        };

        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.strokePath (curveFor (1.0f), juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
        const auto now = curveFor (sustain);
        g.setColour (fd::ember().withAlpha (on ? 0.16f : 0.05f));
        g.strokePath (now, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (on ? fd::ember() : juce::Colours::white.withAlpha (0.4f));
        g.strokePath (now, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (on)
        {
            const float lvl = juce::jlimit (-70.0f, 0.0f, processor.getSustainLevelDb());
            const juce::Point<float> dot (xOf (lvl), yOf (juce::jlimit (-20.0f, 36.0f, processor.getSustainGainDb())));
            g.setColour (fd::gold().withAlpha (0.3f));
            g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (dot));
            g.setColour (fd::goldHi());
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (dot));
            g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
            g.drawText ((processor.getSustainGainDb() > 0.05f ? "+" : "") + juce::String (processor.getSustainGainDb(), 1) + " dB",
                        juce::Rectangle<float> (left + width - 100.0f, py - 38.0f, 96.0f, 18.0f), juce::Justification::centredRight, false);
        }
        else
        {
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText ("Sustainer is off", juce::Rectangle<float> (left, top + 4.0f, width, 20.0f), juce::Justification::centred, false);
        }

        return;
    }

    if (block == blocks::Wah)
    {
        // The filter's gain by pitch (80 Hz to 8 kHz), as worked out from the same numbers the filter runs on: the heel and the toe faint, where the treadle is now bright.
        const bool on = foot->getToggleState();
        const float rest = (float) knobValue (0) / 10.0f, peak = (float) knobValue (1) / 10.0f, autoAmount = (float) knobValue (2) / 10.0f;
        const float shown = on ? processor.getWahPosition() : rest;
        const float left = px + 14.0f, width = pw - 28.0f, top = py + 22.0f, bottom = py + ph - 30.0f;
        const auto yOf = [&] (double db) { return top + (float) juce::jlimit (0.0, 1.0, (15.0 - db) / 45.0) * (bottom - top); };   // +15 dB at the top, -30 dB at the bottom
        const auto xOf = [&] (double hz) { return left + (float) ((std::log (hz) - std::log (80.0)) / (std::log (8000.0) - std::log (80.0))) * width; };
        const auto dbAt = [&] (float position, double hz) { return amp::fx::wahResponseDb (position, peak, hz) + 20.0 * std::log10 ((double) amp::fx::Wah::matchGain (position)); };
        const auto curveFor = [&] (float position)
        {
            juce::Path curve;

            for (int i = 0; i <= 200; ++i)
            {
                const double hz = 80.0 * std::pow (100.0, (double) i / 200.0);
                const float x = left + width * (float) i / 200.0f, y = yOf (dbAt (position, hz));

                if (i == 0) curve.startNewSubPath (x, y);
                else        curve.lineTo (x, y);
            }

            return curve;
        };

        for (double d : { 12.0, 0.0, -12.0, -24.0 })
        {
            g.setColour (juce::Colours::white.withAlpha (d == 0.0 ? 0.2f : 0.07f));
            g.drawHorizontalLine ((int) yOf (d), left, left + width);
        }

        g.setFont (fd::font (fd::Face::SemiBold, 11.0f));

        for (double hz : { 100.0, 300.0, 1000.0, 3000.0 })
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawVerticalLine ((int) xOf (hz), top, bottom);
            g.setColour (fd::creamDim());
            g.drawText (hz >= 1000.0 ? juce::String (hz / 1000.0, 0) + "k" : juce::String (juce::roundToInt (hz)), juce::Rectangle<float> (40.0f, 14.0f).withCentre (juce::Point<float> (xOf (hz), bottom + 14.0f)), juce::Justification::centred, false);
        }

        for (float ghost : { 0.0f, 1.0f })
        {
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.strokePath (curveFor (ghost), juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
        }

        if (autoAmount > 0.001f && rest < 0.999f)   // the way a hard pick can open it: from the rest position to the toe
        {
            g.setColour (fd::gold().withAlpha (0.10f + 0.20f * autoAmount));
            g.fillRoundedRectangle (juce::Rectangle<float> (xOf (amp::fx::wahCentreHz (rest)), bottom - 5.0f, xOf (amp::fx::wahCentreHz (rest + (1.0f - rest) * autoAmount)) - xOf (amp::fx::wahCentreHz (rest)), 5.0f), 2.5f);
        }

        const auto now = curveFor (shown);
        g.setColour (fd::ember().withAlpha (on ? 0.16f : 0.05f));
        g.strokePath (now, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (on)
            g.setColour (fd::ember());
        else
            g.setColour (juce::Colours::white.withAlpha (0.4f));

        g.strokePath (now, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const double centre = (double) amp::fx::wahCentreHz (shown);
        const juce::Point<float> dot (xOf (centre), yOf (dbAt (shown, centre)));
        g.setColour (fd::gold().withAlpha (0.3f));
        g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (dot));
        g.setColour (fd::goldHi());
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (dot));
        g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
        g.setColour (fd::goldHi());
        g.drawText (centre >= 1000.0 ? juce::String (centre / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (centre)) + " Hz",
                    juce::Rectangle<float> (left + width - 100.0f, py - 38.0f, 96.0f, 18.0f), juce::Justification::centredRight, false);

        if (! on)
        {
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText ("Wah is off", juce::Rectangle<float> (left, top + 4.0f, width, 20.0f), juce::Justification::centred, false);
        }

        return;
    }

    if (block == blocks::Contour)
    {
        // The pedal's gain by pitch (40 Hz to 16 kHz, plus and minus 15 dB), worked out from the sliders as they are now.
        float db[amp::fx::eq7Bands];

        for (int i = 0; i < amp::fx::eq7Bands; ++i)
            db[i] = (float) ((knobValue (i) - 5.0) * 3.0);

        const float left = px + 14.0f, width = pw - 28.0f, top = py + 22.0f, bottom = py + ph - 30.0f;
        const auto yOf = [&] (double d) { return top + (float) (0.5 - d / 30.0) * (bottom - top); };
        const auto xOf = [&] (double f) { return left + (float) ((std::log (f) - std::log (40.0)) / (std::log (16000.0) - std::log (40.0))) * width; };

        for (double d : { -15.0, -7.5, 0.0, 7.5, 15.0 })
        {
            g.setColour (juce::Colours::white.withAlpha (d == 0.0 ? 0.22f : 0.07f));
            g.drawHorizontalLine ((int) yOf (d), left, left + width);
        }

        g.setFont (fd::font (fd::Face::SemiBold, 11.0f));
        g.setColour (fd::creamDim());

        for (int i = 0; i < amp::fx::eq7Bands; ++i)
        {
            const double hz = (double) amp::fx::eq7CentreHz[i];
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawVerticalLine ((int) xOf (hz), top, bottom);
            g.setColour (fd::creamDim());
            g.drawText (hz >= 1000.0 ? juce::String (hz / 1000.0, 1) + "k" : juce::String (juce::roundToInt (hz)), juce::Rectangle<float> (40.0f, 14.0f).withCentre (juce::Point<float> (xOf (hz), bottom + 14.0f)), juce::Justification::centred, false);
        }

        juce::Path curve;

        for (int i = 0; i <= 200; ++i)
        {
            const double f = std::exp (std::log (40.0) + (std::log (16000.0) - std::log (40.0)) * i / 200.0);
            const float x = left + width * (float) i / 200.0f, y = yOf (juce::jlimit (-15.0, 15.0, amp::fx::eq7ResponseDb (db, f)));

            if (i == 0) curve.startNewSubPath (x, y);
            else        curve.lineTo (x, y);
        }

        g.setColour (fd::ember().withAlpha (0.16f));
        g.strokePath (curve, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (fd::ember());
        g.strokePath (curve, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        for (int i = 0; i < amp::fx::eq7Bands; ++i)   // a dot on the line at each slider's own pitch
        {
            const double hz = (double) amp::fx::eq7CentreHz[i];
            g.setColour (juce::Colours::white);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (juce::Point<float> (xOf (hz), yOf (juce::jlimit (-15.0, 15.0, amp::fx::eq7ResponseDb (db, hz))))));
        }

        return;
    }

    if (block == blocks::Harmonizer)
    {
        // The notes of the key and scale in two rows: the note you play (white) and the note the harmony plays against it (orange), joined by a line.
        using namespace amp::fx::pitch;
        const int key = keyIndexOf ((float) knobValue (0) / 10.0f), scale = scaleIndexOf ((float) knobValue (1) / 10.0f), steps = intervalSteps[intervalIndexOf ((float) knobValue (2) / 10.0f)];
        const int first = steps < 0 ? -steps : 0, positions = 14;
        const float left = px + 16.0f, spacing = (pw - 32.0f) / (float) (positions - 1), yTop = py + 42.0f, yBottom = py + ph - 46.0f;
        const auto nameAt = [&] (int pos) { return juce::String (keyNames[(key + scales[scale].semis[pos % 7]) % 12]); };
        const auto xAt = [&] (int pos) { return left + (float) pos * spacing; };

        for (int i = 0; i < 7; ++i)
        {
            const int from = first + i, to = from + (steps == 7 ? 7 : steps);

            if (to < 0 || to >= positions)
                continue;

            juce::Path line;
            line.startNewSubPath (xAt (from), yTop);
            line.lineTo (xAt (to), yBottom);
            g.setColour (fd::ember().withAlpha (0.35f));
            g.strokePath (line, juce::PathStrokeType (1.4f));
        }

        g.setFont (fd::font (fd::Face::SemiBold, 11.0f));

        for (int pos = 0; pos < positions; ++pos)
        {
            const bool played = pos >= first && pos < first + 7, target = pos >= first + steps && pos < first + steps + 7 && pos >= 0;
            const bool root = pos % 7 == 0;
            g.setColour (juce::Colours::white.withAlpha (played ? 0.95f : 0.18f));
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ xAt (pos), yTop }));
            g.setColour (fd::ember().withAlpha (target ? 1.0f : 0.18f));
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ xAt (pos), yBottom }));

            if (root)
            {
                g.setColour (fd::goldHi().withAlpha (0.8f));
                g.drawEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ xAt (pos), yTop }), 1.3f);
                g.drawEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ xAt (pos), yBottom }), 1.3f);
            }

            g.setColour (played ? fd::cream() : fd::creamDim().withAlpha (0.45f));
            g.drawText (nameAt (pos), juce::Rectangle<float> (30.0f, 14.0f).withCentre ({ xAt (pos), yTop - 17.0f }), juce::Justification::centred, false);
            g.setColour (target ? fd::cream() : fd::creamDim().withAlpha (0.45f));
            g.drawText (nameAt (pos), juce::Rectangle<float> (30.0f, 14.0f).withCentre ({ xAt (pos), yBottom + 17.0f }), juce::Justification::centred, false);
        }

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
        g.drawText ("you play", juce::Rectangle<float> (px, yTop + 12.0f, 90.0f, 14.0f), juce::Justification::centredLeft, false);
        g.drawText ("harmony", juce::Rectangle<float> (px, yBottom - 26.0f, 90.0f, 14.0f), juce::Justification::centredLeft, false);
        return;
    }

    // Comp, boost and drive: the same sine in and what comes out of the pedal.
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) (py + ph * 0.5f), px, px + pw);

    const double sustain = knobValue (0), level = knobValue (block == blocks::Drive ? 2 : 1), tone = knobValue (1);
    juce::ignoreUnused (tone);
    juce::Path in, out;
    const int steps = 160;
    std::vector<float> real;

    if (blocks::isDrivePedal (block))   // what the real model does to the same sine, level-matched like the pedal
        real = drivePedalWave (block, [this] (int i) { return knobValue (i); }, steps);

    for (int i = 0; i <= steps; ++i)
    {
        const double t = (double) i / steps, x = px + t * pw;
        double s = std::sin (t * juce::MathConstants<double>::pi * 4.0) * 0.55, o;

        if (! real.empty())
            o = real[(size_t) i];
        else if (block == blocks::Drive)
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
    g.strokePath (in, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
    fd::strokeGlow (g, out, fd::ember(), 2.5f, 6.0f);

    if (block == blocks::Comp)
    {
        // Gain reduction: a bar from the left, 0 to 24 dB, with the most of the last 1.2 s marked and the number beside it.
        const bool on = foot->getToggleState();
        const float barX = px + 96.0f, barW = pw - 96.0f - 70.0f, barH = 10.0f, barY = py + ph - 22.0f;
        const auto xAt = [&] (float db) { return barX + barW * juce::jlimit (0.0f, 1.0f, db / 24.0f); };
        g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
        g.setColour (fd::creamDim());
        g.drawText ("Gain reduction", juce::Rectangle<float> (px, barY - 3.0f, 94.0f, 16.0f), juce::Justification::centredLeft, false);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (barX, barY, barW, barH, 3.0f);

        for (int db = 6; db <= 18; db += 6)
            g.fillRect (xAt ((float) db) - 0.5f, barY - 3.0f, 1.0f, barH + 6.0f);

        if (on)
        {
            g.setColour (fd::ember());
            g.fillRoundedRectangle (barX, barY, juce::jmax (2.0f, xAt (compShown) - barX), barH, 3.0f);

            if (compPeak > 0.2f)
            {
                g.setColour (fd::goldHi());
                g.fillRect (xAt (compPeak) - 1.0f, barY - 3.0f, 2.0f, barH + 6.0f);
            }

            g.setColour (fd::goldHi());
            g.drawText ("-" + juce::String (compShown, 1) + " dB", juce::Rectangle<float> (barX + barW + 6.0f, barY - 3.0f, 64.0f, 16.0f), juce::Justification::centredLeft, false);
        }
        else
        {
            g.setColour (fd::creamDim());
            g.drawText ("off", juce::Rectangle<float> (barX + barW + 6.0f, barY - 3.0f, 64.0f, 16.0f), juce::Justification::centredLeft, false);
        }
    }
}

void PedalPage::paint (juce::Graphics& g)
{
    if (spec != nullptr)
    {
        paintDesigned (g);
        return;
    }

    const auto& info = blocks::info (block);

    // The side columns.
    paintSideText (g, juce::Rectangle<float> (0.0f, 6.0f, wide ? 285.0f : 330.0f, 300.0f), false);
    paintPicture (g, glass);
    paintSideText (g, glass.withHeight (0.0f), true);

    // The enclosure, its jacks and its etched title.
    static const char* art[blocks::Count] = { "pedal_comp", "pedal_boost", "pedal_drive", "", "", "", "pedal_delay", "pedal_reverb", "pedal_gate", "pedal_trem", "pedal_mod", "pedal_chorus", "pedal_flanger", "pedal_jade", "pedal_lemon", "pedal_gilt", "pedal_gnaw", "pedal_fuzz", "pedal_octave", "pedal_harmonizer", "pedal_contour", "pedal_wah", "pedal_sustain" };
    fd::drawArt (g, art[block], pedal);

    {
        // The title in blackletter, in a rounded outline box: white, or red on the yellow Drive pedal.
        const auto titleFont = fd::font (fd::Face::Fraktur, 32.0f);
        const juce::String title (info.shortName);
        const float tw = fd::textWidth (titleFont, title);
        const auto box = juce::Rectangle<float> (tw + 54.0f, 46.0f).withCentre ({ pedal.getCentreX(), pedal.getY() + 20.0f + 23.0f });
        const auto ink = block == blocks::Drive ? fd::enamelRed() : juce::Colours::white;
        g.setColour (ink);
        g.drawRoundedRectangle (box.reduced (1.5f), 12.0f, 3.0f);
        g.setFont (titleFont);
        g.drawText (title, box.withTrimmedBottom (4.0f), juce::Justification::centred, false);
    }

    fd::drawArt (g, "footswitch", foot->getBounds().toFloat().reduced (foot->isDown() ? 1.5f : 0.0f));

    // The lamp above the footswitch.
    const bool on = foot->getToggleState();
    const auto led = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ pedal.getCentreX(), pedal.getBottom() - 150.0f + 8.0f });
    g.setColour (juce::Colour (0xff0a0a0b));
    g.fillEllipse (led.expanded (3.0f));

    if (on)
    {
        juce::ColourGradient glow (fd::pedalLed().withAlpha (0.6f), led.getCentreX(), led.getCentreY(), fd::pedalLed().withAlpha (0.0f), led.getCentreX() + 30.0f, led.getCentreY(), true);
        g.setGradientFill (glow);
        g.fillEllipse (led.expanded (30.0f));
    }

    g.setGradientFill (on ? juce::ColourGradient (juce::Colour (0xffeaffff), led.getX() + 6.0f, led.getY() + 5.0f, juce::Colour (0xff0b7f86), led.getRight(), led.getBottom(), true)
                          : juce::ColourGradient (juce::Colour (0xff555555), led.getX() + 6.0f, led.getY() + 5.0f, juce::Colour (0xff222222), led.getRight(), led.getBottom(), true));
    g.fillEllipse (led);

    if (on)
    {
        g.setColour (fd::pedalLed().withAlpha (0.75f));
        g.fillEllipse (led.reduced (3.5f));
        g.setColour (juce::Colour (0xffeaffff).withAlpha (0.9f));
        g.fillEllipse (led.reduced (5.5f).translated (-1.0f, -1.0f));
    }

    if (block == blocks::Comp)
    {
        g.setColour (juce::Colours::white);
        g.setFont (fd::font (fd::Face::Bold, 12.5f, 0.1f));
        g.drawText ("ATTACK", attackLabel, juce::Justification::centred, false);
    }

    // The delay's echo-time window.
    if (block == blocks::Delay)
    {
        fd::drawGlass (g, echoGlass);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::SemiBold, 12.0f));
        g.drawText ("Echo time", juce::Rectangle<float> (echoGlass.getX() + 22.0f, echoGlass.getY() + 10.0f, 200.0f, 16.0f), juce::Justification::centredLeft, false);

        const auto big = fd::font (fd::Face::Bold, 34.0f);
        g.setFont (big);
        g.setColour (fd::gold().withAlpha (0.3f));
        g.drawText (lastReadout, juce::Rectangle<float> (echoGlass.getX() + 22.0f, echoGlass.getY() + 25.0f, 240.0f, 40.0f).expanded (1.0f), juce::Justification::centredLeft, false);
        g.setColour (fd::goldHi());
        g.drawText (lastReadout, juce::Rectangle<float> (echoGlass.getX() + 22.0f, echoGlass.getY() + 25.0f, 240.0f, 40.0f), juce::Justification::centredLeft, false);

        const auto parts = juce::StringArray::fromTokens (lastSide, "|", "");

        if (parts.size() == 2)
        {
            g.setColour (fd::goldHi());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText (parts[0], juce::Rectangle<float> (echoGlass.getRight() - 222.0f, echoGlass.getY() + 12.0f, 200.0f, 17.0f), juce::Justification::centredRight, false);
            g.setColour (fd::creamDim());
            g.drawText (parts[1], juce::Rectangle<float> (echoGlass.getRight() - 222.0f, echoGlass.getY() + 29.0f, 200.0f, 17.0f), juce::Justification::centredRight, false);
        }
    }
}

juce::Rectangle<float> PedalPage::modeSelector() const
{
    return juce::Rectangle<float> (140.0f, 40.0f).withCentre ({ pedal.getX() + spec->selX * pedalScale, pedal.getY() + (spec->selY + 4.0f) * pedalScale }).withWidth (140.0f * pedalScale).withHeight (46.0f * pedalScale);
}

void PedalPage::mouseDown (const juce::MouseEvent& e)
{
    if (spec != nullptr && block == blocks::Mod && spec->selX >= 0.0f && modeSelector().contains (e.position))
    {
        const int which = juce::jlimit (0, 2, (int) std::floor ((e.position.x - (pedal.getX() + spec->selX * pedalScale) + 75.0f * pedalScale) / (50.0f * pedalScale)));

        if (auto* mode = processor.apvts.getParameter ("mod.mode"))
        {
            mode->beginChangeGesture();
            mode->setValueNotifyingHost (mode->convertTo0to1 ((float) which));
            mode->endChangeGesture();
        }
    }
}

void PedalPage::paintDesigned (juce::Graphics& g)
{
    const float sc = pedalScale;
    const bool on = foot->getToggleState();
    const auto info = blocks::info (block);

    paintSideText (g, juce::Rectangle<float> (0.0f, 6.0f, wide ? 285.0f : 330.0f, 300.0f), false);
    paintPicture (g, glass);
    paintSideText (g, glass.withHeight (0.0f), true);

    // The pedal itself, as it stands on the board, only bigger: its cast shadow, its picture (dimmed when it is off), what is printed and lit on it.
    for (int i = 6; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.09f));
        g.fillRoundedRectangle (pedal.translated (5.0f * sc, 12.0f * sc).expanded ((float) i * 2.2f * sc), (14.0f + (float) i * 2.2f) * sc);
    }

    g.setOpacity (1.0f);
    fd::drawArt (g, on ? juce::String (spec->art) : juce::String (spec->art) + "_off", pedal);

    const juce::Colour ink (spec->nameInk);
    juce::String text (info.shortName);

    if (spec->caps)
        text = text.toUpperCase();

    const float hgt = juce::jmax (spec->nameSize * 1.5f, 22.0f);
    const auto nameBox = juce::Rectangle<float> (pedal.getX() + 10.0f * sc, pedal.getY() + (spec->nameY - hgt * 0.5f) * sc, (spec->w - 20.0f) * sc, hgt * sc).toNearestInt();
    g.setFont (fd::font (pedallook::faceFor (spec->font), spec->nameSize * sc, spec->nameSpacing));

    if (ink.getPerceivedBrightness() > 0.55f)
    {
        g.setColour (juce::Colours::black.withAlpha (on ? 0.28f : 0.15f));
        g.drawFittedText (text, nameBox.translated (0, juce::roundToInt (1.2f * sc)), juce::Justification::centred, 1, 0.7f);
    }

    g.setColour (ink.withAlpha (on ? 1.0f : 0.55f));
    g.drawFittedText (text, nameBox, juce::Justification::centred, 1, 0.7f);

    pedallook::paintLamp (g, { pedal.getX() + spec->lampX * sc, pedal.getY() + spec->lampY * sc }, spec->lampR * sc, juce::Colour (spec->led), on);

    if (spec->bandY >= 0.0f)
        pedallook::paintBand (g, spec, pedal.getX(), pedal.getY(), sc, ink.withAlpha (on ? 0.8f : 0.45f));

    pedallook::paintSub (g, spec, pedal.getX(), pedal.getY(), sc, ink.withAlpha (on ? 0.7f : 0.4f));

    const auto footSprite = [&] (const juce::Component& c, float footSize)
    {
        const int art = spec->footArt;
        const float object = (art == 1 ? (footSize + 8.0f) * 80.0f / 72.0f : art == 2 ? (footSize + 10.0f) * 80.0f / 67.0f : art == 3 ? (footSize + 12.0f) * 80.0f / 62.0f : footSize * 70.0f / 60.0f) * sc;
        const bool down = dynamic_cast<const juce::Button&> (c).isDown();
        if (! dynamic_cast<const juce::Button&> (c).isDown())
            pedallook::paintCapShadow (g, c.getBounds().toFloat().getCentre(), object * 0.30f);

        fd::drawArt (g, art == 1 ? "foot_hex" : art == 2 ? "foot_black" : art == 3 ? "foot_steel" : "footswitch",
                     juce::Rectangle<float> (object, object).withCentre (c.getBounds().toFloat().getCentre()).translated (0.0f, down ? 1.5f : 0.0f));
    };

    footSprite (*foot, spec->footSize);

    if (foot2 != nullptr)
    {
        footSprite (*foot2, spec->foot2Size);
        if (spec->footArt == 3)
        {
            pedallook::paintLamp (g, { pedal.getX() + (spec->foot2X + spec->lampX - spec->footX) * sc, pedal.getY() + spec->lampY * sc }, spec->lampR * sc, juce::Colour (spec->led2), foot2->getToggleState());
            g.setColour (ink.withAlpha (0.85f));
            g.setFont (fd::font (fd::Face::Bold, juce::jmax (8.0f, 12.0f * sc), 0.16f));
            const float ty = pedal.getY() + (spec->footY - 8.0f) * sc;
            g.drawText ("EFFECT", juce::Rectangle<float> (pedal.getX() + (spec->footX + 36.0f) * sc, ty, 96.0f * sc, 16.0f * sc), juce::Justification::centredLeft, false);
            g.drawText ("TEMPO", juce::Rectangle<float> (pedal.getX() + (spec->foot2X + 36.0f) * sc, ty, 96.0f * sc, 16.0f * sc), juce::Justification::centredLeft, false);
        }
        else
        {
            pedallook::paintLamp (g, { pedal.getX() + spec->foot2X * sc, pedal.getY() + spec->lampY * sc }, spec->lampR * sc, juce::Colour (spec->led2), foot2->getToggleState());
            g.setColour (ink.withAlpha (0.75f));
            g.setFont (fd::font (fd::Face::Bold, juce::jmax (8.0f, 9.5f * sc), 0.12f));
            g.drawText ("EFFECT", juce::Rectangle<float> (pedal.getX() + spec->footX * sc - 40.0f, pedal.getY() + (spec->lampY - 26.0f) * sc, 80.0f, 12.0f * sc), juce::Justification::centred, false);
            g.drawText ("TEMPO", juce::Rectangle<float> (pedal.getX() + spec->foot2X * sc - 40.0f, pedal.getY() + (spec->lampY - 26.0f) * sc, 80.0f, 12.0f * sc), juce::Justification::centred, false);
        }
    }

    if (spec->disp[2] > 0.0f)
    {
        // The delay's display: the time (or the tempo and note) as the page reads it out.
        const auto box = (juce::Rectangle<float> (spec->disp[0], spec->disp[1], spec->disp[2] - spec->disp[0], spec->disp[3] - spec->disp[1]) * sc).translated (pedal.getX(), pedal.getY());
        const juce::Colour lcd = on ? juce::Colour (0xff4ff0ff) : juce::Colour (0xff1b5a63);
        g.setColour (juce::Colour (0xff03181c));
        g.fillRoundedRectangle (box, 3.0f * sc);
        g.setColour (lcd.withAlpha (0.06f));

        for (float y = box.getY() + 2.0f; y < box.getBottom(); y += 3.0f)
            g.drawHorizontalLine ((int) y, box.getX() + 2.0f, box.getRight() - 2.0f);

        const bool sync = syncButton.getToggleState();
        const auto parts = juce::StringArray::fromTokens (lastSide, "|", "");
        g.setColour (lcd.withAlpha (0.8f));
        g.setFont (fd::font (fd::Face::Bold, 11.0f * sc, 0.14f));
        g.drawText (sync ? "TEMPO MODE" : "TIME", box.reduced (10.0f * sc, 6.0f * sc).withHeight (14.0f * sc), juce::Justification::centredLeft, false);
        g.drawText (sync && parts.size() == 2 ? parts[1] : juce::String(), box.reduced (10.0f * sc, 6.0f * sc).withHeight (14.0f * sc), juce::Justification::centredRight, false);
        g.setColour (lcd);
        g.setFont (fd::font (fd::Face::Bold, 38.0f * sc, 0.02f));
        g.drawText (lastReadout, box.withTrimmedTop (18.0f * sc).reduced (10.0f * sc, 0.0f), juce::Justification::centred, false);
    }

    if (spec->selX >= 0.0f && block == blocks::Mod)
    {
        int current = 0;

        if (auto* mode = processor.apvts.getParameter ("mod.mode"))
            current = juce::jlimit (0, 2, juce::roundToInt (mode->convertFrom0to1 (mode->getValue())));

        static const char* names[] = { "CHORUS", "FLANGER", "PHASER" };

        for (int i = 0; i < 3; ++i)
        {
            const juce::Point<float> at (pedal.getX() + spec->selX * sc + (float) (i - 1) * 50.0f * sc, pedal.getY() + spec->selY * sc - 3.0f * sc);
            pedallook::paintLamp (g, at, 5.0f * sc, juce::Colour (spec->led), i == current);
            g.setColour (ink.withAlpha (i == current ? 1.0f : 0.55f));
            g.setFont (fd::font (fd::Face::Bold, juce::jmax (6.5f, 6.5f * sc), 0.0f));
            const float cxLabel = at.x - (float) (i - 1) * 6.0f * sc;   // the outer names lean inward, inside the selector's frame
            g.drawText (names[i], juce::Rectangle<float> (42.0f * sc, 12.0f * sc).withCentre ({ cxLabel, at.y + 15.0f * sc }), juce::Justification::centred, false);
        }
    }

    if (block == blocks::Comp)
    {
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::Bold, 12.5f, 0.1f));
        g.drawText ("ATTACK", attackLabel, juce::Justification::centred, false);
    }

    if (block == blocks::Gate && gateNote.isNotEmpty())
    {
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawFittedText (gateNote, gateNoteArea.toNearestInt(), juce::Justification::topLeft, 4);
    }

    if (! extraKnobs.empty() || block == blocks::Trem || block == blocks::Delay || block == blocks::Comp || block == blocks::Reverb)
    {
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.2f));
        g.drawText ("MORE CONTROLS", juce::Rectangle<float> (glass.getX(), extraTop - 22.0f, glass.getWidth(), 16.0f), juce::Justification::centredLeft);
    }
}

void PedalPage::layoutDesigned()
{
    const float areaW = 440.0f, areaH = 574.0f;
    pedalScale = juce::jmin (1.75f, areaW / spec->w, areaH / spec->h);
    const float cx = wide ? 560.0f : 572.0f;
    pedal = juce::Rectangle<float> (spec->w * pedalScale, spec->h * pedalScale).withCentre ({ cx, 6.0f + areaH * 0.5f });
    glass = wide ? juce::Rectangle<float> (859.0f, 6.0f, 285.0f, 200.0f) : juce::Rectangle<float> (814.0f, 6.0f, 330.0f, 236.0f);
    echoGlass = {};

    const float sc = pedalScale;

    for (size_t i = 0; i < faceKnobs.size() && (int) i < spec->nKnobs; ++i)
    {
        const float d = spec->kd[i] * sc;
        auto* knob = knobs[(size_t) faceKnobs[i]].get();
        knob->setLabelScale (juce::jlimit (0.8f, 1.15f, sc / 1.1f));
        knob->setLabelDrop (spec->knobArt >= 4 ? 9.0f * sc : 0.0f);
        const float shrink = 1.0f;   // the enamel knobs' rings reach past their box, so leave their names room
        knob->setBox ({ pedal.getX() + spec->kx[i] * sc - d * 0.5f * shrink, pedal.getY() + spec->ky[i] * sc - d * 0.5f * shrink, d * shrink, d * shrink });

        if (block == blocks::Delay && i == 0 && tempoKnob != nullptr)
            tempoKnob->setBox ({ pedal.getX() + spec->kx[i] * sc - d * 0.5f, pedal.getY() + spec->ky[i] * sc - d * 0.5f, d, d });
    }

    const auto place = [&] (juce::Component& c, float x, float y, float size) { c.setBounds (juce::Rectangle<int> (juce::roundToInt (size * 1.3f * sc), juce::roundToInt (size * 1.3f * sc)).withCentre ({ juce::roundToInt (pedal.getX() + x * sc), juce::roundToInt (pedal.getY() + y * sc) })); };
    place (*foot, spec->footX, spec->footY, spec->footSize);

    if (foot2 != nullptr)
        place (*foot2, spec->foot2X, spec->foot2Y, spec->foot2Size);

    // Under the picture on the right: whatever the pedal's face has no room for.
    const float x0 = glass.getX(), w = glass.getWidth();
    extraTop = glass.getBottom() + 96.0f;
    float y = extraTop;

    if (! extraKnobs.empty())
    {
        float x = x0 + 10.0f;
        const float rowStep = 112.0f;

        for (int index : extraKnobs)
        {
            if (x + 76.0f > x0 + w + 4.0f)   // a full row: on to the next
            {
                x = x0 + 10.0f;
                y += rowStep;
            }

            knobs[(size_t) index]->setBox ({ x, y, 76.0f, 76.0f });
            x += 98.0f;
        }

        y += 140.0f;
    }

    const auto rowOf = [&] (std::initializer_list<juce::Component*> list, std::initializer_list<float> widths)
    {
        float x = x0;
        auto it = widths.begin();

        for (auto* c : list)
        {
            c->setBounds (juce::Rectangle<float> (x, y, *it, 34.0f).toNearestInt());
            x += *it + 8.0f;
            ++it;
        }

        y += 44.0f;
    };

    switch (block)
    {
        case blocks::Comp:
            attackLabel = { x0, y, w, 18.0f };
            y += 24.0f;
            rowOf ({ &attackSlow, &attackFast }, { 90.0f, 90.0f });
            break;
        case blocks::Gate:
            rowOf ({ &gateSetButton }, { 170.0f });
            gateNoteArea = { x0, y, w, 64.0f };
            break;
        case blocks::Chorus:
            rowOf ({ &delayModeBox }, { 170.0f });
            rowOf ({ &syncButton, &hostButton }, { 104.0f, 84.0f });
            rowOf ({ &divisionBox }, { 170.0f });
            break;
        case blocks::Trem:
        case blocks::Mod:
        case blocks::Flanger:
            rowOf ({ &syncButton, &hostButton }, { 104.0f, 84.0f });
            rowOf ({ &divisionBox }, { 170.0f });
            break;
        case blocks::Reverb:
            rowOf ({ &divisionBox }, { 170.0f });
            break;
        case blocks::Delay:
            rowOf ({ &delayModeBox, &syncButton, &hostButton }, { 124.0f, 76.0f, 64.0f });
            rowOf ({ &tapButton, &divisionBox }, { 70.0f, 150.0f });
            break;
        default:
            break;
    }
}

void PedalPage::resized()
{
    if (spec != nullptr)
    {
        layoutDesigned();
        return;
    }

    // Positions come from design/foundry/layout/<page>.json, in window coordinates; this page starts at (28, 218).
    const auto at = [] (float x, float y, float w, float h) { return juce::Rectangle<float> (x - 28.0f, y - 218.0f, w, h); };

    pedal = at (wide ? 340.0f : 400.0f, 220.0f, wide ? 520.0f : 400.0f, 578.0f);
    glass = wide ? at (887.0f, 224.0f, 285.0f, 200.0f) : at (842.0f, 224.0f, 330.0f, 236.0f);

    switch (block)
    {
        case blocks::Comp:   // Comp and Level on top, the attack switch beneath
            knobs[0]->setBox (at (446.0f, 276.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (622.0f, 276.0f, 132.0f, 132.0f));
            attackLabel = at (500.0f, 470.0f, 200.0f, 18.0f);
            attackSlow.setBounds (at (506.0f, 494.0f, 90.0f, 34.0f).toNearestInt());
            attackFast.setBounds (at (604.0f, 494.0f, 90.0f, 34.0f).toNearestInt());
            break;

        case blocks::Boost:   // Gain and Level on top, Bass and Treble beneath (knob order: gain, treble, level, bass)
            knobs[0]->setBox (at (446.0f, 276.0f, 132.0f, 132.0f));
            knobs[2]->setBox (at (622.0f, 276.0f, 132.0f, 132.0f));
            knobs[3]->setBox (at (446.0f, 484.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (622.0f, 484.0f, 132.0f, 132.0f));
            break;

        case blocks::Drive:   // Drive and Level on top, Tone beneath
            knobs[0]->setBox (at (446.0f, 276.0f, 132.0f, 132.0f));
            knobs[2]->setBox (at (622.0f, 276.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (540.0f, 458.0f, 120.0f, 120.0f));
            break;

        case blocks::Gate:   // Threshold and Release on top, Depth beneath
            knobs[0]->setBox (at (446.0f, 276.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (622.0f, 276.0f, 132.0f, 132.0f));
            knobs[2]->setBox (at (540.0f, 458.0f, 120.0f, 120.0f));
            break;

        case blocks::Trem:   // Rate and Depth on top, Shape beneath, the tempo controls under that
            knobs[0]->setBox (at (446.0f, 276.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (622.0f, 276.0f, 132.0f, 132.0f));
            knobs[2]->setBox (at (548.0f, 452.0f, 104.0f, 104.0f));
            syncButton.setBounds (at (438.0f, 610.0f, 84.0f, 34.0f).toNearestInt());
            hostButton.setBounds (at (530.0f, 610.0f, 66.0f, 34.0f).toNearestInt());
            divisionBox.setBounds (at (604.0f, 610.0f, 158.0f, 34.0f).toNearestInt());
            break;

        case blocks::Mod:   // Rate and Depth on top, Mix beneath, the mode under that
            knobs[0]->setBox (at (446.0f, 276.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (622.0f, 276.0f, 132.0f, 132.0f));
            knobs[2]->setBox (at (548.0f, 452.0f, 104.0f, 104.0f));
            divisionBox.setBounds (at (500.0f, 610.0f, 200.0f, 34.0f).toNearestInt());
            break;

        case blocks::Reverb:
            knobs[0]->setXL (true);
            knobs[0]->setBox (at (536.0f, 298.0f, 128.0f, 128.0f));
            knobs[1]->setBox (at (446.0f, 500.0f, 80.0f, 80.0f));
            knobs[2]->setBox (at (560.0f, 500.0f, 80.0f, 80.0f));
            knobs[3]->setBox (at (674.0f, 500.0f, 80.0f, 80.0f));
            break;

        case blocks::Delay:
        {
            echoGlass = at (380.0f, 282.0f, 440.0f, 70.0f);
            knobs[0]->setBox (at (378.0f, 372.0f, 132.0f, 132.0f));
            tempoKnob->setBox (at (378.0f, 372.0f, 132.0f, 132.0f));
            knobs[1]->setBox (at (524.0f, 382.0f, 96.0f, 96.0f));
            knobs[2]->setBox (at (622.0f, 382.0f, 96.0f, 96.0f));
            knobs[3]->setBox (at (720.0f, 382.0f, 96.0f, 96.0f));
            delayModeBox.setBounds (at (373.5f, 596.0f, 108.5f, 34.0f).toNearestInt());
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

    if (id == "gate.threshold")
        return [] (double v) { return juce::String (juce::roundToInt (-100.0 + 10.0 * v)) + " dB"; };

    if (id == "gate.release")
        return [] (double v) { const double ms = 30.0 * std::pow (40.0, v / 10.0);
                               return ms >= 995.0 ? juce::String (ms / 1000.0, 1) + " s" : juce::String (juce::roundToInt (ms)) + " ms"; };

    if (id == "gate.hold")
        return [] (double v) { return juce::String (juce::roundToInt (40.0 * std::pow (4.0, (v / 10.0 - 0.5) * 2.0))) + " ms"; };

    if (id == "gate.depth")
        return [] (double v) { return "-" + juce::String (juce::roundToInt (12.0 + 6.8 * v)) + " dB"; };

    if (id == "trem.rate")
        return [] (double v) { const double hz = 0.4 * std::pow (35.0, v / 10.0);
                               return juce::String (hz, hz < 10.0 ? 1 : 0) + " Hz"; };

    if (id == "trem.depth")
        return [] (double v) { return juce::String (juce::roundToInt (v * 10.0)) + "%"; };

    if (id == "trem.pan")
        return [] (double v) { return v < 0.05 ? juce::String ("Off") : juce::String (juce::roundToInt (v * 10.0)) + "%"; };

    if (id == "trem.shape")
        return [] (double v) { return v < 0.5 ? juce::String ("Sine") : v < 4.5 ? juce::String ("Sine-tri") : v < 5.5 ? juce::String ("Triangle")
                                    : v < 9.5 ? juce::String ("Tri-square") : juce::String ("Square"); };

    if (id == "mod.rate" || id == "chorus.rate" || id == "flanger.rate")
        return [] (double v) { const double hz = 0.1 * std::pow (80.0, v / 10.0);
                               return juce::String (hz, hz < 10.0 ? (hz < 1.0 ? 2 : 1) : 0) + " Hz"; };

    if (id == "mod.depth" || id == "mod.mix" || id == "chorus.depth" || id == "chorus.mix" || id == "flanger.depth" || id == "flanger.mix" || id == "mod.feedback" || id == "flanger.feedback")
        return [] (double v) { return juce::String (juce::roundToInt (v * 10.0)) + "%"; };

    if (id == "mod.width" || id == "chorus.width" || id == "flanger.width")
        return [] (double v) { return v < 0.05 ? juce::String ("mono") : juce::String (juce::roundToInt (v * 18.0)) + juce::String::fromUTF8 ("\xc2\xb0"); };

    if (id == "flanger.manual")
        return [] (double v) { return juce::String (0.5 + 0.3 * v, 1) + " ms"; };

    if (id == "fuzz.tone")
        return [] (double v) { const double hz = 450.0 * std::pow (20.0, v / 10.0);
                               return hz >= 1000.0 ? juce::String (hz / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; };

    if (id == "octave.tone")
        return [] (double v) { const double hz = 500.0 * std::pow (12.0, v / 10.0);
                               return hz >= 1000.0 ? juce::String (hz / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; };

    if (id == "octave.down" || id == "octave.up")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String (juce::roundToInt (v * 16.0)) + "%"; };

    if (id == "octave.dry")
        return [] (double v) { return juce::String (juce::roundToInt (v / 0.7 * 10.0)) + "%"; };

    if (id == "contour.level" || id.startsWith ("contour.b"))
        return [] (double v) { const double db = (v - 5.0) * 3.0; return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB"; };

    if (id == "wah.pedal")
        return [] (double v) { const double hz = (double) amp::fx::wahCentreHz ((float) (v / 10.0));
                               return hz >= 1000.0 ? juce::String (hz / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; };

    if (id == "wah.peak")
        return [] (double v) { return "Q " + juce::String ((double) amp::fx::wahQ ((float) (v / 10.0)), 1); };

    if (id == "wah.auto")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String (juce::roundToInt (v * 10.0)) + "%"; };

    if (id == "wah.level")
        return [] (double v) { const double db = (v - 5.0) * 2.4; return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB"; };

    if (id == "sustain.sustain")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String ((double) amp::fx::sustainRatio ((float) (v / 10.0)), 1) + ":1"; };

    if (id == "sustain.tone")
        return [] (double v) { return juce::String ((double) amp::fx::sustainToneHz ((float) (v / 10.0)) / 1000.0, 1) + " kHz"; };

    if (id == "sustain.bloom")
        return [] (double v) { return juce::String ((double) amp::fx::sustainReleaseSeconds ((float) (v / 10.0)), 2) + " s"; };

    if (id == "sustain.level")
        return [] (double v) { const double db = (v - 5.0) * 2.4; return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB"; };

    if (id == "sustain.swell")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String ((double) amp::fx::sustainSwellSeconds ((float) (v / 10.0)), 2) + " s"; };

    if (id == "harmonizer.key")
        return [] (double v) { return juce::String (amp::fx::pitch::keyNames[amp::fx::pitch::keyIndexOf ((float) (v / 10.0))]); };

    if (id == "harmonizer.scale")
        return [] (double v) { return juce::String (amp::fx::pitch::scales[amp::fx::pitch::scaleIndexOf ((float) (v / 10.0))].shortName); };

    if (id == "harmonizer.interval")
        return [] (double v) { return juce::String (amp::fx::pitch::intervalNames[amp::fx::pitch::intervalIndexOf ((float) (v / 10.0))]); };

    if (id == "harmonizer.harmony")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String (juce::roundToInt (v * 20.0)) + "%"; };

    if (id == "harmonizer.chords")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String (juce::roundToInt (v * 10.0)) + "%"; };

    if (id == "harmonizer.tone")
        return [] (double v) { const double hz = 1200.0 * std::pow (8.0, v / 10.0);
                               return juce::String (hz / 1000.0, 1) + " kHz"; };

    if (id == "reverb.decay")
        return [spread] (double v) { return juce::String (std::min (8.0, 0.9 * spread (v) * amp::roomTypeDecayScale (amp::displayRoomType.load())), 2) + " s"; };

    if (id == "reverb.size")
        return [spread] (double v) { return juce::String (juce::roundToInt (12.0 * spread (v))) + " ms"; };

    if (id == "reverb.tone")
        return [spread] (double v) { return juce::String (5.0 * spread (v), 1) + " kHz"; };

    if (id == "reverb.shdelay")
        return [] (double v) { return v < 0.05 ? juce::String ("none") : juce::String (juce::roundToInt (80.0 * v)) + " ms"; };

    if (id == "reverb.shswell")
        return [] (double v) { return juce::String (std::pow (4.0, (v - 5.0) / 5.0) * 0.4, 2) + " s"; };

    if (id == "reverb.shtone")
        return [] (double v) { return juce::String (2.5 * std::pow (2.0, (v - 5.0) / 5.0), 1) + " kHz"; };

    if (id == "reverb.shlow")
        return [] (double v) { return v < 0.05 ? juce::String ("none") : juce::String (juce::roundToInt (v * 20.0)) + "%"; };

    if (id == "reverb.predelay")
        return [] (double v) { return v < 0.05 ? juce::String ("none") : juce::String (juce::roundToInt (12.0 * v)) + " ms"; };

    if (id == "chorus.lowcut" || id == "mod.lowcut" || id == "flanger.lowcut")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String (juce::roundToInt (50.0 * std::pow (2.0, 0.35 * v))) + " Hz"; };

    if (id == "chorus.tone")
        return [] (double v) { return v >= 9.95 ? juce::String ("open") : juce::String (juce::roundToInt (1400.0 * std::pow (2.0, 0.38 * v))) + " Hz"; };

    if (id == "delay.lowcut")
        return [] (double v) { return juce::String (juce::roundToInt (60.0 * std::pow (10.0, v * 0.1))) + " Hz"; };

    if (id == "reverb.lowcut")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String (juce::roundToInt (50.0 * std::pow (2.0, 0.35 * v))) + " Hz"; };

    if (id == "reverb.shimmer")
        return [] (double v) { return v < 0.05 ? juce::String ("off") : juce::String (juce::roundToInt (v * 10.0)) + "%"; };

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
    const auto& info = blocks::info (blocks::Eq);

    for (size_t i = 0; i < faders.size(); ++i)
    {
        auto& fader = faders[i];
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setLookAndFeel (&faderLook);
        fader.setTitle (juce::String (info.knobs[i].label) + " Hz");
        addAndMakeVisible (fader);

        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, info.knobs[i].id, fader));
        fader.textFromValueFunction = eqDecibels;
        fader.setDoubleClickReturnValue (true, 5.0);
        fader.onValueChange = [this] { repaint(); };
    }

    level = std::make_unique<fd::Knob> (p.apvts, info.knobs[10].id, "Level", eqDecibels);
    level->setSkin (fd::Skin::Black);
    level->setShowText (false, false);   // the page prints Level and its value under the bezel
    addAndMakeVisible (*level);

    onButton.setClickingTogglesState (true);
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

    startTimerHz (30);
}

EqPage::~EqPage()
{
    stopTimer();

    for (auto& fader : faders)
        fader.setLookAndFeel (nullptr);
}

// Where band i sits, in this page's coordinates (the layout in design/foundry/layout/eq.json is in window coordinates).
juce::Rectangle<float> EqPage::slotBounds (size_t band) const
{
    return { unitX + 66.7f + 77.4f * (float) band - 23.0f, unitY + 234.0f, 70.0f, 200.0f };
}

void EqPage::timerCallback()
{
    float peaks[amp::fx::eqBands];
    processor.takeEqBandPeaks (peaks);

    // Rise at once, fall at about 40 dB a second, on a -60..0 dB scale.
    const float fall = 0.022f;

    for (size_t i = 0; i < bandLevel.size(); ++i)
    {
        const float position = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (peaks[i], -60.0f) + 60.0f) / 60.0f);
        const float next = juce::jmax (position, bandLevel[i] - fall);

        if (juce::roundToInt (next * 28.0f) != juce::roundToInt (bandLevel[i] * 28.0f))
            repaint (slotBounds (i).translated (35.0f, 0.0f).withWidth (16.0f).toNearestInt());

        bandLevel[i] = next;
    }
}

void EqPage::paint (juce::Graphics& g)
{
    // One solid unit: the display, ten fader slots and the level bezel, rendered like the amp.
    g.setOpacity (1.0f);
    fd::drawArt (g, "eq_rack", juce::Rectangle<float> (unitX, unitY, 1092.0f, 520.0f));

    static const double centres[10] = { 31.25, 62.5, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 };
    double gains[10];

    for (size_t i = 0; i < 10; ++i)
        gains[i] = (faders[i].getValue() - 5.0) * 2.4 * (onButton.getToggleState() ? 1.0 : 0.0);

    fd::drawCurveGlass (g, curveGlass, "Equaliser response", [&] (double f)
    {
        double sum = 0.0;

        for (size_t i = 0; i < 10; ++i)
            sum += gains[i] * std::exp (-std::pow (std::log (f / centres[i]), 2.0) / (2.0 * 0.5 * 0.5));

        return sum;
    }, 14.0, 3);

    for (size_t i = 0; i < 10; ++i)
    {
        const auto slot = slotBounds (i);
        const float trackX = slot.getX() + 19.0f, centreX = trackX + 4.0f;

        // Track and ticks.
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.fillRoundedRectangle (juce::Rectangle<float> (trackX, slot.getY() + 1.0f, 8.0f, slot.getHeight()), 5.0f);
        g.setColour (juce::Colour (0xff050607));
        g.fillRoundedRectangle (juce::Rectangle<float> (trackX, slot.getY(), 8.0f, slot.getHeight()), 5.0f);

        g.setColour (juce::Colours::white.withAlpha (0.08f));

        for (int t = 0; t <= 4; ++t)
            g.fillRect (trackX - 12.0f, slot.getY() + slot.getHeight() * (float) t / 4.0f, 32.0f, 1.0f);

        // The band's level: 28 segments of 6 px with 2 px between, filling from the bottom.
        const int lit = juce::roundToInt (bandLevel[i] * 24.0f);

        for (int n = 0; n < 24; ++n)
        {
            const auto seg = juce::Rectangle<float> (slot.getX() + 35.0f, slot.getBottom() - 6.0f - (float) n * 8.0f, 16.0f, 6.0f);
            const bool on = n < lit, hot = on && n >= 21;

            if (on)
            {
                g.setColour ((hot ? juce::Colour (0xffe8321c) : fd::goldHi()).withAlpha (0.25f));
                g.fillRoundedRectangle (seg.expanded (2.0f), 3.0f);
            }

            g.setColour (on ? (hot ? juce::Colour (0xffe8321c) : fd::goldHi()) : juce::Colour (0xff1c1912));
            g.fillRoundedRectangle (seg, 2.0f);
        }

        // The thumb.
        const float prop = (float) faders[i].valueToProportionOfLength (faders[i].getValue());
        const float cy = slot.getBottom() - prop * slot.getHeight();
        g.setOpacity (onButton.getToggleState() ? 1.0f : 0.45f);
        fd::drawArt (g, "fader_thumb", juce::Rectangle<float> (36.0f, 44.0f).withCentre ({ centreX, cy }));
        g.setOpacity (1.0f);

        // Frequency and gain.
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
        g.drawText (blocks::info (blocks::Eq).knobs[i].label, juce::Rectangle<float> (0.0f, slot.getBottom() + 24.0f, 60.0f, 16.0f).withCentre ({ centreX, slot.getBottom() + 32.0f }), juce::Justification::centred, false);
        fd::drawReadout (g, juce::Rectangle<float> (52.0f, 19.6f).withCentre ({ centreX, slot.getBottom() + 54.0f }), eqDecibels (faders[i].getValue()), 13.0f, fd::Skin::Black);
    }

    g.setColour (fd::cream());
    g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
    g.drawText ("Level", juce::Rectangle<float> (unitX + 868.0f, unitY + 424.0f, 70.0f, 20.0f), juce::Justification::centredRight, false);
    fd::drawReadout (g, juce::Rectangle<float> (64.0f, 21.0f).withPosition (unitX + 946.0f, unitY + 423.0f), eqDecibels (level->getValue()), 13.0f, fd::Skin::Black);
}

void EqPage::resized()
{
    curveGlass = { unitX + 44.0f, unitY + 38.0f, 1004.0f, 168.0f };

    for (size_t i = 0; i < faders.size(); ++i)
        faders[i].setBounds (slotBounds (i).toNearestInt());

    onButton.setBounds (juce::Rectangle<float> (unitX + 848.0f, unitY + 226.0f, 200.0f, 32.0f).toNearestInt());
    level->setBox (juce::Rectangle<float> (unitX + 904.0f, unitY + 308.0f, 88.0f, 88.0f));
    resetButton.setBounds (juce::Rectangle<float> (unitX + 848.0f, unitY + 464.0f, 200.0f, 28.0f).toNearestInt());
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
                                      .withTitle ("shred-meOff")
                                      .withMessage ("Couldn't read \"" + file.getFileName() + "\" as an impulse response.")
                                      .withButton ("OK", 0),
                                  [] (int) {});
}

// A window for clearing out the IR library after a bulk copy: pick any number of IRs (click, shift-click, Ctrl-click, Ctrl+A),
// hear one with a double-click or "Use as IR 1/2", and move the ones you don't want to the Recycle Bin. Only files in the
// app's IR folder are listed, so the originals on a NAS or stick are never touched.
class IrManager : public juce::Component,
                  private juce::ListBoxModel,
                  private juce::ChangeListener,
                  private juce::Timer
{
public:
    explicit IrManager (AmpProcessor& p)
        : processor (p)
    {
        list.setModel (this);
        list.setMultipleSelectionEnabled (true);
        list.setRowHeight (26);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff070605));
        list.setColour (juce::ListBox::outlineColourId, fd::gold().withAlpha (0.8f));
        list.setOutlineThickness (2);
        list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, fd::gold().withAlpha (0.8f));
        addAndMakeVisible (list);

        for (auto* b : { &use1, &use2, &trash })
            addAndMakeVisible (b);

        use1.onClick = [this] { useSelected (0); };
        use2.onClick = [this] { useSelected (1); };
        trash.onClick = [this] { trashSelected(); };
        use1.setTooltip ("Listen to the selected IR in slot 1");
        use2.setTooltip ("Listen to the selected IR in slot 2");
        trash.setTooltip ("Move the selected IRs to the " SHRED_BIN_NAME " (Delete key). Restore them from there if you change your mind.");

        message.setJustificationType (juce::Justification::centredLeft);
        message.setMinimumHorizontalScale (1.0f);
        message.setColour (juce::Label::textColourId, fd::cream());
        addAndMakeVisible (message);

        processor.irBroadcaster.addChangeListener (this);
        refresh();
        startTimer (2000);
        setSize (640, 520);
    }

    ~IrManager() override { processor.irBroadcaster.removeChangeListener (this); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff050404));
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        fd::drawQuietPanel (g, getLocalBounds().toFloat().reduced (14.0f));
        fd::drawHeading (g, { 38.0f, 32.0f, (float) getWidth() - 76.0f, 30.0f }, "IR library", "Pick several and recycle them", false);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (38, 34);
        r.removeFromTop (46);
        auto bar = r.removeFromBottom (34);
        r.removeFromBottom (6);
        message.setBounds (r.removeFromBottom (36));
        r.removeFromBottom (4);
        list.setBounds (r);
        trash.setBounds (bar.removeFromRight (180));
        bar.removeFromRight (10);
        use2.setBounds (bar.removeFromRight (110));
        bar.removeFromRight (6);
        use1.setBounds (bar.removeFromRight (110));
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { list.repaint(); }
    void timerCallback() override { refresh(); }

    int getNumRows() override { return files.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, files.size()))
            return;

        if (selected)
            g.fillAll (juce::Colour (0xff4a3a14));
        else if (row % 2 == 1)
            g.fillAll (juce::Colours::white.withAlpha (0.03f));

        const auto& file = files.getReference (row);
        juce::String tags;

        if (processor.savedIrFile (0) == file)  tags << "IR 1  ";
        if (processor.savedIrFile (1) == file)  tags << "IR 2  ";

        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::SemiBold, 14.0f));
        g.drawText (shortName (file), 10, 0, width - 160, height, juce::Justification::centredLeft, true);
        g.setColour (fd::goldHi());
        g.drawText (tags + juce::File::descriptionOfSizeInBytes (file.getSize()), width - 150, 0, 140, height, juce::Justification::centredRight, true);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        list.selectRow (row);
        useSelected (0);
    }

    void deleteKeyPressed (int) override { trashSelected(); }
    void returnKeyPressed (int) override { useSelected (0); }
    void selectedRowsChanged (int) override { updateButtons(); }

    void updateButtons()
    {
        const int n = list.getNumSelectedRows();
        use1.setEnabled (n == 1);
        use2.setEnabled (n == 1);
        trash.setEnabled (n > 0);
        trash.setButtonText (n > 1 ? SHRED_BIN_VERB " " + juce::String (n) + " IRs" : "Move to " SHRED_BIN_NAME);
    }

    void refresh()
    {
        auto folder = AmpProcessor::irFolder();
        juce::Array<juce::File> found;

        for (const auto& entry : juce::RangedDirectoryIterator (folder, false, AmpProcessor::irFilePatterns(), juce::File::findFiles))
            found.add (entry.getFile());

        struct ByName { static int compareElements (const juce::File& a, const juce::File& b)
                        { return a.getFileName().compareNatural (b.getFileName()); } } sorter;
        found.sort (sorter);

        if (found == files)
            return;

        juce::Array<juce::File> keep;
        const auto selected = list.getSelectedRows();

        for (int i = 0; i < selected.size(); ++i)
            if (juce::isPositiveAndBelow (selected[i], files.size()))
                keep.add (files[selected[i]]);

        files = found;
        list.updateContent();
        list.deselectAllRows();

        for (const auto& f : keep)
            if (const int i = files.indexOf (f); i >= 0)
                list.selectRow (i, false, false);

        list.repaint();
        updateButtons();
        setTitle();
    }

    void setTitle()
    {
        if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
            w->setName (juce::String (juce::CharPointer_UTF8 ("IR library \xe2\x80\x94 ")) + juce::String (files.size()) + " files");
    }

    void useSelected (int slot)
    {
        if (list.getNumSelectedRows() != 1)
            return;

        const auto file = files[list.getSelectedRow (0)];

        if (! processor.requestIrFile (file, slot))
            message.setText ("Couldn't read \"" + file.getFileName() + "\" as an impulse response.", juce::dontSendNotification);
        else
            message.setText ("IR " + juce::String (slot + 1) + ": " + shortName (file), juce::dontSendNotification);
    }

    void trashSelected()
    {
        const auto rows = list.getSelectedRows();

        if (rows.isEmpty())
            return;

        juce::Array<juce::File> doomed;

        for (int i = 0; i < rows.size(); ++i)
            doomed.add (files[rows[i]]);

        const int firstRow = rows[0];
        int moved = 0, presetHits = 0;
        bool resetSlot = false;
        juce::String problems;

        for (const auto& file : doomed)
        {
            const auto presets = processor.presetsUsingIr (file);
            resetSlot = resetSlot || processor.savedIrFile (0) == file || processor.savedIrFile (1) == file;
            juce::String problem;

            if (processor.deleteIrFile (file, problem))
            {
                ++moved;
                presetHits += presets.size();
            }
            else
                problems << "\n" << problem;
        }

        files.clear();   // force refresh() to rebuild the list
        refresh();
        list.deselectAllRows();

        if (files.size() > 0)
            list.selectRow (juce::jmin (firstRow, files.size() - 1));   // ready to go on with the next one

        juce::String text = "Moved " + juce::String (moved) + (moved == 1 ? " IR" : " IRs") + " to the " SHRED_BIN_NAME ".";

        if (resetSlot)
            text << " A cabinet slot that used one was reset.";

        if (presetHits > 0)
            text << " " << juce::String (presetHits) << " saved preset" << (presetHits == 1 ? "" : "s") << " pointed at them; those use the built-in cabinet now when loaded.";

        message.setText (text + problems, juce::dontSendNotification);
        updateButtons();
    }

    AmpProcessor& processor;
    juce::ListBox list;
    juce::Array<juce::File> files;
    juce::TextButton use1 { "Use as IR 1" }, use2 { "Use as IR 2" }, trash { "Move to " SHRED_BIN_NAME };
    juce::Label message;
};

// A window that remembers where the player left it and how big it was, between runs. The bounds are kept in a small file of their own
// (AmpSim/window_<name>.txt, never in a rig), and are only used again when they still land on a screen that is connected.
// Where the windows' remembered sizes are kept (SHRED_WINDOW_FOLDER moves it; the picture tool does, so it never touches the real ones).
static juce::File windowStateFolder()
{
    if (const auto over = juce::SystemStats::getEnvironmentVariable ("SHRED_WINDOW_FOLDER", {}); over.isNotEmpty())
        return juce::File (over);

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim");
}

class RememberedBounds : private juce::ComponentListener, private juce::Timer
{
public:
    RememberedBounds (juce::Component& w, const juce::String& name, int defaultWidth, int defaultHeight)
        : window (w), file (windowStateFolder().getChildFile ("window_" + name + ".txt"))
    {
        restore (defaultWidth, defaultHeight);
        window.addComponentListener (this);
    }

    ~RememberedBounds() override { window.removeComponentListener (this); stopTimer(); }

private:
    void restore (int defaultWidth, int defaultHeight)
    {
        const auto parts = juce::StringArray::fromTokens (file.loadFileAsString().trim(), " ", "");
        juce::Rectangle<int> r (0, 0, defaultWidth, defaultHeight);
        bool fromFile = false;

        if (parts.size() == 4)
        {
            r = { parts[0].getIntValue(), parts[1].getIntValue(), parts[2].getIntValue(), parts[3].getIntValue() };
            fromFile = r.getWidth() >= 200 && r.getHeight() >= 150;
        }

        if (auto* area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto user = area->userArea;
            r.setSize (juce::jmin (r.getWidth(), user.getWidth()), juce::jmin (r.getHeight(), user.getHeight()));

            // Still reachable: at least part of the title bar is on a connected screen.
            const auto grip = juce::Rectangle<int> (r.getX(), r.getY(), r.getWidth(), 40);
            bool onScreen = false;

            for (const auto& d : juce::Desktop::getInstance().getDisplays().displays)
                onScreen = onScreen || d.userArea.getIntersection (grip).getWidth() >= 120 && d.userArea.getIntersection (grip).getHeight() >= 20;

            if (fromFile && onScreen)
            {
                window.setBounds (r);
                return;
            }

            window.setSize (r.getWidth(), r.getHeight());

            if (auto* dw = dynamic_cast<juce::DocumentWindow*> (&window))
                dw->centreWithSize (r.getWidth(), r.getHeight());
        }
    }

    void componentMovedOrResized (juce::Component&, bool, bool) override { startTimer (500); }

    void timerCallback() override
    {
        stopTimer();

        if (! window.isVisible())
            return;

        const auto b = window.getBounds();
        file.getParentDirectory().createDirectory();
        file.replaceWithText (juce::String (b.getX()) + " " + juce::String (b.getY()) + " " + juce::String (b.getWidth()) + " " + juce::String (b.getHeight()));
    }

    juce::Component& window;
    juce::File file;
};

class IrManagerWindow : public juce::DocumentWindow
{
public:
    explicit IrManagerWindow (AmpProcessor& p)
        : juce::DocumentWindow ("IR library", juce::Colour (0xff0d0e11), juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new IrManager (p), true);
        setResizable (true, false);
        setResizeLimits (420, 320, 1400, 1200);
        remembered = std::make_unique<RememberedBounds> (*this, "ir_library", getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override { setVisible (false); }

private:
    std::unique_ptr<RememberedBounds> remembered;
};

// ---- the NAM library window's own pictures: small original drawings of an amp head, a combo and a pedal, and the sidebar's icons ----
float libTextWidth (const juce::Font& f, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (f, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}

juce::uint32 libHash (const juce::String& s)
{
    juce::uint32 h = 2166136261u;

    for (auto c : s)
        h = (h ^ (juce::uint32) c) * 16777619u;

    return h;
}

/** A capture's picture in a 60 x 40 box: an amp head (or a combo, for amp + cab) in a tolex colour taken from its name, a pedal, or a dimmed head when the type is not set. */
void drawCaptureArt (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& gear, const juce::String& seed)
{
    const auto h = libHash (seed);

    if (gear == "pedal")
    {
        static const juce::uint32 enamel[] = { 0xffb5121b, 0xff1d5fa8, 0xff2c8a4a, 0xffd8a21a, 0xff6a3a9a, 0xffc8c4b8, 0xff1c1a18, 0xffd2642a };
        const auto body = juce::Colour (enamel[h % 8]);
        const auto box = juce::Rectangle<float> (a.getCentreX() - 14.0f, a.getY() + 1.0f, 28.0f, a.getHeight() - 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (box.translated (1.0f, 1.5f), 3.5f);
        g.setColour (body);
        g.fillRoundedRectangle (box, 3.5f);
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.drawRoundedRectangle (box.reduced (0.5f), 3.5f, 1.0f);
        g.setColour (juce::Colour (0xff15110c));

        for (float dx : { -6.0f, 6.0f })
            g.fillEllipse (box.getCentreX() + dx - 2.6f, box.getY() + 5.0f, 5.2f, 5.2f);

        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.fillRect (box.getX() + 5.0f, box.getY() + 14.0f, box.getWidth() - 10.0f, 1.5f);
        g.setColour (fd::pedalLed());
        g.fillEllipse (box.getCentreX() - 1.6f, box.getY() + 17.0f, 3.2f, 3.2f);
        g.setColour (juce::Colour (0xffb9b3a6));
        g.fillEllipse (box.getCentreX() - 5.0f, box.getBottom() - 12.0f, 10.0f, 10.0f);
        g.setColour (juce::Colour (0xff4a463e));
        g.drawEllipse (box.getCentreX() - 5.0f, box.getBottom() - 12.0f, 10.0f, 10.0f, 1.0f);
        return;
    }

    if (gear == "cab")   // a speaker cabinet: cloth front with one, two or four speakers
    {
        static const juce::uint32 cloth[] = { 0xff2a2620, 0xff5b4b2e, 0xff1e2a36, 0xff3a2420 };
        const auto box = a.reduced (4.0f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (box.translated (1.0f, 1.2f), 2.5f);
        g.setColour (juce::Colour (0xff15110c));
        g.fillRoundedRectangle (box, 2.5f);
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawRoundedRectangle (box.reduced (0.5f), 2.5f, 1.0f);
        const auto front = box.reduced (3.0f);
        g.setColour (juce::Colour (cloth[h % 4]));
        g.fillRoundedRectangle (front, 1.5f);
        const int n = seed.contains ("4x") ? 4 : seed.contains ("2x") ? 2 : 1;
        const float d = n == 4 ? 11.0f : n == 2 ? 13.0f : 20.0f;
        g.setColour (juce::Colours::black.withAlpha (0.65f));

        for (int k = 0; k < n; ++k)
        {
            const float cx = n == 1 ? front.getCentreX() : n == 2 ? front.getX() + front.getWidth() * (k == 0 ? 0.28f : 0.72f)
                                                                  : front.getX() + front.getWidth() * (k % 2 == 0 ? 0.3f : 0.7f);
            const float cy = n == 4 ? front.getY() + front.getHeight() * (k < 2 ? 0.28f : 0.74f) : front.getCentreY();
            g.drawEllipse (cx - d * 0.5f, cy - d * 0.5f, d, d, 1.3f);
            g.fillEllipse (cx - 1.8f, cy - 1.8f, 3.6f, 3.6f);
        }

        return;
    }

    static const juce::uint32 tolex[] = { 0xff1c1a18, 0xffa98d58, 0xff5a3b22, 0xff7c2a24, 0xff22385a, 0xff233d2e };
    const bool known = gear.isNotEmpty();
    auto body = juce::Colour (tolex[h % 6]);

    if (! known)
        body = body.withSaturation (0.0f).brighter (0.2f);

    const bool combo = gear == "ampcab";
    const auto box = a.reduced (2.0f, 0.0f);
    const float top = box.getY() + 5.0f;

    // handle
    g.setColour (juce::Colour (0xff0e0c0a));
    g.drawRoundedRectangle (box.getCentreX() - 9.0f, box.getY() + 1.0f, 18.0f, 6.0f, 2.5f, 1.6f);

    // cabinet
    const auto cab = juce::Rectangle<float> (box.getX(), top, box.getWidth(), box.getBottom() - top);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (cab.translated (1.0f, 1.2f), 2.5f);
    g.setColour (body);
    g.fillRoundedRectangle (cab, 2.5f);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (cab.reduced (0.5f), 2.5f, 1.0f);

    // control plate with its knobs and a lamp
    const auto plate = juce::Rectangle<float> (cab.getX() + 3.0f, cab.getY() + 3.0f, cab.getWidth() - 6.0f, 10.0f);
    g.setColour (juce::Colour (0xffcfb56a));
    g.fillRoundedRectangle (plate, 1.5f);
    g.setColour (juce::Colour (0xff1a1510));

    for (int k = 0; k < 5; ++k)
        g.fillEllipse (plate.getX() + 7.0f + (float) k * (plate.getWidth() - 20.0f) / 4.0f, plate.getCentreY() - 2.0f, 4.0f, 4.0f);

    g.setColour (known ? fd::lampOn() : juce::Colour (0xff6a655a));
    g.fillEllipse (plate.getRight() - 6.0f, plate.getCentreY() - 1.7f, 3.4f, 3.4f);

    // grille: cloth with a speaker in it for a combo
    const auto grille = juce::Rectangle<float> (cab.getX() + 3.0f, plate.getBottom() + 3.0f, cab.getWidth() - 6.0f, cab.getBottom() - plate.getBottom() - 6.0f);
    g.setColour (juce::Colour (0xff15110c));
    g.fillRoundedRectangle (grille, 1.5f);
    g.setColour (juce::Colour (0xff6b5d3e).withAlpha (0.8f));

    if (combo)
    {
        const float d = juce::jmin (grille.getHeight() - 3.0f, 14.0f);
        g.drawEllipse (grille.getCentreX() - d * 0.5f, grille.getCentreY() - d * 0.5f, d, d, 1.2f);
        g.fillEllipse (grille.getCentreX() - 2.0f, grille.getCentreY() - 2.0f, 4.0f, 4.0f);
    }
    else
    {
        for (float x = grille.getX() + 3.0f; x < grille.getRight() - 1.0f; x += 3.0f)
            g.drawVerticalLine (juce::roundToInt (x), grille.getY() + 1.0f, grille.getBottom() - 1.0f);
    }
}

/** The sidebar's icons: 0 the whole library, 1 favourites, 2 amps, 3 pedals, 4 type not set, 5 cabinets. */
void drawLibIcon (juce::Graphics& g, int kind, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    const juce::PathStrokeType stroke (1.6f);

    if (kind == 0)          // a stack of cards
    {
        for (int i = 0; i < 3; ++i)
            g.drawRoundedRectangle (r.getX() + 2.0f, r.getY() + 3.0f + (float) i * 6.0f, r.getWidth() - 4.0f, 4.5f, 1.5f, 1.4f);
    }
    else if (kind == 1)     // a star
    {
        juce::Path s;
        s.addStar (r.getCentre(), 5, r.getWidth() * 0.2f, r.getWidth() * 0.5f);
        g.strokePath (s, stroke);
    }
    else if (kind == 2)     // an amp head
    {
        g.drawRoundedRectangle (r.getX() + 1.0f, r.getY() + 6.0f, r.getWidth() - 2.0f, r.getHeight() - 10.0f, 2.5f, 1.6f);
        g.drawRoundedRectangle (r.getCentreX() - 4.0f, r.getY() + 2.0f, 8.0f, 4.0f, 1.5f, 1.3f);

        for (int k = 0; k < 4; ++k)
            g.fillEllipse (r.getX() + 5.0f + (float) k * (r.getWidth() - 12.0f) / 3.0f, r.getY() + 10.0f, 2.6f, 2.6f);
    }
    else if (kind == 6)     // a list with a note: the presets
    {
        for (int i = 0; i < 3; ++i)
            g.drawLine (r.getX() + 2.0f, r.getY() + 5.0f + (float) i * 6.0f, r.getX() + (i == 2 ? 9.0f : 13.0f), r.getY() + 5.0f + (float) i * 6.0f, 1.6f);

        g.fillEllipse (r.getRight() - 9.0f, r.getBottom() - 9.0f, 5.5f, 4.5f);
        g.drawLine (r.getRight() - 4.0f, r.getBottom() - 7.0f, r.getRight() - 4.0f, r.getY() + 4.0f, 1.5f);
    }
    else if (kind == 5)     // a speaker cabinet
    {
        g.drawRoundedRectangle (r.getX() + 2.0f, r.getY() + 1.0f, r.getWidth() - 4.0f, r.getHeight() - 2.0f, 2.5f, 1.6f);
        g.drawEllipse (r.getCentreX() - 5.5f, r.getY() + 4.5f, 11.0f, 11.0f, 1.4f);
        g.fillEllipse (r.getCentreX() - 1.6f, r.getY() + 8.4f, 3.2f, 3.2f);
    }
    else if (kind == 3)     // a pedal
    {
        g.drawRoundedRectangle (r.getCentreX() - 7.0f, r.getY() + 1.0f, 14.0f, r.getHeight() - 2.0f, 2.5f, 1.6f);
        g.fillEllipse (r.getCentreX() - 1.8f, r.getY() + 5.0f, 3.6f, 3.6f);
        g.drawEllipse (r.getCentreX() - 3.5f, r.getBottom() - 9.0f, 7.0f, 7.0f, 1.4f);
    }
    else                    // a question mark in a circle
    {
        g.drawEllipse (r.reduced (2.0f), 1.5f);
        g.setFont (fd::font (fd::Face::Bold, 13.0f));
        g.drawText ("?", r.toNearestInt(), juce::Justification::centred, false);
    }
}

// ---- the Presets section of the library window: every whole-rig preset, yours and the ones that come with the app ----
/** The small pictures on a preset row's buttons: 0 star, 1 load, 2 rename, 3 duplicate, 4 up, 5 down, 6 delete. */
void drawPresetAction (juce::Graphics& g, int kind, juce::Rectangle<float> r, juce::Colour c, bool filled = false)
{
    g.setColour (c);
    const juce::PathStrokeType stroke (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const auto m = r.reduced (7.0f);

    if (kind == 0)
    {
        juce::Path s;
        s.addStar (r.getCentre(), 5, r.getWidth() * 0.17f, r.getWidth() * 0.42f);

        if (filled)
            g.fillPath (s);
        else
            g.strokePath (s, stroke);
    }
    else if (kind == 1)        // a triangle: play this sound
    {
        juce::Path t;
        t.addTriangle (m.getX() + 2.0f, m.getY(), m.getX() + 2.0f, m.getBottom(), m.getRight(), m.getCentreY());
        g.fillPath (t);
    }
    else if (kind == 2)        // a pencil
    {
        juce::Path p;
        p.startNewSubPath (m.getX() + 1.0f, m.getBottom() - 1.0f);
        p.lineTo (m.getX() + 1.0f, m.getBottom() - 4.5f);
        p.lineTo (m.getRight() - 3.5f, m.getY() + 1.0f);
        p.lineTo (m.getRight(), m.getY() + 4.5f);
        p.lineTo (m.getX() + 4.5f, m.getBottom() - 1.0f);
        p.closeSubPath();
        g.strokePath (p, stroke);
    }
    else if (kind == 3)        // two sheets
    {
        g.drawRoundedRectangle (m.getX(), m.getY() + 3.0f, m.getWidth() - 3.0f, m.getHeight() - 3.0f, 1.8f, 1.5f);
        g.drawRoundedRectangle (m.getX() + 3.0f, m.getY(), m.getWidth() - 3.0f, m.getHeight() - 3.0f, 1.8f, 1.5f);
    }
    else if (kind == 4 || kind == 5)   // an arrow up or down
    {
        const float dir = kind == 4 ? 1.0f : -1.0f;
        const float cx = m.getCentreX(), top = kind == 4 ? m.getY() : m.getBottom(), bottom = kind == 4 ? m.getBottom() : m.getY();
        juce::Path p;
        p.startNewSubPath (cx, bottom);
        p.lineTo (cx, top);
        p.startNewSubPath (cx - 4.0f, top + 4.0f * dir);
        p.lineTo (cx, top);
        p.lineTo (cx + 4.0f, top + 4.0f * dir);
        g.strokePath (p, stroke);
    }
    else                       // a bin
    {
        g.drawLine (m.getX(), m.getY() + 2.0f, m.getRight(), m.getY() + 2.0f, 1.6f);
        g.drawLine (m.getCentreX() - 2.5f, m.getY(), m.getCentreX() + 2.5f, m.getY(), 1.6f);
        juce::Path p;
        p.startNewSubPath (m.getX() + 1.5f, m.getY() + 4.0f);
        p.lineTo (m.getX() + 2.5f, m.getBottom());
        p.lineTo (m.getRight() - 2.5f, m.getBottom());
        p.lineTo (m.getRight() - 1.5f, m.getY() + 4.0f);
        g.strokePath (p, stroke);
    }
}

// A row of gain buttons (Clean, Edge, Crunch, Lead, High Gain) that can be combined: none lit means every gain level. Used by the library and by the Presets list.
class GainChips : public juce::Component
{
public:
    GainChips()
    {
        const auto groups = namlib::gainGroups();

        for (int i = 0; i < groups.size(); ++i)
        {
            auto* b = buttons.add (new juce::TextButton (groups[i]));
            b->setClickingTogglesState (true);
            b->setTooltip ("Show " + groups[i] + (groups[i] == "High Gain" ? " amps" : " amps") + ". Press several to see more than one; press none to see every gain level.");
            b->onClick = [this] { if (onChange) onChange(); };
            addAndMakeVisible (b);
        }
    }

    juce::StringArray selected() const
    {
        juce::StringArray s;

        for (auto* b : buttons)
            if (b->getToggleState())
                s.add (b->getButtonText());

        return s;
    }

    void setSelected (const juce::StringArray& names)
    {
        for (auto* b : buttons)
            b->setToggleState (names.contains (b->getButtonText()), juce::dontSendNotification);
    }

    void clear() { setSelected ({}); }
    juce::Button* button (const juce::String& name) const { for (auto* b : buttons) if (b->getButtonText() == name) return b; return nullptr; }

    /** Whether a thing with this gain name passes: anything does while no button is lit. */
    bool allows (const juce::String& gainName) const
    {
        const auto s = selected();
        return s.isEmpty() || s.contains (gainName);
    }

    std::function<void()> onChange;

    void resized() override
    {
        auto r = getLocalBounds();
        const int gap = 6, n = buttons.size();
        const int w = n > 0 ? (getWidth() - gap * (n - 1)) / n : 0;

        for (int i = 0; i < n; ++i)
        {
            buttons[i]->setBounds (i == n - 1 ? r : r.removeFromLeft (w));
            r.removeFromLeft (gap);
        }
    }

private:
    juce::OwnedArray<juce::TextButton> buttons;
};

class PresetManagerPanel : public juce::Component,
                           private juce::ListBoxModel,
                           private juce::ChangeListener,
                           private juce::Timer
{
public:
    enum Group { mine = 0, factoryGroup = 1, favourites = 2 };
    enum Action { aStar = 0, aLoad, aRename, aCopy, aUp, aDown, aDelete, numActions };

    PresetManagerPanel (AmpProcessor& p, std::function<const juce::Array<namlib::Entry>&()> entriesFn)
        : processor (p), entries (std::move (entriesFn))
    {
        list.setModel (this);
        list.setRowHeight (64);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff070605));
        list.setColour (juce::ListBox::outlineColourId, fd::gold().withAlpha (0.25f));
        list.setOutlineThickness (1);
        list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, fd::gold().withAlpha (0.8f));
        addAndMakeVisible (list);
        list.getViewport()->getViewedComponent()->addMouseListener (this, true);

        search.setTextToShowWhenEmpty ("Search presets, amps, profiles...", fd::cream().withAlpha (0.45f));
        search.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0d0b09));
        search.setColour (juce::TextEditor::textColourId, fd::cream());
        search.setColour (juce::TextEditor::outlineColourId, fd::gold().withAlpha (0.45f));
        search.setColour (juce::TextEditor::focusedOutlineColourId, fd::gold().withAlpha (0.9f));
        search.setFont (fd::font (fd::Face::Medium, 15.0f));
        search.setIndents (32, 10);
        search.onTextChange = [this] { rebuild(); };
        addAndMakeVisible (search);

        gainBox.onChange = [this] { rebuild(); };
        addAndMakeVisible (gainBox);

        saveButton.setTooltip ("Save the sound you have now as a preset (an existing name is replaced)");
        saveButton.onClick = [this] { askNameAndSave(); };
        importButton.setTooltip ("Add presets from files you were given (.ampsimpreset)");
        importButton.onClick = [this] { importPresets(); };
        addAndMakeVisible (saveButton);
        addAndMakeVisible (importButton);

        message.setJustificationType (juce::Justification::centredLeft);
        message.setColour (juce::Label::textColourId, fd::cream());
        message.setMinimumHorizontalScale (1.0f);
        message.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (message);

        emptyNote.setJustificationType (juce::Justification::centred);
        emptyNote.setColour (juce::Label::textColourId, fd::cream().withAlpha (0.6f));
        emptyNote.setInterceptsMouseClicks (false, false);
        addChildComponent (emptyNote);

        processor.presetBroadcaster.addChangeListener (this);
        rebuild();
        startTimer (500);
    }

    ~PresetManagerPanel() override { processor.presetBroadcaster.removeChangeListener (this); stopTimer(); }

    void setGroup (int g)
    {
        group = g;
        rebuild();
    }

    void refreshNow() { rebuild(); }

    /** For the checks. */
    int numShown() const { return rows.size(); }
    juce::String nameAt (int row) const { return juce::isPositiveAndBelow (row, rows.size()) ? rows[row].key : juce::String(); }
    void selectByKey (const juce::String& key) { for (int i = 0; i < rows.size(); ++i) if (rows[i].key == key) list.selectRow (i); }
    void doAction (const juce::String& key, int action) { for (int i = 0; i < rows.size(); ++i) if (rows[i].key == key) act (i, (Action) action); }
    void setSearchText (const juce::String& text) { search.setText (text, false); rebuild(); }
    void setGainFilter (int id)   // 1 = every gain level, 2 and up: that one (Clean, Edge, ...)
    {
        const auto groups = namlib::gainGroups();
        gainBox.setSelected (id > 1 && id - 2 < groups.size() ? juce::StringArray (groups[id - 2]) : juce::StringArray());
        rebuild();
    }
    void renameTo (const juce::String& key, const juce::String& to) { const auto r = processor.renameRigPreset (key, to); say (r.ok ? "Renamed to " + r.message + "." : r.message); rebuild (r.ok ? r.message : key); }
    juce::Point<int> actionCentre (int row, int action) const
    {
        const auto at = list.getRowPosition (row, true).getTopLeft();
        return list.getPosition() + at + actionRect (list.getVisibleRowWidth(), list.getRowHeight(), action).getCentre();
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        const auto b = search.getBounds().toFloat();
        const auto c = juce::Point<float> (b.getX() + 17.0f, b.getCentreY() - 1.0f);
        g.setColour (fd::creamDim());
        g.drawEllipse (c.x - 6.0f, c.y - 6.0f, 11.0f, 11.0f, 1.6f);
        g.drawLine (c.x + 2.5f, c.y + 2.5f, c.x + 7.0f, c.y + 7.0f, 1.8f);
    }

    void resized() override
    {
        auto c = getLocalBounds();
        auto top = c.removeFromTop (38);
        search.setBounds (top);
        c.removeFromTop (8);
        gainBox.setBounds (c.removeFromTop (30));
        c.removeFromTop (10);
        auto bar = c.removeFromBottom (36);
        c.removeFromBottom (6);
        message.setBounds (c.removeFromBottom (24));
        c.removeFromBottom (4);
        list.setBounds (c);
        emptyNote.setBounds (c.reduced (30, 0));
        saveButton.setBounds (bar.removeFromLeft (170));
        bar.removeFromLeft (8);
        importButton.setBounds (bar.removeFromLeft (130));
    }

private:
    struct Row
    {
        juce::String key;        // the file's name, or "factory:Name"
        juce::String name;
        bool factory = false, favourite = false;
        juce::String line2, gear, seed, gain;
    };

    static juce::Rectangle<int> actionRect (int width, int height, int action)
    {
        const int size = 32, gap = 2;
        const int x = width - 12 - (numActions - action) * (size + gap) + gap;
        return { x, height / 2 - size / 2, size, size };
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }

    void timerCallback() override
    {
        // the header's Save and the arrows change what is playing and what is in the folder: follow them
        juce::String signature = processor.currentRigPreset() + (processor.rigPresetEdited (processor.currentRigPreset()) ? "*" : "") + "|"
                                 + processor.listPresets (-1).joinIntoString ("\n") + "|" + processor.favouriteNames (-1).joinIntoString ("\n");

        if (signature != lastSignature)
            rebuild();
    }

    void say (const juce::String& text)
    {
        baseMessage = text;
        message.setText (text, juce::dontSendNotification);
    }

    void rebuild (const juce::String& keepKey = {})
    {
        auto keep = keepKey;

        if (keep.isEmpty() && list.getSelectedRow() >= 0 && list.getSelectedRow() < rows.size())
            keep = rows[list.getSelectedRow()].key;

        current = processor.currentRigPreset();
        edited = current.isNotEmpty() && processor.rigPresetEdited (current);
        lastSignature = current + (edited ? "*" : "") + "|" + processor.listPresets (-1).joinIntoString ("\n") + "|" + processor.favouriteNames (-1).joinIntoString ("\n");
        ownCount = processor.listPresets (-1).size();
        rows.clear();
        const auto words = juce::StringArray::fromTokens (search.getText().trim(), " ", "");
        const auto wantedGain = gainBox.selected();
        const auto marked = processor.favouriteNames (-1);
        const auto& library = entries();

        const auto add = [&] (const juce::String& key, const juce::String& name, bool factory)
        {
            Row r;
            r.key = key;
            r.name = name;
            r.factory = factory;
            r.favourite = marked.contains (key);

            if (group == favourites && ! r.favourite) return;
            if (group == mine && factory) return;
            if (group == factoryGroup && ! factory) return;

            const auto info = processor.rigPresetInfo (key);
            juce::String gain;

            if (info.nam)
            {
                juce::File file (info.namPath);

                if (! file.existsAsFile())
                    file = namlib::resolve (file);

                const namlib::Entry* found = nullptr;

                for (const auto& e : library)
                    if (e.file == file || e.file.getFullPathName() == info.namPath)
                        found = &e;

                if (found != nullptr)
                {
                    r.line2 = found->amp + juce::String (juce::CharPointer_UTF8 ("  \xe2\x80\x94  ")) + found->model;
                    r.gear = found->gear.isEmpty() ? juce::String ("ampcab") : found->gear;
                    r.seed = found->amp;
                    gain = found->gain;
                }
                else
                {
                    const auto where = juce::File (info.namPath);
                    r.line2 = where.getParentDirectory().getFileName() + juce::String (juce::CharPointer_UTF8 ("  \xe2\x80\x94  ")) + where.getFileNameWithoutExtension() + "  (not in the library)";
                    r.gear = "ampcab";
                    r.seed = where.getParentDirectory().getFileName();
                }
            }
            else
            {
                r.line2 = juce::String ("Built-in amp, channel ") + (info.channel == 0 ? "1 (clean)" : "2 (gain)");
                r.gear = "amp";
                r.seed = info.channel == 0 ? "built-in clean" : "built-in gain";
                gain = info.valid ? namlib::gainFromSetting ((double) info.gain / 10.0) : juce::String();
            }

            r.gain = gain;

            if (wantedGain.size() > 0 && ! wantedGain.contains (gain))
                return;

            const auto hay = name + " " + r.line2 + " " + (factory ? "factory" : "") + " " + gain;

            for (const auto& w : words)
                if (! hay.containsIgnoreCase (w))
                    return;

            rows.add (r);
        };

        if (group != factoryGroup)
            for (const auto& n : processor.listPresets (-1))
                add (n, n, false);

        if (group != mine)
            for (const auto& n : AmpProcessor::factoryPresetNames())
                add (AmpProcessor::factoryPrefix + n, n, true);

        filtered = words.size() > 0 || wantedGain.size() > 0;
        emptyNote.setText (group == mine && ownCount == 0 ? "You have not saved any presets yet.\n\nSet the sound up, then press Save current sound."
                           : group == favourites ? "No favorites yet. Press the star on a preset to keep it here."
                           : "Nothing matches. Clear the search or the gain filter.", juce::dontSendNotification);
        emptyNote.setVisible (rows.isEmpty());
        list.updateContent();
        list.deselectAllRows();

        for (int i = 0; i < rows.size(); ++i)
            if (rows[i].key == keep)
            {
                list.selectRow (i, false, false);
                list.scrollToEnsureRowIsOnscreen (i);
                break;
            }

        if (baseMessage.isEmpty())
            say (group == mine ? juce::String (ownCount) + (ownCount == 1 ? " preset of yours" : " presets of yours") + ". Double-click one to play it; the arrows in the header step through them in this order."
                 : group == factoryGroup ? "These come with the app. Copy one to make your own version of it."
                 : "Your starred presets. The header's arrows step through these when you have any.");

        list.repaint();
        repaint();
    }

    int getNumRows() override { return rows.size(); }

    bool enabledFor (int row, int action) const
    {
        const auto& r = rows[row];

        switch ((Action) action)
        {
            case aRename: case aDelete: return ! r.factory;
            case aUp:   return ! r.factory && ! filtered && group == mine && row > 0;
            case aDown: return ! r.factory && ! filtered && group == mine && row < rows.size() - 1;
            default:    return true;
        }
    }

    static const char* hintFor (int action, bool factory)
    {
        switch ((Action) action)
        {
            case aStar:   return "Star it: the header's arrows then step through your starred presets only";
            case aLoad:   return "Play this preset";
            case aRename: return factory ? "A factory preset cannot be renamed: copy it first" : "Rename this preset";
            case aCopy:   return factory ? "Copy it to your own presets, to change and save" : "Make a copy of this preset";
            case aUp:     return "Move up (the header's arrows follow this order)";
            case aDown:   return "Move down (the header's arrows follow this order)";
            case aDelete: return factory ? "A factory preset is part of the app and cannot be deleted" : "Delete this preset";
            default:      return "";
        }
    }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, rows.size()))
            return;

        const auto& r = rows.getReference (row);
        const bool playing = r.key == current && current.isNotEmpty();

        if (selected)
        {
            g.fillAll (juce::Colour (0xff201909));
            g.setColour (fd::gold());
            g.fillRect (0, 0, 3, height);
        }
        else if (row % 2 == 1)
            g.fillAll (juce::Colours::white.withAlpha (0.025f));

        if (playing)
        {
            g.setColour (fd::lampOn().withAlpha (0.10f));
            g.fillRect (0, 0, width, height);
            g.setColour (fd::lampOn());
            g.fillRect (0, 6, 3, height - 12);
        }

        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine (height - 1, 0.0f, (float) width);
        drawCaptureArt (g, { 16.0f, (float) height * 0.5f - 20.0f, 60.0f, 40.0f }, r.gear, r.seed);

        const int textX = 94, textRight = actionRect (width, height, aStar).getX() - 14;
        const auto titleFont = fd::font (fd::Face::Bold, 16.0f);
        g.setColour (fd::cream());
        g.setFont (titleFont);
        int chipX = textX;
        const int titleW = juce::jmin (textRight - textX - 10, (int) std::ceil (libTextWidth (titleFont, r.name)) + 4);
        g.drawText (r.name, textX, 10, juce::jmax (40, titleW), 22, juce::Justification::centredLeft, true);
        chipX = textX + juce::jmax (40, titleW) + 8;

        const auto chip = [&] (const juce::String& text, juce::Colour c)
        {
            const auto f = fd::font (fd::Face::SemiBold, 11.0f);
            const int w = (int) std::ceil (libTextWidth (f, text)) + 14;

            if (chipX + w > textRight)
                return;

            g.setColour (c.withAlpha (0.18f));
            g.fillRoundedRectangle ((float) chipX, 14.0f, (float) w, 16.0f, 8.0f);
            g.setColour (c);
            g.setFont (f);
            g.drawText (text, chipX, 14, w, 16, juce::Justification::centred, false);
            chipX += w + 6;
        };

        if (r.factory)
            chip ("Factory", fd::goldHi());

        if (playing)
            chip (edited ? "Playing, changed" : "Playing", fd::lampOn());

        if (r.gain.isNotEmpty())
            chip (r.gain, fd::creamDim());

        g.setColour (fd::goldHi().withAlpha (0.85f));
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawText (r.line2, textX, 34, juce::jmax (40, textRight - textX), 20, juce::Justification::centredLeft, true);

        for (int a = 0; a < numActions; ++a)
        {
            const auto box = actionRect (width, height, a).toFloat();
            const bool on = enabledFor (row, a);
            const bool hot = a == hoverAction && row == hoverRow && on;

            if (hot)
            {
                g.setColour (juce::Colours::white.withAlpha (0.09f));
                g.fillRoundedRectangle (box.reduced (1.0f), 6.0f);
            }

            const auto colour = a == aStar && r.favourite ? fd::gold()
                              : on ? (hot ? fd::cream() : fd::cream().withAlpha (0.75f))
                                   : fd::creamDim().withAlpha (0.25f);
            drawPresetAction (g, a, box, colour, a == aStar && r.favourite);
        }
    }

    int actionAt (int width, int height, juce::Point<int> p) const
    {
        for (int a = 0; a < numActions; ++a)
            if (actionRect (width, height, a).contains (p))
                return a;

        return -1;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto inList = e.getEventRelativeTo (&list).getPosition();
        const int row = list.getRowContainingPosition (inList.x, inList.y);
        int action = -1;

        if (row >= 0 && row < rows.size())
        {
            const auto top = list.getRowPosition (row, true).getTopLeft();
            action = actionAt (list.getVisibleRowWidth(), list.getRowHeight(), inList - top);
        }

        if (action != hoverAction || row != hoverRow)
        {
            hoverAction = action;
            hoverRow = row;
            list.repaint();
            message.setText (action >= 0 ? juce::String (hintFor (action, rows[row].factory)) : baseMessage, juce::dontSendNotification);
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoverAction != -1)
        {
            hoverAction = hoverRow = -1;
            list.repaint();
            message.setText (baseMessage, juce::dontSendNotification);
        }
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! juce::isPositiveAndBelow (row, rows.size()))
            return;

        const int a = actionAt (list.getVisibleRowWidth(), list.getRowHeight(), e.getPosition());

        if (a >= 0 && enabledFor (row, a))
            act (row, (Action) a);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override
    {
        if (juce::isPositiveAndBelow (row, rows.size()) && actionAt (list.getVisibleRowWidth(), list.getRowHeight(), e.getPosition()) < 0)
            act (row, aLoad);
    }

    void returnKeyPressed (int row) override { if (juce::isPositiveAndBelow (row, rows.size())) act (row, aLoad); }
    void deleteKeyPressed (int row) override { if (juce::isPositiveAndBelow (row, rows.size()) && enabledFor (row, aDelete)) act (row, aDelete); }

    void act (int row, Action a)
    {
        if (! juce::isPositiveAndBelow (row, rows.size()))
            return;

        const auto r = rows[row];

        switch (a)
        {
            case aStar:
                processor.setFavouritePreset (-1, r.key, ! r.favourite);
                rebuild (r.key);
                break;

            case aLoad:
            {
                const auto result = r.factory ? processor.loadFactoryPreset (r.name) : processor.loadPreset (-1, r.name);
                say (! result.ok ? result.message : result.message.isNotEmpty() ? result.message : "Playing " + r.name + ".");
                rebuild (r.key);
                break;
            }

            case aRename: askNewName (r); break;

            case aCopy:
            {
                const auto result = processor.duplicateRigPreset (r.key);
                say (result.ok ? "Made \"" + result.message + "\"." + (r.factory ? " It is in My presets." : juce::String()) : result.message);

                if (result.ok && r.factory)
                {
                    group = mine;   // the copy of a factory preset is one of yours: show it there
                    groupChanged();
                }

                rebuild (result.ok ? result.message : r.key);
                break;
            }

            case aUp: case aDown:
                processor.moveRigPreset (r.name, a == aUp ? -1 : 1);
                rebuild (r.key);
                break;

            case aDelete: confirmDelete (r); break;
            default: break;
        }
    }

    void askNewName (const Row& r)
    {
        auto* window = new juce::AlertWindow ("Rename preset", "New name for \"" + r.name + "\":", juce::MessageBoxIconType::NoIcon);
        window->addTextEditor ("name", r.name, {});
        window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PresetManagerPanel> safe (this);
        const auto key = r.key;
        window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window, key] (int result)
        {
            const auto name = window->getTextEditorContents ("name");

            if (result == 1 && safe != nullptr)
                safe->renameTo (key, name);
        }), true);
    }

    void confirmDelete (const Row& r)
    {
        juce::Component::SafePointer<PresetManagerPanel> safe (this);
        const auto name = r.name;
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
                                              safe->processor.deletePreset (-1, name);
                                              safe->say ("Deleted \"" + name + "\".");
                                              safe->rebuild();
                                          }
                                      });
    }

    void askNameAndSave()
    {
        const auto now = processor.currentRigPreset();
        auto* window = new juce::AlertWindow ("Save preset", "Name for the preset (an existing name is replaced):", juce::MessageBoxIconType::NoIcon);
        window->addTextEditor ("name", now.isNotEmpty() && ! now.startsWith (AmpProcessor::factoryPrefix) ? now : juce::String ("My preset"), {});
        window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PresetManagerPanel> safe (this);
        window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
        {
            const auto name = window->getTextEditorContents ("name");

            if (result == 1 && safe != nullptr)
                safe->saveAs (name);
        }), true);
    }

public:
    void saveAs (const juce::String& name)
    {
        const auto result = processor.savePreset (-1, name);
        say (result.ok ? "Saved \"" + juce::File::createLegalFileName (name.trim()) + "\"." : result.message);

        if (result.ok)
        {
            group = mine;
            groupChanged();
        }

        rebuild (result.ok ? juce::File::createLegalFileName (name.trim()) : juce::String());
    }

    std::function<void()> onGroupChanged;   // the panel moved to another group by itself (a copy of a factory preset lands in My presets)

private:
    void groupChanged() { if (onGroupChanged) onGroupChanged(); }

    void importPresets()
    {
        chooser = std::make_unique<juce::FileChooser> ("Add presets", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), "*.ampsimpreset");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc) { addFiles (fc.getResults()); });
    }

public:
    void addFiles (const juce::Array<juce::File>& files)
    {
        int added = 0, skipped = 0;
        const auto folder = AmpProcessor::presetFolder (-1);
        juce::String last;

        for (const auto& f : files)
        {
            auto xml = juce::XmlDocument::parse (f);

            if (xml == nullptr || xml->getTagName() != processor.apvts.state.getType().toString())
            {
                ++skipped;   // not a whole-rig preset (or not a preset at all)
                continue;
            }

            auto name = juce::File::createLegalFileName (f.getFileNameWithoutExtension());

            for (int n = 2; folder.getChildFile (name + ".ampsimpreset").existsAsFile(); ++n)
                name = juce::File::createLegalFileName (f.getFileNameWithoutExtension()) + " (" + juce::String (n) + ")";

            if (folder.createDirectory() && xml->writeTo (folder.getChildFile (name + ".ampsimpreset")))
            {
                ++added;
                last = name;
            }
            else
                ++skipped;
        }

        say ("Added " + juce::String (added) + (added == 1 ? " preset" : " presets") + (skipped > 0 ? ", " + juce::String (skipped) + " skipped (not a rig preset)" : juce::String()) + ".");

        if (added > 0)
        {
            group = mine;
            groupChanged();
        }

        rebuild (last);
    }

private:
    AmpProcessor& processor;
    std::function<const juce::Array<namlib::Entry>&()> entries;
    juce::ListBox list;
    juce::TextEditor search;
    GainChips gainBox;
    juce::TextButton saveButton { "Save current sound" }, importButton { "Import..." };
    juce::Label message, emptyNote;
    juce::Array<Row> rows;
    juce::String current, lastSignature, baseMessage;
    bool edited = false, filtered = false;
    int group = mine, ownCount = 0, hoverAction = -1, hoverRow = -1;
    std::unique_ptr<juce::FileChooser> chooser;
};

// The NAM library window: every profile in the app's NAM folder, with a sidebar (the whole library, favourites, amps, pedals, each with the
// folders inside it), search, a path to click back along, and one click to load into channel 1 or 2. Profiles loaded from anywhere on the PC
// and everything downloaded through Browse TONE3000 are in it.
class NamLibraryManager : public juce::Component,
                          public NamLibraryProbe,
                          public juce::FileDragAndDropTarget,
                          private juce::ListBoxModel,
                          private juce::ChangeListener,
                          private juce::Timer
{
public:
    std::function<void()> openRecommended;

    NamLibraryManager (AmpProcessor& p, std::function<void (int, const juce::File&)> loadInto, std::function<int()> channelInUse)
        : processor (p), load (std::move (loadInto)), inUse (std::move (channelInUse))
    {
        setLookAndFeel (&look);   // the app's own buttons and drop-downs
        list.setModel (this);
        list.setMultipleSelectionEnabled (true);
        list.setRowHeight (64);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff070605));
        list.setColour (juce::ListBox::outlineColourId, fd::gold().withAlpha (0.25f));
        list.setOutlineThickness (1);
        list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, fd::gold().withAlpha (0.8f));
        addAndMakeVisible (list);

        sideList.setModel (&sideModel);
        sideList.setRowHeight (36);
        sideList.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        sideList.setOutlineThickness (0);
        sideList.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, fd::gold().withAlpha (0.6f));
        addAndMakeVisible (sideList);

        search.setTextToShowWhenEmpty ("Search captures, amps, creators...", fd::cream().withAlpha (0.45f));
        search.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0d0b09));
        search.setColour (juce::TextEditor::textColourId, fd::cream());
        search.setColour (juce::TextEditor::outlineColourId, fd::gold().withAlpha (0.45f));
        search.setColour (juce::TextEditor::focusedOutlineColourId, fd::gold().withAlpha (0.9f));
        search.setFont (fd::font (fd::Face::Medium, 15.0f));
        search.setIndents (32, 10);   // room for the magnifying glass, and the text in the middle of the box
        search.onTextChange = [this] { rebuild(); };
        addAndMakeVisible (search);

        sortBox.addItemList (juce::StringArray { "Sort: by amp", "Sort: A to Z", "Sort: newest first", "Sort: by creator" }, 1);
        sortBox.setSelectedId (1, juce::dontSendNotification);
        sortBox.setTooltip ("How the list is ordered. By amp keeps the profiles of one amp together.");
        sortBox.onChange = [this] { rebuild(); };
        kindBox.addItemList (juce::StringArray { "All amps", "Amp + cab", "Amp only" }, 1);
        kindBox.setSelectedId (1, juce::dontSendNotification);
        kindBox.setTooltip ("Show only whole amp and cab captures, or only amps without a cabinet. The kind comes from TONE3000 or from the profile file; click a profile's tag to set it yourself.");
        kindBox.onChange = [this] { rebuild(); };
        gainChips.onChange = [this] { rebuild(); };
        addChildComponent (gainChips);
        creatorBox.setTooltip ("Show only the profiles from one creator");
        creatorBox.onChange = [this] { rebuild(); };
        emptyNote.setJustificationType (juce::Justification::centred);
        emptyNote.setColour (juce::Label::textColourId, fd::cream().withAlpha (0.6f));
        emptyNote.setInterceptsMouseClicks (false, false);
        counts.setJustificationType (juce::Justification::centredRight);
        counts.setColour (juce::Label::textColourId, fd::creamDim());
        counts.setFont (fd::font (fd::Face::Medium, 13.0f));
        counts.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (sortBox);
        addChildComponent (kindBox);
        addAndMakeVisible (creatorBox);
        addAndMakeVisible (counts);
        addChildComponent (emptyNote);

        for (auto* b : { &addFiles, &addFolder, &load1, &load2, &trash, &showFolder, &recommended })
            addAndMakeVisible (b);

        addChildComponent (builtinCab);
        builtinCab.onClick = [this]
        {
            if (cabSlot == 1)
                processor.clearSecondIr();
            else
                processor.requestBuiltinCab();

            message.setText (cabSlot == 1 ? "Cabinet 2 is empty." : "Cabinet 1 is the built-in cabinet.", juce::dontSendNotification);
            list.repaint();
        };

        recommended.onClick = [this] { if (openRecommended) openRecommended(); };
        recommended.setTooltip ("The packs worth having: see which you already have, and download the others one at a time");
        addFiles.onClick = [this] { chooseFiles(); };
        addFolder.onClick = [this] { chooseFolder(); };
        load1.onClick = [this] { loadSelected (0); };
        load2.onClick = [this] { loadSelected (1); };
        trash.onClick = [this] { trashSelected(); };
        showFolder.onClick = [this] { const auto folder = scope.section == 4 ? namlib::irRoot() : scope.section == 5 ? AmpProcessor::presetFolder (-1) : namlib::root(); folder.createDirectory(); folder.revealToUser(); };
        addFiles.setTooltip ("Copy .nam files from anywhere into the library (the originals stay where they are)");
        addFolder.setTooltip ("Copy every .nam file under a folder into the library, grouped by the folder they were in");
        trash.setTooltip ("Move the selected profiles to the " SHRED_BIN_NAME " (Delete key). Restore them from there if you change your mind.");
        showFolder.setTooltip ("Open the library folder: " + namlib::root().getFullPathName());

        message.setJustificationType (juce::Justification::centredLeft);
        message.setMinimumHorizontalScale (1.0f);
        message.setColour (juce::Label::textColourId, fd::cream());
        addAndMakeVisible (message);

        if (sideWidthFile().existsAsFile())
            sideWidth = juce::jlimit (200, 520, sideWidthFile().loadFileAsString().trim().getIntValue());

        presets = std::make_unique<PresetManagerPanel> (processor, [this]() -> const juce::Array<namlib::Entry>& { return all; });
        presets->onGroupChanged = [this] { scope = Scope { 5, false, {}, "mine" }; rebuildSide(); repaint(); };
        addChildComponent (*presets);

        processor.namLibraryBroadcaster.addChangeListener (this);
        processor.irBroadcaster.addChangeListener (this);
        refresh (true);
        startTimer (8000);
        setSize (1120, 700);
    }

    ~NamLibraryManager() override
    {
        processor.namLibraryBroadcaster.removeChangeListener (this);
        processor.irBroadcaster.removeChangeListener (this);
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff050404));
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

        // the sidebar and the panel beside it, and the grip between them
        fd::drawQuietPanel (g, sideArea.toFloat());
        fd::drawQuietPanel (g, contentArea.toFloat());
        g.setColour (fd::gold().withAlpha (draggingDivider ? 0.9f : 0.4f));

        for (int k = -1; k <= 1; ++k)
            g.fillEllipse ((float) dividerArea.getCentreX() - 1.5f, (float) dividerArea.getCentreY() + (float) k * 8.0f - 1.5f, 3.0f, 3.0f);

        // the title and what it is
        juce::String title = "Library", sub = "Every capture you have downloaded or loaded";

        if (scope.fav)                     { title = "Favorites"; sub = "The captures you have starred"; }
        else if (scope.section == 1)       { title = "Amps";      sub = "Amp captures for your rig"; }
        else if (scope.section == 2)       { title = "Pedals";    sub = "Pedal captures"; }
        else if (scope.section == 4)       { title = "Cabinets";  sub = "Speaker cabinet impulse responses"; }
        else if (scope.section == 3)       { title = "Type not set"; sub = "Click a tag to say what each one is"; }
        else if (scope.section == 5)       { title = "Presets";   sub = "Your saved sounds and the ones that come with the app"; }

        const auto head = contentArea.reduced (24, 18);
        g.setColour (fd::cream());
        const auto titleFont = fd::font (fd::Face::Bold, 28.0f);
        g.setFont (titleFont);
        g.drawText (title, head.getX(), head.getY(), 400, 38, juce::Justification::centredLeft, false);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 14.0f));
        const int titleW = juce::roundToInt (libTextWidth (titleFont, title)) + 16;
        g.drawText (sub, head.getX() + titleW, head.getY() + 6, juce::jmax (0, head.getWidth() - titleW), 30, juce::Justification::centredLeft, true);

        // the path: Library > Amps > folder, each part but the last clickable
        crumbRects.clear();
        if (! presetMode)
        {
            juce::Array<std::pair<juce::String, Scope>> parts;
            parts.add ({ "Library", Scope {} });

            if (scope.section != 0)
                parts.add ({ sectionName (scope.section), Scope { scope.section, false, {} } });

            if (scope.fav)
                parts.add ({ "Favorites", Scope { scope.section, true, {} } });

            if (scope.gain.isNotEmpty())
                parts.add ({ scope.gain, scope });

            if (scope.amp.isNotEmpty())
                parts.add ({ scope.amp, scope });

            const auto f = fd::font (fd::Face::Medium, 15.0f);
            float x = (float) crumbArea.getX();
            const float cy = (float) crumbArea.getCentreY();

            for (int i = 0; i < parts.size(); ++i)
            {
                const bool last = i == parts.size() - 1;
                const float w = libTextWidth (f, parts[i].first);
                const auto box = juce::Rectangle<int> (juce::roundToInt (x), crumbArea.getY(), juce::roundToInt (w) + 2, crumbArea.getHeight());
                g.setColour (last ? fd::cream() : fd::goldHi().withAlpha (0.85f));
                g.setFont (f);
                g.drawText (parts[i].first, box, juce::Justification::centredLeft, false);

                if (! last)
                    crumbRects.add ({ box, parts[i].second });

                x += w + 10.0f;

                if (! last || parts.size() == 1 || scope.amp.isNotEmpty())
                {
                    juce::Path chevron;
                    chevron.startNewSubPath (x, cy - 4.5f);
                    chevron.lineTo (x + 4.5f, cy);
                    chevron.lineTo (x, cy + 4.5f);
                    g.setColour (fd::creamDim().withAlpha (0.8f));
                    g.strokePath (chevron, juce::PathStrokeType (1.4f));
                    x += 16.0f;
                }
            }
        }

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 14.0f));

        if (! presetMode)
            g.drawText ("Results: " + juce::String (shownCount), resultsArea, juce::Justification::centredLeft, false);

        // What is known about the profile that is selected, under the list.
        if (! presetMode && ! detailArea.isEmpty())
        {
            const auto box = detailArea.toFloat();
            g.setColour (juce::Colour (0xff0d0b09));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (fd::gold().withAlpha (0.3f));
            g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
            const auto inner = detailArea.reduced (12, 6);
            const auto sel = selectedEntries();

            if (sel.size() == 1)
            {
                const auto& e = sel[0];
                g.setColour (fd::cream());
                g.setFont (fd::font (fd::Face::Bold, 15.0f));
                g.drawText (e.model, inner.getX(), inner.getY(), inner.getWidth(), 20, juce::Justification::centredLeft, true);
                g.setColour (fd::goldHi().withAlpha (0.9f));
                g.setFont (fd::font (fd::Face::Medium, 12.0f));
                juce::StringArray bits;
                bits.add (e.amp);
                bits.add (e.gear.isEmpty() ? juce::String ("type not set") : namlib::gearLabel (e.gear));
                if (e.creator.isNotEmpty()) bits.add ("by " + e.creator);

                if (e.gear == "amp" || e.gear == "ampcab")
                {
                    const auto how = e.gainHow == "you" ? "set by you" : e.gainHow == "name" ? "from its name" : e.gainHow == "pack" ? "from its pack's title"
                                   : e.gainHow == "folder" ? "from the folder it was copied from" : e.gainHow == "type" ? "from its tone type" : e.gainHow == "gain" ? "estimated from its gain setting" : "nothing says";
                    bits.add ("gain folder " + (e.gain.isEmpty() ? juce::String ("Not sorted") : e.gain) + " (" + how + ")");
                }

                bits.add (sizeText (e.file));
                bits.add ("added " + e.file.getLastModificationTime().formatted ("%d %b %Y"));
                g.drawText (bits.joinIntoString (juce::String::fromUTF8 ("   \xc2\xb7   ")), inner.getX(), inner.getY() + 21, inner.getWidth(), 16, juce::Justification::centredLeft, true);
                g.setColour (fd::cream().withAlpha (0.65f));
                g.drawFittedText (tone3000::licenceText (e.licence) + (e.source.isNotEmpty() ? juce::String::fromUTF8 ("   \xc2\xb7   ") + e.source : juce::String()),
                                  inner.getX(), inner.getY() + 39, inner.getWidth(), 28, juce::Justification::topLeft, 2, 1.0f);
            }
            else
            {
                g.setColour (fd::cream().withAlpha (0.55f));
                g.setFont (fd::font (fd::Face::Medium, 13.0f));
                g.drawText (sel.isEmpty() ? (scope.section == 4 ? (cabSlot == 1 ? "Click a cabinet to see its details. Double-click it to load it into Cab 2; use Load into Cab 1 for the first slot." : "Click a cabinet to see its details. Double-click it to load it into Cab 1; use Load into Cab 2 for the second slot.")
                                                                 : "Click a profile to see its details. Double-click it to load it into the channel in use.")
                                          : juce::String (sel.size()) + " profiles selected",
                            inner, juce::Justification::centredLeft, true);
            }
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        // the magnifying glass in the search box
        const auto b = search.getBounds().toFloat();
        const auto c = juce::Point<float> (b.getX() + 17.0f, b.getCentreY() - 1.0f);
        g.setColour (fd::creamDim());
        g.drawEllipse (c.x - 6.0f, c.y - 6.0f, 11.0f, 11.0f, 1.6f);
        g.drawLine (c.x + 2.5f, c.y + 2.5f, c.x + 7.0f, c.y + 7.0f, 1.8f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        sideWidth = juce::jlimit (200, juce::jmax (200, getWidth() - 28 - 12 - 520), sideWidth);
        sideArea = r.removeFromLeft (sideWidth);
        dividerArea = r.removeFromLeft (12);
        contentArea = r;

        // sidebar: the list, and the three buttons that put captures in
        auto s = sideArea.reduced (8, 10);
        auto buttons = s.removeFromBottom (130);
        s.removeFromBottom (6);
        sideList.setBounds (s);
        addFiles.setBounds (buttons.removeFromTop (28));
        buttons.removeFromTop (6);
        addFolder.setBounds (buttons.removeFromTop (28));
        buttons.removeFromTop (6);
        showFolder.setBounds (buttons.removeFromTop (28));
        buttons.removeFromTop (6);
        recommended.setBounds (buttons.removeFromTop (28));

        auto c = contentArea.reduced (24, 18);
        presets->setBounds (c.withTrimmedTop (46));
        c.removeFromTop (46);
        auto top = c.removeFromTop (38);
        sortBox.setBounds (top.removeFromRight (142));
        top.removeFromRight (8);
        creatorBox.setBounds (top.removeFromRight (150));
        top.removeFromRight (8);

        if (kindBox.isVisible())
        {
            kindBox.setBounds (top.removeFromRight (130));
            top.removeFromRight (8);
        }

        search.setBounds (top);
        c.removeFromTop (8);
        gainRow = c.removeFromTop (gainChips.isVisible() ? 30 : 0);
        gainChips.setBounds (gainRow);
        c.removeFromTop (gainChips.isVisible() ? 8 : 2);
        crumbArea = c.removeFromTop (28);
        auto res = c.removeFromTop (26);
        resultsArea = res.removeFromLeft (160);
        counts.setBounds (res);
        c.removeFromTop (4);

        auto bar = c.removeFromBottom (34);
        c.removeFromBottom (6);
        message.setBounds (c.removeFromBottom (24));
        c.removeFromBottom (4);
        detailArea = c.removeFromBottom (74);
        c.removeFromBottom (6);
        list.setBounds (c);
        emptyNote.setBounds (c.reduced (30, 0));
        trash.setBounds (bar.removeFromRight (150));
        bar.removeFromRight (8);
        load1.setBounds (bar.removeFromLeft (130));
        bar.removeFromLeft (6);
        load2.setBounds (bar.removeFromLeft (130));
        bar.removeFromLeft (6);
        builtinCab.setBounds (bar.removeFromLeft (150));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (dividerArea.expanded (4, 0).contains (e.getPosition()))
        {
            draggingDivider = true;
            dragStartWidth = sideWidth;
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggingDivider)
        {
            sideWidth = dragStartWidth + e.getDistanceFromDragStartX();
            resized();
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (draggingDivider)
        {
            draggingDivider = false;
            sideWidthFile().replaceWithText (juce::String (sideWidth));
            return;
        }

        for (const auto& c : crumbRects)
            if (c.first.contains (e.getPosition()))
            {
                goTo (c.second);
                return;
            }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        bool over = false;

        for (const auto& c : crumbRects)
            over = over || c.first.contains (e.getPosition());

        setMouseCursor (dividerArea.expanded (4, 0).contains (e.getPosition()) ? juce::MouseCursor::LeftRightResizeCursor
                                                                                : over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    // Things dropped on the window are added to the library.
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (const auto& f : files)
            if (f.endsWithIgnoreCase (".nam") || juce::File (f).isDirectory())
                return true;

        return false;
    }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        juce::Array<juce::File> list_;

        for (const auto& f : files)
            list_.add (juce::File (f));

        addAll (list_);
    }

    /** For the checks: the rows as shown, and a way to drive the buttons. */
    int numProfilesShown() const override { return rows.size(); }
    int numGroupsShown() const override { juce::StringArray amps; for (const auto& r : rows) amps.addIfNotAlreadyThere (r.entry.amp); return amps.size(); }
    void setSearch (const juce::String& text) override { search.setText (text, false); rebuild(); }
    void setFavoritesOnly (bool on) override { scope = on ? Scope { 0, true, {} } : Scope {}; rebuild(); }
    void selectProfile (const juce::String& model) override { for (int i = 0; i < rows.size(); ++i) if (rows[i].entry.model == model) list.selectRow (i); }
    void toggleFavoriteOfSelected() override { for (int i = 0; i < rows.size(); ++i) if (list.isRowSelected (i)) toggleFavorite (i); }
    void loadSelectedInto (int channel) override { loadSelected (channel); }
    void trashSelectedProfiles() override { trashSelected(); }
    void addAll (const juce::Array<juce::File>& files) override
    {
        int added = 0, already = 0, failed = 0;
        juce::String problems;

        for (const auto& f : files)
        {
            if (f.isDirectory())
            {
                int dup = 0;
                added += namlib::importFolder (f, dup);
                already += dup;
            }
            else
            {
                juce::File out;
                juce::String problem;
                const bool existed = juce::File (namlib::root()).getChildFile (tone3000::safeFileName (namlib::ampNameFor (f))).getChildFile (f.getFileName()).existsAsFile();

                if (namlib::importFile (f, out, problem))
                    (existed ? already : added) += 1;
                else
                {
                    ++failed;
                    problems << "\n" << problem;
                }
            }
        }

        refresh (true);
        message.setText ("Added " + juce::String (added) + (added == 1 ? " profile" : " profiles")
                             + (already > 0 ? " (" + juce::String (already) + " already there)" : juce::String())
                             + (failed > 0 ? ", " + juce::String (failed) + " skipped" : juce::String()) + "." + problems, juce::dontSendNotification);
    }

    /** For the pictures and checks: which part of the library is showing (0 all, 1 amps, 2 pedals, 3 type not set), and which folder. */
    int sidebarWidth() const override { return sideArea.getWidth(); }
    int numSidebarRows() const override { return side.size(); }
    juce::Point<int> sidebarRowCentre (const juce::String& label) const override
    {
        for (int i = 0; i < side.size(); ++i)
            if (side[i].label == label)
                return sideList.getPosition() + sideList.getRowPosition (i, true).getCentre();

        return { -1, -1 };
    }
    juce::Point<int> dividerCentre() const override { return dividerArea.getCentre(); }
    void clickSidebar (const juce::String& label) override { for (int i = 0; i < side.size(); ++i) if (side[i].label == label) { clickSide (i); return; } }
    void showSection (int section, const juce::String& folder) override { scope = Scope { section, false, folder }; rebuild(); }
    void presetsShow (int group) override { goTo (Scope { 5, false, {}, group == 1 ? "factory" : group == 2 ? "fav" : "mine" }); }
    int presetsShown() const override { return presets->numShown(); }
    juce::String presetKeyAt (int row) const override { return presets->nameAt (row); }
    void presetsDo (const juce::String& key, int action) override { presets->doAction (key, action); }
    void presetsRename (const juce::String& key, const juce::String& to) override { presets->renameTo (key, to); }
    void presetsSearch (const juce::String& text, int gainId) override { presets->setSearchText (text); presets->setGainFilter (gainId); }

private:
    // What part of the library is showing: everything, the favourites, one type (amps, pedals, type not set) and, inside it, favourites or one folder.
    struct Scope
    {
        int section = 0;          // 0 any, 1 amps (amp and amp + cab), 2 pedals, 3 type not set
        bool fav = false;
        juce::String amp;         // a folder (the amp the profiles were captured from); empty for all of them
        juce::String gain;        // a gain folder of the amps ("Clean" ... "High Gain", or "Not sorted"); empty for all of them
        bool operator== (const Scope& o) const { return section == o.section && fav == o.fav && amp == o.amp && gain == o.gain; }
    };

    struct Row { namlib::Entry entry; juce::String meta; };
    struct Side { int kind = 0; int icon = 0; juce::String label; int count = 0; Scope scope; };   // kind: 0 library item, 1 section, 2 item inside a section

    struct SideModel : public juce::ListBoxModel
    {
        explicit SideModel (NamLibraryManager& o) : owner (o) {}
        int getNumRows() override { return owner.side.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override { owner.paintSide (row, g, w, h); }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override { owner.clickSide (row); }
        juce::String getTooltipForRow (int row) override { return juce::isPositiveAndBelow (row, owner.side.size()) ? owner.side[row].label : juce::String(); }
        NamLibraryManager& owner;
    };

    static juce::String sectionName (int s) { return s == 1 ? "Amps" : s == 2 ? "Pedals" : s == 4 ? "Cabinets" : "Type not set"; }
    static int sectionOf (const namlib::Entry& e) { return e.gear == "amp" || e.gear == "ampcab" ? 1 : e.gear == "pedal" ? 2 : e.gear == "cab" ? 4 : 3; }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh (true); }
    void timerCallback() override { refresh (false); }

    void goTo (const Scope& s)
    {
        if (s.section != scope.section)
        {
            kindBox.setSelectedId (1, juce::dontSendNotification);
            sideFolded[s.section] = false;
        }

        scope = s;

        if (s.section == 5 && s.gain.isEmpty())
            scope.gain = "mine";

        if (s.amp.isNotEmpty())
            ampNamesOpen = true;

        rebuild();
    }

    bool inScope (const namlib::Entry& e) const
    {
        if (scope.section != 0 && sectionOf (e) != scope.section) return false;
        if (scope.fav && ! e.favorite) return false;
        if (scope.amp.isNotEmpty() && e.amp != scope.amp) return false;
        if (scope.gain.isNotEmpty() && (e.gain.isEmpty() ? juce::String ("Not sorted") : e.gain) != scope.gain) return false;
        return true;
    }

    void refresh (bool force)
    {
        auto found = namlib::scan();
        const auto cabFavourites = processor.favouriteNames (-2);   // a cabinet's star is the cab page's favourite, so both places agree

        for (auto& e : found)
            if (e.gear == "cab")
                e.favorite = cabFavourites.contains (e.file.getFullPathName());

        if (! force && found.size() == all.size())
        {
            bool same = true;

            for (int i = 0; i < found.size() && same; ++i)
                same = found[i].file == all[i].file && found[i].favorite == all[i].favorite;

            if (same)
                return;
        }

        all = found;
        refillCreators();
        rebuild();
    }

    static juce::String sizeText (const juce::File& f)
    {
        const double mb = (double) f.getSize() / (1024.0 * 1024.0);
        return mb >= 1.0 ? juce::String (mb, 1) + " MB" : juce::String (juce::roundToInt ((double) f.getSize() / 1024.0)) + " KB";
    }

    void refillCreators()
    {
        const auto before = creatorBox.getSelectedId() > 1 ? creatorBox.getText() : juce::String();
        juce::StringArray creators;

        for (const auto& e : all)
            if (e.creator.isNotEmpty())
                creators.addIfNotAlreadyThere (e.creator);

        creators.sort (true);
        creatorBox.clear (juce::dontSendNotification);
        creatorBox.addItem ("All creators", 1);

        for (int i = 0; i < creators.size(); ++i)
            creatorBox.addItem (creators[i], i + 2);

        const int index = before.isEmpty() ? -1 : creators.indexOf (before);
        creatorBox.setSelectedId (index >= 0 ? index + 2 : 1, juce::dontSendNotification);
    }

    void rebuildSide()
    {
        side.clear();
        int favs = 0;
        int inSection[5] = { 0, 0, 0, 0, 0 };

        for (const auto& e : all)
        {
            favs += e.favorite ? 1 : 0;
            ++inSection[sectionOf (e)];
        }

        {
            const int own = processor.listPresets (-1).size(), factoryN = AmpProcessor::factoryPresetNames().size(), favN = processor.favouritePresets (-1).size();
            side.add ({ 1, 6, "Presets", own + factoryN, Scope { 5, false, {}, {} } });

            if (scope.section == 5 && ! sideFolded[5])
            {
                side.add ({ 2, 0, "My presets", own, Scope { 5, false, {}, "mine" } });
                side.add ({ 2, 0, "Factory presets", factoryN, Scope { 5, false, {}, "factory" } });
                side.add ({ 2, 1, "Favorites", favN, Scope { 5, false, {}, "fav" } });
            }
        }

        side.add ({ 0, 0, "All profiles", all.size(), Scope {} });
        side.add ({ 0, 1, "Favorites", favs, Scope { 0, true, {} } });

        for (const int s : { 1, 2, 4, 3 })
        {
            if ((s == 3 || s == 4) && inSection[s] == 0 && scope.section != s)
                continue;

            side.add ({ 1, s == 1 ? 2 : s == 2 ? 3 : s == 4 ? 5 : 4, sectionName (s), inSection[s], Scope { s, false, {} } });

            if (scope.section != s || sideFolded[s])
                continue;

            int favsHere = 0;
            juce::StringArray folders;

            for (const auto& e : all)
                if (sectionOf (e) == s)
                {
                    favsHere += e.favorite ? 1 : 0;
                    folders.addIfNotAlreadyThere (e.amp);
                }

            folders.sortNatural();
            side.add ({ 2, 1, "Favorites", favsHere, Scope { s, true, {} } });

            if (s == 1)   // amps are also sorted by how hard they are driven
            {
                const auto groups = namlib::gainGroups();
                int perGain[6] = { 0, 0, 0, 0, 0, 0 };

                for (const auto& e : all)
                    if (sectionOf (e) == 1)
                        ++perGain[e.gain.isEmpty() ? 5 : juce::jmax (0, groups.indexOf (e.gain))];

                for (int g = 0; g < 5; ++g)
                    side.add ({ 2, 6, groups[g], perGain[g], Scope { 1, false, {}, groups[g] } });

                if (perGain[5] > 0 || scope.gain == "Not sorted")
                    side.add ({ 2, 6, "Not sorted", perGain[5], Scope { 1, false, {}, "Not sorted" } });

                side.add ({ 3, 0, "By amp", folders.size(), Scope { 1, false, {} } });
            }

            if (s != 1 || ampNamesOpen)
                for (const auto& f : folders)
                {
                    int n = 0;

                    for (const auto& e : all)
                        n += (sectionOf (e) == s && e.amp == f) ? 1 : 0;

                    side.add ({ 2, 5, f, n, Scope { s, false, f } });
                }

            side.add ({ 2, 0, "All captures", inSection[s], Scope { s, false, {} } });
        }

        sideList.updateContent();
        sideList.repaint();

        for (int i = 0; i < side.size(); ++i)
            if (side[i].kind == 2 && side[i].scope == scope && (scope.amp.isNotEmpty() || scope.gain.isNotEmpty()))
            {
                sideList.scrollToEnsureRowIsOnscreen (i);
                break;
            }
    }

    void paintSide (int row, juce::Graphics& g, int w, int h)
    {
        if (! juce::isPositiveAndBelow (row, side.size()))
            return;

        const auto& s = side.getReference (row);
        const bool current = s.kind != 3 && s.scope == scope && ! (s.kind == 1 && scope.section == 0);
        const bool open = s.kind == 1 && scope.section == s.scope.section;

        if (current)
        {
            g.setColour (juce::Colour (0xff2a200c));
            g.fillRoundedRectangle (4.0f, 2.0f, (float) w - 8.0f, (float) h - 4.0f, 5.0f);
            g.setColour (fd::gold());
            g.fillRoundedRectangle (1.0f, 6.0f, 3.0f, (float) h - 12.0f, 1.5f);
        }

        if (s.kind == 3)   // the "By amp" line: a click shows or hides the amps' own folders
        {
            g.setColour (fd::goldHi().withAlpha (0.75f));
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f, 0.04f));
            g.drawText (s.label.toUpperCase(), 34, 0, w - 34 - 80, h, juce::Justification::centredLeft, true);
            g.setColour (fd::creamDim().withAlpha (0.7f));
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText (juce::String (s.count), w - 50, 0, 38, h, juce::Justification::centredRight, false);
            const float cx = (float) w - 64.0f, cy = (float) h * 0.5f;
            juce::Path chevron;

            if (ampNamesOpen) { chevron.startNewSubPath (cx - 4.0f, cy - 2.0f); chevron.lineTo (cx, cy + 2.5f); chevron.lineTo (cx + 4.0f, cy - 2.0f); }
            else              { chevron.startNewSubPath (cx - 2.0f, cy - 4.0f); chevron.lineTo (cx + 2.5f, cy); chevron.lineTo (cx - 2.0f, cy + 4.0f); }

            g.setColour (fd::creamDim().withAlpha (0.85f));
            g.strokePath (chevron, juce::PathStrokeType (1.5f));
        }
        else if (s.kind != 2)
        {
            const bool lit = current || open;
            drawLibIcon (g, s.icon, juce::Rectangle<float> (16.0f, (float) h * 0.5f - 11.0f, 22.0f, 22.0f),
                         lit ? fd::gold() : fd::creamDim());
            g.setColour (lit ? fd::cream() : fd::cream().withAlpha (0.85f));
            g.setFont (fd::font (fd::Face::Bold, 16.0f));
            g.drawText (s.label, 50, 0, w - 50 - 56, h, juce::Justification::centredLeft, true);
            g.setColour (fd::creamDim().withAlpha (0.75f));
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText (juce::String (s.count), w - 54, 0, 42, h, juce::Justification::centredRight, false);

            if (s.kind == 1)   // which way a click on the section goes: open (pointing down) or closed (pointing right)
            {
                const bool down = open && ! sideFolded[s.scope.section];
                const float cx = (float) w - 64.0f, cy = (float) h * 0.5f;
                juce::Path chevron;

                if (down) { chevron.startNewSubPath (cx - 4.0f, cy - 2.0f); chevron.lineTo (cx, cy + 2.5f); chevron.lineTo (cx + 4.0f, cy - 2.0f); }
                else      { chevron.startNewSubPath (cx - 2.0f, cy - 4.0f); chevron.lineTo (cx + 2.5f, cy); chevron.lineTo (cx - 2.0f, cy + 4.0f); }

                g.setColour (fd::creamDim().withAlpha (0.85f));
                g.strokePath (chevron, juce::PathStrokeType (1.5f));
            }
        }
        else
        {
            g.setColour (current ? fd::goldHi() : fd::creamDim());
            g.setFont (fd::font (current ? fd::Face::SemiBold : fd::Face::Medium, 14.0f));
            g.drawText (s.label, 34, 0, w - 34 - 50, h, juce::Justification::centredLeft, true);
            g.setColour (fd::creamDim().withAlpha (0.7f));
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText (juce::String (s.count), w - 50, 0, 38, h, juce::Justification::centredRight, false);
        }
    }

    void clickSide (int row)
    {
        if (! juce::isPositiveAndBelow (row, side.size()))
            return;

        const auto& item = side.getReference (row);

        if (item.kind == 3)
        {
            ampNamesOpen = ! ampNamesOpen;
            rebuildSide();
            return;
        }

        if (item.kind == 1 && scope.section == item.scope.section)   // an open section: a second click closes it (and opens it again the click after that)
        {
            sideFolded[item.scope.section] = ! sideFolded[item.scope.section];
            rebuildSide();
            return;
        }

        goTo (item.scope);
    }

    void setPresetMode (bool on)
    {
        if (presetMode == on)
            return;

        presetMode = on;
        presets->setVisible (on);

        for (auto* c : std::initializer_list<juce::Component*> { &list, &sortBox, &creatorBox, &gainChips, &counts, &load1, &load2, &trash, &addFiles, &addFolder, &recommended, &message })
            c->setVisible (! on);

        if (on)
        {
            kindBox.setVisible (false);
            builtinCab.setVisible (false);
            emptyNote.setVisible (false);
        }

        showFolder.setTooltip (on ? "Open the presets folder: " + AmpProcessor::presetFolder (-1).getFullPathName()
                                  : "Open the library folder: " + namlib::root().getFullPathName());
        repaint();
    }

    void rebuild()
    {
        if (scope.section == 5)
        {
            setPresetMode (true);
            presets->setGroup (scope.gain == "factory" ? PresetManagerPanel::factoryGroup : scope.gain == "fav" ? PresetManagerPanel::favourites : PresetManagerPanel::mine);
            rebuildSide();
            repaint();
            return;
        }

        setPresetMode (false);
        juce::Array<juce::File> keep;

        for (int i = 0; i < rows.size(); ++i)
            if (list.isRowSelected (i))
                keep.add (rows[i].entry.file);

        // a folder that has no profiles left (all removed) is not a place to stay
        if (scope.amp.isNotEmpty())
        {
            bool any = false;

            for (const auto& e : all)
                any = any || (sectionOf (e) == scope.section && e.amp == scope.amp);

            if (! any)
                scope.amp = {};
        }

        if (scope.section == 3 && ! scope.fav)
        {
            bool any = false;

            for (const auto& e : all)
                any = any || sectionOf (e) == 3;

            if (! any)
                scope = Scope {};
        }

        rows.clear();
        const auto words = juce::StringArray::fromTokens (search.getText().trim(), " ", "");
        const auto creatorWanted = creatorBox.getSelectedId() > 1 ? creatorBox.getText() : juce::String();
        const int mode = juce::jmax (0, sortBox.getSelectedId() - 1);
        const bool ampsHere = scope.section == 1;
        const int kind = ampsHere ? kindBox.getSelectedId() : 1;
        const bool gainHere = scope.section == 0 || scope.section == 1 || scope.section == 3;   // pedals and cabinets have no gain level
        const auto gainPick = gainHere ? gainChips.selected() : juce::StringArray();
        std::vector<namlib::Entry> passing;

        for (const auto& e : all)
        {
            if (! inScope (e))
                continue;

            if (creatorWanted.isNotEmpty() && e.creator != creatorWanted)
                continue;

            if (gainPick.size() > 0 && ! gainPick.contains (e.gain.isEmpty() ? juce::String ("Not sorted") : e.gain)) continue;
            if (kind == 2 && e.gear != "ampcab") continue;
            if (kind == 3 && e.gear != "amp")    continue;

            const auto hay = e.amp + " " + e.model + " " + e.creator + " " + tone3000::licenceText (e.licence);
            bool ok = true;

            for (const auto& w : words)
                ok = ok && hay.containsIgnoreCase (w);

            if (ok)
                passing.push_back (e);
        }

        std::vector<size_t> order (passing.size());

        for (size_t k = 0; k < order.size(); ++k)
            order[k] = k;

        if (mode != 0)
            std::stable_sort (order.begin(), order.end(), [&] (size_t x, size_t y)
            {
                const auto& ex = passing[x];
                const auto& ey = passing[y];

                if (mode == 2) return ex.file.getLastModificationTime().toMilliseconds() > ey.file.getLastModificationTime().toMilliseconds();
                if (mode == 3) { const int c = ex.creator.compareIgnoreCase (ey.creator); if (c != 0) return c < 0; }
                return ex.model.compareNatural (ey.model) < 0;
            });

        for (auto k : order)
        {
            Row r;
            r.entry = passing[k];
            juce::StringArray bits;
            bits.add (r.entry.amp);
            if (r.entry.creator.isNotEmpty()) bits.add (r.entry.creator);
            r.meta = bits.joinIntoString (juce::String::fromUTF8 ("  \xc2\xb7  "));
            rows.add (r);
        }

        shownCount = (int) passing.size();
        {
            int irs = 0;

            for (const auto& e : all)
                irs += e.gear == "cab" ? 1 : 0;

            counts.setText (juce::String (all.size() - irs) + (all.size() - irs == 1 ? " profile" : " profiles") + juce::String::fromUTF8 ("   \xc2\xb7   ") + juce::String (ampCount()) + (ampCount() == 1 ? " amp" : " amps")
                                + juce::String::fromUTF8 ("   \xc2\xb7   ") + juce::String (irs) + (irs == 1 ? " cabinet IR" : " cabinet IRs"), juce::dontSendNotification);
        }
        emptyNote.setText (all.isEmpty() ? "Your library is empty.\n\nUse Browse TONE3000 in the app, Add files... or Add folder..., or drop .nam files here."
                                         : "Nothing matches. Clear the search or the filters, or pick another folder.", juce::dontSendNotification);
        emptyNote.setVisible (rows.isEmpty());

        if (gainChips.isVisible() != gainHere)
        {
            gainChips.setVisible (gainHere);
            resized();
        }

        if (kindBox.isVisible() != ampsHere)
        {
            kindBox.setVisible (ampsHere);
            resized();
        }

        list.updateContent();
        list.deselectAllRows();

        for (int i = 0; i < rows.size(); ++i)
            if (keep.contains (rows[i].entry.file))
                list.selectRow (i, false, false);

        list.repaint();
        rebuildSide();
        updateButtons();
        repaint();

        if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
            w->setName (juce::String (juce::CharPointer_UTF8 ("NAM library \xe2\x80\x94 ")) + juce::String (all.size()) + (all.size() == 1 ? " profile" : " profiles"));
    }

    int getNumRows() override { return rows.size(); }

    // Where the parts of a row sit: the channel chips at the right edge, then the type tag, then the star.
    static juce::Rectangle<int> typeTag (int width, int height) { return { width - 14 - 100 - 10 - 84, height / 2 - 11, 84, 22 }; }
    static juce::Rectangle<int> gainTag (int width, int height) { return { typeTag (width, height).getX() - 10 - 84, height / 2 - 11, 84, 22 }; }
    static juce::Rectangle<int> starBox (int width, int height) { return { gainTag (width, height).getX() - 10 - 28, height / 2 - 14, 28, 28 }; }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, rows.size()))
            return;

        const auto& r = rows.getReference (row);

        if (selected)
        {
            g.fillAll (juce::Colour (0xff201909));
            g.setColour (fd::gold());
            g.fillRect (0, 0, 3, height);
        }
        else if (row % 2 == 1)
            g.fillAll (juce::Colours::white.withAlpha (0.025f));

        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine (height - 1, 0.0f, (float) width);

        drawCaptureArt (g, { 16.0f, (float) height * 0.5f - 20.0f, 60.0f, 40.0f }, r.entry.gear, r.entry.amp);

        // the star: gold when it is a favourite
        const auto star = starBox (width, height).toFloat();
        juce::Path s;
        s.addStar (star.getCentre(), 5, 4.5f, 10.0f);
        g.setColour (r.entry.favorite ? fd::goldHi() : juce::Colours::white.withAlpha (0.22f));

        if (r.entry.favorite)
            g.fillPath (s);
        else
            g.strokePath (s, juce::PathStrokeType (1.3f));

        // Which channels have it loaded right now: a lit gold chip each.
        int chipsW = 0;

        for (int c = 1; c >= 0; --c)
            if (r.entry.gear == "cab" ? processor.savedIrFile (c) == r.entry.file : processor.nam.status (c).path == r.entry.file.getFullPathName())
            {
                const auto chip = juce::Rectangle<float> ((float) (width - 14 - chipsW - 44), (float) height * 0.5f - 11.0f, 44.0f, 22.0f);
                g.setColour (fd::gold());
                g.fillRoundedRectangle (chip, 11.0f);
                g.setColour (fd::panelInk());
                g.setFont (fd::font (fd::Face::Bold, 12.0f, 0.04f));
                g.drawText ((r.entry.gear == "cab" ? "CAB " : "CH ") + juce::String (c + 1), chip, juce::Justification::centred, false);
                chipsW += 50;
            }

        // The type tag: what kind of capture it is. Click it to change; a profile nobody has described shows a dashed "Set type".
        {
            const auto tag = typeTag (width, height);
            const bool known = r.entry.gear.isNotEmpty();
            g.setColour (known ? fd::gold().withAlpha (r.entry.gearFromYou ? 0.95f : 0.55f) : fd::creamDim().withAlpha (0.7f));

            if (known)
                g.drawRoundedRectangle (tag.toFloat().reduced (0.5f), 11.0f, 1.2f);
            else
            {
                juce::Path outline;
                outline.addRoundedRectangle (tag.toFloat().reduced (0.5f), 11.0f);
                juce::Path dashed;
                const float pattern[] = { 3.0f, 3.0f };
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, pattern, 2);
                g.fillPath (dashed);
            }

            g.setFont (fd::font (fd::Face::SemiBold, 12.0f, 0.02f));
            g.drawText (known ? namlib::gearLabel (r.entry.gear) : juce::String ("Set type"), tag, juce::Justification::centred, false);
        }

        // The gain folder an amp is in (click it to move the capture to another): each kind in its own colour, a dashed "Not sorted" when nothing says.
        if (r.entry.gear == "amp" || r.entry.gear == "ampcab")
        {
            const auto tag = gainTag (width, height);
            const auto groups = namlib::gainGroups();
            const int index = r.entry.gain.isEmpty() ? -1 : groups.indexOf (r.entry.gain);
            static const juce::uint32 colours[] = { 0xffcfe3d6, 0xfff1dc9c, 0xffe3a84a, 0xffe8743b, 0xffe2452a };
            const auto colour = index >= 0 ? juce::Colour (colours[index]) : fd::creamDim();
            g.setColour (colour.withAlpha (index < 0 ? 0.7f : r.entry.gainHow == "you" ? 1.0f : 0.75f));

            if (index >= 0)
            {
                g.setColour (colour.withAlpha (0.14f));
                g.fillRoundedRectangle (tag.toFloat().reduced (0.5f), 11.0f);
                g.setColour (colour.withAlpha (r.entry.gainHow == "you" ? 1.0f : 0.7f));
                g.drawRoundedRectangle (tag.toFloat().reduced (0.5f), 11.0f, 1.2f);
            }
            else
            {
                juce::Path outline;
                outline.addRoundedRectangle (tag.toFloat().reduced (0.5f), 11.0f);
                juce::Path dashed;
                const float pattern[] = { 3.0f, 3.0f };
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, pattern, 2);
                g.fillPath (dashed);
            }

            g.setFont (fd::font (fd::Face::SemiBold, 12.0f, 0.02f));
            g.drawText (index >= 0 ? r.entry.gain : juce::String ("Not sorted"), tag, juce::Justification::centred, false);
        }

        const int textX = 92;
        const int textW = juce::jmax (40, star.toNearestInt().getX() - 10 - textX);
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::SemiBold, 16.5f));
        g.drawText (r.entry.model, textX, 10, textW, 24, juce::Justification::centredLeft, true);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawText (r.meta, textX, 35, textW, 19, juce::Justification::centredLeft, true);
    }

    void chooseGain (int row)
    {
        juce::Array<juce::File> targets;

        if (list.isRowSelected (row))
            for (const auto& e : selectedEntries())
            {
                if (e.gear == "amp" || e.gear == "ampcab")
                    targets.add (e.file);
            }
        else
            targets.add (rows[row].entry.file);

        const auto groups = namlib::gainGroups();
        juce::PopupMenu menu;
        menu.setLookAndFeel (&getLookAndFeel());
        menu.addSectionHeader (targets.size() > 1 ? "Gain folder of these " + juce::String (targets.size()) + " amps" : "Move to a gain folder");

        for (int i = 0; i < groups.size(); ++i)
            menu.addItem (i + 1, groups[i]);

        menu.addItem (6, "Not sorted");
        menu.addSeparator();
        menu.addItem (7, "Automatic (from the name, the pack or the profile)");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&list),
                            [safe = juce::Component::SafePointer<NamLibraryManager> (this), targets, groups] (int result)
                            {
                                if (safe == nullptr || result == 0)
                                    return;

                                const juce::String choice = result <= 5 ? groups[result - 1] : result == 6 ? juce::String ("Not sorted") : juce::String();

                                for (const auto& f : targets)
                                    namlib::setGain (f, choice);

                                safe->refresh (true);
                            });
    }

    void chooseType (int row)
    {
        juce::Array<juce::File> targets;

        if (list.isRowSelected (row))
            for (const auto& e : selectedEntries())
                targets.add (e.file);
        else
            targets.add (rows[row].entry.file);

        juce::PopupMenu menu;
        menu.setLookAndFeel (&getLookAndFeel());
        menu.addSectionHeader (targets.size() > 1 ? "Type of these " + juce::String (targets.size()) + " profiles" : "What kind of profile is this?");
        menu.addItem (1, "Amp + cab (an amp and its speaker cabinet)");
        menu.addItem (2, "Amp (no cabinet)");
        menu.addItem (3, "Pedal");
        menu.addSeparator();
        menu.addItem (4, "Not set (use what TONE3000 or the file says)");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&list),
                            [safe = juce::Component::SafePointer<NamLibraryManager> (this), targets] (int result)
                            {
                                if (safe == nullptr || result == 0)
                                    return;

                                const char* kinds[] = { "ampcab", "amp", "pedal", "" };

                                for (const auto& f : targets)
                                    namlib::setGear (f, kinds[result - 1]);

                                safe->refresh (true);
                            });
    }

public:
    /** Opens on the profile loaded in the channel in use: no filter hides it, it is selected and in view. */
    // Opened from a cab slot's Load button: the Cabinets section, a double-click loads into that slot, and the IR the slot has now is selected.
    void showCabinets (int slot)
    {
        cabSlot = slot;
        refresh (true);
        search.setText ({}, juce::dontSendNotification);
        creatorBox.setSelectedId (1, juce::dontSendNotification);
        kindBox.setSelectedId (1, juce::dontSendNotification);
        sideFolded[4] = false;
        goTo (Scope { 4, false, {} });
        const auto now = processor.savedIrFile (slot);

        for (int i = 0; i < rows.size(); ++i)
            if (now != juce::File {} && rows[i].entry.file == now)
            {
                list.selectRow (i);
                list.scrollToEnsureRowIsOnscreen (i);
                break;
            }

        updateButtons();
        repaint (detailArea);
    }

    void showPresets()
    {
        cabSlot = -1;
        sideFolded[5] = false;
        goTo (Scope { 5, false, {}, "mine" });
    }

    PresetManagerPanel* presetPanel() const { return presets.get(); }

    void showLoaded()
    {
        cabSlot = -1;
        refresh (true);
        const auto path = processor.nam.status (inUse()).path;

        if (path.isEmpty())
            return;

        bool found = false;

        for (const auto& e : all)
            found = found || e.file.getFullPathName() == path;

        if (! found)
            return;

        const auto rowOf = [&]
        {
            for (int i = 0; i < rows.size(); ++i)
                if (rows[i].entry.file.getFullPathName() == path)
                    return i;

            return -1;
        };

        if (rowOf() < 0)   // something hides it: back to the whole library, with no filter
        {
            search.setText ({}, juce::dontSendNotification);
            creatorBox.setSelectedId (1, juce::dontSendNotification);
            kindBox.setSelectedId (1, juce::dontSendNotification);
            scope = Scope {};
            rebuild();
        }

        const int row = rowOf();

        if (row >= 0)
        {
            list.selectRow (row);
            list.scrollToEnsureRowIsOnscreen (row);
            updateButtons();
            repaint (detailArea);
        }
    }

private:
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! juce::isPositiveAndBelow (row, rows.size()))
            return;

        const int w = list.getVisibleRowWidth(), h = list.getRowHeight();

        if (starBox (w, h).contains (e.getPosition()))
            toggleFavorite (row);
        else if (typeTag (w, h).contains (e.getPosition()) && rows[row].entry.gear != "cab")
            chooseType (row);
        else if (gainTag (w, h).contains (e.getPosition()) && (rows[row].entry.gear == "amp" || rows[row].entry.gear == "ampcab"))
            chooseGain (row);
    }

    void toggleFavorite (int row)
    {
        auto e = rows[row].entry;

        if (e.gear == "cab")
            processor.setFavouritePreset (-2, e.file.getFullPathName(), ! e.favorite);
        else
            namlib::setFavorite (e.file, ! e.favorite);

        refresh (true);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override
    {
        const int w = list.getVisibleRowWidth(), h = list.getRowHeight();

        if (juce::isPositiveAndBelow (row, rows.size()) && ! starBox (w, h).contains (e.getPosition()) && ! typeTag (w, h).contains (e.getPosition()))
        {
            list.selectRow (row);
            loadSelected (rows[row].entry.gear == "cab" ? juce::jmax (0, cabSlot) : inUse());
        }
    }

    void deleteKeyPressed (int) override { trashSelected(); }
    void returnKeyPressed (int) override { const auto sel = selectedEntries(); loadSelected (sel.size() == 1 && sel[0].gear == "cab" ? juce::jmax (0, cabSlot) : inUse()); }
    void selectedRowsChanged (int) override { updateButtons(); repaint (detailArea); }

    juce::Array<namlib::Entry> selectedEntries() const
    {
        juce::Array<namlib::Entry> out;

        for (int i = 0; i < rows.size(); ++i)
            if (list.isRowSelected (i))
                out.add (rows[i].entry);

        return out;
    }

    void updateButtons()
    {
        const auto sel = selectedEntries();
        const int n = sel.size();
        const bool cab = (n == 1 && sel[0].gear == "cab") || (n == 0 && scope.section == 4);
        load1.setEnabled (n == 1);
        load2.setEnabled (n == 1);
        load1.setTooltip (cab ? "Put the selected cabinet in the first cab slot" : "Put the selected profile on channel 1");
        load2.setTooltip (cab ? "Put the selected cabinet in the second cab slot (blended with the first)" : "Put the selected profile on channel 2");
        builtinCab.setVisible (cab && ! presetMode);   // the way back to the built-in cabinet (slot 1), or to an empty second slot
        builtinCab.setButtonText (cabSlot == 1 ? "Empty Cab 2" : "Built-in cabinet");
        builtinCab.setTooltip (cabSlot == 1 ? "Take the impulse response out of the second cab slot" : "Use the built-in cabinet in the first cab slot");
        load1.setButtonText (cab ? "Load into Cab 1" : "Load into CH 1");
        load2.setButtonText (cab ? "Load into Cab 2" : "Load into CH 2");
        bool anyPackCab = false;   // a cabinet in a downloaded pack is not removed here; the player's own IRs (in the IR folder) are

        for (const auto& e : sel)
            anyPackCab = anyPackCab || (e.gear == "cab" && e.file.getParentDirectory() != namlib::irRoot());

        trash.setEnabled (n > 0 && ! anyPackCab);
        addFiles.setButtonText (scope.section == 4 ? "Add IRs..." : "Add files...");
        addFolder.setButtonText (scope.section == 4 ? "Add IR folder..." : "Add folder...");
        trash.setButtonText (n > 1 ? SHRED_BIN_VERB " " + juce::String (n) + " profiles" : "Move to " SHRED_BIN_NAME);
    }

    void loadSelected (int channel)
    {
        const auto sel = selectedEntries();

        if (sel.size() != 1)
            return;

        if (sel[0].gear == "cab")
        {
            const bool ok = processor.requestIrFile (sel[0].file, channel);
            message.setText (ok ? "Cabinet " + juce::String (channel + 1) + ": " + sel[0].model : "Could not read " + sel[0].file.getFileName(), juce::dontSendNotification);
            list.repaint();
            return;
        }

        load (channel, sel[0].file);
        message.setText ("Channel " + juce::String (channel + 1) + ": " + sel[0].model, juce::dontSendNotification);
        list.repaint();
    }

    void trashSelected()
    {
        const auto sel = selectedEntries();

        if (sel.isEmpty())
            return;

        int moved = 0;
        juce::String problems;

        for (const auto& e : sel)
        {
            juce::String problem;

            if (e.gear == "cab")   // one of the player's own IRs: the same removal the cab page has (a slot using it falls back, presets are told)
            {
                if (processor.deleteIrFile (e.file, problem))
                {
                    tone3000::noteFor (e.file).moveToTrash();
                    ++moved;
                }
                else
                    problems << "\n" << problem;
            }
            else if (namlib::recycle (e.file, problem))
                ++moved;
            else
                problems << "\n" << problem;
        }

        refresh (true);
        message.setText ("Moved " + juce::String (moved) + (moved == 1 ? " profile" : " profiles") + " to the " SHRED_BIN_NAME
                             + ". A saved rig that used one will say \"Load failed\" until you load a profile again." + problems, juce::dontSendNotification);
    }

    // Copies impulse responses into the IR folder (never over a file of the same name: the copy gets a number, unless it is the same file).
    void addIrs (const juce::Array<juce::File>& picked)
    {
        juce::Array<juce::File> files;

        for (const auto& item : picked)
        {
            if (item.isDirectory())
                for (const auto& entry : juce::RangedDirectoryIterator (item, true, AmpProcessor::irFilePatterns(), juce::File::findFiles))
                    files.add (entry.getFile());
            else
                files.add (item);
        }

        auto folder = namlib::irRoot();
        folder.createDirectory();
        int added = 0, already = 0, failed = 0;

        for (const auto& source : files)
        {
            auto target = folder.getChildFile (source.getFileName());

            if (source.getParentDirectory() == folder || (target.existsAsFile() && target.hasIdenticalContentTo (source)))
            {
                ++already;
                continue;
            }

            for (int n = 2; target.exists(); ++n)
                target = folder.getChildFile (source.getFileNameWithoutExtension() + " " + juce::String (n) + source.getFileExtension());

            if (source.copyFileTo (target) && target.getSize() == source.getSize())
                ++added;
            else
            {
                target.deleteFile();
                ++failed;
            }
        }

        refresh (true);
        message.setText ("Added " + juce::String (added) + (added == 1 ? " impulse response" : " impulse responses") + (already > 0 ? " (" + juce::String (already) + " already there)" : juce::String())
                             + (failed > 0 ? ", " + juce::String (failed) + " could not be copied" : juce::String()) + ". They are under Cabinets, My IRs.", juce::dontSendNotification);
    }

    void chooseFiles()
    {
        if (scope.section == 4)
        {
            chooser = std::make_unique<juce::FileChooser> ("Add impulse responses to your IR folder", juce::File {}, AmpProcessor::irFilePatterns());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this] (const juce::FileChooser& fc) { addIrs (fc.getResults()); });
            return;
        }

        chooser = std::make_unique<juce::FileChooser> ("Add Neural Amp Modeler profiles to the library", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), "*.nam");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc) { addAll (fc.getResults()); });
    }

    void chooseFolder()
    {
        if (scope.section == 4)
        {
            chooser = std::make_unique<juce::FileChooser> ("Add every impulse response in a folder to your IR folder", juce::File {});
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File {}) addIrs ({ fc.getResult() }); });
            return;
        }

        chooser = std::make_unique<juce::FileChooser> ("Add every profile in a folder to the library", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File {}) addAll ({ fc.getResult() }); });
    }

    AmpProcessor& processor;
    std::function<void (int, const juce::File&)> load;
    std::function<int()> inUse;
    juce::ListBox list, sideList;
    SideModel sideModel { *this };
    juce::TextEditor search;
    juce::Array<namlib::Entry> all;
    juce::Array<Row> rows;
    juce::Array<Side> side;
    Scope scope;
    juce::Array<std::pair<juce::Rectangle<int>, Scope>> crumbRects;
    int ampCount() const { juce::StringArray amps; for (const auto& e : all) if (e.gear != "cab") amps.addIfNotAlreadyThere (e.amp); return amps.size(); }

    fd::Look look;
    juce::ComboBox sortBox, kindBox, creatorBox;
    GainChips gainChips;   // Clean ... High Gain, above the list (amps only; the cabinets and pedals have no gain level)
    juce::Rectangle<int> gainRow;
    juce::Label emptyNote, counts;
    juce::Rectangle<int> sideArea, dividerArea, contentArea, crumbArea, resultsArea, detailArea;
    int sideWidth = 292, dragStartWidth = 0;
    bool draggingDivider = false;
    bool sideFolded[6] = { false, false, false, false, false, false };
    bool presetMode = false;
    std::unique_ptr<PresetManagerPanel> presets;
    bool ampNamesOpen = false;   // the amps' own folders, under "By amp"
    static juce::File sideWidthFile() { return windowStateFolder().getChildFile ("window_nam_library_side.txt"); }
    int shownCount = 0;
    int cabSlot = -1;   // the cab slot the window was opened for (-1: opened from the amp)
    juce::TextButton addFiles { "Add files..." }, addFolder { "Add folder..." },
                     load1 { "Load into CH 1" }, load2 { "Load into CH 2" }, builtinCab { "Built-in cabinet" }, trash { "Move to " SHRED_BIN_NAME }, showFolder { "Open folder" }, recommended { "Recommended packs..." };
    juce::Label message;
    std::unique_ptr<juce::FileChooser> chooser;
};

class NamLibraryWindow : public juce::DocumentWindow
{
public:
    NamLibraryWindow (AmpProcessor& p, std::function<void (int, const juce::File&)> loadInto, std::function<int()> channelInUse, std::function<void()> openRecommended)
        : juce::DocumentWindow ("NAM library", juce::Colour (0xff0d0e11), juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        content = new NamLibraryManager (p, std::move (loadInto), std::move (channelInUse));
        content->openRecommended = std::move (openRecommended);
        setContentOwned (content, true);
        setResizable (true, false);
        setResizeLimits (900, 520, 1800, 1400);
        remembered = std::make_unique<RememberedBounds> (*this, "nam_library_sidebar", getWidth(), getHeight());
        setVisible (true);
        content->showLoaded();   // opens on the profile that is loaded in the channel in use
    }

    void closeButtonPressed() override { setVisible (false); }
    NamLibraryManager* manager() const { return content; }

private:
    NamLibraryManager* content = nullptr;
    std::unique_ptr<RememberedBounds> remembered;
};
}

void showLoadedInNamLibrary (juce::DocumentWindow& window)
{
    if (auto* w = dynamic_cast<NamLibraryWindow*> (&window))
        if (auto* m = w->manager())
            m->showLoaded();
}

void showPresetsInNamLibrary (juce::DocumentWindow& window)
{
    if (auto* w = dynamic_cast<NamLibraryWindow*> (&window))
        if (auto* m = w->manager())
            m->showPresets();
}

void showCabinetsInNamLibrary (juce::DocumentWindow& window, int slot)
{
    if (auto* w = dynamic_cast<NamLibraryWindow*> (&window))
        if (auto* m = w->manager())
            m->showCabinets (slot);
}

std::unique_ptr<juce::DocumentWindow> makeNamLibraryWindow (AmpProcessor& p, std::function<void (int, const juce::File&)> loadInto, std::function<int()> channelInUse, std::function<void()> openRecommended)
{
    return std::make_unique<NamLibraryWindow> (p, std::move (loadInto), std::move (channelInUse), std::move (openRecommended));
}

// ---- Recommended packs ---------------------------------------------------------------------------------------------------------
namespace
{
class RecommendedPacks : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener, private juce::Timer
{
public:
    RecommendedPacks (AmpProcessor& p, std::function<void (const juce::String&, bool)> downloadFn, std::function<juce::String()> statusFn)
        : processor (p), download (std::move (downloadFn)), status (std::move (statusFn))
    {
        list.setModel (this);
        list.setRowHeight (56);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (list);
        onlyMissing.setButtonText ("Only the ones I do not have");
        onlyMissing.onClick = [this] { rebuild(); };
        addAndMakeVisible (onlyMissing);
        statusLabel.setColour (juce::Label::textColourId, fd::creamDim());
        statusLabel.setFont (fd::font (fd::Face::Medium, 13.0f));
        addAndMakeVisible (statusLabel);
        processor.namLibraryBroadcaster.addChangeListener (this);
        rebuild();
        startTimerHz (2);
    }

    ~RecommendedPacks() override { processor.namLibraryBroadcaster.removeChangeListener (this); stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        fd::drawQuietPanel (g, getLocalBounds().toFloat().reduced (10.0f));
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::Bold, 22.0f));
        g.drawText ("Recommended packs", 28, 20, 400, 30, juce::Justification::centredLeft, false);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawFittedText ("Tones on TONE3000 worth having, with the ones already in your library marked. Each download opens TONE3000 in your browser to sign in, one pack at a time; "
                          "the files stay on your computer and are not shared by this app.", 28, 52, getWidth() - 56, 36, juce::Justification::topLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 20);
        r.removeFromTop (74);
        auto top = r.removeFromTop (26);
        onlyMissing.setBounds (top.removeFromLeft (260));
        statusLabel.setBounds (top);
        r.removeFromTop (6);
        list.setBounds (r);
    }

private:
    struct Row { int pack; int have; };

    static juce::String kindOf (const juce::String& gear) { return gear == "pedal" ? "Pedal" : gear == "cab" ? "Cabinet IRs" : gear == "amp-cab" ? "Amp + cab" : "Amp"; }

    void rebuild()
    {
        std::map<juce::String, int> haveByTone;

        for (const auto& e : namlib::scan())
            if (e.toneId.isNotEmpty())
                ++haveByTone[e.toneId];

        rows.clear();
        int missing = 0;

        for (int i = 0; i < recommended::numPacks; ++i)
        {
            const auto it = haveByTone.find (recommended::packs[i].toneId);
            const int have = it == haveByTone.end() ? 0 : it->second;
            missing += have == 0 ? 1 : 0;

            if (! onlyMissing.getToggleState() || have == 0)
                rows.push_back ({ i, have });
        }

        summary = juce::String (recommended::numPacks - missing) + " of " + juce::String (recommended::numPacks) + " packs are in your library.";
        list.updateContent();
        list.repaint();
    }

    int getNumRows() override { return (int) rows.size(); }

    juce::Rectangle<int> buttonBox (int w, int h) const { return { w - 140, h / 2 - 15, 122, 30 }; }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) rows.size())
            return;

        const auto& pack = recommended::packs[rows[(size_t) row].pack];
        const int have = rows[(size_t) row].have;
        g.setColour (fd::creamDim().withAlpha (0.12f));
        g.fillRect (12, h - 1, w - 24, 1);
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::SemiBold, 15.0f));
        g.drawText (pack.title, 18, 6, w - 360, 22, juce::Justification::centredLeft, true);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.drawText (juce::String (pack.creator) + juce::String::fromUTF8 ("  \xc2\xb7  ") + kindOf (pack.gear) + juce::String::fromUTF8 ("  \xc2\xb7  ") + juce::String (pack.models) + (pack.models == 1 ? " model" : " models")
                        + juce::String::fromUTF8 ("  \xc2\xb7  ") + (juce::String (pack.licence) == "t3k" ? juce::String ("TONE3000 licence") : juce::String (pack.licence)), 18, 30, w - 360, 20, juce::Justification::centredLeft, true);

        const auto box = buttonBox (w, h);

        if (have > 0)
        {
            g.setColour (fd::goldHi());
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText ("In your library (" + juce::String (have) + ")", box.withX (box.getX() - 210).withWidth (200), juce::Justification::centredRight, false);
        }

        g.setColour (fd::gold().withAlpha (have > 0 ? 0.08f : 0.18f));
        g.fillRoundedRectangle (box.toFloat(), 6.0f);
        g.setColour (fd::gold().withAlpha (have > 0 ? 0.6f : 1.0f));
        g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 6.0f, 1.2f);
        g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
        g.drawText (have > 0 ? "Download again" : "Download", box, juce::Justification::centred, false);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || row >= (int) rows.size())
            return;

        const auto& pack = recommended::packs[rows[(size_t) row].pack];

        if (buttonBox (list.getViewport()->getViewWidth(), 56).contains (e.getPosition()) && download)
            download (pack.toneId, juce::String (pack.gear) == "cab");
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }

    void timerCallback() override
    {
        const auto text = status ? status() : juce::String();
        statusLabel.setText (text.isNotEmpty() ? text : summary, juce::dontSendNotification);
    }

    AmpProcessor& processor;
    std::function<void (const juce::String&, bool)> download;
    std::function<juce::String()> status;
    juce::ListBox list;
    juce::ToggleButton onlyMissing;
    juce::Label statusLabel;
    std::vector<Row> rows;
    juce::String summary;
};

class RecommendedPacksWindow : public juce::DocumentWindow
{
public:
    RecommendedPacksWindow (AmpProcessor& p, std::function<void (const juce::String&, bool)> download, std::function<juce::String()> status)
        : juce::DocumentWindow ("Recommended packs", juce::Colour (0xff0d0e11), juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new RecommendedPacks (p, std::move (download), std::move (status)), true);
        setResizable (true, false);
        setResizeLimits (620, 420, 1400, 1200);
        remembered = std::make_unique<RememberedBounds> (*this, "recommended_packs", 860, 680);
        setVisible (true);
    }

    void closeButtonPressed() override { setVisible (false); }

private:
    std::unique_ptr<RememberedBounds> remembered;
};
}

std::unique_ptr<juce::DocumentWindow> makeRecommendedPacksWindow (AmpProcessor& p, std::function<void (const juce::String&, bool)> download, std::function<juce::String()> status)
{
    return std::make_unique<RecommendedPacksWindow> (p, std::move (download), std::move (status));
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
    onButton.setClickingTogglesState (true);
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "cab", onButton);
    onButton.onStateChange = [this] { repaint (front.toNearestInt()); };
    addAndMakeVisible (onButton);
    addChildComponent (useAnyway);
    useAnyway.onClick = [this]
    {
        const int slot = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0;

        if (auto* mode = processor.apvts.getParameter (slot == 0 ? "amp.cabmode1" : "amp.cabmode2"))
            mode->setValueNotifyingHost (mode->convertTo0to1 (1.0f));
    };

    builtinIr.onClick = [this] { processor.requestBuiltinCab(); };
    // Load... opens the same library window the amp's profile button does, on its Cabinets (your own IRs and the downloaded packs); the old file picker is the fallback.
    loadIr1.onClick = [this] { if (openLibraryOnCabinets) openLibraryOnCabinets (0); else chooseIrFile (0); };
    loadIr2.onClick = [this] { if (openLibraryOnCabinets) openLibraryOnCabinets (1); else chooseIrFile (1); };
    addIr1.onClick = [this] { addIrFiles (0); };
    addIr2.onClick = [this] { addIrFiles (1); };

    for (auto* button : { &addIr1, &addIr2 })
        button->setTooltip ("Copy IR files into " + AmpProcessor::irFolder().getFullPathName()
                            + " and use the first one. The copy keeps working when the drive it came from is offline.");
    for (auto* button : { &loadIr1, &loadIr2 })
        button->setTooltip ("Use an IR file where it is. It stops working if that drive goes offline; Add... keeps a copy instead.");
    clearIr2.onClick = [this] { processor.clearSecondIr(); };
    removeIr1.onClick = [this] { removeLoadedIr (0); };
    removeIr2.onClick = [this] { removeLoadedIr (1); };
    manageIr1.onClick = [this] { if (openLibraryOnCabinets) openLibraryOnCabinets (0); else openManager(); };
    manageIr2.onClick = [this] { if (openLibraryOnCabinets) openLibraryOnCabinets (1); else openManager(); };

    for (auto* button : { &removeIr1, &removeIr2 })
        button->setTooltip ("Move the IR in this slot to the " SHRED_BIN_NAME " and load the next one in the list. Only copies in the IR folder are removed, never the original.");
    for (auto* button : { &manageIr1, &manageIr2 })
        button->setTooltip ("Open the IR library: pick several IRs and move them to the " SHRED_BIN_NAME " together.");

    irStatus.setJustificationType (juce::Justification::centredLeft);
    irStatus.setColour (juce::Label::textColourId, fd::cream());
    irStatus.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (irStatus);

    for (auto* button : { &builtinIr, &loadIr1, &loadIr2, &clearIr2, &addIr1, &addIr2, &removeIr1, &removeIr2, &manageIr1, &manageIr2 })
        addAndMakeVisible (button);

    for (int slot = 0; slot < 2; ++slot)
    {
        prevIr[slot].setButtonText ("<");
        nextIr[slot].setButtonText (">");
        moreIr[slot].setButtonText ("Manage  v");
        prevIr[slot].setTooltip ("The previous IR in the list");
        nextIr[slot].setTooltip ("The next IR in the list");
        moreIr[slot].setTooltip ("Remove, Manage, Add, Load" + juce::String (slot == 0 ? ", Built-in" : ", Clear"));
        prevIr[slot].onClick = [this, slot] { stepIr (slot, -1); };
        nextIr[slot].onClick = [this, slot] { stepIr (slot, 1); };
        moreIr[slot].onClick = [this, slot] { showIrMenu (slot); };
        addAndMakeVisible (prevIr[slot]);
        addAndMakeVisible (nextIr[slot]);
        // The Manage menu is gone: the library window (the name box, above) does the loading, adding, removing, built-in and favourites.
    }

    irList1.setTitle ("Cabinet IR 1");
    irList2.setTitle ("Cabinet IR 2");

    for (auto* list : { &irList1, &irList2 })
    {
        list->setTooltip ("Audio files in " + AmpProcessor::irFolder().getFullPathName() + " are listed here");
        addAndMakeVisible (list);
    }

    for (auto* list : { &irList1, &irList2 })
        list->searchHint = "Type to find a cabinet file";

    for (auto* list : { &irList1, &irList2 })
        list->favouriteIds = [this]
        {
            std::vector<int> ids;

            for (int i = 0; i < irFiles.size(); ++i)
                if (processor.isFavouritePreset (-2, irFiles[i].getFullPathName()))
                    ids.push_back (firstFileId + i);

            return ids;
        };

    irList1.onChange = [this] { irListChanged (0); };
    irList2.onChange = [this] { irListChanged (1); };

    // A click on the name box opens the library window on Cabinets for that slot (the plain file picker is the fallback where nothing has wired it).
    irList1.takeOver = [this] { if (openLibraryOnCabinets) openLibraryOnCabinets (0); else chooseIrFile (0); };
    irList2.takeOver = [this] { if (openLibraryOnCabinets) openLibraryOnCabinets (1); else chooseIrFile (1); };

    const auto& info = blocks::info (blocks::Cab);
    const std::function<juce::String (double)> formats[] = { blendText, decibelsText, alignText, {}, {}, lowCutText, highCutText };

    // Position and Distance only shape the tone (see CabSim.h). To drop them from the page, set this to false;
    // the parameters stay, so saved settings still load.
    constexpr bool showMicVoicing = true;

    for (int i = 0; i < info.numKnobs; ++i)
        if (showMicVoicing || (i != 3 && i != 4))
        {
            knobs.push_back (std::make_unique<fd::Knob> (p.apvts, info.knobs[i].id, info.knobs[i].label, formats[i]));
            knobs.back()->setSkin (fd::Skin::Black);
            knobs.back()->onValueChange = [this] { repaint (curveGlass.toNearestInt()); };
            addAndMakeVisible (*knobs.back());
        }

    // Space: a real stereo room after the cabinet, its own knob at the right end of the row. 0 is off (the sound is untouched).
    spaceKnob = std::make_unique<fd::Knob> (p.apvts, "space.amount", "Space");
    spaceKnob->setSkin (fd::Skin::Black);
    spaceKnob->setNumDecimalPlacesToDisplay (1);
    spaceKnob->setTooltip ("Space: a real stereo room added after the cabinet, the way a recording room would give it back. 0 is off: the sound is untouched. "
                           "Your own room (a WAV of a room's impulse response) goes in your AmpSim\\Space folder (in your user folder) as room.wav and is used instead.");
    addAndMakeVisible (*spaceKnob);

    startTimerHz (10);

    // The IR names follow the processor, which announces every change of IR on the message thread.
    processor.irBroadcaster.addChangeListener (this);
    scanIrFolder();
}

CabPage::~CabPage()
{
    stopTimer();
    processor.irBroadcaster.removeChangeListener (this);
    manager.reset();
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

void CabPage::say (const juce::String& text)
{
    irStatus.setText (text, juce::dontSendNotification);
    sayTicks = 100;   // ten seconds
}

void CabPage::openManager()
{
    if (manager == nullptr)
        manager = std::make_unique<IrManagerWindow> (processor);
    else
    {
        manager->setVisible (true);
        manager->toFront (true);
    }
}

// Auditioning in bulk: Remove throws away the IR that is in this slot (into the Recycle Bin, and only if it is a copy in the
// IR folder) and puts the next one in the list in its place, so you can go straight on listening.
void CabPage::removeLoadedIr (int slot)
{
    const auto file = processor.savedIrFile (slot);

    if (file == juce::File {})
    {
        say (slot == 0 ? "The built-in cabinet is in use; there is no file to remove." : "This slot is empty.");
        return;
    }

    // The neighbour to move on to: the next one down the list, or the one above if this was the last.
    juce::File next;
    const int index = irFiles.indexOf (file);

    if (index >= 0)
    {
        const auto usable = [this] (int i) { return irFiles[i].existsAsFile() && irFiles[i].getParentDirectory() == AmpProcessor::irFolder(); };

        for (int i = index + 1; i < irFiles.size() && next == juce::File {}; ++i)
            if (usable (i)) next = irFiles[i];

        for (int i = index - 1; i >= 0 && next == juce::File {}; --i)
            if (usable (i)) next = irFiles[i];
    }

    const bool otherUses = processor.savedIrFile (1 - slot) == file;
    const auto presets = processor.presetsUsingIr (file);
    juce::String problem;

    if (! processor.deleteIrFile (file, problem))
    {
        say (problem);
        return;
    }

    scanIrFolder();
    juce::String text = "Moved \"" + shortName (file) + "\" to the " SHRED_BIN_NAME ".";

    if (next != juce::File {})
    {
        if (processor.requestIrFile (next, slot))
            text << " Now: " << shortName (next) << ".";
        else
            showCouldntRead (next);
    }

    if (otherUses)
        text << " IR " << (2 - slot) << " used it too and was " << (slot == 0 ? "cleared." : "set to the built-in cabinet.");

    if (! presets.isEmpty())
        text << " " << presets.size() << " saved preset" << (presets.size() == 1 ? "" : "s") << " use it; they fall back to the built-in cabinet.";

    say (text);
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

// Copies the chosen IR files into the IR folder, so they stay available when a network drive or USB stick is gone, and puts
// the first one in the slot. An existing file of the same name is never overwritten: if it has the same content it is simply
// used, otherwise the copy gets a number ("name 2.wav").
void CabPage::addIrFiles (int slot)
{
    fileChooser = std::make_unique<juce::FileChooser> ("Add impulse responses to the IR folder", juce::File {}, AmpProcessor::irFilePatterns());
    juce::Component::SafePointer<CabPage> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [safeThis, slot] (const juce::FileChooser& chooser)
                              {
                                  if (safeThis != nullptr)
                                      safeThis->importIrFiles (chooser.getResults(), slot);
                              });
}

// Files or whole folders dropped on the cabinet page are copied into the IR library (a folder brings every audio file in it,
// sub-folders included). Nothing is loaded, so a drop never changes the sound being played.
bool CabPage::isInterestedInFileDrag (const juce::StringArray& paths)
{
    return ! paths.isEmpty();
}

void CabPage::filesDropped (const juce::StringArray& paths, int, int)
{
    dropping = false;
    repaint (front.toNearestInt());
    juce::Array<juce::File> sources;

    for (const auto& path : paths)
        sources.add (juce::File (path));

    importIrFiles (sources, -1);
}

// `slot` is where the first usable file is put to use, or -1 to just add the files.
void CabPage::importIrFiles (const juce::Array<juce::File>& picked, int slot)
{
    juce::Array<juce::File> files;

    for (const auto& item : picked)
    {
        if (item.isDirectory())
            for (const auto& entry : juce::RangedDirectoryIterator (item, true, AmpProcessor::irFilePatterns(), juce::File::findFiles))
                files.add (entry.getFile());
        else
            files.add (item);
    }

    struct ByName { static int compareElements (const juce::File& a, const juce::File& b)
                    { return a.getFileName().compareNatural (b.getFileName()); } } sorter;
    files.sort (sorter);

    auto folder = AmpProcessor::irFolder();
    folder.createDirectory();

    juce::StringArray added, renamed, failed;
    bool usedOne = false;

    for (const auto& source : files)
    {
        if (! source.existsAsFile())
            continue;

        auto target = folder.getChildFile (source.getFileName());
        bool copied = false;

        if (source.getParentDirectory() == folder)
            target = source;
        else if (target.existsAsFile() && target.hasIdenticalContentTo (source))
            ;   // already in the library
        else
        {
            for (int n = 2; target.exists(); ++n)
                target = folder.getChildFile (source.getFileNameWithoutExtension() + " " + juce::String (n) + source.getFileExtension());

            copied = source.copyFileTo (target) && target.getSize() == source.getSize();

            if (! copied)
            {
                target.deleteFile();
                failed.add (source.getFileName() + " (couldn't copy it)");
                continue;
            }
        }

        if (slot >= 0 && ! usedOne)
        {
            if (processor.requestIrFile (target, slot))
                usedOne = true;
            else
            {
                if (copied)
                    target.deleteFile();   // not an IR we can use: don't leave it in the library

                failed.add (source.getFileName() + " (not readable as an impulse response)");
                continue;
            }
        }

        if (copied)
        {
            added.add (target.getFileName());

            if (target.getFileName() != source.getFileName())
                renamed.add (source.getFileName() + " is now " + target.getFileName() + ", because a different file of that name was already there");
        }
    }

    scanIrFolder();

    if (renamed.isEmpty() && failed.isEmpty())
    {
        say (added.isEmpty() ? "Everything was already in the IR folder." : "Added " + juce::String (added.size()) + " IR" + (added.size() == 1 ? "" : "s") + " to the IR folder.");
        return;
    }

    juce::String message;

    if (! added.isEmpty())
        message << "Added " + juce::String (added.size()) + " file(s) to the IR folder.\n";

    if (! renamed.isEmpty())
        message << "\n" << renamed.joinIntoString ("\n") << "\nNothing was overwritten.\n";

    if (! failed.isEmpty())
        message << "\nNot added:\n" << failed.joinIntoString ("\n");

    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("shred-meOff").withMessage (message).withButton ("OK", 0), [] (int) {});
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

void CabPage::stepIr (int slot, int direction)
{
    auto& list = slot == 0 ? irList1 : irList2;
    int index = list.getSelectedItemIndex();

    for (int tries = 0; tries < list.getNumItems(); ++tries)
    {
        index += direction;

        if (index < 0 || index >= list.getNumItems())
            return;

        if (list.getItemId (index) > 0)
        {
            list.setSelectedItemIndex (index, juce::sendNotification);
            return;
        }
    }
}

// One small menu per slot holds the file actions; the buttons themselves stay as they were, out of sight, so each action is the same code as before.
void CabPage::showIrMenu (int slot)
{
    juce::TextButton* actions[5] = { slot == 0 ? &removeIr1 : &removeIr2, slot == 0 ? &manageIr1 : &manageIr2, slot == 0 ? &addIr1 : &addIr2,
                                     slot == 0 ? &loadIr1 : &loadIr2, slot == 0 ? &builtinIr : &clearIr2 };
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());

    for (int k = 0; k < 5; ++k)
        menu.addItem (k + 1, actions[k]->getButtonText(), actions[k]->isEnabled());

    // Favourites: the chosen file, starred or not (it is listed first when the list opens).
    const int selectedFile = (slot == 0 ? irList1 : irList2).getSelectedId() - firstFileId;
    const bool hasFile = selectedFile >= 0 && selectedFile < irFiles.size();
    const bool starred = hasFile && processor.isFavouritePreset (-2, irFiles[selectedFile].getFullPathName());
    menu.addSeparator();
    menu.addItem (10, starred ? "Remove from favourites" : "Add to favourites", hasFile);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreIr[slot]), [this, actions, hasFile, starred, selectedFile] (int result)
    {
        if (result == 10 && hasFile)
            processor.setFavouritePreset (-2, irFiles[selectedFile].getFullPathName(), ! starred);
        else if (result > 0)
            actions[result - 1]->onClick();
    });
}

void CabPage::paint (juce::Graphics& g)
{
    // The cabinet is the hero: a rendered 4x12 in the middle. The two left speakers play IR 1, the two right ones IR 2; the pair carrying more of the sound glows.
    g.setOpacity (1.0f);
    fd::drawArt (g, "cab_4x12", front);

    const bool cabOn = onButton.getToggleState();
    const bool second = processor.apvts.state.getProperty (AmpProcessor::cabIr2Property).toString().isNotEmpty();
    const float blend = processor.apvts.getRawParameterValue ("cab.blend")->load() * 0.1f;
    const float glow[2] = { (second ? 1.0f - blend : 1.0f) * (cabOn ? 1.0f : 0.0f), (second ? blend : 0.0f) * (cabOn ? 1.0f : 0.0f) };
    const float sc = front.getWidth() / 340.0f;

    for (int column = 0; column < 2; ++column)
    {
        const float cx = front.getX() + (column == 0 ? 97.0f : 243.0f) * sc;
        const float gl = glow[column];

        for (int row = 0; row < 2; ++row)
        {
            const float cy = front.getY() + (row == 0 ? 104.0f : 268.0f) * sc;

            if (gl > 0.01f)
            {
                const float reach = (52.0f + gl * 16.0f) * sc;
                g.setGradientFill (juce::ColourGradient (fd::ember().withAlpha (gl * 0.5f), cx, cy, fd::ember().withAlpha (0.0f), cx + reach, cy, true));
                g.fillEllipse (cx - reach, cy - reach, reach * 2.0f, reach * 2.0f);
            }
            else
            {
                g.setColour (juce::Colours::black.withAlpha (cabOn ? 0.55f : 0.45f));
                g.fillEllipse (cx - 62.0f * sc, cy - 62.0f * sc, 124.0f * sc, 124.0f * sc);
            }
        }

        const juce::String label = column == 0 ? juce::String ("IR 1") : (second ? juce::String ("IR 2") : juce::String ("IR 2  empty"));
        fd::drawCaptionPill (g, juce::Rectangle<float> (0.0f, 0.0f).withCentre ({ cx, front.getY() + 186.0f * sc }), label, true);
    }

    if (shownBypassed)
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (front.reduced (3.0f), 10.0f);
        fd::drawCaptionPill (g, juce::Rectangle<float> (0.0f, 0.0f).withCentre ({ front.getCentreX(), front.getY() + 34.0f }), "Bypassed: the profile has its own cab", true);
    }

    if (dropping)
    {
        g.setColour (fd::goldHi());
        g.drawRoundedRectangle (front.reduced (3.0f), 10.0f, 2.5f);
    }

    // Quiet dark side panels, one for each slot, next to the speakers it drives.
    for (int slot = 0; slot < 2; ++slot)
    {
        const auto area = slotPanel[(size_t) slot];
        g.setColour (juce::Colour (0xff101011));
        g.fillRoundedRectangle (area, 10.0f);
        g.setColour (juce::Colour (0xff2a2a2e));
        g.drawRoundedRectangle (area.reduced (0.5f), 10.0f, 1.0f);
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::Bold, 14.0f, 0.1f));
        g.drawText (slot == 0 ? "IR 1" : "IR 2", juce::Rectangle<float> (area.getX() + 16.0f, area.getY() + 10.0f, 60.0f, 24.0f), juce::Justification::centredLeft);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::SemiBold, 12.0f, 0.1f));
        g.drawText (slot == 0 ? "left two speakers" : "right two speakers", juce::Rectangle<float> (area.getRight() - 196.0f, area.getY() + 10.0f, 180.0f, 24.0f), juce::Justification::centredRight);
    }

    // The cabinet's response, under the IR 1 panel; the drop hint under the IR 2 panel.
    const auto value = [this] (int i) { return (double) knobs[(size_t) i]->getValue(); };
    const double lcut = value (5), hcut = value (6), position = value (3), distance = value (4);
    fd::drawCurveGlass (g, curveGlass, "Cabinet response", [=] (double f)
    {
        const auto bell = [] (double ff, double fc, double w) { return std::exp (-std::pow (std::log (ff / fc), 2.0) / (2.0 * w * w)); };
        const double lc = 20.0 * std::pow (25.0, lcut / 10.0), hc = 20000.0 * std::pow (0.05, 1.0 - hcut / 10.0);
        const double hp = 1.0 / std::sqrt (1.0 + std::pow (lc * 2.2 / f, 4.0)), lp = 1.0 / std::sqrt (1.0 + std::pow (f / juce::jmin (hc, 7500.0), 4.0));
        return 20.0 * std::log10 (juce::jmax (1.0e-3, hp * lp)) + 3.0 * bell (f, 2500.0, 0.4) + (position - 5.0) * 1.2 * bell (f, 5000.0, 0.6) - (distance - 5.0) * 0.8;
    }, 24.0, 5);

    g.setColour (dropping ? fd::goldHi() : fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f, 0.1f));
    g.drawFittedText (dropping ? "Let go to add these impulse responses" : "Drop impulse response .wav files, or a folder of them, anywhere on this page.", hintArea.toNearestInt(), juce::Justification::topLeft, 3);

    // The seven cabinet knobs sit under "MIX AND VOICING"; Space, after a gap, under "ROOM" with the name of the room that is in use.
    const float mixCentre = (float) getWidth() * 0.5f - 64.0f, roomCentre = (float) getWidth() * 0.5f + 3.5f * 128.0f;
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.2f));
    g.drawText ("MIX AND VOICING", juce::Rectangle<float> (mixCentre - 100.0f, 444.0f, 200.0f, 16.0f), juce::Justification::centred);
    g.drawText ("ROOM", juce::Rectangle<float> (roomCentre - 50.0f, 444.0f, 100.0f, 16.0f), juce::Justification::centred);
    g.setColour (juce::Colour (0xff2a2a2e));
    g.fillRect (juce::Rectangle<float> (60.0f, 452.0f, mixCentre - 60.0f - 104.0f, 1.0f));
    g.fillRect (juce::Rectangle<float> (mixCentre + 104.0f, 452.0f, roomCentre - 56.0f - (mixCentre + 104.0f) - 8.0f, 1.0f));
    g.fillRect (juce::Rectangle<float> (roomCentre + 56.0f, 452.0f, (float) getWidth() - 60.0f - (roomCentre + 56.0f), 1.0f));

    const int roomSource = processor.getSpaceRoomSource();
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 11.0f, 0.05f));
    g.drawFittedText (roomSource == 1 ? "your room.wav" : roomSource == 2 ? "ToneGrid's room" : "built-in room", juce::Rectangle<float> (roomCentre - 80.0f, 607.0f, 160.0f, 16.0f).toNearestInt(), juce::Justification::centred, 1);
}

void CabPage::resized()
{
    const float cw = 388.0f, ch = cw * 372.0f / 340.0f;
    front = juce::Rectangle<float> (cw, ch).withCentre ({ (float) getWidth() * 0.5f, 6.0f + ch * 0.5f });

    const float pw = 352.0f, ph = 140.0f, sideGap = 22.0f;
    slotPanel[0] = { front.getX() - sideGap - pw, 14.0f, pw, ph };
    slotPanel[1] = { front.getRight() + sideGap, 14.0f, pw, ph };
    panelArea = slotPanel[0].getUnion (slotPanel[1]).toNearestInt();

    const auto row = [&] (int slot, juce::ComboBox& list, juce::TextButton& a, juce::TextButton& b, juce::TextButton& c, juce::TextButton& d, juce::TextButton& e)
    {
        const auto p = slotPanel[(size_t) slot];
        list.setBounds (juce::Rectangle<float> (p.getX() + 16.0f, p.getY() + 42.0f, pw - 32.0f, 40.0f).toNearestInt());
        prevIr[slot].setBounds (juce::Rectangle<float> (p.getX() + 16.0f, p.getY() + 94.0f, 52.0f, 34.0f).toNearestInt());
        nextIr[slot].setBounds (juce::Rectangle<float> (p.getX() + 76.0f, p.getY() + 94.0f, 52.0f, 34.0f).toNearestInt());

        for (auto* button : { &a, &b, &c, &d, &e })
        {
            button->setBounds (0, 0, 0, 0);
            button->setVisible (false);
        }
    };

    row (0, irList1, removeIr1, manageIr1, addIr1, loadIr1, builtinIr);
    row (1, irList2, removeIr2, manageIr2, addIr2, loadIr2, clearIr2);

    // Under the IR 1 panel: the response curve. Under the IR 2 panel: the On switch, a status line and the drop hint.
    curveGlass = { slotPanel[0].getX(), 170.0f, pw, 250.0f };
    onButton.setBounds (juce::Rectangle<float> (slotPanel[1].getX(), 178.0f, 150.0f, 36.0f).toNearestInt());
    irStatus.setBounds (juce::Rectangle<float> (slotPanel[1].getX(), 226.0f, pw, 40.0f).toNearestInt());
    hintArea = { slotPanel[1].getX(), 292.0f, pw, 54.0f };
    useAnyway.setBounds (juce::Rectangle<int> ((int) front.getCentreX() - 90, (int) front.getBottom() - 56, 180, 30));

    // The seven knobs in a row under the cabinet, then Space at the right end.
    const float step = 128.0f, midX = (float) getWidth() * 0.5f;

    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i]->setBox (juce::Rectangle<float> (84.0f, 84.0f).withCentre ({ midX + ((float) i - 3.5f) * step, 506.0f }));

    spaceKnob->setBox (juce::Rectangle<float> (84.0f, 84.0f).withCentre ({ midX + 3.5f * step, 506.0f }));
}

//==============================================================================
std::function<juce::String (double)> knobFormatFor (const juce::String& parameterId) { return formatFor (parameterId); }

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
    repaint (referenceArea.toNearestInt());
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

namespace
{
void paintPlate (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    flatPlate (g, bounds.toFloat());
}

// Text with a soft glow round it.
void drawGlowText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification j, juce::Colour colour, juce::Colour glow, float radius)
{
    g.setColour (glow);

    for (int i = 0; i < 12; ++i)
    {
        const float a = (float) i * juce::MathConstants<float>::twoPi / 12.0f;
        g.drawText (text, area.translated (std::cos (a) * radius, std::sin (a) * radius), j, false);
    }

    g.setColour (colour);
    g.drawText (text, area, j, false);
}
}

void TunerPanel::paint (juce::Graphics& g)
{
    paintPlate (g, getLocalBounds());
    fd::drawGlass (g, glass);

    const bool inTune = reading.valid && std::abs (reading.cents) < 5.0f;
    const float gx = glass.getX(), gy = glass.getY(), gw = glass.getWidth();

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText (juce::String::fromUTF8 ("Tuner \xc2\xb7 output is muted while this is open"), juce::Rectangle<float> (gx + 16.0f, gy + 10.0f, 500.0f, 20.0f), juce::Justification::centredLeft, false);

    // The note, large, with its octave beside it.
    if (reading.valid)
    {
        const juce::String name (amp::fx::Tuner::noteName (reading.midiNote));
        const juce::String octave (reading.midiNote / 12 - 1);
        const auto big = fd::font (fd::Face::Bold, 150.0f);
        const auto small = fd::font (fd::Face::SemiBold, 40.0f);
        const float nameW = fd::textWidth (big, name), octW = fd::textWidth (small, octave), total = nameW + 6.0f + octW;
        const float x0 = gx + (gw - total) * 0.5f, baseline = gy + 191.0f;

        g.setFont (big);

        for (int ring = 1; ring <= 3; ++ring)
            for (int i = 0; i < 12; ++i)
            {
                const float a = (float) i * juce::MathConstants<float>::twoPi / 12.0f, r = (float) ring * 8.0f;
                g.setColour (juce::Colour (0xffff8c1e).withAlpha (0.018f));
                g.drawSingleLineText (name, juce::roundToInt (x0 + std::cos (a) * r), juce::roundToInt (baseline + std::sin (a) * r));
            }

        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff0b8), 0.0f, baseline - 150.0f, juce::Colour (0xff8a5f17), 0.0f, baseline, false));
        g.drawSingleLineText (name, juce::roundToInt (x0), juce::roundToInt (baseline));
        g.setFont (small);
        g.setColour (juce::Colour (0xfff4d584));
        g.drawSingleLineText (octave, juce::roundToInt (x0 + nameW + 6.0f), juce::roundToInt (baseline));
    }

    // The scale: a mark every two cents, a longer one every twenty, a white one at zero; a needle that follows the pitch.
    const float sx = gx + 60.0f, sw = gw - 120.0f, base = gy + 268.0f + 90.0f - 34.0f;

    for (int i = 0; i <= 50; ++i)
    {
        const int c = i - 25;
        const float x = sx + (float) i / 50.0f * sw;
        const bool centre = c == 0, bigMark = c % 10 == 0;
        g.setColour (centre ? juce::Colours::white : juce::Colour (0xfff4e8c6).withAlpha (0.35f));
        g.fillRoundedRectangle (x - 1.0f, base - (centre ? 56.0f : bigMark ? 44.0f : 20.0f), 2.0f, centre ? 56.0f : bigMark ? 44.0f : 20.0f, 1.0f);
    }

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    const struct { float cents; const char* text; } labels[] = { { -50.0f, "flat" }, { -25.0f, "\xe2\x88\x92" "25" }, { 0.0f, "in tune" }, { 25.0f, "+25" }, { 50.0f, "sharp" } };

    for (const auto& l : labels)
        g.drawText (juce::String::fromUTF8 (l.text), juce::Rectangle<float> (sx + (l.cents + 50.0f) / 100.0f * sw - 50.0f, gy + 268.0f + 90.0f - 20.0f, 100.0f, 16.0f), juce::Justification::centred, false);

    if (reading.valid)
    {
        const float x = sx + (juce::jlimit (-50.0f, 50.0f, shownCents) + 50.0f) / 100.0f * sw;
        const auto needle = juce::Rectangle<float> (6.0f, 70.0f).withCentre ({ x, gy + 268.0f + 90.0f - 26.0f - 35.0f });
        g.setColour (fd::lampOn().withAlpha (0.3f));
        g.fillRoundedRectangle (needle.expanded (7.0f), 9.0f);
        g.setColour (inTune ? juce::Colour (0xffffd9c4) : fd::lampOn());
        g.fillRoundedRectangle (needle, 3.0f);
    }

    // Frequency, lamps and cents.
    const float rowY = gy + glass.getHeight() - 22.0f - 30.0f;
    const auto numbers = fd::font (fd::Face::Bold, 22.0f);
    g.setFont (numbers);

    const juce::String freq = reading.valid ? juce::String (reading.frequencyHz, 1) + " Hz" : juce::String ("Play a string");
    const juce::String cents = ! reading.valid ? juce::String() : inTune ? juce::String ("in tune")
                                                                          : juce::String (juce::roundToInt (std::abs (reading.cents))) + " cents " + (reading.cents < 0.0f ? "flat" : "sharp");
    const float lampsW = 5.0f * 26.0f + 4.0f * 10.0f, cx = gx + gw * 0.5f;
    g.setColour (fd::cream());
    g.drawText (freq, juce::Rectangle<float> (cx - lampsW * 0.5f - 30.0f - 220.0f, rowY, 220.0f, 30.0f), juce::Justification::centredRight, false);
    g.setColour (fd::goldHi());
    g.drawText (cents, juce::Rectangle<float> (cx + lampsW * 0.5f + 30.0f, rowY, 260.0f, 30.0f), juce::Justification::centredLeft, false);

    int lit = -1;

    if (reading.valid)
        lit = reading.cents < -25.0f ? 0 : reading.cents < -5.0f ? 1 : reading.cents <= 5.0f ? 2 : reading.cents <= 25.0f ? 3 : 4;

    for (int i = 0; i < 5; ++i)
    {
        const auto lamp = juce::Rectangle<float> (26.0f, 10.0f).withPosition (cx - lampsW * 0.5f + (float) i * 36.0f, rowY + 10.0f);

        if (i == lit)
        {
            g.setColour (fd::lampOn().withAlpha (0.35f));
            g.fillRoundedRectangle (lamp.expanded (4.0f), 7.0f);
        }

        g.setColour (i == lit ? fd::lampOn() : juce::Colour (0xff1c1912));
        g.fillRoundedRectangle (lamp, 5.0f);
    }

    // The concert pitch between the minus and plus buttons.
    fd::drawGlass (g, referenceArea);
    drawGlowText (g, "A = " + juce::String (juce::roundToInt (referenceHz)) + " Hz", referenceArea, juce::Justification::centred, fd::cream(), fd::gold().withAlpha (0.05f), 6.0f);
}

void TunerPanel::resized()
{
    const auto at = [] (float x, float y, float w, float h) { return juce::Rectangle<float> (x - 28.0f, y - 218.0f, w, h); };

    glass = at (72.0f, 246.0f, 1056.0f, 428.0f);
    lower.setBounds (at (398.0f, 730.0f, 56.0f, 38.0f).toNearestInt());
    higher.setBounds (at (746.0f, 730.0f, 56.0f, 38.0f).toNearestInt());
    referenceArea = at (470.0f, 722.0f, 260.0f, 54.0f);
}

//==============================================================================
Stepper::Stepper (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterId, const juce::String& label, std::function<juce::String (int)> formatter)
    : labelText (label), format (std::move (formatter))
{
    parameter = apvts.getParameter (parameterId);
    jassert (parameter != nullptr);

    for (auto* b : { &minus, &plus })
    {
        b->setConnectedEdges (0);
        b->setRepeatSpeed (400, 70);
        addAndMakeVisible (*b);
    }

    minus.setTitle (label + " down");
    plus.setTitle (label + " up");
    minus.onClick = [this] { nudge (-1); };
    plus.onClick = [this] { nudge (1); };

    attachment = std::make_unique<juce::ParameterAttachment> (*parameter, [this] (float v) { value = juce::roundToInt (v); repaint(); });
    attachment->sendInitialUpdate();
}

void Stepper::nudge (int by)
{
    const auto range = parameter->getNormalisableRange();
    attachment->setValueAsCompleteGesture ((float) juce::jlimit ((int) range.start, (int) range.end, value + by));
}

void Stepper::resized()
{
    auto r = getLocalBounds().withTrimmedTop (22);
    minus.setBounds (r.removeFromLeft (38));
    plus.setBounds (r.removeFromRight (38));
    readout = r.reduced (6, 0).toFloat();
}

void Stepper::paint (juce::Graphics& g)
{
    if (dimmed)
        g.setOpacity (0.45f);

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText (labelText, getLocalBounds().removeFromTop (18), juce::Justification::centred, false);
    fd::drawReadout (g, readout, format (value), 17.0f);
}

//==============================================================================
MetronomePanel::MetronomePanel (AmpProcessor& p) : processor (p)
{
    bpmKnob = std::make_unique<fd::Knob> (p.apvts, "metro.bpm", "Tempo", [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; });
    beatsKnob = std::make_unique<fd::Knob> (p.apvts, "metro.beats", "Beats in a bar", [] (double v) { return juce::String (juce::roundToInt (v)); });
    levelKnob = std::make_unique<fd::Knob> (p.apvts, "metro.level", "Click level");
    bpmKnob->setXL (true);
    for (auto* knob : { bpmKnob.get(), beatsKnob.get(), levelKnob.get() })
        knob->setSkin (fd::Skin::Black);

    for (auto* knob : { bpmKnob.get(), beatsKnob.get(), levelKnob.get() })
        addAndMakeVisible (*knob);

    stepStepper = std::make_unique<Stepper> (p.apvts, "metro.step", "Faster by", [] (int v) { return "+" + juce::String (v) + " BPM"; });
    everyStepper = std::make_unique<Stepper> (p.apvts, "metro.every", "Every", [] (int v) { return juce::String (v) + (v == 1 ? " bar" : " bars"); });
    topStepper = std::make_unique<Stepper> (p.apvts, "metro.top", "Up to", [] (int v) { return juce::String (v) + " BPM"; });
    stepStepper->setTooltip ("How many BPM faster the click gets at each step");
    everyStepper->setTooltip ("How many bars it plays at each tempo before the next step");
    topStepper->setTooltip ("The tempo where it stops getting faster");

    subdivStepper = std::make_unique<Stepper> (p.apvts, "metro.subdiv", "Click between beats", [] (int v)
    {
        static const char* names[] = { "Beats only", "Eighths", "Triplets", "Sixteenths" };
        return juce::String (names[juce::jlimit (0, 3, v)]);
    });
    playStepper = std::make_unique<Stepper> (p.apvts, "metro.playbars", "Click for", [] (int v) { return juce::String (v) + (v == 1 ? " bar" : " bars"); });
    silentStepper = std::make_unique<Stepper> (p.apvts, "metro.silentbars", "Then silent for", [] (int v) { return juce::String (v) + (v == 1 ? " bar" : " bars"); });
    subdivStepper->setTooltip ("Add quieter clicks between the beats: eighths, triplets or sixteenths. Only for this page's Start; the Record count-in is unaffected.");
    playStepper->setTooltip ("How many bars the click plays before it drops out");
    silentStepper->setTooltip ("How many bars it stays silent before the click comes back. The beats are still counted, so you have to keep the time");

    for (auto* s : { stepStepper.get(), everyStepper.get(), topStepper.get(), subdivStepper.get(), playStepper.get(), silentStepper.get() })
        addAndMakeVisible (*s);

    dropoutButton.setClickingTogglesState (true);
    dropoutButton.getProperties().set ("chip", true);
    dropoutButton.setTooltip ("Practise keeping time: the click plays some bars and then drops out for some, again and again. Only for this page's Start; the Record count-in is unaffected.");
    dropoutAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "metro.dropout", dropoutButton);
    addAndMakeVisible (dropoutButton);

    trainerButton.setClickingTogglesState (true);
    trainerButton.getProperties().set ("chip", true);
    trainerButton.setTooltip ("Start at the Tempo above and go faster by a set amount every few bars, until the top tempo. Only for this page's Start; the Record count-in is unaffected.");
    trainerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "metro.trainer", trainerButton);
    addAndMakeVisible (trainerButton);

    startButton.setClickingTogglesState (true);
    startButton.getProperties().set ("accent", true);
    startButton.onClick = [this] { processor.setMetronomeRunning (startButton.getToggleState()); startButton.setButtonText (startButton.getToggleState() ? "Stop" : "Start"); };
    addAndMakeVisible (startButton);

    tapButton.onClick = [this] { tap(); };
    tapButton.setTooltip ("Tap the beat to set the tempo");
    addAndMakeVisible (tapButton);

    accentButton.setClickingTogglesState (true);
    accentButton.getProperties().set ("chip", true);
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

juce::String MetronomePanel::trainerSummary (juce::String& second) const
{
    const auto value = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
    const bool on = value ("metro.trainer") > 0.5f;
    const int start = juce::roundToInt (value ("metro.bpm")), step = juce::roundToInt (value ("metro.step")),
              every = juce::roundToInt (value ("metro.every")), top = juce::jmax (start, juce::roundToInt (value ("metro.top")));

    if (! on)
    {
        second = "Switch it on to climb from the Tempo";
        return "Off";
    }

    if (trainerBar > 0 && processor.isMetronomeRunning())
    {
        const int now = juce::roundToInt (liveBpm);

        if (now >= top)
        {
            second = "Bar " + juce::String (trainerBar) + ", at the top";
            return juce::String (now) + " BPM";
        }

        const int left = every - (trainerBar - 1) % every;
        const int next = juce::jmin (top, now + step);
        second = "Bar " + juce::String (trainerBar) + ", " + juce::String (next) + " BPM in " + juce::String (left) + (left == 1 ? " bar" : " bars");
        return juce::String (now) + " BPM";
    }

    const int steps = start >= top ? 0 : (top - start + step - 1) / step;
    second = steps == 0 ? "Top is not above the Tempo" : juce::String (steps) + (steps == 1 ? " step" : " steps") + ", " + juce::String (steps * every) + " bars to the top";
    return juce::String (start) + " to " + juce::String (top);
}

juce::String MetronomePanel::dropoutSummary (juce::String& second) const
{
    const auto value = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
    const bool on = value ("metro.dropout") > 0.5f;
    const int play = juce::roundToInt (value ("metro.playbars")), silent = juce::roundToInt (value ("metro.silentbars"));
    const auto bars = [] (int n) { return juce::String (n) + (n == 1 ? " bar" : " bars"); };

    if (! on)
    {
        second = "Switch it on to practise holding the time with no click";
        return "Off";
    }

    if (dropPos > 0 && processor.isMetronomeRunning())
    {
        if (dropPos <= play)
        {
            const int left = play - dropPos + 1;
            second = "Click, silent in " + bars (left);
            return "Click";
        }

        const int left = play + silent - dropPos + 1;
        second = "Click returns in " + bars (left);
        return "Silent";
    }

    second = "Then " + bars (silent) + " with no click, and again";
    return bars (play) + " on";
}

void MetronomePanel::timerCallback()
{
    const bool running = processor.isMetronomeRunning();
    const int b = running ? processor.getMetronomeBeat() : 0;
    const int inBar = juce::roundToInt (processor.apvts.getRawParameterValue ("metro.beats")->load());
    const int tb = running ? processor.getTrainerBar() : 0;
    const float bpmNow = running ? processor.getMetronomeBpm() : 0.0f;
    const bool trainerOn = processor.apvts.getRawParameterValue ("metro.trainer")->load() > 0.5f;
    const bool dropoutOn = processor.apvts.getRawParameterValue ("metro.dropout")->load() > 0.5f;
    const int dp = running ? processor.getMetronomeDropoutPosition() : 0;

    for (auto* s : { stepStepper.get(), everyStepper.get(), topStepper.get() })
        s->setDimmed (! trainerOn);

    for (auto* s : { playStepper.get(), silentStepper.get() })
        s->setDimmed (! dropoutOn);

    subdivStepper->setDimmed (juce::roundToInt (processor.apvts.getRawParameterValue ("metro.subdiv")->load()) == 0);

    if (dp != dropPos)
    {
        dropPos = dp;
        repaint (dropoutBand.toNearestInt());
    }

    if (b != beat || inBar != beatsInBar)
    {
        beat = b;
        beatsInBar = inBar;
        repaint (glass.toNearestInt());
    }

    if (tb != trainerBar || bpmNow != liveBpm)
    {
        trainerBar = tb;
        liveBpm = bpmNow;
        repaint (trainerBand.toNearestInt());
    }
    else
    {
        // The summary also follows the knobs, so look again a few times a second.
        if (++ticks % 8 == 0)
        {
            repaint (trainerBand.toNearestInt());
            repaint (dropoutBand.toNearestInt());
        }
    }

    if (startButton.getToggleState() != processor.isMetronomeRunning())
    {
        startButton.setToggleState (processor.isMetronomeRunning(), juce::dontSendNotification);
        startButton.setButtonText (processor.isMetronomeRunning() ? "Stop" : "Start");
    }
}

void MetronomePanel::paint (juce::Graphics& g)
{
    paintPlate (g, getLocalBounds());
    fd::drawGlass (g, glass);

    // Dark glass behind the controls, so no text sits on the flames.
    {
        const juce::Rectangle<float> r (28.0f, 287.0f, 1088.0f, 273.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xf0050403), 0.0f, r.getY(), juce::Colour (0xf0120d06), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (fd::gold().withAlpha (0.55f));
        g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    }

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText ("Beat", juce::Rectangle<float> (glass.getX() + 16.0f, glass.getY() + 10.0f, 200.0f, 20.0f), juce::Justification::centredLeft, false);

    // One lamp a beat, 60 px with 22 between, centred; the first is the accent.
    const int count = juce::jlimit (1, 12, beatsInBar);
    const float d = count > 8 ? 36.0f : 46.0f, gap = count > 8 ? 10.0f : 20.0f;
    const float total = d * (float) count + gap * (float) (count - 1);
    float x = glass.getCentreX() - total * 0.5f;
    const float y = glass.getY() + 30.0f;

    for (int i = 1; i <= count; ++i, x += d + gap)
    {
        const auto r = juce::Rectangle<float> (x, y, d, d);
        const bool lit = beat == i, accent = i == 1;
        g.setColour (juce::Colour (0xff0d0e11));
        g.fillEllipse (r.expanded (5.0f));

        if (lit)
        {
            const float reach = d * (accent ? 1.0f : 0.8f);
            g.setGradientFill (juce::ColourGradient ((accent ? juce::Colour (0xffffaa55) : fd::lampOn()).withAlpha (0.7f), r.getCentreX(), r.getCentreY(),
                                                     juce::Colours::transparentBlack, r.getCentreX() + reach, r.getCentreY(), true));
            g.fillEllipse (r.expanded (reach * 0.7f));
        }

        g.setGradientFill (lit ? (accent ? juce::ColourGradient (juce::Colours::white, r.getX() + d * 0.4f, r.getY() + d * 0.3f, juce::Colour (0xffff7a2a), r.getRight(), r.getBottom(), true)
                                         : juce::ColourGradient (juce::Colour (0xfffff1e8), r.getX() + d * 0.4f, r.getY() + d * 0.3f, juce::Colour (0xff8a1608), r.getRight(), r.getBottom(), true))
                               : juce::ColourGradient (juce::Colour (0xff26282d), r.getX() + d * 0.4f, r.getY() + d * 0.3f, juce::Colour (0xff0a0b0d), r.getRight(), r.getBottom(), true));
        g.fillEllipse (r);
        if (! lit)
        {
            g.setColour (fd::gold().withAlpha (0.55f));
            g.drawEllipse (r.reduced (1.0f), 2.0f);
        }
    }

    // The bands along the bottom of the glass: a rule, then what the speed trainer or the silent bars will do or are doing.
    const auto drawBand = [&] (const juce::Rectangle<float>& band, bool on, bool live, const juce::String& first, const juce::String& second)
    {
        g.setColour (fd::gold().withAlpha (0.25f));
        g.fillRect (juce::Rectangle<float> (band.getX() + 14.0f, band.getY(), band.getWidth() - 28.0f, 1.0f));

        const auto text = juce::Rectangle<float> (band.getRight() - 224.0f, band.getY() + 5.0f, 210.0f, 72.0f);

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
        g.drawText (live ? "Now" : "Plan", text.withHeight (16.0f), juce::Justification::centredLeft, false);

        g.setColour (on ? fd::goldHi() : fd::creamDim());
        g.setFont (fd::font (fd::Face::Bold, 21.0f));
        g.drawText (first, text.withTrimmedTop (17.0f).withHeight (28.0f), juce::Justification::centredLeft, false);

        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 12.0f));
        g.drawFittedText (second, text.withTrimmedTop (46.0f).withHeight (26.0f).toNearestInt(), juce::Justification::topLeft, 2);
    };

    {
        juce::String second;
        const auto first = trainerSummary (second);
        const bool on = processor.apvts.getRawParameterValue ("metro.trainer")->load() > 0.5f;
        drawBand (trainerBand, on, trainerBar > 0 && on && processor.isMetronomeRunning(), first, second);
    }

    {
        juce::String second;
        const auto first = dropoutSummary (second);
        const bool on = processor.apvts.getRawParameterValue ("metro.dropout")->load() > 0.5f;
        drawBand (dropoutBand, on, dropPos > 0 && on && processor.isMetronomeRunning(), first, second);
    }
}

void MetronomePanel::resized()
{
    const auto at = [] (float x, float y, float w, float h) { return juce::Rectangle<float> (x - 28.0f, y - 218.0f, w, h); };

    // The glass: the beat lights (and the subdivision control) on top, then the speed trainer, then the silent bars.
    glass = at (72.0f, 246.0f, 1056.0f, 242.0f);
    subdivStepper->setBounds (at (922.0f, 254.0f, 190.0f, 66.0f).toNearestInt());
    trainerBand = at (72.0f, 330.0f, 1056.0f, 78.0f);
    trainerButton.setBounds (at (102.0f, 351.0f, 190.0f, 40.0f).toNearestInt());
    stepStepper->setBounds (at (318.0f, 338.0f, 176.0f, 66.0f).toNearestInt());
    everyStepper->setBounds (at (512.0f, 338.0f, 176.0f, 66.0f).toNearestInt());
    topStepper->setBounds (at (706.0f, 338.0f, 176.0f, 66.0f).toNearestInt());
    dropoutBand = at (72.0f, 408.0f, 1056.0f, 78.0f);
    dropoutButton.setBounds (at (102.0f, 429.0f, 190.0f, 40.0f).toNearestInt());
    playStepper->setBounds (at (318.0f, 416.0f, 176.0f, 66.0f).toNearestInt());
    silentStepper->setBounds (at (512.0f, 416.0f, 176.0f, 66.0f).toNearestInt());

    const float dy = 12.0f;   // the controls below sit a little lower to make room for the second band
    bpmKnob->setBox (at (135.5f, 508.0f + dy, 190.0f, 190.0f));
    beatsKnob->setBox (at (457.0f, 543.0f + dy, 130.0f, 130.0f));
    levelKnob->setBox (at (703.5f, 543.0f + dy, 130.0f, 130.0f));
    startButton.setBounds (at (901.5f, 551.5f + dy, 226.5f, 56.0f).toNearestInt());
    tapButton.setBounds (at (901.5f, 619.5f + dy, 226.5f, 44.0f).toNearestInt());
    accentButton.setBounds (at (901.5f, 675.5f + dy, 226.5f, 34.0f).toNearestInt());
}

//==============================================================================
constexpr int PlayAlongPanel::speedValues[7];
constexpr int PlayAlongPanel::barLoopCounts[4];

namespace
{
juce::String clock (double seconds)
{
    const int total = juce::jmax (0, (int) seconds);
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}
}

PlayAlongPanel::PlayAlongPanel (AmpProcessor& p) : processor (p)
{
    openButton.setTooltip ("Choose a song or backing track to play along with (or drop a file here). WAV, AIFF, FLAC or OGG, up to 10 minutes.");
    openButton.onClick = [this] { openChooser(); };
    removeButton.setTooltip ("Take the track out of memory");
    removeButton.onClick = [this] { processor.clearPlayAlong(); restartBarCounter(); notice = {}; repaint(); };
    playButton.getProperties().set ("accent", true);
    playButton.onClick = [this] { togglePlay(); };
    rewindButton.setTooltip ("Back to the start of the loop (or the start of the track)");
    rewindButton.onClick = [this]
    {
        auto& player = processor.getPlayAlong();
        player.seek (player.isLooping() ? player.getLoopStart() : 0.0);
    };
    back5Button.setTooltip ("Skip back 5 seconds (Left arrow; Shift for 1 second). Inside a loop it stays inside the loop.");
    back5Button.onClick = [this] { processor.getPlayAlong().skip (-5.0); };
    fwd5Button.setTooltip ("Skip forward 5 seconds (Right arrow; Shift for 1 second). Inside a loop it goes round to the start of the loop.");
    fwd5Button.onClick = [this] { processor.getPlayAlong().skip (5.0); };
    loopButton.setClickingTogglesState (true);
    loopButton.getProperties().set ("chip", true);
    loopButton.setTooltip ("Repeat the passage you dragged across on the picture (or the whole track if you have not chosen one)");
    loopButton.onClick = [this]
    {
        auto& player = processor.getPlayAlong();

        if (loopButton.getToggleState() && player.getLoopEnd() <= player.getLoopStart() + 0.5)
            player.setLoop (true, 0.0, player.getLength());
        else
            player.setLoop (loopButton.getToggleState(), player.getLoopStart(), player.getLoopEnd());
    };
    clearLoopButton.setTooltip ("Forget the passage: the loop covers the whole track");
    clearLoopButton.onClick = [this] { auto& player = processor.getPlayAlong(); player.setLoop (player.isLooping(), 0.0, player.getLength()); repaint(); };

    for (int i = 0; i < 7; ++i)
    {
        auto& chip = speedChips[i];
        chip.setButtonText (juce::String (speedValues[i]) + "%");
        chip.setClickingTogglesState (false);
        chip.getProperties().set ("chip", true);
        chip.setTooltip ("Play at " + juce::String (speedValues[i]) + "% of the speed. The pitch stays where it is.");
        chip.onClick = [this, i] { chooseSpeed (speedValues[i]); };
        addAndMakeVisible (chip);
    }

    barTempoDown.setTooltip ("Song tempo down by 1 BPM (the bar counter uses it)");
    barTempoDown.onClick = [this] { setBarTempo (std::round (processor.getBarCounter().bpm) - 1.0); };
    barTempoUp.setTooltip ("Song tempo up by 1 BPM (the bar counter uses it)");
    barTempoUp.onClick = [this] { setBarTempo (std::round (processor.getBarCounter().bpm) + 1.0); };
    barTap.setTooltip ("Tap the song's beat (two taps or more) to set its tempo for the bar counter");
    barTap.onClick = [this]
    {
        const double bpm = barTapper.tap (juce::Time::getMillisecondCounterHiRes() * 0.001);

        if (bpm > 0.0)
            setBarTempo (std::round (bpm));
    };
    barMark.setTooltip ("Press on the song's first beat (or pause on it): the counter calls this bar 1, beat 1");
    barMark.onClick = [this] { processor.getBarCounter().firstBeat = processor.getPlayAlong().getPosition(); processor.rememberBarCounter (processor.getPlayAlongFile()); repaint(); };
    barBeats.setTooltip ("How many beats are in a bar: click to go 2, 3, 4 ... 7 and round again");
    barBeats.onClick = [this]
    {
        auto& counter = processor.getBarCounter();
        counter.setBeatsPerBar (counter.beatsPerBar >= 7 ? 2 : counter.beatsPerBar + 1);
        barBeats.setButtonText (juce::String (counter.beatsPerBar) + " beats");
        processor.rememberBarCounter (processor.getPlayAlongFile());
        repaint();
    };
    barBeats.setButtonText (juce::String (processor.getBarCounter().beatsPerBar) + " beats");

    for (int i = 0; i < 4; ++i)
    {
        auto& chip = barLoop[i];
        chip.setButtonText (juce::String (barLoopCounts[i]) + (barLoopCounts[i] == 1 ? " bar" : " bars"));
        chip.getProperties().set ("chip", true);
        chip.setTooltip ("Loop " + juce::String (barLoopCounts[i]) + (barLoopCounts[i] == 1 ? " bar" : " bars") + " from the start of the bar the song is in now, and turn Loop on");
        chip.onClick = [this, i] { loopBars (barLoopCounts[i]); };
        addAndMakeVisible (chip);
    }

    levelSlider.setColour (juce::Slider::thumbColourId, fd::goldHi());
    levelSlider.setColour (juce::Slider::trackColourId, fd::gold().withAlpha (0.7f));
    levelSlider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff26282d));
    levelSlider.setRange (0.0, 10.0, 0.1);
    levelSlider.setValue (processor.getPlayAlong().getLevel() * 10.0);
    levelSlider.setTooltip ("How loud the track is. It has its own level: the Output knob does not change it.");
    levelSlider.onValueChange = [this] { processor.getPlayAlong().setLevel ((float) levelSlider.getValue() * 0.1f); };

    for (auto* c : std::initializer_list<juce::Component*> { &openButton, &removeButton, &playButton, &rewindButton, &back5Button, &fwd5Button, &loopButton, &clearLoopButton, &levelSlider, &barTempoDown, &barTempoUp, &barTap, &barMark, &barBeats })
        addAndMakeVisible (*c);

    setSpeedChip (juce::roundToInt (processor.getPlayAlong().getSpeed() * 100.0f));
    startTimerHz (20);
}

PlayAlongPanel::~PlayAlongPanel() { stopTimer(); }

void PlayAlongPanel::setSpeedChip (int percent)
{
    shownSpeed = percent;

    for (int i = 0; i < 7; ++i)
        speedChips[i].setToggleState (speedValues[i] == percent, juce::dontSendNotification);
}

void PlayAlongPanel::chooseSpeed (int percent)
{
    processor.getPlayAlong().setSpeed ((float) percent * 0.01f);
    setSpeedChip (percent);
    repaint();
}

void PlayAlongPanel::openChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a track to play along with", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    juce::Component::SafePointer<PlayAlongPanel> self (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [self] (const juce::FileChooser& fc)
    {
        if (self != nullptr && fc.getResult() != juce::File())
            self->load (fc.getResult());
    });
}

juce::String PlayAlongPanel::load (const juce::File& file)
{
    const auto result = processor.loadPlayAlongFile (file);
    notice = result.wasOk() ? juce::String() : result.getErrorMessage();
    processor.getPlayAlong().setLoop (false, 0.0, processor.getPlayAlong().getLength());
    loopButton.setToggleState (false, juce::dontSendNotification);

    if (result.wasOk())   // a track seen before comes back with its tempo, beat 1 and beats in a bar
    {
        processor.recallBarCounter (file);
        barBeats.setButtonText (juce::String (processor.getBarCounter().beatsPerBar) + " beats");
    }
    else
        restartBarCounter();

    shownPosition = -1.0;
    repaint();
    return notice;
}

// A new track starts the counter over: 120 BPM, four beats, beat 1 at the start of the file.
void PlayAlongPanel::restartBarCounter()
{
    processor.getBarCounter() = {};
    barBeats.setButtonText ("4 beats");
}

// Loops `bars` bars from the start of the bar the song is in (the first bar while it is still in the count-in), ending at the end of the track at the latest.
void PlayAlongPanel::loopBars (int bars)
{
    auto& player = processor.getPlayAlong();

    if (! player.hasTrack())
    {
        notice = "Open a track first.";
        repaint();
        return;
    }

    auto& counter = processor.getBarCounter();
    const auto place = counter.locate (player.getPosition());
    const double start = juce::jmax (0.0, counter.startOfBar (place.beforeStart ? 1 : place.bar));
    const double end = juce::jmin (player.getLength(), start + (double) bars * (double) counter.beatsPerBar * counter.secondsPerBeat());

    if (end <= start + 0.05)
    {
        notice = "That bar is at the very end of the track; go back a little first.";
        repaint();
        return;
    }

    notice = {};
    player.setLoop (true, start, end);
    loopButton.setToggleState (true, juce::dontSendNotification);
    repaint();
}

void PlayAlongPanel::setBarTempo (double bpm)
{
    processor.getBarCounter().setBpm (bpm);
    processor.rememberBarCounter (processor.getPlayAlongFile());
    repaint (barArea.toNearestInt());
}

void PlayAlongPanel::togglePlay()
{
    auto& player = processor.getPlayAlong();

    if (! player.hasTrack())
    {
        notice = "Open a track first.";
        repaint();
        return;
    }

    player.setPlaying (! player.isPlaying());
}

bool PlayAlongPanel::handleKey (const juce::KeyPress& key)
{
    auto& player = processor.getPlayAlong();

    if (key.getModifiers().isCommandDown() || key.getModifiers().isAltDown())
        return false;

    const double step = key.getModifiers().isShiftDown() ? 1.0 : 5.0;

    if (key == juce::KeyPress::spaceKey)     { togglePlay(); return true; }
    if (key.getKeyCode() == juce::KeyPress::leftKey)  { if (player.hasTrack()) player.skip (-step); return true; }
    if (key.getKeyCode() == juce::KeyPress::rightKey) { if (player.hasTrack()) player.skip (step);  return true; }
    if (key == juce::KeyPress::homeKey)      { rewindButton.onClick(); return true; }

    if (key.getTextCharacter() == '[' || key.getTextCharacter() == ']')
    {
        if (! player.hasTrack())
            return true;

        const auto loop = amp::fx::PlayAlong::markLoop (player.getPosition(), player.getLength(), player.getLoopStart(), player.getLoopEnd(), key.getTextCharacter() == '[');

        if (loop.second - loop.first >= 0.5)
        {
            player.setLoop (true, loop.first, loop.second);
            loopButton.setToggleState (true, juce::dontSendNotification);
            repaint();
        }

        return true;
    }
    return false;
}

double PlayAlongPanel::timeAtX (float x) const
{
    const double length = processor.getPlayAlong().getLength();
    return length * juce::jlimit (0.0, 1.0, (double) ((x - waveArea.getX()) / waveArea.getWidth()));
}

void PlayAlongPanel::mouseDown (const juce::MouseEvent& e)
{
    dragging = false;
    dragFrom = dragTo = -1.0;

    if (processor.getPlayAlong().hasTrack() && waveArea.contains (e.position))
    {
        downX = e.position.x;
        dragFrom = timeAtX (e.position.x);
    }
}

void PlayAlongPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0.0)
        return;

    if (std::abs (e.position.x - downX) > 5.0f)
    {
        dragging = true;
        dragTo = timeAtX (e.position.x);
        repaint (waveArea.toNearestInt());
    }
}

void PlayAlongPanel::mouseUp (const juce::MouseEvent& e)
{
    auto& player = processor.getPlayAlong();

    if (dragFrom >= 0.0 && player.hasTrack())
    {
        if (dragging)
        {
            const double a = juce::jmin (dragFrom, dragTo), b = juce::jmax (dragFrom, dragTo);

            if (b - a >= 0.5)
            {
                player.setLoop (true, a, b);
                loopButton.setToggleState (true, juce::dontSendNotification);
                player.seek (a);
            }
        }
        else
            player.seek (timeAtX (e.position.x));
    }

    dragging = false;
    dragFrom = dragTo = -1.0;
    repaint();
}

void PlayAlongPanel::timerCallback()
{
    auto& player = processor.getPlayAlong();
    playButton.setButtonText (player.isPlaying() ? "Stop" : "Play");
    removeButton.setEnabled (player.hasTrack());
    clearLoopButton.setEnabled (player.hasTrack() && (player.getLoopStart() > 0.0 || (player.getLoopEnd() > 0.0 && player.getLoopEnd() < player.getLength() - 0.01)));
    loopButton.setToggleState (player.isLooping(), juce::dontSendNotification);

    if (juce::roundToInt (player.getSpeed() * 100.0f) != shownSpeed)
        setSpeedChip (juce::roundToInt (player.getSpeed() * 100.0f));

    const double position = player.getPosition();

    if (std::abs (position - shownPosition) > 0.02 || ! player.isPlaying())
    {
        shownPosition = position;
        repaint();
    }
}

void PlayAlongPanel::resized()
{
    glass = { 44.0f, 28.0f, 1056.0f, 110.0f };
    waveArea = { 64.0f, 176.0f, 1016.0f, 150.0f };
    openButton.setBounds (juce::Rectangle<float> (886.0f, 44.0f, 194.0f, 34.0f).toNearestInt());
    removeButton.setBounds (juce::Rectangle<float> (886.0f, 88.0f, 194.0f, 34.0f).toNearestInt());
    rewindButton.setBounds (juce::Rectangle<float> (64.0f, 376.0f, 56.0f, 44.0f).toNearestInt());
    playButton.setBounds (juce::Rectangle<float> (128.0f, 376.0f, 150.0f, 44.0f).toNearestInt());
    back5Button.setBounds (juce::Rectangle<float> (286.0f, 376.0f, 64.0f, 44.0f).toNearestInt());
    fwd5Button.setBounds (juce::Rectangle<float> (356.0f, 376.0f, 64.0f, 44.0f).toNearestInt());
    loopButton.setBounds (juce::Rectangle<float> (438.0f, 376.0f, 110.0f, 44.0f).toNearestInt());
    clearLoopButton.setBounds (juce::Rectangle<float> (556.0f, 376.0f, 140.0f, 44.0f).toNearestInt());

    for (int i = 0; i < 7; ++i)
        speedChips[i].setBounds (juce::Rectangle<float> (64.0f + 88.0f * (float) i, 482.0f, 80.0f, 40.0f).toNearestInt());

    levelSlider.setBounds (juce::Rectangle<float> (64.0f, 582.0f, 400.0f, 30.0f).toNearestInt());

    // The bar counter, right of the transport buttons: tempo row, then the beat 1 mark and beats in a bar, then the reading.
    barArea = { 720.0f, 356.0f, 360.0f, 268.0f };
    barTempoDown.setBounds (juce::Rectangle<float> (720.0f, 392.0f, 44.0f, 44.0f).toNearestInt());
    barTempoArea = { 770.0f, 392.0f, 120.0f, 44.0f };
    barTempoUp.setBounds (juce::Rectangle<float> (896.0f, 392.0f, 44.0f, 44.0f).toNearestInt());
    barTap.setBounds (juce::Rectangle<float> (948.0f, 392.0f, 132.0f, 44.0f).toNearestInt());
    barMark.setBounds (juce::Rectangle<float> (720.0f, 446.0f, 190.0f, 44.0f).toNearestInt());
    barBeats.setBounds (juce::Rectangle<float> (918.0f, 446.0f, 162.0f, 44.0f).toNearestInt());

    for (int i = 0; i < 4; ++i)
        barLoop[i].setBounds (juce::Rectangle<float> (720.0f + 92.0f * (float) i, 566.0f, 84.0f, 38.0f).toNearestInt());
}

void PlayAlongPanel::paint (juce::Graphics& g)
{
    paintPlate (g, getLocalBounds());
    fd::drawGlass (g, glass);
    auto& player = processor.getPlayAlong();
    const bool has = player.hasTrack();

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText ("Track", juce::Rectangle<float> (glass.getX() + 16.0f, glass.getY() + 10.0f, 300.0f, 20.0f), juce::Justification::centredLeft, false);
    g.setFont (fd::font (fd::Face::Bold, 26.0f));
    g.setColour (has ? fd::goldHi() : fd::creamDim());
    const auto name = has ? processor.getPlayAlongFile().getFileNameWithoutExtension() : juce::String ("no track loaded");
    g.drawText (name, juce::Rectangle<float> (glass.getX() + 16.0f, glass.getY() + 34.0f, 780.0f, 34.0f), juce::Justification::centredLeft, true);
    g.setFont (fd::font (fd::Face::Medium, 15.0f));
    g.setColour (notice.isNotEmpty() ? juce::Colour (0xffe8604c) : fd::cream());
    g.drawText (notice.isNotEmpty() ? notice : has ? clock (player.getPosition()) + " of " + clock (player.getLength()) + "   at " + juce::String (shownSpeed) + "% speed"
                                                   : juce::String ("Open a song or drop a file here; it plays after your sound, and is never in a take."),
                juce::Rectangle<float> (glass.getX() + 16.0f, glass.getY() + 74.0f, 840.0f, 24.0f), juce::Justification::centredLeft, true);

    // The bar counter: its name, the song's tempo, and where the song is now in bars and beats.
    {
        auto& counter = processor.getBarCounter();
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.2f));
        g.drawText ("BAR COUNTER", juce::Rectangle<float> (barArea.getX(), barArea.getY(), barArea.getWidth(), 16.0f), juce::Justification::centredLeft, false);
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::SemiBold, 17.0f));
        g.drawText (juce::String (juce::roundToInt (counter.bpm)) + " BPM", barTempoArea, juce::Justification::centred, false);
        const auto place = counter.locate (player.getPosition());
        const juce::String reading = ! has ? juce::String ("no track") : place.beforeStart ? "Count-in"
                                   : "Bar " + juce::String (place.bar) + "  beat " + juce::String (place.beat);
        g.setColour (has ? fd::goldHi() : fd::creamDim());
        g.setFont (fd::font (fd::Face::Bold, 30.0f));
        g.drawText (reading, juce::Rectangle<float> (barArea.getX(), 498.0f, barArea.getWidth(), 40.0f), juce::Justification::centredLeft, false);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.2f));
        g.drawText ("LOOP FROM THIS BAR", juce::Rectangle<float> (barArea.getX(), 548.0f, barArea.getWidth(), 16.0f), juce::Justification::centredLeft, false);
        g.setFont (fd::font (fd::Face::Medium, 12.0f));
        g.drawFittedText ("Set the tempo (or tap it), pause on the song's first beat, press Beat 1 here.",
                          juce::Rectangle<int> ((int) barArea.getX(), 608, (int) barArea.getWidth(), 30), juce::Justification::topLeft, 2);
    }

    // The picture of the track, on dark glass so no text sits on the flames.
    const auto panel = waveArea.expanded (16.0f, 14.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xf0050403), 0.0f, panel.getY(), juce::Colour (0xf0120d06), 0.0f, panel.getBottom(), false));
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (fd::gold().withAlpha (0.55f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    const auto& peaks = processor.getPlayAlongPeaks();
    const double length = player.getLength();

    if (has && ! peaks.empty() && length > 0.0)
    {
        const auto xOf = [&] (double t) { return waveArea.getX() + (float) (t / length) * waveArea.getWidth(); };

        if (player.isLooping() || dragging)
        {
            const double a = dragging ? juce::jmin (dragFrom, dragTo) : player.getLoopStart();
            const double b = dragging ? juce::jmax (dragFrom, dragTo) : (player.getLoopEnd() > a ? player.getLoopEnd() : length);
            g.setColour (fd::gold().withAlpha (0.22f));
            g.fillRect (juce::Rectangle<float> (xOf (a), waveArea.getY(), xOf (b) - xOf (a), waveArea.getHeight()));
            g.setColour (fd::gold().withAlpha (0.9f));
            g.fillRect (juce::Rectangle<float> (xOf (a) - 1.0f, waveArea.getY(), 2.0f, waveArea.getHeight()));
            g.fillRect (juce::Rectangle<float> (xOf (b) - 1.0f, waveArea.getY(), 2.0f, waveArea.getHeight()));
        }

        const float mid = waveArea.getCentreY();
        const int columns = (int) waveArea.getWidth();
        g.setColour (fd::cream().withAlpha (0.8f));

        for (int c = 0; c < columns; c += 2)
        {
            const auto lo = (size_t) ((long long) c * (long long) peaks.size() / columns);
            const auto hi = juce::jmax (lo + 1, (size_t) ((long long) (c + 2) * (long long) peaks.size() / columns));
            float peak = 0.0f;

            for (size_t i = lo; i < juce::jmin (hi, peaks.size()); ++i)
                peak = juce::jmax (peak, peaks[i]);

            const float h = juce::jmax (1.0f, peak * waveArea.getHeight() * 0.5f);
            g.fillRect (juce::Rectangle<float> (waveArea.getX() + (float) c, mid - h, 1.6f, h * 2.0f));
        }

        g.setColour (juce::Colour (0xffff7a2a));
        g.fillRect (juce::Rectangle<float> (xOf (player.getPosition()) - 1.0f, waveArea.getY() - 6.0f, 2.0f, waveArea.getHeight() + 12.0f));
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 12.0f));
        g.drawText ("Drag across the picture to loop a passage. Click to move the play position. Space plays, Left and Right skip 5 s, [ and ] mark the loop start and end.", juce::Rectangle<float> (waveArea.getX(), waveArea.getBottom() + 12.0f, 1016.0f, 18.0f), juce::Justification::centredLeft, false);

        if (player.isLooping() || dragging)
        {
            const double a = dragging ? juce::jmin (dragFrom, dragTo) : player.getLoopStart();
            const double b = dragging ? juce::jmax (dragFrom, dragTo) : (player.getLoopEnd() > a ? player.getLoopEnd() : length);
            g.setColour (fd::goldHi());
            g.drawText ("Loop " + clock (a) + " to " + clock (b), juce::Rectangle<float> (waveArea.getRight() - 300.0f, waveArea.getBottom() + 12.0f, 300.0f, 18.0f), juce::Justification::centredRight, false);
        }
    }
    else
    {
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 15.0f));
        g.drawText ("The track will show here", waveArea.toNearestInt(), juce::Justification::centred, false);
    }

    g.setColour (fd::goldHi());
    g.setFont (fd::font (fd::Face::Bold, 15.0f));
    g.drawText ("Speed", juce::Rectangle<float> (64.0f, 452.0f, 200.0f, 22.0f), juce::Justification::centredLeft, false);
    g.drawText ("Track level", juce::Rectangle<float> (64.0f, 552.0f, 200.0f, 22.0f), juce::Justification::centredLeft, false);
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::Medium, 13.0f));
    g.drawText ("Slower keeps the pitch.", juce::Rectangle<float> (64.0f, 526.0f, 600.0f, 24.0f), juce::Justification::centredLeft, true);
    g.drawText ("Its own level; the Output knob does not move it. It is not recorded in a take.", juce::Rectangle<float> (64.0f, 614.0f, 640.0f, 22.0f), juce::Justification::centredLeft, true);
}

//==============================================================================
namespace
{
void showMessage (const juce::String& text)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("shred-meOff").withMessage (text).withButton ("OK", 0), [] (int) {});
}
}

//==============================================================================
std::vector<PresetRow> filterPresetRows (const std::vector<PresetRow>& rows, const juce::String& query)
{
    const auto words = juce::StringArray::fromTokens (query.trim().toLowerCase(), " ", "");
    std::vector<PresetRow> out;

    for (const auto& row : rows)
    {
        if (row.heading)
        {
            out.push_back (row);
            continue;
        }

        const auto text = row.text.toLowerCase();
        bool all = true;

        for (const auto& word : words)
            all = all && text.contains (word);

        if (all)
            out.push_back (row);
    }

    // A heading with nothing under it goes.
    std::vector<PresetRow> kept;

    for (size_t i = 0; i < out.size(); ++i)
        if (! out[i].heading || (i + 1 < out.size() && ! out[i + 1].heading))
            kept.push_back (out[i]);

    return kept;
}

bool PresetSearch::Editor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::downKey)  { if (onMove) onMove (1);  return true; }
    if (key == juce::KeyPress::upKey)    { if (onMove) onMove (-1); return true; }
    return juce::TextEditor::keyPressed (key);
}

PresetSearch::PresetSearch (std::vector<PresetRow> allRows, int selectedId, std::function<void (int)> onPick)
    : all (std::move (allRows)), current (selectedId), pick (std::move (onPick))
{
    editor.setTextToShowWhenEmpty ("Type to find a preset", fd::creamDim());
    editor.setFont (fd::font (fd::Face::Medium, 15.0f));
    editor.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0d0d0e));
    editor.setColour (juce::TextEditor::textColourId, fd::cream());
    editor.setColour (juce::TextEditor::outlineColourId, fd::goldLo());
    editor.setColour (juce::TextEditor::focusedOutlineColourId, fd::gold());
    editor.setIndents (10, 7);
    editor.addListener (this);
    editor.onMove = [this] (int by) { move (by); };
    addAndMakeVisible (editor);

    listBox.setRowHeight (30);
    listBox.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff141416));
    listBox.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (listBox);
    type ({});
}

void PresetSearch::parentHierarchyChanged()
{
    if (isShowing())
        editor.grabKeyboardFocus();
}

void PresetSearch::resized()
{
    auto area = getLocalBounds().reduced (8);
    editor.setBounds (area.removeFromTop (34));
    area.removeFromTop (6);
    listBox.setBounds (area);
}

void PresetSearch::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff141416));
}

void PresetSearch::type (const juce::String& query)
{
    rows = filterPresetRows (all, query);
    listBox.updateContent();
    int first = -1, at = -1;

    for (int i = 0; i < (int) rows.size(); ++i)
    {
        if (! rows[(size_t) i].heading && first < 0) first = i;
        if (! rows[(size_t) i].heading && rows[(size_t) i].id == current && at < 0) at = i;
    }

    // With nothing typed the list opens on the preset that is loaded; with a word typed, on the first match.
    const int row = query.trim().isEmpty() && at >= 0 ? at : first;

    if (row >= 0)
    {
        listBox.selectRow (row);
        listBox.scrollToEnsureRowIsOnscreen (row);   // a long list opens with the loaded preset in view, not at the top
    }
    else
        listBox.deselectAllRows();

    listBox.repaint();
}

void PresetSearch::setHint (const juce::String& text)
{
    editor.setTextToShowWhenEmpty (text, fd::creamDim());
}

void PresetSearch::pickSelected()
{
    choose (listBox.getSelectedRow());
}

void PresetSearch::choose (int row)
{
    if (row < 0 || row >= (int) rows.size() || rows[(size_t) row].heading)
        return;

    const int id = rows[(size_t) row].id;

    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();

    if (pick)
        pick (id);
}

void PresetSearch::move (int by)
{
    int row = listBox.getSelectedRow();

    do
        row += by;
    while (row >= 0 && row < (int) rows.size() && rows[(size_t) row].heading);

    if (row >= 0 && row < (int) rows.size())
    {
        listBox.selectRow (row);
        listBox.scrollToEnsureRowIsOnscreen (row);
    }
}

void PresetSearch::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= (int) rows.size())
        return;

    const auto& r = rows[(size_t) row];

    if (r.heading)
    {
        g.setFont (fd::font (fd::Face::Bold, 11.0f, 0.12f));
        g.setColour (fd::creamDim());
        g.drawText (r.text.toUpperCase(), 10, 0, width - 20, height, juce::Justification::bottomLeft, false);
        return;
    }

    if (selected)
    {
        g.setColour (fd::gold().withAlpha (0.22f));
        g.fillRoundedRectangle (2.0f, 1.0f, (float) width - 4.0f, (float) height - 2.0f, 5.0f);
    }

    g.setFont (fd::font (fd::Face::Medium, 15.0f));
    g.setColour (r.id == current ? fd::goldHi() : fd::cream());
    g.drawText (r.text, 12, 0, width - 24, height, juce::Justification::centredLeft, true);
}

void PresetSearch::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    choose (row);
}

void PresetSearch::textEditorTextChanged (juce::TextEditor& e)
{
    type (e.getText());
}

void PresetSearch::textEditorReturnKeyPressed (juce::TextEditor&)
{
    pickSelected();
}

void PresetSearch::textEditorEscapeKeyPressed (juce::TextEditor&)
{
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
}

std::vector<PresetRow> withFavouriteSection (std::vector<PresetRow> rows, const std::vector<int>& favourites)
{
    std::vector<PresetRow> top { { "Favourites", 0, true } };

    for (int id : favourites)
        for (const auto& r : rows)
            if (! r.heading && r.id == id)
                top.push_back (r);

    if (top.size() == 1)
        return rows;

    top.push_back ({ "All", 0, true });
    top.insert (top.end(), rows.begin(), rows.end());
    return top;
}

void SearchableCombo::mouseDown (const juce::MouseEvent& e)
{
    blockReopen = openBox != nullptr;
    juce::ComboBox::mouseDown (e);
}

void SearchableCombo::showPopup()
{
    // A ComboBox marks itself "menu active" when clicked and clears that only when its own PopupMenu closes. This list is not a
    // PopupMenu, so without this the second click on it does nothing, ever (the first click after the app starts works).
    hidePopup();

    if (takeOver)
    {
        takeOver();
        return;
    }

    if (openBox != nullptr || blockReopen)
    {
        blockReopen = false;
        return;
    }

    std::vector<PresetRow> rows;

    for (int i = 0; i < getNumItems(); ++i)
    {
        const int id = getItemId (i);
        const auto text = getItemText (i);

        if (id > 0)
            rows.push_back ({ text, id, false });
        else if (text.isNotEmpty())
            rows.push_back ({ text, 0, true });   // a section heading (a separator has no text)
    }

    if (rows.empty())
        return;

    if (favouriteIds != nullptr)
        rows = withFavouriteSection (std::move (rows), favouriteIds());

    juce::Component::SafePointer<SearchableCombo> self (this);
    auto content = std::make_unique<PresetSearch> (std::move (rows), getSelectedId(), [self] (int id)
    {
        if (self != nullptr)
            self->setSelectedId (id, juce::sendNotificationSync);
    });
    content->setHint (searchHint);
    content->setSize (juce::jmax (getWidth(), 300), 360);
    openBox = &juce::CallOutBox::launchAsynchronously (std::move (content), getScreenBounds(), nullptr);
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
        const int id = list.getSelectedId();

        if (filling || id <= 0)
            return;

        if (id >= favouriteIdBase)
        {
            const auto name = shownFavourites[id - favouriteIdBase];

            if (name.startsWith (AmpProcessor::factoryPrefix))
                loadFactory (name.substring (AmpProcessor::factoryPrefix.length()));
            else
                load (name);
        }
        else if (id >= factoryIdBase)
            loadFactory (list.getText());
        else
            load (list.getText());

        updateFavouriteButton();
    };
    addAndMakeVisible (list);

    if (block < 0)   // the header's bar: the name opens the preset manager, which has the list, favourites, rename, delete and the order
    {
        list.takeOver = [this] { if (openManager) openManager(); };
        list.setTooltip ("Open the preset manager: all your presets, with search, rename, delete, copy, order and favorites");
    }

    favButton.setClickingTogglesState (false);
    favButton.setTooltip ("Mark the selected preset as a favourite: it goes to the top of the list, and the arrows (and MIDI control change 44 and 45) step through your favourites only");
    favButton.onClick = [this] { toggleFavourite(); };
    addAndMakeVisible (favButton);

    prevButton.setTooltip ("The previous preset (the previous favourite, if you have marked any)");
    prevButton.onClick = [this] { step (-1); };
    addAndMakeVisible (prevButton);
    nextButton.setTooltip ("The next preset (the next favourite, if you have marked any)");
    nextButton.onClick = [this] { step (1); };
    addAndMakeVisible (nextButton);

    saveButton.setTooltip ("Save the current settings as a preset");
    saveButton.onClick = [this] { askNameAndSave(); };
    addAndMakeVisible (saveButton);

    deleteButton.setTooltip ("Delete the selected preset");
    deleteButton.onClick = [this] { confirmDelete(); };
    addAndMakeVisible (deleteButton);

    refill();

    // The whole-rig bar shows the preset the rig came from, and whether it has been changed since.
    if (block < 0)
    {
        favButton.setVisible (false);
        deleteButton.setVisible (false);
        showRigState();
        startTimerHz (2);
    }
}

void PresetBar::timerCallback()
{
    if (block < 0 && ! list.isPopupActive())
        showRigState();
}

void PresetBar::showRigState()
{
    const auto name = processor.currentRigPreset();
    const bool isFactory = name.startsWith (AmpProcessor::factoryPrefix);
    const auto names = processor.listPresets (-1);
    const auto factoryNames = AmpProcessor::factoryPresetNames();
    const auto shownName = isFactory ? name.substring (AmpProcessor::factoryPrefix.length()) : name;
    const int index = isFactory ? factoryNames.indexOf (shownName) : names.indexOf (name);
    filling = true;

    if (index < 0)
    {
        list.setSelectedId (0, juce::dontSendNotification);   // never saved, or since deleted
        deleteButton.setEnabled (false);
    }
    else
    {
        const bool edited = processor.rigPresetEdited (name);
        const auto shown = shownName;   // the name stays as it is; unsaved changes light the Save button instead
        const int id = isFactory ? factoryIdBase + index : index + 1;

        if (list.getNumItems() != names.size() + factoryNames.size() + shownFavourites.size())
            refill (name);

        saveButton.setToggleState (edited, juce::dontSendNotification);
        saveButton.setTooltip (edited ? "This sound has changes that are not saved. Save them under the same name, or pick the preset again to undo them." : "Save the current settings as a preset");

        if (list.getText() != shown || (! edited && list.getSelectedId() != id) || (edited && list.getSelectedId() != 0))
        {
            if (edited)
            {
                list.setSelectedId (0, juce::dontSendNotification);   // so choosing the preset again reloads it, undoing the edits
                list.setText (shown, juce::dontSendNotification);
            }
            else
            {
                list.setSelectedId (id, juce::dontSendNotification);
            }
        }

        deleteButton.setEnabled (! isFactory);   // the factory presets are part of the app
    }

    filling = false;
    updateFavouriteButton();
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

    // The favourites first, under their own heading (the same presets are in the list below too).
    shownFavourites = processor.favouritePresets (block);

    if (! shownFavourites.isEmpty())
    {
        list.addSectionHeading ("Favourites");

        for (int i = 0; i < shownFavourites.size(); ++i)
            list.addItem (shownFavourites[i].startsWith (AmpProcessor::factoryPrefix) ? shownFavourites[i].substring (AmpProcessor::factoryPrefix.length()) : shownFavourites[i], favouriteIdBase + i);

        list.addSeparator();
        list.addSectionHeading (block < 0 ? "Yours" : "All");
    }

    const auto names = processor.listPresets (block);

    for (int i = 0; i < names.size(); ++i)
        list.addItem (names[i], i + 1);

    int selectedId = 0;

    if (const int index = names.indexOf (select); index >= 0)
        selectedId = index + 1;

    // The whole-rig list ends with the presets that come with the app, under their own heading.
    if (block < 0)
    {
        if (names.size() > 0)
            list.addSeparator();

        list.addSectionHeading ("Factory");
        const auto factoryNames = AmpProcessor::factoryPresetNames();

        for (int i = 0; i < factoryNames.size(); ++i)
            list.addItem (factoryNames[i], factoryIdBase + i);

        if (select.startsWith (AmpProcessor::factoryPrefix))
            if (const int index = factoryNames.indexOf (select.substring (AmpProcessor::factoryPrefix.length())); index >= 0)
                selectedId = factoryIdBase + index;
    }

    list.setSelectedId (selectedId, juce::dontSendNotification);
    deleteButton.setEnabled (selectedId > 0 && selectedId < factoryIdBase);
    filling = false;
    updateFavouriteButton();
}

juce::String PresetBar::currentName() const
{
    if (block < 0)
    {
        const auto name = processor.currentRigPreset();

        if (name.startsWith (AmpProcessor::factoryPrefix))
            return AmpProcessor::factoryPresetNames().contains (name.substring (AmpProcessor::factoryPrefix.length())) ? name : juce::String();

        return processor.listPresets (-1).contains (name) ? name : juce::String();
    }

    const int id = list.getSelectedId();

    if (id > 0 && id < factoryIdBase)
        return list.getText();

    if (id >= favouriteIdBase)
        return shownFavourites[id - favouriteIdBase];

    return {};
}

void PresetBar::updateFavouriteButton()
{
    const auto name = currentName();
    favButton.setEnabled (name.isNotEmpty());
    favButton.setToggleState (name.isNotEmpty() && processor.isFavouritePreset (block, name), juce::dontSendNotification);
}

void PresetBar::toggleFavourite()
{
    const auto name = currentName();

    if (name.isEmpty())
        return;

    processor.setFavouritePreset (block, name, ! processor.isFavouritePreset (block, name));
    refill (name);
}

void PresetBar::step (int direction)
{
    if (block < 0)
    {
        const auto result = processor.stepRigPreset (direction);

        if (! result.ok)
            showMessage (result.message);

        showRigState();
        return;
    }

    auto names = processor.favouritePresets (block);

    if (names.isEmpty())
        names = processor.listPresets (block);

    if (names.isEmpty())
        return;

    const int at = names.indexOf (currentName());
    const int next = at < 0 ? (direction > 0 ? 0 : names.size() - 1) : (at + (direction > 0 ? 1 : names.size() - 1)) % names.size();
    load (names[next]);
    refill (names[next]);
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

void PresetBar::loadFactory (const juce::String& name)
{
    const auto result = processor.loadFactoryPreset (name);
    deleteButton.setEnabled (false);

    if (! result.ok)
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
    if (list.getSelectedId() >= factoryIdBase)
        return;   // the factory presets are not files

    const auto name = list.getSelectedId() > 0 ? list.getText() : (block < 0 ? processor.currentRigPreset() : juce::String());

    if (name.isEmpty() || ! processor.listPresets (block).contains (name))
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
    if (showCaption)
        fd::drawCaptionPill (g, captionArea.toFloat(), captionText);
}

// Laid out from the right, as in the design: Delete, Save, the 280 px list, then the caption.
void PresetBar::resized()
{
    auto area = getLocalBounds();
    const auto centred = [&] (juce::Rectangle<int> r, int h) { return r.withSizeKeepingCentre (r.getWidth(), h); };

    const bool compact = block < 0;   // the header's bar: arrows, the name, Save

    if (! compact)
    {
        deleteButton.setBounds (centred (area.removeFromRight (67), 32));
        area.removeFromRight (10);
    }

    saveButton.setBounds (centred (area.removeFromRight (59), 32));
    area.removeFromRight (10);

    if (! compact)
    {
        favButton.setBounds (centred (area.removeFromRight (50), 32));
        area.removeFromRight (10);
    }

    // The caption is a pill at the bar's left; a long name (Reverb, Cabinet) narrows the list rather than sticking out.
    const int pill = (int) std::ceil (fd::textWidth (fd::font (fd::Face::Bold, 12.5f), captionText)) + 22;
    const int arrows = 2 * 32 + 6 + 10;   // the two step buttons and the gaps round them
    list.setBounds (centred (area.removeFromRight (showCaption ? juce::jmin (280, area.getWidth() - (16 + pill + 10 + arrows)) : juce::jmax (40, area.getWidth() - arrows)), 34));
    area.removeFromRight (6);
    nextButton.setBounds (centred (area.removeFromRight (32), 32));
    area.removeFromRight (6);
    prevButton.setBounds (centred (area.removeFromRight (32), 32));
    area.removeFromRight (10);
    captionArea = area;
}

//==============================================================================
MidiPanel::MidiPanel (AmpProcessor& p) : processor (p)
{
    channelStepper = std::make_unique<Stepper> (p.apvts, "midi.channel", "MIDI channel", [] (int v) { return v == 0 ? juce::String ("Any") : juce::String (v); });
    channelStepper->setTooltip ("Which MIDI channel the controls listen on. Any hears all sixteen.");
    addAndMakeVisible (*channelStepper);

    learnButton.setTooltip ("MIDI learn: choose what to teach, then move a control on your device. Press again while it is waiting to cancel.");
    learnButton.onClick = [this]
    {
        if (processor.getMidiLearnTarget() >= 0)
            processor.cancelMidiLearn();
        else
            chooseLearnTarget();
    };
    clearButton.setTooltip ("Forget everything you have taught: the controls go back to the numbers listed below.");
    clearButton.onClick = [this] { processor.clearMidiMap(); repaint(); };
    addAndMakeVisible (learnButton);
    addAndMakeVisible (clearButton);
    startTimerHz (10);
}

MidiPanel::~MidiPanel() { stopTimer(); }

void MidiPanel::chooseLearnTarget()
{
    std::vector<PresetRow> rows;
    const auto mappings = processor.getMidiMappings();

    for (const auto& target : AmpProcessor::midiTargets())
    {
        juce::String text = target.label;

        for (const auto& [from, to] : mappings)
            if (to == target.cc)
                text << "   (your CC " << from << ")";

        rows.push_back ({ text, target.cc, false });
    }

    juce::Component::SafePointer<MidiPanel> self (this);
    auto content = std::make_unique<PresetSearch> (std::move (rows), 0, [self] (int cc)
    {
        if (self != nullptr)
            self->processor.startMidiLearn (cc);
    });
    content->setHint ("Type to find what to teach");
    content->setSize (360, 380);
    juce::CallOutBox::launchAsynchronously (std::move (content), learnButton.getScreenBounds(), nullptr);
}

void MidiPanel::timerCallback()
{
    const int count = processor.getMidiMessageCount();
    const auto message = processor.getLastMidiMessage(), result = processor.getLastMidiText();

    learnButton.setButtonText (processor.getMidiLearnTarget() >= 0 ? "Cancel" : "Learn...");
    clearButton.setEnabled (! processor.getMidiMappings().empty());

    if (count != shownCount || message != shownMessage || result != shownResult)
    {
        shownCount = count;
        shownMessage = message;
        shownResult = result;
        repaint();
    }
}

void MidiPanel::resized()
{
    glass = { 44.0f, 28.0f, 1056.0f, 110.0f };
    mapArea = { 44.0f, 156.0f, 1056.0f, 500.0f };
    channelStepper->setBounds (juce::Rectangle<float> (886.0f, 50.0f, 190.0f, 66.0f).toNearestInt());
    learnButton.setBounds (juce::Rectangle<float> (640.0f, 64.0f, 110.0f, 34.0f).toNearestInt());
    clearButton.setBounds (juce::Rectangle<float> (758.0f, 64.0f, 110.0f, 34.0f).toNearestInt());
}

void MidiPanel::paint (juce::Graphics& g)
{
    paintPlate (g, getLocalBounds());
    fd::drawGlass (g, glass);

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
    g.drawText ("Last message", juce::Rectangle<float> (glass.getX() + 16.0f, glass.getY() + 10.0f, 300.0f, 20.0f), juce::Justification::centredLeft, false);

    const bool any = shownCount > 0;
    g.setFont (fd::font (fd::Face::Bold, 30.0f));
    g.setColour (any ? fd::goldHi() : fd::creamDim());
    g.drawText (any ? shownMessage : juce::String ("none yet"), juce::Rectangle<float> (glass.getX() + 16.0f, glass.getY() + 34.0f, 500.0f, 38.0f), juce::Justification::centredLeft, false);
    g.setFont (fd::font (fd::Face::Medium, 15.0f));
    g.setColour (fd::cream());
    g.drawText (shownResult, juce::Rectangle<float> (glass.getX() + 16.0f, glass.getY() + 74.0f, 800.0f, 24.0f), juce::Justification::centredLeft, false);

    // The map, on dark glass so no text sits on the flames.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xf0050403), 0.0f, mapArea.getY(), juce::Colour (0xf0120d06), 0.0f, mapArea.getBottom(), false));
    g.fillRoundedRectangle (mapArea, 10.0f);
    g.setColour (fd::gold().withAlpha (0.55f));
    g.drawRoundedRectangle (mapArea.reduced (0.5f), 10.0f, 1.0f);

    const auto heading = [&] (const juce::String& text, float y)
    {
        g.setColour (fd::goldHi());
        g.setFont (fd::font (fd::Face::Bold, 15.0f));
        g.drawText (text, juce::Rectangle<float> (mapArea.getX() + 24.0f, y, 900.0f, 22.0f), juce::Justification::centredLeft, false);
    };
    const auto line = [&] (const juce::String& text, float y)
    {
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::Medium, 14.5f));
        g.drawText (text, juce::Rectangle<float> (mapArea.getX() + 24.0f, y, 1000.0f, 22.0f), juce::Justification::centredLeft, false);
    };

    float y = mapArea.getY() + 16.0f;
    heading ("Control change 20 to 30, 32 to 43 and 46 to 49: press to switch on or off", y);
    y += 26.0f;
    juce::String row;

    for (int cc = midictl::firstBlockCc; cc <= midictl::lastBlockCc; ++cc)
    {
        const int block = cc - midictl::firstBlockCc;

        if (blocks::info (block).onId == nullptr)
            continue;

        row << juce::String (cc) << "  " << blocks::info (block).name << (cc == midictl::lastBlockCc ? "" : "      ");

        if (cc == 25 || cc == 29)
        {
            line (row, y);
            y += 22.0f;
            row.clear();
        }
    }

    row << "      32  Chorus      33  Flanger      34  Jade      35  Lemon      36  Gilt      37  Gnaw";
    line (row, y);
    y += 22.0f;
    row.clear();
    row << "38  Fuzz      39  Octave      40  Harmonizer      41  Contour      42  Wah      43  Sustainer";
    line (row, y);
    y += 22.0f;
    row.clear();
    row << "46  Amp channel (clean or gain)      47  Doubler      48  Limiter      49  Rig A / B (flips slots)";
    line (row, y);
    y += 22.0f;
    row.clear();

    line ("A value of 64 or more counts as a press; letting go does nothing, so a footswitch that sends 127 and then 0 switches once.", y);
    y += 28.0f;
    heading ("Control change 11: the wah pedal", y);
    y += 28.0f;
    line ("An expression pedal moves the Wah's Pedal knob, heel (0) to toe (127), and the knob on its page follows. Switch the Wah on with control change 42.", y);
    y += 28.0f;
    heading ("Control change 31: tap the tempo", y);
    y += 28.0f;
    line ("Tap a few times. The Metronome's tempo and the Delay's tempo follow the average of the last five taps (40 to 240 BPM).", y);
    y += 28.0f;
    heading ("Control change 44 and 45: next and previous preset", y);
    y += 28.0f;
    line ("A press steps through your favourites (the Fav button on the preset bar), or through all presets if you have none.", y);
    y += 28.0f;
    const auto names = AmpProcessor::factoryPresetNames();
    heading ("Program change 0 to " + juce::String (names.size() - 1) + ": factory presets", y);
    y += 28.0f;
    juce::String presets;

    for (int i = 0; i < names.size(); ++i)
    {
        presets << i << "  " << names[i] << "      ";

        if (i % 7 == 6 || i + 1 == names.size())   // seven to a line: three lines hold up to 21 presets
        {
            line (presets, y);
            y += 22.0f;
            presets.clear();
        }
    }

    y += 10.0f;
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::Medium, 13.5f));
    g.drawText ("In the standalone app pick your MIDI input in the app's audio settings; in a DAW send a MIDI track to the plugin. Notes and other messages are ignored.",
                juce::Rectangle<float> (mapArea.getX() + 24.0f, y, 1010.0f, 40.0f), juce::Justification::topLeft, true);
    g.drawText ("Learn... teaches a control on your own device any of these jobs (it moves to that number); Clear mine forgets what you taught.",
                juce::Rectangle<float> (mapArea.getX() + 24.0f, y + 18.0f, 1010.0f, 22.0f), juce::Justification::topLeft, true);
}
}
