#include "Stage.h"
#include "PedalLook.h"
#include "Tone3000Brand.h"
#include "../Tone3000.h"
#include "../dsp/fx/InputCalibration.h"

#include <algorithm>

namespace ui
{
namespace
{
using namespace pedallook;

juce::Colour pedalColour (int b)
{
    switch (b)
    {
        case blocks::Gate:   return juce::Colour (0xff4b6a73);
        case blocks::Comp:   return juce::Colour (0xff2d7aa6);
        case blocks::Boost:  return juce::Colour (0xffc2402a);
        case blocks::Drive:  return juce::Colour (0xffffdf00);
        case blocks::Jade:   return juce::Colour (0xff3f9a4a);
        case blocks::Lemon:  return juce::Colour (0xffe8d24a);
        case blocks::Gilt:   return juce::Colour (0xffc7a867);
        case blocks::Gnaw:   return juce::Colour (0xff6a6a70);
        case blocks::Fuzz:   return juce::Colour (0xff7a3fc0);
        case blocks::Octave: return juce::Colour (0xffd9cfa8);
        case blocks::Harmonizer: return juce::Colour (0xffc2375c);
        case blocks::Contour: return juce::Colour (0xff5a6b7c);
        case blocks::Wah:    return juce::Colour (0xffd9503c);
        case blocks::Sustain: return juce::Colour (0xffe0a33a);
        case blocks::Trem:   return juce::Colour (0xffa84a6a);
        case blocks::Mod:    return juce::Colour (0xff33a7a0);
        case blocks::Chorus: return juce::Colour (0xffd8580c);
        case blocks::Flanger: return juce::Colour (0xff7a2742);
        case blocks::Delay:  return juce::Colour (0xff2f8f60);
        case blocks::Reverb: return juce::Colour (0xff7a58c4);
        default:             return fd::gold();
    }
}

const char* blurbFor (int b)
{
    switch (b)
    {
        case blocks::Gate:   return "Noise Gate: shuts the hiss between the notes. Threshold is how loud a note has to be to open it.";
        case blocks::Comp:   return "Compressor: evens out the level before the amp, for a longer sustain.";
        case blocks::Boost:  return "Boost: clean level in front of the amp. Gain sets how much, Treble and Level shape what comes out.";
        case blocks::Drive:  return "Drive: an overdrive in front of the amp. Drive is how hard, Tone how bright, Level how loud.";
        case blocks::Jade:   return "Jade: a mid-hump overdrive. Drive is how hard, Tone how bright, Level how loud (5 is matched to the pedal off).";
        case blocks::Lemon:  return "Lemon: a plain two-knob overdrive. Gain is how hard, Level how loud.";
        case blocks::Gilt:   return "Gilt: a transparent overdrive that keeps your clean sound in the mix. Gain adds the drive, Treble the top, Level how loud.";
        case blocks::Gnaw:   return "Gnaw: a hard-clipping distortion. Distortion is how much, Filter closes the highs, Volume how loud.";
        case blocks::Fuzz:   return "Fuzz: a two-transistor fuzz, thick and woolly. Fuzz is how hard it is driven, Tone closes the top, Level how loud (5 is matched to the pedal off).";
        case blocks::Octave: return "Octave: one octave below and one above, chords included. Down and Up mix each in, Dry is your own note, Tone darkens the two octaves. About 2 ms of delay.";
        case blocks::Harmonizer: return "Harmonizer: a second voice in the key you set, for twin-guitar leads. Key, Scale and Interval choose the notes, Harmony how loud, Tone how bright. One note at a time.";
        case blocks::Contour: return "Contour: a seven-band EQ with real sliders, 100 Hz to 6.4 kHz (the top one is a shelf), each plus or minus 15 dB, and a Level slider. Works before the amp to shape what it hears, or after it to shape what comes out.";
        case blocks::Wah:    return "Wah: a filter that sweeps up and down the sound. Pedal is where the foot is (a MIDI expression pedal on CC 11 moves it too), Peak how sharp, Auto lets a harder pick open it by itself, Level how loud (5 is as loud as with it off).";
        case blocks::Sustain: return "Sustainer: holds a note at one level as it dies away so it sings without more gain. Sustain is how hard it holds, Tone how dark, Bloom how slowly the note swells back up, Level how loud (5 is as loud as with it off).";
        case blocks::Trem:   return "Tremolo: the level rising and falling. Rate is how fast, Depth how far.";
        case blocks::Mod:    return "Phaser: two moving notches sweep through the sound. Rate is how fast, Depth how far, Feedback how sharp.";
        case blocks::Chorus: return "Chorus: a slightly detuned copy thickens the note. Pick a type (Classic, Single, Triple, Warm, Wide). Rate is how fast, Depth how far, Tone softens the highs of the effect, Mix how much.";
        case blocks::Flanger: return "Flanger: a jet-like sweep. Manual is where it starts, Feedback how hard it rings.";
        case blocks::Delay:  return "Delay: echoes. Time is how far apart, Repeats how many, Mix how loud.";
        case blocks::Reverb: return "Reverb: room, plate, hall, cathedral or spring (the Type button). Mix is how much, Decay how long.";
        default:             return "";
    }
}

bool isOn (AmpProcessor& p, int block)
{
    const char* id = blocks::info (block).onId;
    return id == nullptr || p.apvts.getRawParameterValue (id)->load() > 0.5f;
}

juce::String pedalName (AmpProcessor& p, int block)
{
    return blocks::info (block).shortName;
}

void paintBlackPanel (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (juce::Colour (0xff0b0907));
    g.fillRoundedRectangle (area, 14.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff16110b), area.getX(), area.getY(), juce::Colour (0xff0b0907), area.getX(), area.getBottom(), false));
    g.fillRoundedRectangle (area.reduced (1.0f), 13.0f);
    g.setColour (fd::goldLo().withAlpha (0.85f));
    g.drawRoundedRectangle (area.reduced (0.75f), 14.0f, 1.5f);
    g.setColour (fd::gold().withAlpha (0.12f));
    g.drawRoundedRectangle (area.reduced (3.0f), 11.0f, 1.0f);
}

void setBlockOn (AmpProcessor& p, int block, bool on)
{
    if (auto* parameter = p.apvts.getParameter (blocks::info (block).onId))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (on ? 1.0f : 0.0f);
        parameter->endChangeGesture();
    }
}

juce::String irName (AmpProcessor& p, const juce::Identifier& property, const juce::String& none)
{
    const auto path = p.apvts.state.getProperty (property, juce::var()).toString();
    return path.isEmpty() ? none : juce::File (path).getFileNameWithoutExtension();
}
}

//==============================================================================
// The amp's body
void AmpBackdrop::resized() {}

void AmpBackdrop::paint (juce::Graphics& g)
{
    // The head and the cab it stands on: a rendered picture (tools/amp_art/render_amp.py), lit from the top left.
    fd::drawArt (g, nam ? "nam_head" : "amp_head", getLocalBounds().toFloat());

    // The maker's badge on the grille cloth (the NAM unit has a display there instead).
    if (! nam)
        fd::drawArt (g, "logo_plaque", { 320.0f, 63.0f, 560.0f, 150.0f });

    // The cab runs off the bottom: let it sink into the window.
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, 0.0f, (float) getHeight() - 90.0f, juce::Colour (0xff0e0e10), 0.0f, (float) getHeight() - 6.0f, false));
    g.fillRect (0, getHeight() - 90, getWidth(), 90);
}

//==============================================================================
// Which amp each channel plays
SourceBar::SourceBar (AmpProcessor& p) : processor (p)
{
    setTitle ("Source bar");
    setTooltip ("Pick what each channel plays: the built-in amp, or a NAM profile. The lit channel is the one you are editing.");
    timerCallback();
    startTimerHz (10);
}

SourceBar::~SourceBar() { stopTimer(); }

void SourceBar::timerCallback()
{
    const int c = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0;
    bool n[2], l[2];

    for (int i = 0; i < 2; ++i)
    {
        n[i] = processor.apvts.getRawParameterValue (i == 0 ? "amp.source1" : "amp.source2")->load() > 0.5f;
        l[i] = processor.nam.status (i).loaded;
    }

    if (c != channel || n[0] != nam[0] || n[1] != nam[1] || l[0] != loaded[0] || l[1] != loaded[1])
    {
        channel = c;
        nam[0] = n[0]; nam[1] = n[1]; loaded[0] = l[0]; loaded[1] = l[1];
        repaint();
    }
}

juce::Rectangle<float> SourceBar::card (int i) const
{
    const float w = ((float) getWidth() - 24.0f) * 0.5f;
    return { (float) i * (w + 24.0f), 0.0f, w, (float) getHeight() };
}

juce::Rectangle<float> SourceBar::half (int i, int side) const
{
    const auto c = card (i);
    const float total = c.getWidth() - 176.0f, w = total * 0.5f;
    return { c.getX() + 160.0f + (float) side * w, c.getY() + 8.0f, w, c.getHeight() - 16.0f };
}

void SourceBar::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;

    for (int i = 0; i < 2; ++i)
    {
        if (! card (i).contains (pos))
            continue;

        if (auto* ch = processor.apvts.getParameter ("channel"))
        {
            ch->beginChangeGesture();
            ch->setValueNotifyingHost (i == 1 ? 1.0f : 0.0f);
            ch->endChangeGesture();
        }

        for (int side = 0; side < 2; ++side)
            if (half (i, side).contains (pos))
                if (auto* src = processor.apvts.getParameter (i == 0 ? "amp.source1" : "amp.source2"))
                {
                    src->beginChangeGesture();
                    src->setValueNotifyingHost (side == 1 ? 1.0f : 0.0f);
                    src->endChangeGesture();
                }

        timerCallback();
        return;
    }
}

void SourceBar::paint (juce::Graphics& g)
{
    for (int i = 0; i < 2; ++i)
    {
        const auto c = card (i);
        const bool active = channel == i;
        g.setColour (active ? juce::Colour (0xff231d10) : juce::Colour (0xff131314));
        g.fillRoundedRectangle (c, 12.0f);
        g.setColour (active ? fd::gold() : juce::Colour (0xff2c2c30));
        g.drawRoundedRectangle (c.reduced (0.5f), 12.0f, active ? 2.0f : 1.0f);

        // The lamp, the channel and what it is called.
        const auto lamp = juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ c.getX() + 22.0f, c.getCentreY() });

        if (active)
        {
            g.setColour (fd::lampOn().withAlpha (0.35f));
            g.fillEllipse (lamp.expanded (6.0f));
        }

        g.setColour (active ? fd::lampOn() : juce::Colour (0xff3a2a22));
        g.fillEllipse (lamp);
        g.setColour (active ? fd::goldHi() : fd::creamDim());
        g.setFont (fd::font (fd::Face::Bold, 17.0f));
        g.drawText ("Channel " + juce::String (i + 1), juce::Rectangle<float> (c.getX() + 40.0f, c.getY() + 4.0f, 110.0f, c.getHeight() * 0.55f), juce::Justification::centredLeft, false);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 12.0f));
        g.drawText (i == 0 ? "clean" : "gain", juce::Rectangle<float> (c.getX() + 40.0f, c.getCentreY() + 4.0f, 110.0f, 16.0f), juce::Justification::centredLeft, false);

        // The two-way switch.
        for (int side = 0; side < 2; ++side)
        {
            const bool on = (nam[i] ? 1 : 0) == side;
            const auto h = half (i, side);
            g.setColour (on ? (side == 1 ? juce::Colour (0xff3ee6ea) : fd::gold()) : juce::Colour (0xff1b1b1e));
            g.fillRoundedRectangle (h, 8.0f);
            g.setColour (on ? juce::Colours::black.withAlpha (0.5f) : juce::Colour (0xff34343a));
            g.drawRoundedRectangle (h.reduced (0.5f), 8.0f, 1.0f);
            g.setColour (on ? juce::Colour (0xff17100a) : fd::cream());
            g.setFont (fd::font (fd::Face::Bold, 16.0f));
            const auto label = side == 0 ? juce::String ("Built-in amp")
                                         : (nam[i] && ! loaded[i]) ? juce::String ("NAM profile: none yet") : juce::String ("NAM profile");
            g.drawText (label, h, juce::Justification::centred, false);
        }
    }
}

//==============================================================================
// The NAM unit's display
NamFace::NamFace (AmpProcessor& p, std::function<void (int, const juce::File&)> load)
    : processor (p), loadInto (std::move (load))
{
    prev.setTooltip ("The previous favourite (or the previous profile in your library if you have no favourites)");
    next.setTooltip ("The next favourite (or the next profile in your library if you have no favourites)");
    prev.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    library.setTooltip ("Every profile you have downloaded or loaded, grouped by amp: search, favourites, one click to load into this channel");
    library.onClick = [this] { if (onLibrary) onLibrary(); };
    browse.setTooltip ("Pick a tone on tone3000.com in your browser; the app downloads the models you choose");
    browse.onClick = [this] { if (onBrowse) onBrowse(); };
    match.setClickingTogglesState (true);
    match.setTooltip ("Brings every profile to the same loudness, so switching between them or to the built-in amp does not jump");
    matchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "amp.match", match);
    calib.setClickingTogglesState (true);
    calib.setTooltip ("Feeds a profile the level it was captured at, when the profile says what that was, so it breaks up as it did for its maker. "
                      "Set the box beside it to your interface's instrument-input full-scale level (Universal Audio Volt 476: 12.5 dBu) with the interface's gain knob at minimum. "
                      "Off: every profile gets your guitar as it is. The Input level knob is not counted, so Set level keeps working for the gate and pedals.");
    calibAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "amp.calib", calib);
    calibRef.setSliderStyle (juce::Slider::LinearBar);
    calibRef.setTextBoxIsEditable (true);
    calibRef.setTooltip ("Your interface's full-scale level at its instrument input with the gain at minimum, in dBu (double-click to type; Volt 476: 12.5).");
    calibRefAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "amp.calibref", calibRef);
    clearButton.setTooltip ("Take this profile out of the channel (it stays in your library)");
    clearButton.onClick = [this] { processor.clearNamProfile (channel); };
    cab.addItemList (juce::StringArray { "Auto: off when the profile has a cab", "Always use the Cab tab", "Never use the Cab tab" }, 1);
    cab.setTooltip ("Whether this channel's sound also goes through the Cab tab's speaker. Many profiles already include a speaker, and a second one would double it.\n"
                    "Auto: the Cab is skipped when the profile says it already has a speaker. Always: the Cab is always on. Never: the Cab is always skipped.");

    for (auto* c : { (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &library, (juce::Component*) &browse, (juce::Component*) &match, (juce::Component*) &calib, (juce::Component*) &calibRef, (juce::Component*) &cab, (juce::Component*) &clearButton })
        addAndMakeVisible (*c);

    setChannel (0);
    startTimerHz (5);
}

