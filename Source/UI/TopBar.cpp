#include "TopBar.h"

namespace ui
{
namespace
{
juce::String decibels (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " dB"; }

void drawLadder (juce::Graphics& g, float x, float y, float level)
{
    const int segments = 8;
    const int lit = juce::roundToInt (level * (float) segments);

    for (int i = 0; i < segments; ++i)
    {
        const auto r = juce::Rectangle<float> (x + (float) i * 9.0f, y, 7.0f, 16.0f);
        const bool on = i < lit;
        const bool hot = on && i >= segments - 2;

        if (on)
        {
            g.setColour ((hot ? juce::Colour (0xffe8321c) : fd::goldHi()).withAlpha (0.22f));
            g.fillRoundedRectangle (r.expanded (2.5f), 4.0f);
        }

        g.setColour (on ? (hot ? juce::Colour (0xffe8321c) : fd::goldHi()) : juce::Colour (0xff1a1713));
        g.fillRoundedRectangle (r, 2.0f);

        if (! on)
        {
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawHorizontalLine ((int) r.getY(), r.getX() + 1.0f, r.getRight() - 1.0f);
        }
    }
}
}

TopBar::TopBar (AmpProcessor& p)
    : processor (p),
      inKnob (p.apvts, "input.level", "Input level", decibels),
      outKnob (p.apvts, "output.level", "Output level", decibels),
      doubleKnob (p.apvts, "double.ms", "Doubler time", [] (double v) { return juce::String (juce::roundToInt (v)) + " ms"; })
{
    for (auto* knob : { &inKnob, &outKnob, &doubleKnob })
    {
        knob->setShowText (false, true);
        knob->setSkin (fd::Skin::Black);
        addAndMakeVisible (*knob);
    }

    inKnob.setTooltip ("Input level (double-click for 0 dB)");
    outKnob.setTooltip ("Output level (double-click for 0 dB)");
    doubleKnob.setTooltip ("Doubler time: the right side of the output plays this many milliseconds later than the left, 3 to 40 (double-click for 20 ms)");

    // The doubler: a second copy of the guitar a few ms late, spread to the right, so one guitar sounds like two.
    doubleButton.setClickingTogglesState (true);
    doubleButton.getProperties().set ("chip", true);
    doubleButton.setTooltip ("Doubler: delays the right side of the output a few milliseconds against the left, so one guitar sounds like two. Heard in recordings too.");
    addAndMakeVisible (doubleButton);

    // Set level: play your loudest for five seconds and the Input level is set so that peak lands where the rig was voiced.
    levelButton.getProperties().set ("chip", true);
    levelButton.setTooltip ("Set level: play your loudest chord or hardest notes for five seconds and the Input level is set so the loudest peak lands at -8 dBFS, where the presets were balanced");
    levelButton.onClick = [this]
    {
        if (processor.isListeningForLevel())
        {
            processor.cancelInputLevel();
            setLevelListening (false);
        }
        else
        {
            processor.startInputLevel();
            setLevelListening (true);
        }
    };
    addAndMakeVisible (levelButton);
    doubleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "double.on", doubleButton);

}

juce::Rectangle<int> TopBar::laddersArea() const
{
    const int dx = getWidth() - 1200;   // the right-hand group sits at the right edge of a wider window
    return { 792 + dx - 6, 22, (936 - 792) + 8 * 9 + 12 + 16, 28 };
}

void TopBar::setLevels (float input, float output)
{
    const int segments = 8;
    const bool changed = juce::roundToInt (input * segments) != juce::roundToInt (inLevel * segments)
                      || juce::roundToInt (output * segments) != juce::roundToInt (outLevel * segments);
    inLevel = input;
    outLevel = output;

    if (changed)
        repaint (laddersArea());   // only the ladders, and only when a segment lights or goes out
}

void TopBar::setClipPeaks (float rawInputPeak, float outputPeak)
{
    const bool wasIn = inClipHold > 0, wasOut = outClipHold > 0;
    constexpr int hold = 90;   // 3 s

    if (rawInputPeak >= 0.989f)  inClipHold = hold;  else if (inClipHold > 0)  --inClipHold;
    if (outputPeak >= 0.9999f)   outClipHold = hold; else if (outClipHold > 0) --outClipHold;

    if (wasIn != (inClipHold > 0) || wasOut != (outClipHold > 0))
        repaint (laddersArea());
}

void TopBar::resized()
{
    // The right-hand group sits against the right edge of whatever width the bar has.
    const float dx = (float) (getWidth() - 1200);
    inKnob.setBox ({ 742.0f + dx, 17.0f, 40.0f, 40.0f });
    outKnob.setBox ({ 886.0f + dx, 17.0f, 40.0f, 40.0f });
    doubleButton.setBounds (1030 + (int) dx, 22, 98, 36);
    levelButton.setBounds (636 + (int) dx, 22, 88, 36);
    doubleKnob.setBox ({ 1144.0f + dx, 17.0f, 40.0f, 40.0f });
}