NamFace::~NamFace() { stopTimer(); }

void NamFace::setChannel (int c)
{
    channel = c;
    cabAttachment.reset();
    cabAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*processor.apvts.getParameter (c == 0 ? "amp.cabmode1" : "amp.cabmode2"), cab);
    timerCallback();
    resized();
    repaint();
}

void NamFace::timerCallback()
{
    const auto status = processor.nam.status (channel);
    const bool has = status.loaded;
    const auto newPath = has ? status.path : juce::String();

    juce::String text;

    if (has && processor.apvts.getRawParameterValue ("amp.calib")->load() > 0.5f)
    {
        if (status.hasInputLevel)
        {
            const float db = processor.apvts.getRawParameterValue ("amp.calibref")->load() - status.inputLevelDbu;   // what the profile gets, counting the Input level knob
            text = "Captured at " + juce::String (status.inputLevelDbu, 1) + " dBu: " + (db >= 0.0f ? "+" : "") + juce::String (db, 1) + " dB to match";
        }
        else
            text = "This profile does not say what level it was captured at, so it plays as it is";
    }

    const bool unknown = has && ! status.hasInputLevel;

    if (text != calibText || unknown != calibUnknown)
    {
        calibText = text;
        calibUnknown = unknown;
        repaint();
    }

    if (has != hasProfile || newPath != path || status.loading != loading || status.error != error)
    {
        hasProfile = has;
        path = newPath;
        toneImage = {};
        fromTone3000 = false;
        setTooltip (has ? juce::File (newPath).getFileNameWithoutExtension() : juce::String());   // the whole name, on hover

        if (has)
        {
            const juce::File model (path);
            fromTone3000 = tone3000::noteFor (model).existsAsFile() && tone3000::attributionFor (model).isNotEmpty();

            if (tone3000::imageFor (model).existsAsFile())
                toneImage = juce::ImageFileFormat::loadFrom (tone3000::imageFor (model));
        }

        loading = status.loading;
        error = status.error;
        layoutFor (hasProfile);
        repaint();
    }
}

void NamFace::setBrowseStatus (const juce::String& text, bool busy)
{
    if (text == browseText && busy == browsing)
        return;

    browseText = text;
    browsing = busy;
    layoutFor (hasProfile);
    repaint();
}

void NamFace::step (int direction)
{
    auto list = namlib::scan();
    juce::Array<namlib::Entry> pool;

    for (const auto& e : list)
        if (e.favorite)
            pool.add (e);

    if (pool.isEmpty())
        pool = list;

    if (pool.isEmpty())
    {
        if (onLibrary)
            onLibrary();

        return;
    }

    int at = -1;

    for (int i = 0; i < pool.size(); ++i)
        if (pool[i].file.getFullPathName() == path)
            at = i;

    const int to = at < 0 ? (direction > 0 ? 0 : pool.size() - 1) : (at + direction + pool.size()) % pool.size();

    if (loadInto)
        loadInto (channel, pool[to].file);
}

void NamFace::layoutFor (bool has)
{
    const int w = getWidth();

    if (! has)
    {
        // Nothing loaded: two big buttons.
        prev.setVisible (false);
        next.setVisible (false);
        match.setVisible (false);
        calib.setVisible (false);
        calibRef.setVisible (false);
        cab.setVisible (false);
        clearButton.setVisible (false);
        library.setButtonText ("Choose a profile...");
        library.setBounds (18, 98, 270, 54);
        browse.setButtonText (browsing ? "Cancel" : "Browse TONE3000");
        browse.setBounds (300, 98, 270, 54);
        return;
    }

    prev.setVisible (true);
    next.setVisible (true);
    match.setVisible (true);
    calib.setVisible (true);
    calibRef.setVisible (true);
    cab.setVisible (true);
    clearButton.setVisible (true);
    clearButton.setBounds (w - 18 - 30, 8, 30, 26);
    library.setButtonText ("My profiles...");
    prev.setBounds (18, 112, 44, 36);
    next.setBounds (68, 112, 44, 36);
    library.setBounds (122, 112, 150, 36);
    browse.setButtonText (browsing ? "Cancel" : "TONE3000");
    browse.setBounds (280, 112, 130, 36);
    cab.setBounds (w - 18 - 140 - 8 - 250, 112, 250, 36);
    match.setBounds (w - 18 - 140, 112, 140, 36);
    calibRef.setBounds (w - 18 - 110, 80, 110, 24);
    calib.setBounds (w - 18 - 110 - 6 - 90, 80, 90, 24);
}

void NamFace::resized() { layoutFor (hasProfile); }

void NamFace::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const auto cyan = juce::Colour (0xff3ee6ea);
    g.setColour (juce::Colour (0xe0040a0c));
    g.fillRoundedRectangle (area.reduced (1.0f), 8.0f);
    g.setColour (cyan.withAlpha (0.10f));

    for (float y = 4.0f; y < area.getHeight(); y += 4.0f)   // faint scan lines
        g.fillRect (2.0f, y, area.getWidth() - 4.0f, 1.0f);

    g.setColour (cyan.withAlpha (0.65f));
    g.setFont (fd::font (fd::Face::Bold, 13.0f, 0.1f));
    g.drawText ("CHANNEL " + juce::String (channel + 1) + "  -  NAM PROFILE", juce::Rectangle<float> (18.0f, 10.0f, area.getWidth() - 36.0f, 18.0f), juce::Justification::centredLeft, false);

    if (hasProfile && fromTone3000)   // TONE3000's mark, small, in the corner of the display
        if (auto mark = tone3000::brand::t3kMark())
            mark->drawWithin (g, juce::Rectangle<float> (250.0f, 9.0f, 72.0f, 18.0f), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid, 1.0f);

    if (hasProfile)
    {
        juce::String amp, creator;

        for (const auto& e : namlib::scan())
            if (e.file.getFullPathName() == path) { amp = e.amp; creator = e.creator; }

        float tx = 18.0f;   // the tone's picture (when there is one) sits at the left and the text moves over

        if (toneImage.isValid())
        {
            g.drawImageWithin (toneImage, 18, 34, 66, 66, juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
            tx = 18.0f + 66.0f + 12.0f;
        }

        // The capture's whole name, never cut: one line as large as it fits, else two lines (smaller), so the settings at its end can always be read.
        {
            const auto name = juce::File (path).getFileNameWithoutExtension();
            const auto box = juce::Rectangle<float> (tx, 30.0f, area.getWidth() - tx - 18.0f - (calibText.isNotEmpty() ? 420.0f : 0.0f), 52.0f);
            g.setColour (cyan);
            float size = 40.0f;

            for (; size >= 30.0f; size -= 2.0f)
            {
                juce::GlyphArrangement one;
                one.addLineOfText (fd::font (fd::Face::SemiBold, size), name, 0.0f, 0.0f);

                if (one.getBoundingBox (0, -1, true).getWidth() <= box.getWidth())
                    break;
            }

            if (size >= 30.0f)
            {
                g.setFont (fd::font (fd::Face::SemiBold, size));
                g.drawText (name, box, juce::Justification::centredLeft, false);
            }
            else   // wrap to two lines, as large as fit
            {
                for (size = 26.0f; size > 14.0f; size -= 1.0f)
                {
                    juce::AttributedString as;
                    as.append (name, fd::font (fd::Face::SemiBold, size), cyan);
                    as.setWordWrap (juce::AttributedString::byWord);
                    juce::TextLayout layout;
                    layout.createLayout (as, box.getWidth());

                    if (layout.getNumLines() <= 2 && layout.getHeight() <= box.getHeight())
                        break;
                }

                juce::AttributedString as;
                as.append (name, fd::font (fd::Face::SemiBold, size), cyan);
                as.setWordWrap (juce::AttributedString::byWord);
                as.setJustification (juce::Justification::centredLeft);
                as.draw (g, box);
            }
        }

        g.setColour (cyan.withAlpha (0.55f));
        g.setFont (fd::font (fd::Face::Medium, 14.0f));
        auto sub = amp.isNotEmpty() ? amp + (creator.isNotEmpty() ? "   by " + creator : juce::String()) : juce::String ("from a file");
        if (browseText.isNotEmpty()) { sub = "TONE3000: " + browseText; g.setColour (cyan.withAlpha (0.95f)); }
        g.drawText (sub, juce::Rectangle<float> (tx, 84.0f, area.getWidth() - tx - 18.0f - 216.0f, 20.0f), juce::Justification::centredLeft, true);

        if (calibText.isNotEmpty())
        {
            g.setColour (calibUnknown ? juce::Colour (0xffffb04a) : cyan.withAlpha (0.8f));
            g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
            g.drawText (calibText, juce::Rectangle<float> (area.getWidth() - 18.0f - 440.0f, 54.0f, 440.0f, 18.0f), juce::Justification::centredRight, true);
        }

        g.setColour (cyan.withAlpha (0.55f));
        g.setFont (fd::font (fd::Face::Bold, 11.0f, 0.1f));
        g.drawText ("SPEAKER CAB", juce::Rectangle<float> ((float) cab.getX(), 96.0f, 160.0f, 14.0f), juce::Justification::centredLeft, false);
    }
    else
    {
        g.setColour (loading ? cyan : juce::Colour (0xffffb04a));
        g.setFont (fd::font (fd::Face::SemiBold, 36.0f));
        g.drawText (loading ? "Loading..." : error.isNotEmpty() ? "That profile would not load" : "No profile loaded", juce::Rectangle<float> (18.0f, 30.0f, area.getWidth() - 36.0f, 46.0f), juce::Justification::centredLeft, true);
        g.setColour (cyan.withAlpha (0.6f));
        g.setFont (fd::font (fd::Face::Medium, 14.0f));
        if (browseText.isNotEmpty()) g.setColour (cyan.withAlpha (0.95f));
        g.drawText (browseText.isNotEmpty() ? "TONE3000: " + browseText : error.isNotEmpty() ? error : "This channel is set to NAM but has no profile yet, so the built-in amp plays until you pick one.", juce::Rectangle<float> (18.0f, 76.0f, area.getWidth() - 36.0f, 20.0f), juce::Justification::centredLeft, true);
    }
}

//==============================================================================
// The cab
CabPanel::CabPanel (AmpProcessor& p)
    : processor (p), mix (p.apvts, "cab.blend", "IR 2 mix", [] (double v) { return juce::String (juce::roundToInt (v * 10.0)) + "%"; })
{
    onButton.setClickingTogglesState (true);
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "cab", onButton);
    onButton.setTooltip ("The cabinet on or off");
    addAndMakeVisible (onButton);

    openButton.setTooltip ("The full cab page: pick IR files, add or remove them, and shape the voicing");
    openButton.onClick = [this] { if (onOpen) onOpen(); };
    addAndMakeVisible (openButton);

    cabMode.addItemList (juce::StringArray { "Cab: automatic", "Cab: use it", "Cab: bypass" }, 1);
    cabMode.setTooltip ("What the Cab does while this channel plays a profile. Automatic: bypassed when the profile says it includes a cabinet.");
    addAndMakeVisible (cabMode);

    mix.setSkin (fd::Skin::Black);
    mix.setTooltip ("How much of IR 2 is blended in with IR 1 (double-click to reset)");
    mix.onValueChange = [this] { blend = (float) mix.getValue(); repaint (speakers); };
    addAndMakeVisible (mix);

    bindCabMode();
    timerCallback();
    startTimerHz (4);
}

CabPanel::~CabPanel() { stopTimer(); }

void CabPanel::bindCabMode()
{
    const int channel = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0;

    if (channel == boundChannel)
        return;

    boundChannel = channel;
    cabModeAttachment.reset();
    cabModeAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*processor.apvts.getParameter (channel == 0 ? "amp.cabmode1" : "amp.cabmode2"), cabMode);
}

void CabPanel::timerCallback()
{
    bindCabMode();
    const auto a = irName (processor, AmpProcessor::cabIrProperty, "Built-in"), b = irName (processor, AmpProcessor::cabIr2Property, "none");

    if (a != ir1 || b != ir2)
    {
        ir1 = a;
        ir2 = b;
        repaint();
    }
}

void CabPanel::resized()
{
    onButton.setBounds (getWidth() - 14 - 62, 8, 62, 28);
    speakers = { 16, 44, 100, 100 };
    chip1 = { 128, 46, 156, 28 };
    chip2 = { 128, 78, 156, 28 };
    cabMode.setBounds (128, 112, 156, 30);
    openButton.setBounds (294, 118, 68, 30);
    mix.setBox ({ 306.0f, 46.0f, 40.0f, 40.0f });
    mix.setShowText (true, false);
}

void CabPanel::paint (juce::Graphics& g)
{
    paintBlackPanel (g, getLocalBounds().toFloat());
    fd::drawHeading (g, { 18.0f, 10.0f, 200.0f, 28.0f }, "Cab", "speakers and IRs", false, 21.0f);

    // The cabinet: a tolex box with four speakers; the second IR's blend dims or lights the right-hand pair.
    const auto box = speakers.toFloat();
    g.setColour (juce::Colour (0xff050403));
    g.fillRoundedRectangle (box, 8.0f);
    g.setColour (fd::goldLo());
    g.drawRoundedRectangle (box.reduced (0.5f), 8.0f, 1.5f);

    for (int i = 0; i < 4; ++i)
    {
        const auto cell = juce::Rectangle<float> (box.getX() + 5.0f + (float) (i % 2) * 46.0f, box.getY() + 5.0f + (float) (i / 2) * 46.0f, 44.0f, 44.0f);
        g.setOpacity (ir2 == "none" || i % 2 == 0 ? 1.0f : 0.35f + 0.065f * blend);
        fd::drawArt (g, "speaker", cell.reduced (2.0f));
    }

    const auto chip = [&] (juce::Rectangle<int> area, const juce::String& tag, const juce::String& name, bool dimmed)
    {
        g.setColour (juce::Colour (0xff1c150d));
        g.fillRoundedRectangle (area.toFloat(), 7.0f);
        g.setColour (fd::goldLo());
        g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 7.0f, 1.0f);
        g.setColour (fd::gold());
        g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.06f));
        g.drawText (tag, area.withTrimmedLeft (9).withWidth (34), juce::Justification::centredLeft, false);
        g.setColour (dimmed ? fd::creamDim() : fd::cream());
        g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
        g.drawText (name, area.withTrimmedLeft (44).withTrimmedRight (6), juce::Justification::centredLeft, true);
    };

    chip (chip1, "IR 1", ir1, false);
    chip (chip2, "IR 2", ir2, ir2 == "none");
}

//==============================================================================
// The profiles
ProfilesPanel::ProfilesPanel (AmpProcessor& p, std::function<void (int, const juce::File&)> load)
    : processor (p), loadInto (std::move (load))
{
    library.setTooltip ("Every profile you have downloaded or loaded, grouped by amp: search, favourites, one click to load");
    library.onClick = [this] { if (onLibrary) onLibrary(); };
    browse.setTooltip ("Pick a tone on tone3000.com in your browser; the app downloads the models you choose");
    browse.onClick = [this] { if (onBrowse) onBrowse(); };

    match.setClickingTogglesState (true);
    match.setTooltip ("Brings every profile to the same loudness, so switching between them or to the built-in preamp does not jump");
    matchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "amp.match", match);

    for (auto* b : { &ch1, &ch2 })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (4801);
        b->setTooltip ("Which channel a click on a favourite loads it into");
        b->onClick = [this] { followChannel = false; };
    }

    for (int i = 0; i < 2; ++i)
    {
        auto& b = source[i];
        b.setClickingTogglesState (false);
        b.setTooltip ("Channel " + juce::String (i + 1) + ": lit plays the loaded NAM profile, dark plays the built-in preamp");
        auto* parameter = p.apvts.getParameter (i == 0 ? "amp.source1" : "amp.source2");
        sourceAttachment[i] = std::make_unique<juce::ParameterAttachment> (*parameter, [this, i] (float v) { source[i].setToggleState (v > 0.5f, juce::dontSendNotification); repaint(); });
        sourceAttachment[i]->sendInitialUpdate();
        b.onClick = [this, i]
        {
            const bool on = ! source[i].getToggleState();
            sourceAttachment[i]->setValueAsCompleteGesture (on ? 1.0f : 0.0f);

            if (on && ! processor.nam.status (i).loaded && onLibrary)
                onLibrary();   // nothing loaded yet: pick one
        };
    }

    for (auto* c : { (juce::Component*) &library, (juce::Component*) &browse, (juce::Component*) &match, (juce::Component*) &ch1, (juce::Component*) &ch2, (juce::Component*) &source[0], (juce::Component*) &source[1] })
        addAndMakeVisible (*c);

    rescan();
    timerCallback();
    startTimerHz (4);
}

ProfilesPanel::~ProfilesPanel() { stopTimer(); }

void ProfilesPanel::rescan()
{
    favourites.clear();

    for (const auto& e : namlib::scan())
        if (e.favorite)
            favourites.add (e);

    repaint (listArea);
}

int ProfilesPanel::targetChannel() const { return ch2.getToggleState() ? 1 : 0; }

void ProfilesPanel::timerCallback()
{
    if (followChannel)
    {
        const int channel = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f ? 1 : 0;
        ch1.setToggleState (channel == 0, juce::dontSendNotification);
        ch2.setToggleState (channel == 1, juce::dontSendNotification);
    }

    if (++rescanTicks >= 12)
    {
        rescanTicks = 0;
        rescan();
    }

    bool changed = false;

    for (int i = 0; i < 2; ++i)
    {
        const auto status = processor.nam.status (i);
        const auto now = status.loaded ? status.path : juce::String();

        if (now != loadedNames[i])
        {
            loadedNames[i] = now;
            changed = true;
        }
    }

    if (changed)
        repaint (listArea);
}

juce::Rectangle<int> ProfilesPanel::chipRect (int i) const
{
    return { listArea.getX() + i * 168, listArea.getY(), 160, listArea.getHeight() };
}

juce::String ProfilesPanel::getTooltip()
{
    const auto pos = getMouseXYRelative();
    const int row = rowAt (pos);

    if (juce::isPositiveAndBelow (row, favourites.size()))
        return favourites[row].model + "   (" + favourites[row].amp + ")";

    if (pos.y >= 8 && pos.y < 36)   // the strip's "Ch 1 / Ch 2 name" labels
        for (int c = 0; c < 2; ++c)
            if (pos.x >= 292 + c * 268 && pos.x < 292 + 264 + c * 268 && loadedNames[c].isNotEmpty())
                return juce::File (loadedNames[c]).getFileNameWithoutExtension();

    return {};
}

int ProfilesPanel::rowAt (juce::Point<int> pos) const
{
    if (strip)
    {
        for (int i = 0; i < listArea.getWidth() / 168; ++i)
            if (chipRect (i).contains (pos) && firstRow + i < favourites.size())
                return firstRow + i;

        return -1;
    }

    if (! listArea.contains (pos))
        return -1;

    const int row = firstRow + (pos.y - listArea.getY()) / 24;
    return juce::isPositiveAndBelow (row, favourites.size()) ? row : -1;
}

void ProfilesPanel::mouseDown (const juce::MouseEvent& e)
{
    const int row = rowAt (e.getPosition());

    if (row >= 0 && loadInto)
        loadInto (targetChannel(), favourites[row].file);
}

void ProfilesPanel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const int visible = strip ? listArea.getWidth() / 168 : listArea.getHeight() / 24;
    firstRow = juce::jlimit (0, juce::jmax (0, favourites.size() - visible), firstRow + (wheel.deltaY > 0 ? -1 : 1));
    repaint (listArea);
}

void ProfilesPanel::resized()
{
    if (strip)
    {
        library.setBounds (16, 50, 140, 30);
        browse.setBounds (164, 50, 108, 30);
        listArea = { 292, 44, 520, 36 };
        ch1.setBounds (936, 10, 58, 28);
        ch2.setBounds (998, 10, 58, 28);
        match.setBounds (936, 50, 120, 30);
        source[0].setBounds (292 + 38, 10, 52, 26);
        source[1].setBounds (292 + 268 + 38, 10, 52, 26);
        source[0].setVisible (true);
        source[1].setVisible (true);
        return;
    }

    source[0].setVisible (false);
    source[1].setVisible (false);
    ch1.setBounds (312, 62, 58, 28);
    ch2.setBounds (374, 62, 58, 28);
    match.setBounds (312, 98, 120, 28);
    library.setBounds (16, getHeight() - 36, 140, 28);
    browse.setBounds (164, getHeight() - 36, 108, 28);
    listArea = { 16, 40, 292, ((getHeight() - 40 - 44) / 24) * 24 };
}

void ProfilesPanel::paint (juce::Graphics& g)
{
    if (strip)
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff131314));
        g.fillRoundedRectangle (area, 14.0f);
        g.setColour (juce::Colour (0xff2c2c30));
        g.drawRoundedRectangle (area.reduced (0.5f), 14.0f, 1.0f);
        fd::drawHeading (g, { 18.0f, 8.0f, 260.0f, 34.0f }, "NAM", "profile loader", false, 21.0f);
        g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.06f));
        g.setColour (fd::creamDim());
        g.drawText ("LOAD INTO", juce::Rectangle<int> (840, 14, 92, 18), juce::Justification::centredLeft, false);

        // What each channel is playing now.
        g.setFont (fd::font (fd::Face::SemiBold, 13.0f));

        for (int c = 0; c < 2; ++c)
        {
            const bool usingNam = source[c].getToggleState() && loadedNames[c].isNotEmpty();
            const auto name = usingNam ? juce::File (loadedNames[c]).getFileNameWithoutExtension() : source[c].getToggleState() ? juce::String ("no profile loaded") : juce::String ("Built-in preamp");
            g.setColour (fd::creamDim());
            g.drawText (juce::String ("Ch ") + juce::String (c + 1), juce::Rectangle<int> (292 + c * 268, 12, 34, 22), juce::Justification::centredLeft, false);
            g.setColour (usingNam ? fd::goldHi() : fd::creamDim());
            g.drawText (name, juce::Rectangle<int> (292 + 96 + c * 268, 12, 168, 22), juce::Justification::centredLeft, true);
        }

        if (favourites.isEmpty())
        {
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText ("No favourites yet. Click the star beside a profile in My profiles to keep it here.", listArea, juce::Justification::centredLeft, true);
        }

        const int channel = targetChannel();

        for (int i = 0; i < listArea.getWidth() / 168; ++i)
        {
            const int row = firstRow + i;

            if (row >= favourites.size())
                break;

            const auto chip = chipRect (i).toFloat();
            const bool loaded = loadedNames[channel] == favourites[row].file.getFullPathName();
            g.setColour (loaded ? fd::gold().withAlpha (0.25f) : juce::Colour (0xff1c1c1f));
            g.fillRoundedRectangle (chip, 8.0f);
            g.setColour (loaded ? fd::gold() : juce::Colour (0xff3a3a3f));
            g.drawRoundedRectangle (chip.reduced (0.5f), 8.0f, 1.0f);
            g.setColour (loaded ? fd::goldHi() : fd::cream());
            g.setFont (fd::font (loaded ? fd::Face::Bold : fd::Face::SemiBold, 13.0f));
            g.drawText (favourites[row].model, chip.toNearestInt().reduced (10, 0), juce::Justification::centredLeft, true);
        }

        return;
    }

    paintBlackPanel (g, getLocalBounds().toFloat());
    fd::drawHeading (g, { 18.0f, 10.0f, 260.0f, 28.0f }, "Profiles", "your favourites", false, 21.0f);
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.06f));
    g.drawText ("LOAD INTO", juce::Rectangle<int> (322, 40, 104, 18), juce::Justification::centredLeft, false);

    g.saveState();
    g.reduceClipRegion (listArea);

    if (favourites.isEmpty())
    {
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawFittedText ("No favourites yet. Open My profiles and click the star beside a profile to keep it here.", listArea.reduced (6, 4), juce::Justification::topLeft, 3);
    }

    const int channel = targetChannel();
    const int visible = listArea.getHeight() / 24;

    for (int i = 0; i < visible; ++i)
    {
        const int row = firstRow + i;

        if (row >= favourites.size())
            break;

        auto area = juce::Rectangle<int> (listArea.getX(), listArea.getY() + i * 24, listArea.getWidth(), 22);
        const bool loaded = loadedNames[channel] == favourites[row].file.getFullPathName();
        g.setColour (loaded ? fd::gold().withAlpha (0.22f) : juce::Colour (0xff17110b));
        g.fillRoundedRectangle (area.toFloat(), 6.0f);

        // A small star.
        juce::Path star;
        star.addStar (area.getCentre().withX (area.getX() + 13).toFloat(), 5, 3.0f, 7.0f);
        g.setColour (fd::gold());
        g.fillPath (star);

        g.setColour (loaded ? fd::goldHi() : fd::cream());
        g.setFont (fd::font (loaded ? fd::Face::Bold : fd::Face::SemiBold, 13.0f));
        g.drawText (favourites[row].model, area.withTrimmedLeft (26).withTrimmedRight (110), juce::Justification::centredLeft, true);
        auto right = area;
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Medium, 12.0f));
        g.drawText (favourites[row].amp, right.removeFromRight (106), juce::Justification::centredRight, true);
    }

    g.restoreState();
}

//==============================================================================
// The EQ
class EqPanel::Fader : public juce::Slider
{
public:
    Fader (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
    {
        setSliderStyle (juce::Slider::LinearVertical);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, *this);

        if (auto* parameter = apvts.getParameter (id))
            setDoubleClickReturnValue (true, (double) parameter->convertFrom0to1 (parameter->getDefaultValue()));

        setTitle (id);
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat().reduced (0.0f, 8.0f);
        const float cx = area.getCentreX();
        const float p = (float) juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()));
        const float y = area.getBottom() - p * area.getHeight(), mid = area.getCentreY();

        g.setColour (juce::Colour (0xff050403));
        g.fillRoundedRectangle (cx - 3.0f, area.getY(), 6.0f, area.getHeight(), 3.0f);
        g.setColour (fd::gold().withAlpha (0.35f));
        g.fillRect (cx - 9.0f, mid - 0.5f, 18.0f, 1.0f);
        g.setColour (fd::gold());
        g.fillRoundedRectangle (cx - 2.0f, juce::jmin (y, mid), 4.0f, std::abs (y - mid), 2.0f);

        const auto thumb = juce::Rectangle<float> (20.0f, 11.0f).withCentre ({ cx, y });
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (thumb.translated (0.0f, 1.5f), 3.0f);
        g.setGradientFill (juce::ColourGradient (fd::goldHi(), thumb.getX(), thumb.getY(), fd::goldLo(), thumb.getX(), thumb.getBottom(), false));
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRect (thumb.getX() + 4.0f, thumb.getCentreY() - 0.5f, thumb.getWidth() - 8.0f, 1.0f);
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