void TopBar::paint (juce::Graphics& g)
{
    // The wordmark, spelled exactly shred-meOff: gold blackletter, drawn as art.
    fd::drawArt (g, "logo_mark", { 18.0f, 26.0f, 156.0f, 35.2f });

    // Names over the knobs, and the level ladders beside them (the readouts sit under the knobs).
    g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.1f));
    g.setColour (fd::creamDim());
    const float dx = (float) (getWidth() - 1200);
    g.drawText ("INPUT", juce::Rectangle<float> (728.0f + dx, 1.0f, 68.0f, 16.0f), juce::Justification::centred, false);
    g.drawText ("OUTPUT", juce::Rectangle<float> (872.0f + dx, 1.0f, 68.0f, 16.0f), juce::Justification::centred, false);
    g.drawText ("TIME", juce::Rectangle<float> (1130.0f + dx, 1.0f, 68.0f, 16.0f), juce::Justification::centred, false);
    drawLadder (g, 792.0f + dx, 28.0f, inLevel);
    drawLadder (g, 936.0f + dx, 28.0f, outLevel);

    // Clip lamps at the end of each ladder: a dark dot while all is well, a red one (with a glow) for 3 s after a clip.
    const auto lamp = [&] (float x, bool lit)
    {
        const juce::Rectangle<float> r (x, 32.0f, 8.0f, 8.0f);

        if (lit)
        {
            g.setColour (juce::Colour (0xffe8321c).withAlpha (0.25f));
            g.fillEllipse (r.expanded (3.0f));
        }

        g.setColour (lit ? juce::Colour (0xffe8321c) : juce::Colour (0xff2a1512));
        g.fillEllipse (r);
    };
    lamp (868.0f + dx, inClipHold > 0);
    lamp (1012.0f + dx, outClipHold > 0);
}

ToolBar::ToolBar()
{
    recButton.getProperties().set ("dot", true);
    recButton.setTooltip ("Record the mixed output to a WAV file in AmpSim/Recordings");
    tunerButton.setClickingTogglesState (true);
    metroButton.setClickingTogglesState (true);
    midiButton.setClickingTogglesState (true);
    recorderButton.setClickingTogglesState (true);
    playAlongButton.setClickingTogglesState (true);
    playAlongButton.setTooltip ("Play a song or backing track along with you: slow it down without changing the pitch, and loop a passage to practise");
    recorderButton.setTooltip ("The four-track recorder: play along to the click and layer guitar parts");
    midiButton.setTooltip ("MIDI control: footswitch and keyboard messages that switch blocks, tap the tempo (or press T on the keyboard) and load presets");

    limitButton.setClickingTogglesState (true);
    limitButton.onStateChange = [this] { repaint(); };
    limitButton.setTooltip ("Limiter: a safety limiter on the output. Nothing over -1 dBFS gets through, and it does nothing to anything quieter. Heard in recordings too. Off, it is not in the path at all.");
    addAndMakeVisible (limitButton);

    monoButton.setClickingTogglesState (true);
    monoButton.onStateChange = [this] { repaint(); };
    monoButton.setTooltip ("Mono: both outputs play the sum of left and right, for a single speaker, a PA or a phone. Heard in recordings too. Off, nothing runs. It stays as it is when you load a preset.");
    addAndMakeVisible (monoButton);

    for (auto* button : { &recButton, &tunerButton, &metroButton, &midiButton, &recorderButton, &playAlongButton })
        addAndMakeVisible (*button);
}

void ToolBar::resized()
{
    recButton.setBounds (6, 2, 104, 32);
    tunerButton.setBounds (6 + 112, 2, 78, 32);
    metroButton.setBounds (6 + 198, 2, 112, 32);
    midiButton.setBounds (6 + 318, 2, 72, 32);
    recorderButton.setBounds (6 + 398, 2, 104, 32);
    playAlongButton.setBounds (6 + 510, 2, 112, 32);
    limitButton.setBounds (744, 2, 84, 32);
    monoButton.setBounds (944, 2, 72, 32);
}

juce::String ToolBar::cpuText (float load)
{
    return "CPU " + juce::String (juce::jlimit (0, 999, juce::roundToInt (load * 100.0f))) + "%";
}

void ToolBar::setCpu (float load)
{
    const int percent = juce::jlimit (0, 999, juce::roundToInt (load * 100.0f));

    if (percent != cpuPercent)
    {
        cpuPercent = percent;
        repaint();
    }
}

void ToolBar::setLimiterGain (float lowestGain)
{
    const float db = lowestGain < 0.9999f ? -20.0f * std::log10 (std::max (lowestGain, 1.0e-4f)) : 0.0f;

    if (db > 0.05f)
    {
        limitDb = limitHold > 0 ? std::max (limitDb, db) : db;
        limitHold = 12;   // ticks (30 a second)
        repaint();
    }
    else if (limitHold > 0 && --limitHold == 0)
    {
        limitDb = 0.0f;
        repaint();
    }
}

void ToolBar::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff19191b));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);

    // How hard the processor is working: cream while there is room, amber from 60%, red from 85% (where the sound starts to break up).
    g.setFont (fd::font (fd::Face::Medium, 13.0f, 0.05f));
    g.setColour (cpuPercent >= 85 ? juce::Colour (0xffe8604c) : cpuPercent >= 60 ? juce::Colour (0xffe0a33a) : fd::creamDim());
    g.drawText (cpuText ((float) cpuPercent * 0.01f), juce::Rectangle<float> (644.0f, 0.0f, 90.0f, (float) getHeight()), juce::Justification::centredLeft, false);

    // The limiter light: red and the dB the peak was turned down while it is limiting; an unlit ring when it is on and has nothing to do.
    {
        const float cy = (float) getHeight() * 0.5f;
        const bool on = limitButton.getToggleState();

        if (limitHold > 0)
        {
            g.setColour (juce::Colour (0xffe8604c));
            g.fillEllipse (838.0f, cy - 5.0f, 10.0f, 10.0f);
            g.setFont (fd::font (fd::Face::Medium, 13.0f, 0.05f));
            g.drawText ("-" + juce::String (limitDb, 1) + " dB", juce::Rectangle<float> (852.0f, 0.0f, 80.0f, (float) getHeight()), juce::Justification::centredLeft, false);
        }
        else if (on)
        {
            g.setColour (fd::creamDim());
            g.drawEllipse (838.5f, cy - 4.5f, 9.0f, 9.0f, 1.0f);
        }
    }
}
}