namespace
{
juce::String eqLevelText (double v)
{
    const double db = (v - 5.0) * 2.4;
    return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB";
}
}

EqPanel::EqPanel (AmpProcessor& p)
    : processor (p), level (p.apvts, "eq.level", "Level", eqLevelText)
{
    const auto& info = blocks::info (blocks::Eq);

    for (size_t i = 0; i < 10; ++i)
    {
        faders[i] = std::make_unique<Fader> (p.apvts, info.knobs[i].id);
        faders[i]->setTooltip (juce::String (info.knobs[i].label) + " Hz band (double-click to reset)");
        addAndMakeVisible (*faders[i]);
    }

    level.setSkin (fd::Skin::Black);
    level.setShowText (true, false);
    addAndMakeVisible (level);

    onButton.setClickingTogglesState (true);
    onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "eq.on", onButton);
    addAndMakeVisible (onButton);

    resetButton.setTooltip ("Put every band back to flat");
    resetButton.onClick = [this]
    {
        for (int i = 0; i < 10; ++i)
            if (auto* parameter = processor.apvts.getParameter (blocks::info (blocks::Eq).knobs[i].id))
            {
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (parameter->getDefaultValue());
                parameter->endChangeGesture();
            }
    };
    addAndMakeVisible (resetButton);
}

EqPanel::~EqPanel() {}

void EqPanel::mouseDown (const juce::MouseEvent& e)
{
    if (headingArea.contains (e.getPosition()) && onOpen)
        onOpen();
}

void EqPanel::resized()
{
    headingArea = { 14, 6, 150, 34 };
    onButton.setBounds (getWidth() - 14 - 58, 8, 58, 28);
    resetButton.setBounds (getWidth() - 14 - 46 - 6 - 56, 8, 56, 28);
    const int top = 42, h = getHeight() - top - 28;

    for (int i = 0; i < 10; ++i)
        faders[(size_t) i]->setBounds (12 + i * 24, top, 24, h);

    level.setBox ({ 268.0f, 56.0f, 34.0f, 34.0f });
}

void EqPanel::paint (juce::Graphics& g)
{
    paintBlackPanel (g, getLocalBounds().toFloat());
    fd::drawHeading (g, { 18.0f, 10.0f, 140.0f, 28.0f }, "EQ", "ten bands", false, 21.0f);

    static const char* labels[] = { "31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 10.5f));

    for (int i = 0; i < 10; ++i)
        g.drawText (labels[i], juce::Rectangle<int> (6 + i * 24, getHeight() - 26, 36, 16), juce::Justification::centred, false);
}

//==============================================================================
// One pedal on the board
class PedalBoard::Card : public juce::Component
{
public:
    Card (PedalBoard& b, int blockId) : board (b), block (blockId), spec (b.mode != PedalBoard::Mode::Both ? specFor (blockId) : nullptr)
    {
        const auto& info = blocks::info (block);

        for (int index : shownKnobs (block))
        {
            const auto& k = info.knobs[index];
            knobs.push_back (std::make_unique<fd::Knob> (b.processor.apvts, k.id, faceLabel (block, index, k.label), knobFormatFor (k.id)));
            auto& knob = *knobs.back();
            if (spec != nullptr && spec->knobArt < 4)
            {
                knob.setSprite (knobSprite (spec->knobArt), spec->pointer, juce::Colour (spec->pointerInk));
                knob.setLabelColour (juce::Colour (spec->labelInk));

                if (block == blocks::Contour)
                    knob.setFader (juce::Colour (0xffd8dade));   // the seven-band EQ has sliders, not knobs
            }
            else
                knob.setSkin (block == blocks::Drive ? fd::Skin::PedalYellow : fd::Skin::Pedal);

            knob.setShowText (true, false);
            knob.onValueChange = [this, &knob]
            {
                board.say (pedalName (board.processor, block) + ":  " + knob.getTitle() + "  " + knob.getTextFromValue (knob.getValue()));
                repaint();   // the delay's display follows its Time knob
            };
            addAndMakeVisible (knob);
        }

        foot = std::make_unique<Foot> (*this, 0);
        foot->setTitle (juce::String (info.name) + " on or off");
        foot->setTooltip ("Switch " + juce::String (info.name) + " on or off");
        onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (b.processor.apvts, info.onId, *foot);
        foot->onStateChange = [this] { updateLook(); };
        addAndMakeVisible (*foot);

        if (spec != nullptr && spec->foot2X >= 0.0f)
        {
            // The delay's second switch: tempo mode (a tempo and a note in place of the Time knob).
            foot2 = std::make_unique<Foot> (*this, 1);
            foot2->setTitle ("Delay tempo mode");
            foot2->setTooltip ("Tempo mode: the delay time follows a tempo and a note (set them on the large page) instead of the Time knob");
            foot2Attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (b.processor.apvts, "delay.sync", *foot2);
            foot2->onStateChange = [this] { repaint(); };
            addAndMakeVisible (*foot2);
        }

        if (spec != nullptr && spec->selX >= 0.0f && block == blocks::Mod)
        {
            modeSwitch = std::make_unique<ModeSwitch> (*this);
            addAndMakeVisible (*modeSwitch);
        }

        if (spec != nullptr && spec->moreX >= 0.0f)
        {
            // A pedal with controls that do not fit its face says so: a small MORE button that opens the large page.
            more = std::make_unique<MoreButton> (*this);
            addAndMakeVisible (*more);
        }

        if (spec != nullptr && (block == blocks::Reverb || block == blocks::Delay || block == blocks::Chorus))
        {
            if (block == blocks::Chorus)
                typeButton = std::make_unique<TypeButton> (*this, "chorus.type", juce::StringArray { "Classic", "Single", "Triple", "Warm", "Wide" },
                                                           "Chorus type: classic (the chorus it always was), single (one dark, smooth voice), triple (three voices, lusher), warm (two voices, left and right) or wide (three voices with a slow drift)");
            else if (block == blocks::Reverb)
                typeButton = std::make_unique<TypeButton> (*this, "reverb.type", juce::StringArray { "Room", "Plate", "Hall", "Cathedral", "Spring" },
                                                           "Reverb type: room, plate, hall, cathedral or spring");
            else
                typeButton = std::make_unique<TypeButton> (*this, "delay.mode", juce::StringArray { "Stereo", "Analog", "Ping Pong" },
                                                           "Delay type: stereo (each side repeats itself), analog (darker and softer, with a slight wobble) or ping pong (the repeats alternate left and right)");

            addAndMakeVisible (*typeButton);
        }

        addMouseListener (this, true);
        setPaintingIsUnclipped (true);   // the cast shadow reaches past the card
        updateLook();
    }

    int number = 0;
    const PedalSpec* spec = nullptr;   // how this pedal looks (null on the single-row board, which keeps the small cards)

    float scale() const { return spec != nullptr ? (float) getWidth() / spec->w : 1.0f; }
    float specWidth() const { return spec != nullptr ? spec->w : 100.0f; }
    float specHeight() const { return spec != nullptr ? spec->h : 280.0f; }

    bool delaySync() const { return board.processor.apvts.getRawParameterValue ("delay.sync")->load() > 0.5f; }

    void refresh()
    {
        const auto name = pedalName (board.processor, block);

        if (name != shownName || on != isOn (board.processor, block))
            updateLook();

        if (typeButton != nullptr)
            typeButton->refresh();

        if (spec != nullptr && (block == blocks::Delay || block == blocks::Mod))
        {
            // The delay's display and tempo lamp, and the modulation selector, follow their parameters (which the large page and presets also move).
            auto& apvts = board.processor.apvts;
            const auto key = block == blocks::Delay
                ? juce::String (delaySync() ? 1 : 0) + "|" + juce::String (apvts.getRawParameterValue ("delay.tempo")->load()) + "|"
                      + juce::String (apvts.getRawParameterValue ("delay.division")->load()) + "|" + juce::String (knobs[0]->getValue())
                : juce::String();

            if (key != shownKey)
            {
                shownKey = key;
                repaint();
            }

            if (modeSwitch != nullptr)
                modeSwitch->refresh();
        }
    }

    void updateLook()
    {
        on = isOn (board.processor, block);

        for (auto& k : knobs)
            k->setAlpha (on ? 1.0f : 0.55f);

        repaint();
    }

    void resized() override
    {
        const int w = getWidth();
        const int n = (int) knobs.size();

        if (spec != nullptr)
        {
            const float sc = scale();

            for (int i = 0; i < n && i < spec->nKnobs; ++i)
                knobs[(size_t) i]->setLabelScale (juce::jlimit (0.62f, 1.0f, sc / 0.8f) * (spec->footArt == 3 ? 0.88f : 1.0f));

            for (int i = 0; i < n && i < spec->nKnobs; ++i)
                knobs[(size_t) i]->setBox ({ (spec->kx[i] - spec->kd[i] * 0.5f) * sc, (spec->ky[i] - spec->kd[i] * 0.5f) * sc, spec->kd[i] * sc, spec->kd[i] * sc });

            const auto place = [&] (juce::Component& c, float x, float y, float size) { c.setBounds (juce::Rectangle<int> (juce::roundToInt (size * 1.3f * sc), juce::roundToInt (size * 1.3f * sc)).withCentre ({ juce::roundToInt (x * sc), juce::roundToInt (y * sc) })); };
            place (*foot, spec->footX, spec->footY, spec->footSize);

            if (foot2 != nullptr)
                place (*foot2, spec->foot2X, spec->foot2Y, spec->foot2Size);

            if (modeSwitch != nullptr)
                modeSwitch->setBounds (juce::Rectangle<int> (juce::roundToInt (140.0f * sc), juce::roundToInt (62.0f * sc)).withCentre ({ juce::roundToInt (spec->selX * sc), juce::roundToInt ((spec->selY + 7.0f) * sc) }));

            if (typeButton != nullptr)
                typeButton->setBounds (juce::Rectangle<int> (juce::jmax (64, juce::roundToInt (112.0f * sc)), juce::jmax (15, juce::roundToInt (19.0f * sc))).withCentre ({ juce::roundToInt ((block == blocks::Delay ? (spec->disp[0] + spec->disp[2]) * 0.5f : block == blocks::Chorus ? spec->w * 0.5f : 180.0f) * sc), juce::roundToInt ((block == blocks::Delay ? spec->disp[3] + 19.0f : block == blocks::Chorus ? 163.0f : 66.0f) * sc) }));

            if (more != nullptr)
                more->setBounds (juce::Rectangle<int> (juce::jmax (40, juce::roundToInt (50.0f * sc)), juce::jmax (14, juce::roundToInt (18.0f * sc))).withCentre ({ juce::roundToInt (spec->moreX * sc), juce::roundToInt (spec->moreY * sc) }));

            return;
        }

        if (big() && w >= 160 && n >= 2)
        {
            // A layout to suit the pedal: two knobs across the top, the third centred under them.
            const float k = juce::jlimit (52.0f, 78.0f, (float) w * 0.30f);
            const float y1 = 112.0f, y2 = y1 + k + 46.0f;
            const float xl = (float) w * 0.27f - k * 0.5f, xr = (float) w * 0.73f - k * 0.5f, xc = ((float) w - k) * 0.5f;

            if (n == 2)
            {
                knobs[0]->setBox ({ xl, y1 + (k + 46.0f) * 0.5f, k, k });
                knobs[1]->setBox ({ xr, y1 + (k + 46.0f) * 0.5f, k, k });
            }
            else
            {
                knobs[0]->setBox ({ xl, y1, k, k });
                knobs[1]->setBox ({ xr, y1, k, k });
                knobs[2]->setBox ({ xc, y2, k, k });
            }
        }
        else
        {
            const float k = big() ? juce::jlimit (44.0f, 72.0f, (float) w * 0.33f) : 38.0f;
            const float pitch = k + (big() ? 20.0f : 16.0f);
            const float y0 = (big() ? 96.0f : 56.0f) + (float) (3 - n) * pitch * 0.5f;

            for (int i = 0; i < n; ++i)
                knobs[(size_t) i]->setBox ({ ((float) w - k) * 0.5f, y0 + (float) i * pitch, k, k });
        }

        foot->setBounds (juce::Rectangle<int> (big() ? 96 : 60, big() ? 96 : 60).withCentre ({ w / 2, getHeight() - (big() ? 54 : 36) }));
    }

    juce::Rectangle<float> body() const { return getLocalBounds().toFloat().reduced (2.0f).withTrimmedBottom (2.0f); }
    bool big() const { return spec != nullptr; }
    juce::Rectangle<int> titleArea() const
    {
        if (spec != nullptr)
        {
            const float sc = scale(), hgt = juce::jmax (spec->nameSize * 1.5f, 22.0f);
            return juce::Rectangle<float> (10.0f * sc, (spec->nameY - hgt * 0.5f) * sc, (spec->w - 20.0f) * sc, hgt * sc).toNearestInt();
        }

        return juce::Rectangle<int> (6, 18, getWidth() - 12, 32);
    }

    void paintLamp (juce::Graphics& g, juce::Point<float> at, float radius, juce::Colour led, bool lit)
    {
        if (lit)
        {
            g.setGradientFill (juce::ColourGradient (led.withAlpha (0.5f), at.x, at.y, led.withAlpha (0.0f), at.x + radius * 3.2f, at.y, true));
            g.fillEllipse (at.x - radius * 3.2f, at.y - radius * 3.2f, radius * 6.4f, radius * 6.4f);
        }

        const auto disc = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (at);
        g.setGradientFill (juce::ColourGradient (lit ? led.brighter (0.8f) : led.darker (2.4f), at.x - radius * 0.4f, at.y - radius * 0.5f,
                                                 lit ? led.darker (0.2f) : led.darker (3.4f), at.x + radius, at.y + radius, true));
        g.fillEllipse (disc);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawEllipse (disc, 0.8f);
    }

    void paintDesigned (juce::Graphics& g)
    {
        const float sc = scale();
        const auto r = getLocalBounds().toFloat();

        // The cast shadow on the stage, then the pedal itself (its dimmed twin when it is off), then what is printed and lit on it.
        for (int i = 6; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.09f));
            g.fillRoundedRectangle (r.translated (5.0f * sc, 12.0f * sc).expanded ((float) i * 2.2f * sc), (14.0f + (float) i * 2.2f) * sc);
        }

        g.setOpacity (1.0f);   // a picture is drawn at the current colour's opacity: the shadow's would leave it faint
        fd::drawArt (g, on ? juce::String (spec->art) : juce::String (spec->art) + "_off", r);

        if (board.selected == block)
        {
            g.setColour (fd::goldHi());
            g.drawRoundedRectangle (r.expanded (3.0f), 16.0f * sc + 3.0f, 2.5f);
        }

        const juce::Colour ink (spec->nameInk);

        if (isMouseOver (true) || board.selected == block)
        {
            // The grip (drag from anywhere on the pedal) and the place in the chain: a small dark tab, only while the mouse is over the pedal.
            const auto tab = juce::Rectangle<float> (4.0f, 4.0f, 44.0f, 20.0f);
            g.setColour (juce::Colours::black.withAlpha (0.72f));
            g.fillRoundedRectangle (tab, 6.0f);
            g.setColour (juce::Colours::white.withAlpha (0.55f));

            for (int i = 0; i < 6; ++i)
                g.fillEllipse (11.0f + (float) (i % 2) * 5.0f, 8.5f + (float) (i / 2) * 4.5f, 2.8f, 2.8f);

            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.setFont (fd::font (fd::Face::Bold, 12.0f));
            g.drawText (juce::String (number), juce::Rectangle<float> (26.0f, 6.0f, 20.0f, 16.0f), juce::Justification::centred, false);
        }

        shownName = pedalName (board.processor, block);
        auto text = shownName;

        if (spec->caps)
            text = text.toUpperCase();

        const auto nameBox = titleArea().toFloat();
        const bool lightInk = ink.getPerceivedBrightness() > 0.55f;
        g.setFont (fd::font (faceFor (spec->font), spec->nameSize * sc, spec->nameSpacing));

        if (lightInk)
        {
            g.setColour (juce::Colours::black.withAlpha (on ? 0.28f : 0.15f));
            g.drawFittedText (text, nameBox.translated (0.0f, 1.2f * sc).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }

        g.setColour (ink.withAlpha (on ? 1.0f : 0.55f));
        g.drawFittedText (text, nameBox.toNearestInt(), juce::Justification::centred, 1, 0.7f);

        paintLamp (g, { spec->lampX * sc, spec->lampY * sc }, spec->lampR * sc, juce::Colour (spec->led), on);

        if (spec->bandY >= 0.0f)
            paintBand (g, spec, 0.0f, 0.0f, sc, ink.withAlpha (on ? 0.8f : 0.45f));

        paintSub (g, spec, 0.0f, 0.0f, sc, ink.withAlpha (on ? 0.7f : 0.4f));

        if (foot2 != nullptr)
        {
            if (spec->footArt == 3)
            {
                // the lamp sits beside its switch, the name on the other side of it
                paintLamp (g, { (spec->foot2X + spec->lampX - spec->footX) * sc, spec->lampY * sc }, spec->lampR * sc, juce::Colour (spec->led2), delaySync());
                g.setColour (ink.withAlpha (0.85f));
                g.setFont (fd::font (fd::Face::Bold, juce::jmax (8.0f, 12.0f * sc), 0.16f));
                const float ty = (spec->footY - 8.0f) * sc;
                g.drawText ("EFFECT", juce::Rectangle<float> ((spec->footX + 36.0f) * sc, ty, 96.0f * sc, 16.0f * sc), juce::Justification::centredLeft, false);
                g.drawText ("TEMPO", juce::Rectangle<float> ((spec->foot2X + 36.0f) * sc, ty, 96.0f * sc, 16.0f * sc), juce::Justification::centredLeft, false);
            }
            else
            {
                paintLamp (g, { spec->foot2X * sc, spec->lampY * sc }, spec->lampR * sc, juce::Colour (spec->led2), delaySync());
                g.setColour (ink.withAlpha (0.75f));
                g.setFont (fd::font (fd::Face::Bold, juce::jmax (8.0f, 9.5f * sc), 0.12f));
                g.drawText ("EFFECT", juce::Rectangle<float> (spec->footX * sc - 40.0f, (spec->lampY - 18.0f) * sc, 80.0f, 12.0f), juce::Justification::centred, false);
                g.drawText ("TEMPO", juce::Rectangle<float> (spec->foot2X * sc - 40.0f, (spec->lampY - 18.0f) * sc, 80.0f, 12.0f), juce::Justification::centred, false);
            }
        }

        if (spec->disp[2] > 0.0f)
        {
            // The delay's display: the time in milliseconds and the tempo it comes to, or the tempo and note in tempo mode.
            const auto box = juce::Rectangle<float> (spec->disp[0], spec->disp[1], spec->disp[2] - spec->disp[0], spec->disp[3] - spec->disp[1]) * sc;
            auto& apvts = board.processor.apvts;
            const bool sync = delaySync();
            const double ms = 40.0 * std::pow (25.0, knobs[0]->getValue() / 10.0);
            const int bpm = sync ? juce::roundToInt (apvts.getRawParameterValue ("delay.tempo")->load()) : juce::roundToInt (60000.0 / ms);
            juce::String note;

            if (auto* division = apvts.getParameter ("delay.division"))
                note = division->getCurrentValueAsText();

            const juce::Colour lcd = on ? juce::Colour (0xff4ff0ff) : juce::Colour (0xff1b5a63);
            g.setColour (juce::Colour (0xff03181c));
            g.fillRoundedRectangle (box, 3.0f * sc);
            g.setColour (lcd.withAlpha (0.06f));

            for (float y = box.getY() + 2.0f; y < box.getBottom(); y += 3.0f)
                g.drawHorizontalLine ((int) y, box.getX() + 2.0f, box.getRight() - 2.0f);

            g.setColour (lcd.withAlpha (0.8f));
            g.setFont (fd::font (fd::Face::Bold, 11.0f * sc, 0.14f));
            g.drawText (sync ? "TEMPO MODE" : "TIME", box.reduced (10.0f * sc, 6.0f * sc).withHeight (14.0f * sc), juce::Justification::centredLeft, false);
            g.drawText (sync ? note : juce::String(), box.reduced (10.0f * sc, 6.0f * sc).withHeight (14.0f * sc), juce::Justification::centredRight, false);
            g.setColour (lcd);
            g.setFont (fd::font (fd::Face::Bold, 38.0f * sc, 0.02f));
            const auto reading = sync ? juce::String (bpm) + " BPM" : (ms >= 995.0 ? juce::String ("1.0 s") : juce::String (juce::roundToInt (ms)) + " ms");
            g.drawText (reading, box.withTrimmedTop (18.0f * sc).reduced (10.0f * sc, 0.0f), juce::Justification::centred, false);
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (spec != nullptr)
        {
            paintDesigned (g);
            return;
        }

        const auto r = body();
        const auto c = pedalColour (block);
        const auto face = on ? c : c.withMultipliedSaturation (0.3f).withMultipliedBrightness (0.5f);

        if (big())
        {
            // A cast shadow, the box with a front lip (a darker band below the face), a bevelled edge and a sheen.
            for (int i = 6; i >= 1; --i)
            {
                g.setColour (juce::Colours::black.withAlpha (0.09f));
                g.fillRoundedRectangle (r.translated (6.0f, 14.0f).expanded ((float) i * 2.5f), 18.0f + (float) i * 2.5f);
            }

            const float lip = 22.0f;
            const auto top = r.withTrimmedBottom (lip);
            g.setGradientFill (juce::ColourGradient (face.darker (0.35f), r.getX(), r.getBottom() - lip, face.darker (0.8f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 16.0f);
            g.setGradientFill (juce::ColourGradient (face.brighter (0.28f), r.getX(), r.getY(), face.darker (0.22f), r.getX(), top.getBottom(), false));
            g.fillRoundedRectangle (top, 16.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (on ? 0.22f : 0.08f), r.getX(), r.getY(), juce::Colours::transparentWhite, r.getCentreX(), r.getY() + 110.0f, false));
            g.fillRoundedRectangle (top.reduced (3.0f), 14.0f);
            g.setColour (juce::Colours::white.withAlpha (on ? 0.5f : 0.18f));
            g.drawRoundedRectangle (top.reduced (1.5f), 15.0f, 1.2f);   // the lit edge
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.drawRoundedRectangle (r, 16.0f, 1.6f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawHorizontalLine ((int) top.getBottom(), r.getX() + 8.0f, r.getRight() - 8.0f);
        }
        else
        {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 12.0f);
        g.setGradientFill (juce::ColourGradient (face.brighter (0.16f), r.getX(), r.getY(), face.darker (0.4f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (r, 12.0f, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.25f : 0.08f));
        g.drawRoundedRectangle (r.reduced (2.0f), 10.0f, 1.0f);
        }

        if (board.selected == block)
        {
            g.setColour (fd::goldHi());
            g.drawRoundedRectangle (r.expanded (2.5f), 14.0f, 2.5f);
        }

        // Grip dots (drag to move), the place in the chain, the lamp.
        g.setColour (juce::Colours::black.withAlpha (0.4f));

        for (int i = 0; i < 6; ++i)
            g.fillEllipse (r.getX() + 9.0f + (float) (i % 2) * 6.0f, r.getY() + 8.0f + (float) (i / 2) * 5.0f, 3.2f, 3.2f);

        const bool yellow = block == blocks::Drive;
        const auto ink = yellow ? fd::enamelRed() : juce::Colours::white;
        g.setColour (ink.withAlpha (on ? 0.9f : 0.55f));
        g.setFont (fd::font (fd::Face::Bold, 12.0f));
        g.drawText (juce::String (number), juce::Rectangle<float> (r.getCentreX() - 12.0f, r.getY() + 4.0f, 24.0f, 16.0f), juce::Justification::centred, false);

        const auto lamp = juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ r.getRight() - 15.0f, r.getY() + 14.0f });

        if (on)
        {
            g.setColour (fd::pedalLed().withAlpha (0.35f));
            g.fillEllipse (lamp.expanded (6.0f));
        }

        g.setColour (on ? fd::pedalLed() : juce::Colour (0xff2a2a2d));
        g.fillEllipse (lamp);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (lamp, 1.0f);

        if (big())
        {
            // The lamp beside the footswitch.
            const auto led = juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ (float) foot->getBounds().getRight() + 10.0f, (float) foot->getBounds().getCentreY() - 22.0f });

            if (on)
            {
                g.setColour (fd::pedalLed().withAlpha (0.3f));
                g.fillEllipse (led.expanded (8.0f));
            }

            g.setColour (on ? fd::pedalLed() : juce::Colour (0xff1c1c1e));
            g.fillEllipse (led);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawEllipse (led, 1.2f);
        }

        // The name (a click on it opens the large page).
        shownName = pedalName (board.processor, block);
        g.setColour (ink.withAlpha (on ? 1.0f : 0.6f));
        g.setFont (fd::font (fd::Face::Fraktur, big() ? 36.0f : 24.0f));
        g.drawFittedText (shownName, titleArea(), juce::Justification::centred, 1, 0.7f);
    }

    void mouseExit (const juce::MouseEvent& e) override
    {
        if (e.eventComponent == this)
            repaint();
    }

    void mouseEnter (const juce::MouseEvent& e) override
    {
        if (e.eventComponent == this)
            repaint();

        if (e.eventComponent == this)
            board.say (blurbFor (block) + juce::String ("  Click the name to open it, drag the grip to move it, right-click for more."));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (e.eventComponent == this)
            setMouseCursor (titleArea().contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this)
            return;

        if (e.mods.isPopupMenu())
        {
            board.showCardMenu (block);
            return;
        }

        downPoint = e.getEventRelativeTo (&board).getPosition();
        dragging = false;
        pressed = true;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this || ! pressed)
            return;

        const auto here = e.getEventRelativeTo (&board).getPosition();

        if (! dragging && here.getDistanceFrom (downPoint) > 8)
        {
            dragging = true;
            board.dragged = block;
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        }

        if (dragging)
        {
            board.dragPoint = here;
            board.dropMarkX = -2;   // recomputed when painting
            board.repaint();
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this || ! pressed)
            return;

        pressed = false;

        if (dragging)
        {
            dragging = false;
            setMouseCursor (juce::MouseCursor::NormalCursor);
            board.dropAt (block, e.getEventRelativeTo (&board).getPosition());
        }
        else if (titleArea().contains (e.getPosition()) && ! e.mods.isPopupMenu() && board.onOpen)
        {
            board.selected = block;
            board.repaint();
            board.onOpen (block);
        }
    }

    PedalBoard& board;
    int block;
    bool on = false;
    juce::String shownName;

private:
    class Foot : public juce::Button
    {
    public:
        Foot (Card& c, int whichSwitch) : juce::Button ({}), card (c), which (whichSwitch) { setClickingTogglesState (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

        void paintButton (juce::Graphics& g, bool, bool down) override
        {
            if (card.spec != nullptr)
            {
                // The pedal's own switch: the cap sprite a little bigger than the well that is printed into the pedal under it.
                const float fs = which == 0 ? card.spec->footSize : card.spec->foot2Size;
                const int art = card.spec->footArt;
                const float object = (art == 1 ? (fs + 8.0f) * 80.0f / 72.0f : art == 2 ? (fs + 10.0f) * 80.0f / 67.0f : art == 3 ? (fs + 12.0f) * 80.0f / 62.0f : fs * 70.0f / 60.0f) * card.scale();
                if (! down)
                    pedallook::paintCapShadow (g, getLocalBounds().toFloat().getCentre(), object * 0.30f);

                fd::drawArt (g, art == 1 ? "foot_hex" : art == 2 ? "foot_black" : art == 3 ? "foot_steel" : "footswitch",
                             juce::Rectangle<float> (object, object).withCentre (getLocalBounds().toFloat().getCentre()).translated (0.0f, down ? 1.5f : 0.0f));
                return;
            }

            const auto object = getLocalBounds().toFloat().withSizeKeepingCentre (card.big() ? 70.0f : 42.0f, card.big() ? 70.0f : 42.0f).translated (0.0f, down ? 1.5f : 0.0f);
            fd::drawArt (g, "footswitch", object);
        }

        Card& card;
        int which;
    };

    /** The small MORE button on a pedal whose controls do not all fit its face: it opens the large page. */
    class MoreButton : public juce::Button
    {
    public:
        explicit MoreButton (Card& c) : juce::Button ({}), card (c)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTitle ("More controls");
            setTooltip ("More controls: open the large page for this pedal");
            onClick = [this] { if (card.board.onOpen) { card.board.selected = card.block; card.board.repaint(); card.board.onOpen (card.block); } };
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (juce::Colours::black.withAlpha (down ? 0.85f : over ? 0.78f : 0.62f));
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (juce::Colours::white.withAlpha (over ? 0.75f : 0.4f));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (over ? 1.0f : 0.88f));
            g.setFont (fd::font (fd::Face::Bold, juce::jmax (7.0f, r.getHeight() * 0.5f), 0.08f));
            g.drawText ("MORE", r.withTrimmedRight (r.getHeight() * 0.35f), juce::Justification::centred, false);

            // A small arrow after the word.
            juce::Path arrow;
            const float cy = r.getCentreY(), ax = r.getRight() - r.getHeight() * 0.62f, s = r.getHeight() * 0.16f;
            arrow.addTriangle (ax, cy - s, ax, cy + s, ax + s * 1.5f, cy);
            g.fillPath (arrow);
        }

        Card& card;
    };

    /** The big type selector that opens from a pedal's type name, with every name printed at a readable size. Chorus and Reverb: a fluted rotary selector with the names fanned
        round it. Delay: a three-way toggle with the names beside it. Click a name to pick it, click the knob to step to the next, turn the wheel or use the arrow keys. */
    class TypeSelector : public juce::Button
    {
    public:
        enum class Look { Fan, Row, Toggle };

        TypeSelector (Card& c, juce::String id, juce::StringArray choices, juce::String tip, Look l) : juce::Button ({}), card (c), paramId (id), names (choices), look (l)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTitle (tip.upToFirstOccurrenceOf (":", false, false));
            setTooltip (tip + " (click a name to pick it, or turn the mouse wheel)");
            onClick = [this]
            {
                const int n = names.size(), now = current();
                choose (hitSlot >= 0 ? hitSlot : (now + 1) % n);
                if (onPicked) onPicked();
            };
        }

        void choose (int next)
        {
            if (auto* p = card.board.processor.apvts.getParameter (paramId))
            {
                if (next == current())
                    return;

                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 ((float) next));
                p->endChangeGesture();
                card.board.say (names[next]);
            }
        }

        int current() const
        {
            if (auto* p = card.board.processor.apvts.getParameter (paramId))
                return juce::jlimit (0, names.size() - 1, juce::roundToInt (p->convertFrom0to1 (p->getValue())));

            return 0;
        }

        void refresh()
        {
            if (current() != shown)
                repaint();
        }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            const int n = names.size();
            const int step = w.deltaY > 0 ? 1 : -1;
            if (w.deltaY != 0.0f)
                choose (juce::jlimit (0, n - 1, current() + step));
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            const int n = names.size();

            if (k == juce::KeyPress::leftKey || k == juce::KeyPress::upKey)   { choose ((current() + n - 1) % n); return true; }
            if (k == juce::KeyPress::rightKey || k == juce::KeyPress::downKey) { choose ((current() + 1) % n); return true; }
            return juce::Button::keyPressed (k);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            hitSlot = slotAt (e.position);
            juce::Button::mouseDown (e);
        }

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            shown = current();
            const auto b = getLocalBounds().toFloat();
            const int n = names.size();

            if (look == Look::Fan)
            {
                const auto c = fanCentre();
                const float kr = fanKnobRadius();

                for (int i = 0; i < n; ++i)
                {
                    const auto p = fanLabel (i);
                    const bool on = i == shown;
                    const float lh = juce::jlimit (9.0f, 17.0f, b.getHeight() * 0.075f);
                    g.setColour (on ? juce::Colour (0xffffd56b) : juce::Colours::white.withAlpha (0.92f));
                    g.setFont (fd::font (on ? fd::Face::Bold : fd::Face::Medium, lh, 0.08f));
                    const float w = ((float) names[i].length() + 1.0f) * lh * 0.85f;
                    g.drawText (names[i].toUpperCase(), juce::Rectangle<float> (w, lh * 1.4f).withCentre (p), juce::Justification::centred, false);
                    const auto d = fanDot (i);
                    g.setColour (on ? juce::Colour (0xffffd56b) : juce::Colours::white.withAlpha (0.4f));
                    g.fillEllipse (d.x - (on ? 2.6f : 1.6f), d.y - (on ? 2.6f : 1.6f), on ? 5.2f : 3.2f, on ? 5.2f : 3.2f);
                }

                // the fluted knob, its red pointer turned to the chosen name
                g.setColour (juce::Colours::black.withAlpha (0.55f));
                g.fillEllipse (c.x - kr - 1.5f, c.y - kr - 0.5f, (kr + 1.5f) * 2.0f, (kr + 1.5f) * 2.0f);

                const float angle = fanAngle (shown);

                for (int f = 0; f < 20; ++f)
                {
                    const float a = juce::MathConstants<float>::twoPi * (float) f / 20.0f;
                    g.setColour (juce::Colour (0xff17171a));
                    g.drawLine (c.x + std::sin (a) * kr * 0.9f, c.y - std::cos (a) * kr * 0.9f, c.x + std::sin (a) * (kr + 1.2f), c.y - std::cos (a) * (kr + 1.2f), 1.6f);
                }

                g.setColour (juce::Colour (0xff1c1c20));
                g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2f2f2), c.x - kr * 0.6f, c.y - kr * 0.6f, juce::Colour (0xff8e8e92), c.x + kr * 0.7f, c.y + kr * 0.7f, false));
                g.fillEllipse (c.x - kr * 0.68f, c.y - kr * 0.68f, kr * 1.36f, kr * 1.36f);
                g.setColour (juce::Colours::white.withAlpha (over ? 0.95f : 0.6f));
                g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

                juce::Path pointer;
                pointer.addTriangle (0.0f, -kr * 0.95f, kr * 0.26f, -kr * 0.42f, -kr * 0.26f, -kr * 0.42f);
                g.setColour (juce::Colour (0xffff5a3c));
                g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
                return;
            }

            // Row and Toggle: the names evenly spaced in a dark slot; the chosen one lit.
            const auto slot = b.reduced (0.5f);
            g.setColour (juce::Colours::black.withAlpha (over ? 0.8f : 0.66f));
            g.fillRoundedRectangle (slot, slot.getHeight() * 0.5f);
            g.setColour (juce::Colours::white.withAlpha (over ? 0.7f : 0.38f));
            g.drawRoundedRectangle (slot, slot.getHeight() * 0.5f, 1.0f);

            for (int i = 0; i < n; ++i)
            {
                const auto cell = slotRect (i);
                const bool on = i == shown;

                if (on)
                {
                    const auto tab = cell.reduced (1.0f, 1.5f);

                    if (look == Look::Toggle)
                    {
                        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f4f4), tab.getX(), tab.getY(), juce::Colour (0xff9b9b9f), tab.getX(), tab.getBottom(), false));
                        g.fillRoundedRectangle (tab, tab.getHeight() * 0.5f);
                        g.setColour (juce::Colours::black.withAlpha (0.6f));
                        g.drawRoundedRectangle (tab, tab.getHeight() * 0.5f, 1.0f);
                    }
                    else
                    {
                        g.setColour (juce::Colour (0xffffd56b));
                        g.fillRoundedRectangle (tab, tab.getHeight() * 0.5f);
                    }
                }

                g.setColour (on ? juce::Colour (0xff1a1408) : juce::Colours::white.withAlpha (over ? 0.95f : 0.85f));
                g.setFont (fd::font (on ? fd::Face::Bold : fd::Face::Medium, look == Look::Toggle ? juce::jlimit (8.0f, 17.0f, b.getHeight() * 0.3f) : juce::jmax (7.0f, b.getHeight() * 0.5f), 0.06f));
                g.drawText (names[i].toUpperCase(), cell, juce::Justification::centred, false);
            }
        }

        Card& card;
        juce::String paramId;
        juce::StringArray names;
        Look look;
        int shown = 0, hitSlot = -1;
        std::function<void()> onPicked;

    private:
        // Row and Toggle: each name gets a share of the width in proportion to its length, so a long one (CATHEDRAL) is not squeezed.
        juce::Rectangle<float> slotRect (int i) const
        {
            float total = 0.0f;
            for (const auto& s : names)
                total += (float) s.length() + 2.0f;

            const auto b = getLocalBounds().toFloat().reduced (2.0f, 0.0f);
            float x = b.getX();

            for (int k = 0; k < i; ++k)
                x += b.getWidth() * ((float) names[k].length() + 2.0f) / total;

            return { x, b.getY(), b.getWidth() * ((float) names[i].length() + 2.0f) / total, b.getHeight() };
        }

        juce::Point<float> fanCentre() const { return { getWidth() * 0.5f, getHeight() * 0.5f }; }
        float fanKnobRadius() const { return juce::jmin (getWidth() * 0.12f, getHeight() * 0.16f); }
        float fanAngle (int i) const { return juce::degreesToRadians (-120.0f + 240.0f * (float) i / (float) juce::jmax (1, names.size() - 1)); }

        juce::Point<float> fanDot (int i) const
        {
            const auto c = fanCentre();
            const float a = fanAngle (i), r = fanKnobRadius() + 5.0f;
            return { c.x + std::sin (a) * r, c.y - std::cos (a) * r };
        }

        juce::Point<float> fanLabel (int i) const
        {
            const auto c = fanCentre();
            const float a = fanAngle (i);
            const float rx = getWidth() * 0.33f, ry = getHeight() * 0.40f;
            return { c.x + std::sin (a) * rx, c.y - std::cos (a) * ry };
        }

        int slotAt (juce::Point<float> p) const
        {
            const int n = names.size();

            if (look == Look::Fan)
            {
                if (p.getDistanceFrom (fanCentre()) <= fanKnobRadius() + 3.0f)
                    return -1;   // the knob itself: step to the next

                int best = 0;
                float bestD = 1.0e9f;

                for (int i = 0; i < n; ++i)
                    if (const float d = p.getDistanceFrom (fanLabel (i)); d < bestD)
                        bestD = d, best = i;

                return best;
            }

            for (int i = 0; i < n; ++i)
                if (slotRect (i).expanded (0.0f, 4.0f).contains (p))
                    return i;

            return -1;
        }
    };

    /** The reverb's type: a small window on the face with the name (ROOM, PLATE, HALL, CATHEDRAL, SPRING) and an arrow each side. Click the left half for the one before, the right for the next. */
    class TypeButton : public juce::Button
    {
    public:
        TypeButton (Card& c, juce::String id, juce::StringArray choices, juce::String tip) : juce::Button ({}), card (c), paramId (id), names (choices)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTitle (tip.upToFirstOccurrenceOf (":", false, false));
            setTooltip (tip + " (arrows step through them, click the name to open the selector with every name on it)");
            onClick = [this]
            {
                if (auto* p = card.board.processor.apvts.getParameter (paramId))
                {
                    const int n = names.size(), now = current();

                    if (clickedMiddle)
                    {
                        // the name opens the big selector, with every name printed at a readable size
                        openSelector();
                        return;
                    }

                    choose ((now + (clickedLeft ? n - 1 : 1)) % n);
                }
            };
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::downKey)
            {
                openSelector();
                return true;
            }

            return juce::Button::keyPressed (k);
        }

        void openSelector()
        {
            const bool toggle = paramId == "delay.mode";
            auto* panel = new TypeSelector (card, paramId, names, getTooltip().upToFirstOccurrenceOf (" (", false, false),
                                            toggle ? TypeSelector::Look::Toggle : TypeSelector::Look::Fan);
            panel->setSize (toggle ? 380 : 380, toggle ? 64 : 270);
            auto& out = juce::CallOutBox::launchAsynchronously (std::unique_ptr<juce::Component> (panel), getScreenBounds(), nullptr);
            panel->onPicked = [safe = juce::Component::SafePointer<juce::Component> (&out)] { if (safe != nullptr) safe->exitModalState (0); };
        }

        void choose (int next)
        {
            if (auto* p = card.board.processor.apvts.getParameter (paramId))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 ((float) next));
                p->endChangeGesture();
                card.board.say (names[next]);
            }
        }

        int current() const
        {
            if (auto* p = card.board.processor.apvts.getParameter (paramId))
                return juce::jlimit (0, names.size() - 1, juce::roundToInt (p->convertFrom0to1 (p->getValue())));

            return 0;
        }

        void refresh()
        {
            if (current() != shown)
                repaint();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            clickedMiddle = e.x >= getWidth() * 3 / 10 && e.x < getWidth() * 7 / 10;
            clickedLeft = e.x < getWidth() / 2;
            juce::Button::mouseDown (e);
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            shown = current();
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (juce::Colours::black.withAlpha (down ? 0.85f : over ? 0.78f : 0.62f));
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (juce::Colours::white.withAlpha (over ? 0.75f : 0.4f));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (over ? 1.0f : 0.9f));
            g.setFont (fd::font (fd::Face::Bold, juce::jmax (7.0f, r.getHeight() * 0.52f), 0.1f));
            g.drawText (names[shown].toUpperCase(), r, juce::Justification::centred, false);

            const float cy = r.getCentreY(), s = r.getHeight() * 0.17f, inset = r.getHeight() * 0.55f;
            juce::Path left, right;
            left.addTriangle (r.getX() + inset, cy, r.getX() + inset + s * 1.5f, cy - s, r.getX() + inset + s * 1.5f, cy + s);
            right.addTriangle (r.getRight() - inset, cy, r.getRight() - inset - s * 1.5f, cy - s, r.getRight() - inset - s * 1.5f, cy + s);
            g.fillPath (left);
            g.fillPath (right);
        }

        Card& card;
        juce::String paramId;
        juce::StringArray names;
        int shown = 0;
        bool clickedLeft = false, clickedMiddle = false;
    };

    /** The modulation pedal's three-way selector (chorus, flanger, phaser): three lamps in a slot, click one. */
    class ModeSwitch : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ModeSwitch (Card& c) : card (c)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTooltip ("Modulation type: chorus, flanger or phaser");
            setTitle ("Modulation type");
        }

        int current() const
        {
            if (auto* p = card.board.processor.apvts.getParameter ("mod.mode"))
                return juce::jlimit (0, 2, juce::roundToInt (p->convertFrom0to1 (p->getValue())));

            return 0;
        }

        void refresh()
        {
            if (current() != shown)
                repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const float sc = card.scale();
            shown = current();
            const juce::Colour led (card.spec->led);
            static const char* names[] = { "CHORUS", "FLANGER", "PHASER" };

            for (int i = 0; i < 3; ++i)
            {
                const juce::Point<float> at (70.0f * sc + (float) (i - 1) * 50.0f * sc, 24.0f * sc - 7.0f * sc);
                card.paintLamp (g, at, 5.0f * sc, led, i == shown);
                g.setColour (juce::Colour (card.spec->labelInk).withAlpha (i == shown ? 1.0f : 0.6f));
                g.setFont (fd::font (fd::Face::Bold, juce::jmax (7.5f, 8.5f * sc), 0.04f));
                g.drawText (names[i], juce::Rectangle<float> (at.x - 26.0f * sc, at.y + 32.0f * sc, 52.0f * sc, 14.0f * sc), juce::Justification::centred, false);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const float mid = 70.0f * card.scale(), reach = 25.0f * card.scale();
            const int index = (float) e.x < mid - reach ? 0 : (float) e.x > mid + reach ? 2 : 1;

            if (auto* p = card.board.processor.apvts.getParameter ("mod.mode"))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
                p->endChangeGesture();
            }

            card.board.say ("Modulation: " + juce::String (index == 0 ? "Chorus" : index == 1 ? "Flanger" : "Phaser"));
            repaint();
            card.repaint();
        }

        Card& card;
        int shown = -1;
    };

    std::vector<std::unique_ptr<fd::Knob>> knobs;
    std::unique_ptr<Foot> foot, foot2;
    std::unique_ptr<ModeSwitch> modeSwitch;
    std::unique_ptr<MoreButton> more;
    std::unique_ptr<TypeButton> typeButton;
    juce::String shownKey;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment, foot2Attachment;
    juce::Point<int> downPoint;
    bool pressed = false, dragging = false;
};

//==============================================================================
PedalBoard::PedalBoard (AmpProcessor& p, Mode m)
    : processor (p), mode (m)
{
    for (int b = 0; b < blocks::Count; ++b)
    {
        if (b == blocks::Amp || b == blocks::Cab || b == blocks::Eq || ! blocks::info (b).ready || blocks::info (b).onId == nullptr)
            continue;

        cards[(size_t) b] = std::make_unique<Card> (*this, b);
        addChildComponent (*cards[(size_t) b]);
    }

    processor.chainBroadcaster.addChangeListener (this);
    startTimerHz (10);
}

PedalBoard::~PedalBoard()
{
    stopTimer();
    processor.chainBroadcaster.removeChangeListener (this);
}

void PedalBoard::say (const juce::String& text)
{
    if (onStatus)
        onStatus (text);
}

bool PedalBoard::visibleOnBoard (int block) const
{
    return (processor.getHiddenMask() & (1 << block)) == 0 || isOn (processor, block);
}

bool PedalBoard::isOnBoard (int block) const
{
    return std::find (pre.begin(), pre.end(), block) != pre.end() || std::find (post.begin(), post.end(), block) != post.end();
}

bool PedalBoard::isBeforeAmp (int block) const
{
    return std::find (pre.begin(), pre.end(), block) != pre.end();
}

juce::Rectangle<int> PedalBoard::getCardBounds (int block) const
{
    return cards[(size_t) block] != nullptr && isOnBoard (block) ? cards[(size_t) block]->getBounds() : juce::Rectangle<int>();
}

void PedalBoard::timerCallback()
{
    int sig = processor.getHiddenMask();

    for (int b = 0; b < blocks::Count; ++b)
        if (blocks::info (b).onId != nullptr && isOn (processor, b))
            sig |= 1 << (b + 16);

    if (sig != signature)
    {
        signature = sig;
        layoutCards();
    }

    for (auto& c : cards)
        if (c != nullptr && c->isVisible())
            c->refresh();
}

namespace
{
constexpr int cardTop = 44, cardHeight = 280, cardGap = 12, plusWidth = 36, middleGap = 80, sidePad = 16, jackWidth = 26;
constexpr int bigTop = 36, bigHeight = 480, bigGap = 14, bigPlus = 44;
}

void PedalBoard::layoutCards()
{
    pre.clear();
    post.clear();
    const auto order = processor.getChainOrder();
    int ampAt = 0;

    for (int i = 0; i < blocks::Count; ++i)
        if (order[(size_t) i] == blocks::Amp)
            ampAt = i;

    for (int i = 0; i < blocks::Count; ++i)
    {
        const int b = order[(size_t) i];

        if (cards[(size_t) b] == nullptr || ! visibleOnBoard (b))
            continue;

        (i < ampAt ? pre : post).push_back (b);
    }

    for (auto& c : cards)
        if (c != nullptr)
            c->setVisible (false);

    plus[0] = plus[1] = {};
    inJack = outJack = gap = {};

    if (mode != Mode::Both)
    {
        // One side of the amp, large: the pedals in a row, centred, with a plus after the last.
        const auto& list = mode == Mode::Pre ? pre : post;
        const int n = (int) list.size();
        // One row, or two when that makes the pedals bigger (and so their words readable): every pedal at one scale.
        const int stageH = juce::jmax (bigHeight, getHeight() - 36 - 24);
        const int rowGap = 18;
        float tallest = 1.0f;

        for (int b : list)
            tallest = juce::jmax (tallest, cards[(size_t) b]->specHeight());

        const auto widthOf = [&] (int from, int to)
        {
            float sum = 0.0f;

            for (int k = from; k < to; ++k)
                sum += cards[(size_t) list[(size_t) k]]->specWidth();

            return sum;
        };

        int split = n;   // the first row holds list[0..split)
        float scale = 1.0f;

        if (n > 0)
        {
            const int room1 = getWidth() - 2 * 24 - bigPlus - bigGap - juce::jmax (0, n - 1) * bigGap;
            scale = juce::jlimit (0.3f, 1.3f, juce::jmin ((float) room1 / widthOf (0, n), (float) bigHeight / tallest));

            float best = 0.0f;
            std::vector<float> trial ((size_t) n + 1, 0.0f);

            for (int cut = 1; cut < n && n >= 4; ++cut)
            {
                const int roomA = getWidth() - 2 * 24 - (cut - 1) * bigGap, roomB = getWidth() - 2 * 24 - bigPlus - bigGap - (n - cut - 1) * bigGap;
                trial[(size_t) cut] = juce::jlimit (0.3f, 1.3f, juce::jmin ((float) roomA / widthOf (0, cut), juce::jmin ((float) roomB / widthOf (cut, n), (float) (stageH - rowGap) / (2.0f * tallest))));
                best = juce::jmax (best, trial[(size_t) cut]);
            }

            if (best > scale * 1.12f)
            {
                // among the cuts nearly as big as the best, the one that makes the two rows closest in width
                float bestGap = 1.0e9f;

                for (int cut = 1; cut < n; ++cut)
                    if (trial[(size_t) cut] >= best * 0.9f)
                    {
                        const float gap = std::abs (widthOf (0, cut) - widthOf (cut, n));

                        if (gap < bestGap)
                        {
                            bestGap = gap;
                            split = cut;
                            scale = trial[(size_t) cut];
                        }
                    }
            }
        }

        const bool twoRows = split < n;
        const int rowH = twoRows ? (stageH - rowGap) / 2 : bigHeight;
        const int top = twoRows ? 36 : juce::jmax (8, (getHeight() - bigHeight) / 2 - 10);
        int number = mode == Mode::Pre ? 1 : (int) pre.size() + 1;
        int lastRight = 0, lastRowTop = top;

        for (int row = 0; row < (twoRows ? 2 : 1); ++row)
        {
            const int from = row == 0 ? 0 : split, to = row == 0 ? split : n;
            int widths = 0;

            for (int k = from; k < to; ++k)
                widths += juce::roundToInt (cards[(size_t) list[(size_t) k]]->specWidth() * scale);

            const bool hasPlus = row == (twoRows ? 1 : 0);
            const int total = (n == 0 ? 220 : widths) + juce::jmax (0, to - from - 1) * bigGap + (hasPlus ? bigGap + bigPlus : 0);
            int x = (getWidth() - total) / 2;
            const int rowTop = top + row * (rowH + rowGap);

            for (int k = from; k < to; ++k)
            {
                auto& card = *cards[(size_t) list[(size_t) k]];
                const int pw = juce::roundToInt (card.specWidth() * scale);
                const int ph = juce::roundToInt (card.specHeight() * (float) pw / card.specWidth());
                card.number = number++;
                card.setBounds (x, rowTop + (rowH - ph) / 2, pw, ph);   // centred in its row
                card.setVisible (true);
                card.repaint();
                x += pw + bigGap;
            }

            lastRight = x;
            lastRowTop = rowTop;
        }

        plus[mode == Mode::Pre ? 0 : 1] = juce::Rectangle<int> (bigPlus, 110).withCentre ({ lastRight + bigPlus / 2, lastRowTop + rowH / 2 });
        gap = { 0, top, 0, twoRows ? stageH : bigHeight };
        repaint();
        return;
    }

    const int n1 = (int) pre.size(), n2 = (int) post.size();
    const int left = sidePad + jackWidth + 8, right = getWidth() - sidePad - jackWidth - 8;
    const int fixed = middleGap + 2 * (cardGap + plusWidth) + (juce::jmax (0, n1 - 1) + juce::jmax (0, n2 - 1)) * cardGap;
    const int pw = n1 + n2 == 0 ? 100 : juce::jlimit (70, 108, (right - left - fixed) / (n1 + n2));
    int x = left;
    int number = 1;

    const auto place = [&] (const std::vector<int>& list)
    {
        for (int b : list)
        {
            auto& card = *cards[(size_t) b];
            card.number = number++;
            card.setBounds (x, cardTop, pw, cardHeight);
            card.setVisible (true);
            card.repaint();
            x += pw + cardGap;
        }
    };

    place (pre);
    plus[0] = juce::Rectangle<int> (plusWidth, 72).withCentre ({ x + plusWidth / 2, cardTop + cardHeight / 2 });
    x += plusWidth;
    gap = { x, cardTop, middleGap, cardHeight };
    x += middleGap;
    place (post);
    plus[1] = juce::Rectangle<int> (plusWidth, 72).withCentre ({ x + plusWidth / 2, cardTop + cardHeight / 2 });

    inJack = juce::Rectangle<int> (jackWidth, jackWidth).withCentre ({ sidePad + jackWidth / 2, cardTop + cardHeight / 2 });
    outJack = juce::Rectangle<int> (jackWidth, jackWidth).withCentre ({ getWidth() - sidePad - jackWidth / 2, cardTop + cardHeight / 2 });
    repaint();
}

void PedalBoard::takeOff (int block)
{
    setBlockOn (processor, block, false);
    processor.setBlockHidden (block, true);

    if (selected == block)
        selected = -1;

    layoutCards();
}

void PedalBoard::putBack (int block, bool beforeAmp)
{
    processor.setBlockHidden (block, false);
    setBlockOn (processor, block, true);
    processor.setChainOrder (blocks::moved (processor.getChainOrder(), block, beforeAmp ? (int) blocks::Amp : -1));
    layoutCards();
}

namespace
{
    /** One row of the "add a pedal" menu: the pedal's own picture, its name and what it does. A pedal already on the board is dimmed and cannot be picked. */
    class PedalPickItem : public juce::PopupMenu::CustomComponent
    {
    public:
        PedalPickItem (int blockId, const juce::String& artName, const juce::String& blurbText, bool onBoardAlready)
            : block (blockId), art (artName), blurb (blurbText), onBoard (onBoardAlready) {}

        void getIdealSize (int& w, int& h) override { w = 292; h = 44; }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (4.0f, 1.0f);
            const bool lit = isItemHighlighted() && ! onBoard;

            if (lit)
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a4618), r.getX(), r.getY(), juce::Colour (0xff3a2d0e), r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, 5.0f);
                g.setColour (ui::fd::gold());
                g.fillRoundedRectangle (r.getX() + 1.5f, r.getY() + 7.0f, 3.0f, r.getHeight() - 14.0f, 1.5f);
            }

            // The picture sits in a small recessed window so every pedal reads the same size.
            auto well = juce::Rectangle<float> (r.getX() + 12.0f, r.getY() + 3.0f, 36.0f, r.getHeight() - 6.0f);
            g.setColour (juce::Colour (0xff070605));
            g.fillRoundedRectangle (well, 4.0f);
            g.setColour (ui::fd::goldLo().withAlpha (0.7f));
            g.drawRoundedRectangle (well, 4.0f, 1.0f);

            const auto info = ui::fd::artInfo (art);
            const float scale = juce::jmin ((well.getWidth() - 6.0f) / (float) info.w, (well.getHeight() - 6.0f) / (float) info.h);
            const auto pic = juce::Rectangle<float> ((float) info.w * scale, (float) info.h * scale).withCentre (well.getCentre());

            {
                juce::Graphics::ScopedSaveState save (g);
                g.setOpacity (onBoard ? 0.35f : 1.0f);
                ui::fd::drawArt (g, art, pic);
            }

            auto text = r.withTrimmedLeft (60.0f).withTrimmedRight (10.0f);
            const auto name = juce::String (blocks::info (block).name);

            g.setColour (onBoard ? ui::fd::dim() : lit ? ui::fd::goldHi() : ui::fd::cream());
            g.setFont (ui::fd::font (ui::fd::Face::SemiBold, 15.0f));
            g.drawText (name, text.withHeight (r.getHeight() * 0.5f).translated (0.0f, 4.0f), juce::Justification::bottomLeft, false);

            g.setColour (onBoard ? ui::fd::dim() : ui::fd::creamDim());
            g.setFont (ui::fd::font (ui::fd::Face::Medium, 12.0f));
            g.drawText (onBoard ? juce::String ("On the board") : blurb, text.withTrimmedTop (r.getHeight() * 0.5f + 5.0f), juce::Justification::topLeft, true);
        }

    private:
        int block;
        juce::String art, blurb;
        bool onBoard;
    };
}

void PedalBoard::showAddMenu (bool beforeAmp)
{
    struct Entry { int block; const char* art; const char* blurb; };
    struct Group { const char* title; std::vector<Entry> items; };

    const std::vector<Group> groups =
    {
        { "Dynamics",   { { blocks::Gate, "pedal_gate", "Noise gate that tightens the tail" },
                          { blocks::Comp, "pedal_comp", "Evens out loud and soft playing" } } },
        { "Drive",      { { blocks::Boost, "pedal_boost", "Clean boost, with a bass option" },
                          { blocks::Drive, "pedal_drive", "Classic overdrive" },
                          { blocks::Jade, "pedal_jade", "Green overdrive with a mid hump" },
                          { blocks::Lemon, "pedal_lemon", "Plain op-amp overdrive" },
                          { blocks::Gilt, "pedal_gilt", "Open, transparent overdrive" },
                          { blocks::Gnaw, "pedal_gnaw", "Hard-clipping distortion" },
                          { blocks::Fuzz, "pedal_fuzz", "Thick two-transistor fuzz" } } },
        { "Pitch",      { { blocks::Octave, "pedal_octave", "Octave down and up, for single notes" },
                          { blocks::Harmonizer, "pedal_harmonizer", "Second voice in your key, for twin leads" } } },
        { "Tone",       { { blocks::Contour, "pedal_contour", "Seven-band EQ with sliders, before or after the amp" },
                          { blocks::Wah, "pedal_wah", "Wah: moved by the knob, a MIDI expression pedal or how hard you pick" },
                          { blocks::Sustain, "pedal_sustain", "Sustainer: holds the note so it sings, without more gain" } } },
        { "Modulation", { { blocks::Trem, "pedal_trem", "Tremolo, tempo-synced if you like" },
                          { blocks::Chorus, "pedal_chorus", "Thickens the sound with a slow wobble" },
                          { blocks::Flanger, "pedal_flanger", "Jet-plane sweep" },
                          { blocks::Mod, "pedal_mod", "Phaser, a swirling sweep" } } },
        { "Time",       { { blocks::Delay, "pedal_delay", "Stereo, analog or ping-pong echo" },
                          { blocks::Reverb, "pedal_reverb", "Rooms, plates, springs and more" } } },
    };

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader (beforeAmp ? "Add a pedal before the amp" : "Add a pedal after the cab");

    for (const auto& group : groups)
    {
        bool any = false;

        for (const auto& e : group.items)
            any = any || cards[(size_t) e.block] != nullptr;

        if (! any)
            continue;

        menu.addSeparator();
        menu.addSectionHeader (group.title);

        for (const auto& e : group.items)
            if (cards[(size_t) e.block] != nullptr)
            {
                const bool on = isOnBoard (e.block);
                juce::PopupMenu::Item item (blocks::info (e.block).name);
                item.itemID = 100 + e.block;
                item.isEnabled = ! on;
                item.customComponent = new PedalPickItem (e.block, e.art, e.blurb, on);
                menu.addItem (std::move (item));
            }
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (plus[beforeAmp ? 0 : 1])),
                        [safe = juce::Component::SafePointer<PedalBoard> (this), beforeAmp] (int result)
                        {
                            if (safe != nullptr && result >= 100)
                                safe->putBack (result - 100, beforeAmp);
                        });
}

void PedalBoard::showCardMenu (int block)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());

    if (isOnBoard (block))
        menu.addItem (500, isBeforeAmp (block) ? "Move to Post-Effects (after the cab)" : "Move to Pre-Effects (before the amp)");

    menu.addItem (200 + block, "Take " + juce::String (blocks::info (block).name) + " off the board");
    menu.addItem (300, "Tidy up (every pedal to its own side of the amp)");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (juce::Rectangle<int> (juce::Desktop::getMousePosition(), juce::Desktop::getMousePosition()).expanded (1)).withMinimumWidth (250), [safe = juce::Component::SafePointer<PedalBoard> (this), block] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 500)
        {
            const bool toPre = ! safe->isBeforeAmp (block);
            safe->processor.setChainOrder (blocks::moved (safe->processor.getChainOrder(), block, toPre ? (int) blocks::Amp : -1));
        }
        else if (result >= 300)  safe->processor.setChainOrder (blocks::tidied (safe->processor.getChainOrder()));
        else if (result >= 200)  safe->takeOff (result - 200);
    });
}

void PedalBoard::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < 2; ++i)
        if (plus[i].contains (e.getPosition()))
        {
            showAddMenu (i == 0);
            return;
        }

}

void PedalBoard::mouseMove (const juce::MouseEvent& e)
{
    const bool overPlus = plus[0].contains (e.getPosition()) || plus[1].contains (e.getPosition());
    setMouseCursor (overPlus ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);

    if (overPlus)
        say ("Add a pedal here: the ones you have taken off the board are listed, with the ones already on it greyed.");
}

int PedalBoard::dropBefore (juce::Point<int> where, int movedBlock) const
{
    const int split = mode == Mode::Pre ? 1 << 30 : mode == Mode::Post ? -(1 << 30) : gap.getCentreX();
    const auto& list = where.x < split ? pre : post;

    for (int b : list)
        if (b != movedBlock && cards[(size_t) b]->getBounds().getCentreX() > where.x)
            return b;

    return where.x < split ? (int) blocks::Amp : -1;
}

void PedalBoard::dropAt (int block, juce::Point<int> where)
{
    const int before = dropBefore (where, block);
    const auto order = processor.getChainOrder();
    const auto next = blocks::moved (order, block, before);

    dragged = -1;
    dropMarkX = -1;

    if (next != order)
        processor.setChainOrder (next);

    repaint();
}

void PedalBoard::paint (juce::Graphics& g)
{
    if (mode != Mode::Both)
    {
        // Flat: the pedals on the dark stage, a cable behind them, and the plus.
        if (! plus[mode == Mode::Pre ? 0 : 1].isEmpty() && getWidth() > 0)
        {
            const auto list = mode == Mode::Pre ? pre : post;
            const int cyBig = gap.getY() + gap.getHeight() - 88;
            juce::ignoreUnused (cyBig);
            const auto hoverPlus = plus[mode == Mode::Pre ? 0 : 1];
            const bool hover = hoverPlus.contains (getMouseXYRelative());
            const auto r = hoverPlus.toFloat();
            g.setColour (juce::Colour (0xff1a1a1c));
            g.fillRoundedRectangle (r, 12.0f);
            g.setColour (hover ? fd::goldHi() : juce::Colour (0xff4a4a4e));
            g.drawRoundedRectangle (r.reduced (0.75f), 12.0f, 1.5f);
            g.setColour (hover ? fd::goldHi() : fd::creamDim());
            g.fillRoundedRectangle (r.getCentreX() - 11.0f, r.getCentreY() - 2.0f, 22.0f, 4.0f, 2.0f);
            g.fillRoundedRectangle (r.getCentreX() - 2.0f, r.getCentreY() - 11.0f, 4.0f, 22.0f, 2.0f);

            if (list.empty())
            {
                g.setColour (fd::creamDim());
                g.setFont (fd::font (fd::Face::Medium, 16.0f));
                g.drawText (mode == Mode::Pre ? "No pedals before the amp. Add one with the plus." : "No pedals after the cab. Add one with the plus.",
                            getLocalBounds().withHeight (60).withY (gap.getY() - 50), juce::Justification::centred, false);
            }
        }

        return;
    }

    paintBlackPanel (g, getLocalBounds().toFloat());
    fd::drawHeading (g, { 18.0f, 8.0f, 420.0f, 30.0f }, "Pedalboard", "before the amp, and after the cab", false, 21.0f);

    const int cy = cardTop + cardHeight / 2 - 14;

    // The cables: guitar, through every pedal, to the amp, and from the cab through the rest to the output.
    const auto cable = [&] (int x1, int x2)
    {
        if (x2 <= x1)
            return;

        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle ((float) x1, (float) cy - 3.0f, (float) (x2 - x1), 6.0f, 3.0f);
        g.setColour (juce::Colour (0xff5a4a2c));
        g.fillRoundedRectangle ((float) x1, (float) cy - 2.0f, (float) (x2 - x1), 4.0f, 2.0f);
        g.setColour (fd::gold().withAlpha (0.45f));
        g.fillRect ((float) x1, (float) cy - 1.5f, (float) (x2 - x1), 1.0f);
    };

    const auto jack = [&] (juce::Rectangle<int> r, const juce::String& text)
    {
        const auto f = r.toFloat().withCentre ({ r.toFloat().getCentreX(), (float) cy });
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillEllipse (f.expanded (2.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9dce2), f.getX(), f.getY(), juce::Colour (0xff6c7078), f.getX(), f.getBottom(), false));
        g.fillEllipse (f);
        g.setColour (juce::Colour (0xff111111));
        g.fillEllipse (f.reduced (8.0f));
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.1f));
        g.drawText (text, juce::Rectangle<float> (f.getCentreX() - 24.0f, f.getY() - 22.0f, 48.0f, 16.0f), juce::Justification::centred, false);
    };

    int lastRight = inJack.getRight();

    for (int b : pre)
    {
        const auto r = cards[(size_t) b]->getBounds();
        cable (lastRight, r.getX());
        lastRight = r.getRight();
    }

    cable (lastRight, gap.getRight() - 2);
    int lastRight2 = gap.getRight();

    for (int b : post)
    {
        const auto r = cards[(size_t) b]->getBounds();
        cable (lastRight2, r.getX());
        lastRight2 = r.getRight();
    }

    cable (lastRight2, outJack.getX());
    jack (inJack, "IN");
    jack (outJack, "OUT");

    // The middle: the amp and cab sit between the two halves.
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 12.0f));
    g.drawText ("to amp", gap.withY (cy - 30).withHeight (18), juce::Justification::centred, false);
    g.drawText ("and cab", gap.withY (cy + 14).withHeight (18), juce::Justification::centred, false);

    for (int i = 0; i < 2; ++i)
    {
        const auto r = plus[i].toFloat();
        const bool hover = getMouseXYRelative().x >= 0 && plus[i].contains (getMouseXYRelative());
        g.setColour (juce::Colour (0xff17110b));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (hover ? fd::goldHi() : fd::goldLo());
        g.drawRoundedRectangle (r.reduced (0.75f), 8.0f, 1.5f);
        g.setColour (hover ? fd::goldHi() : fd::gold());
        g.fillRoundedRectangle (r.getCentreX() - 8.0f, r.getCentreY() - 1.5f, 16.0f, 3.0f, 1.5f);
        g.fillRoundedRectangle (r.getCentreX() - 1.5f, r.getCentreY() - 8.0f, 3.0f, 16.0f, 1.5f);
    }
}

void PedalBoard::paintOverChildren (juce::Graphics& g)
{
    if (dragged < 0)
        return;

    // Where the pedal would land: a gold bar between two pedals, and the pedal's name following the mouse.
    const int before = dropBefore (dragPoint, dragged);
    int x;

    if (before == blocks::Amp)
        x = plus[0].getX() - (mode == Mode::Both ? cardGap : bigGap) / 2;
    else if (before < 0)
        x = plus[1].getX() - (mode == Mode::Both ? cardGap : bigGap) / 2;
    else
        x = cards[(size_t) before]->getX() - (mode == Mode::Both ? cardGap : bigGap) / 2;

    g.setColour (fd::goldHi());
    g.fillRoundedRectangle ((float) x - 2.0f, (float) (mode == Mode::Both ? cardTop : gap.getY()), 4.0f, (float) (mode == Mode::Both ? cardHeight : bigHeight), 2.0f);

    const auto ghost = juce::Rectangle<float> (92.0f, 40.0f).withCentre (dragPoint.toFloat());
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.fillRoundedRectangle (ghost, 9.0f);
    g.setColour (fd::goldHi());
    g.drawRoundedRectangle (ghost.reduced (1.0f), 9.0f, 2.0f);
    g.setColour (fd::cream());
    g.setFont (fd::font (fd::Face::Fraktur, 22.0f));
    g.drawText (pedalName (processor, dragged), ghost, juce::Justification::centred, false);
}
}
