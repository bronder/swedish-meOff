#include "RecorderPanel.h"
#include "../RecorderSession.h"

#include <juce_audio_utils/juce_audio_utils.h>

#if defined (JucePlugin_Build_Standalone) && JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
 #define SHRED_HAS_STANDALONE_HOLDER 1
#endif

namespace ui
{
using amp::fx::Multitrack;

namespace
{
constexpr int numTracks = Multitrack::tracks;
const juce::Colour recRed { 0xffff4a2a };

juce::String clockText (double seconds)
{
    const int tenths = (int) (seconds * 10.0);
    return juce::String (tenths / 600) + ":" + juce::String ((tenths / 10) % 60).paddedLeft ('0', 2) + "." + juce::String (tenths % 10);
}
}

//==============================================================================
/** A setting with a minus and a plus and a readout, like the metronome page's, but driven by callbacks (not a parameter). */
class RecorderPanel::Step : public juce::Component,
                            public juce::SettableTooltipClient
{
public:
    Step (const juce::String& label, std::function<juce::String()> text, std::function<void (int)> nudgeBy)
        : labelText (label), getText (std::move (text)), nudge (std::move (nudgeBy))
    {
        for (auto* b : { &minus, &plus })
        {
            b->setConnectedEdges (0);
            b->setRepeatSpeed (400, 70);
            addAndMakeVisible (*b);
        }

        minus.setTitle (label + " down");
        plus.setTitle (label + " up");
        minus.onClick = [this] { nudge (-1); repaint(); };
        plus.onClick = [this] { nudge (1); repaint(); };
    }

    void resized() override
    {
        auto r = getLocalBounds().withTrimmedTop (22);
        minus.setBounds (r.removeFromLeft (38));
        plus.setBounds (r.removeFromRight (38));
        readout = r.reduced (6, 0).toFloat();
    }

    void paint (juce::Graphics& g) override
    {
        g.setOpacity (isEnabled() ? 1.0f : 0.45f);
        g.setColour (fd::creamDim());
        g.setFont (fd::font (fd::Face::SemiBold, 12.5f));
        g.drawText (labelText, getLocalBounds().removeFromTop (18), juce::Justification::centred, false);
        fd::drawReadout (g, readout, getText(), 17.0f);
    }

private:
    juce::TextButton minus { juce::String::fromUTF8 ("\xe2\x88\x92") }, plus { "+" };
    juce::String labelText;
    std::function<juce::String()> getText;
    std::function<void (int)> nudge;
    juce::Rectangle<float> readout;
};

/** A level from 0 to 10 for one track: a groove and a handle; drag it, or double-click to put it back to 7. */
class RecorderPanel::LevelBar : public juce::Component,
                                public juce::SettableTooltipClient
{
public:
    std::function<void (float)> onChange;
    float value = 7.0f;
    float resetValue = 7.0f;

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (6.0f, 0.0f);
        const float y = r.getCentreY();
        g.setColour (juce::Colour (0xff2a2212));
        g.fillRoundedRectangle (r.getX(), y - 3.0f, r.getWidth(), 6.0f, 3.0f);
        const float x = r.getX() + r.getWidth() * value / 10.0f;
        g.setColour (fd::gold());
        g.fillRoundedRectangle (r.getX(), y - 3.0f, x - r.getX(), 6.0f, 3.0f);
        g.setColour (fd::goldHi());
        g.fillRoundedRectangle (x - 5.0f, y - 10.0f, 10.0f, 20.0f, 3.0f);
        g.setColour (fd::goldLo());
        g.drawRoundedRectangle (x - 5.0f, y - 10.0f, 10.0f, 20.0f, 3.0f, 1.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override { set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e); }
    void mouseDoubleClick (const juce::MouseEvent&) override { value = resetValue; if (onChange) onChange (value); repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        value = juce::jlimit (0.0f, 10.0f, value + w.deltaY * 2.0f);
        if (onChange) onChange (value);
        repaint();
    }

private:
    void set (const juce::MouseEvent& e)
    {
        const auto r = getLocalBounds().toFloat().reduced (6.0f, 0.0f);
        value = juce::jlimit (0.0f, 10.0f, (e.position.x - r.getX()) / r.getWidth() * 10.0f);
        value = std::round (value * 20.0f) / 20.0f;
        if (onChange) onChange (value);
        repaint();
    }
};

//==============================================================================
RecorderPanel::RecorderPanel (AmpProcessor& p) : processor (p), rec (p.recorder())
{
    for (auto* b : { &rewindButton, &stopButton, &playButton, &recordButton, &loopButton, &countInButton, &clickButton, &undoButton, &mixButton })
        addAndMakeVisible (*b);

    playButton.getProperties().set ("accent", true);
    recordButton.getProperties().set ("dot", true);
    recordButton.setTooltip ("Record on the armed track, after a bar of count-in clicks");
    rewindButton.setTooltip ("Back to the start of the song");
    stopButton.setTooltip ("Stop (the position stays where it is)");
    playButton.setTooltip ("Play the tracks");
    undoButton.setTooltip ("Give back the track as it was before the last recording (press again to redo)");
    mixButton.setTooltip ("Save the four tracks, as levelled, as one WAV file in AmpSim/Recordings");

    clickBar = std::make_unique<LevelBar>();
    clickBar->value = 7.0f;
    clickBar->onChange = [this] (float v) { rec.setClickVolume (v); markDirty(); };
    clickBar->setTooltip ("How loud the click is (the count-in and the click while playing). You hear it; it is never in a recording, a take or the saved mix. "
                          "Double-click for 7. The Record window and the Metronome page have their own.");
    addAndMakeVisible (*clickBar);

    for (auto* b : { &loopButton, &countInButton, &clickButton })
    {
        b->setClickingTogglesState (true);
        b->getProperties().set ("chip", true);
    }

    loopButton.setTooltip ("Go round and round the bars chosen below; each pass of a recording replaces the last (key: L)");
    countInButton.setTooltip ("A bar of four clicks before a recording starts (key: I)");
    clickButton.setTooltip ("Keep the click going while the tracks play (it is never recorded) (key: C)");
    loopButton.onClick = [this] { rec.setLoop (loopButton.getToggleState(), loopFrom, loopTo); markDirty(); };
    countInButton.onClick = [this] { rec.setCountIn (countInButton.getToggleState()); markDirty(); };
    clickButton.onClick = [this] { rec.setClickDuring (clickButton.getToggleState()); markDirty(); };

    rewindButton.setTooltip ("Back to the start (keys: Home or Enter). Left and Right move a bar while stopped.");
    stopButton.setTooltip ("Stop (keys: Space, Escape)");
    playButton.setTooltip ("Play (key: Space; Space again stops)");
    recordButton.setTooltip ("Record on the armed track (key: R; R again stops). Keys 1 to 4 arm a track, M and S mute and solo it, Ctrl+Z undoes the last take.");
    rewindButton.onClick = [this] { rec.command (Multitrack::Rewind); };
    stopButton.onClick = [this] { rec.command (Multitrack::Stop); };
    playButton.onClick = [this] { pressPlay(); };
    recordButton.onClick = [this] { pressRecord(); };
    undoButton.onClick = [this]
    {
        if (rec.undo())
            markDirty();
    };

    mixButton.onClick = [this]
    {
        recorder::Settings s;
        s.tempo = rec.getTempo();
        s.bars = rec.getBars();
        for (int t = 0; t < numTracks; ++t) { s.levels[t] = rec.getLevel (t); s.mutes[t] = rec.getMute (t); }
        fillDrumSettings (s);
        fillKeysSettings (s);
        const auto folder = AmpProcessor::recordingFolder();
        folder.createDirectory();
        const auto file = folder.getNonexistentChildFile (juce::Time::getCurrentTime().formatted ("shred-meOff mix %Y-%m-%d %H-%M-%S"), ".wav");
        const auto error = recorder::exportMix (rec, s, file);
        say (error.isEmpty() ? "Saved " + file.getFileName() + " in AmpSim/Recordings" : error);
    };

    for (int t = 0; t < numTracks; ++t)
    {
        armButton[t].setButtonText ("Rec");
        armButton[t].setClickingTogglesState (false);
        armButton[t].getProperties().set ("dot", true);
        armButton[t].setTooltip ("Arm this track for recording (one at a time)");
        armButton[t].onClick = [this, t]
        {
            if (rec.getState() != Multitrack::Stopped)
                return;

            rec.arm (rec.getArmed() == t ? -1 : t);
        };

        muteButton[t].setButtonText ("M");
        muteButton[t].setClickingTogglesState (true);
        muteButton[t].getProperties().set ("chip", true);
        muteButton[t].setTooltip ("Mute this track");
        muteButton[t].onClick = [this, t] { rec.setMute (t, muteButton[t].getToggleState()); markDirty(); };

        soloButton[t].setButtonText ("S");
        soloButton[t].setClickingTogglesState (true);
        soloButton[t].getProperties().set ("chip", true);
        soloButton[t].setTooltip ("Hear only the soloed tracks");
        soloButton[t].onClick = [this, t] { rec.setSolo (t, soloButton[t].getToggleState()); };

        clearButton[t].setButtonText ("Clear");
        clearButton[t].setTooltip ("Empty this track (Undo gives it back)");
        clearButton[t].onClick = [this, t] { if (rec.clearTrack (t)) markDirty(); };

        level[t] = std::make_unique<LevelBar>();
        level[t]->onChange = [this, t] (float v) { rec.setLevel (t, v); markDirty(); };
        level[t]->setTooltip ("Track level (double-click for the middle)");

        for (auto* c : { &armButton[t], &muteButton[t], &soloButton[t], &clearButton[t] })
            addAndMakeVisible (*c);

        addAndMakeVisible (*level[t]);
    }

    // The backing strip: drums that play themselves from the song position (never recorded on a track).
    drumsButton.setClickingTogglesState (true);
    drumsButton.getProperties().set ("chip", true);
    drumsButton.setTooltip ("A drummer that plays along with the song, in time with the tempo. It is heard but never recorded on a track");
    drumsButton.onClick = [this] { rec.drums().setOn (drumsButton.getToggleState()); markDirty(); };

    for (int i = 0; i < amp::fx::Drums::patternCount; ++i)
        drumPatternBox.addItem (amp::fx::Drums::pattern (i).name, i + 1);

    drumPatternBox.setSelectedId (1, juce::dontSendNotification);
    drumPatternBox.setTooltip ("The drum beat");
    drumPatternBox.onChange = [this]
    {
        const int p = juce::jmax (0, drumPatternBox.getSelectedId() - 1);
        rec.drums().setPattern (p);
        const float feel = amp::fx::Drums::pattern (p).swing;        // a pattern brings the swing it was made for; change it after if you like
        rec.drums().setSwing (feel);
        int best = 1;
        const float feels[] = { 0.0f, 0.10f, 0.20f, 0.33f };
        for (int k = 0; k < 4; ++k) if (std::abs (feels[k] - feel) < std::abs (feels[best - 1] - feel)) best = k + 1;
        drumSwingBox.setSelectedId (best, juce::dontSendNotification);
        markDirty();
    };

    const char* fills[] = { "No fill", "Fill: 2 bars", "Fill: 4 bars", "Fill: 8 bars" };
    for (int i = 0; i < 4; ++i) drumFillBox.addItem (fills[i], i + 1);
    drumFillBox.setSelectedId (1, juce::dontSendNotification);
    drumFillBox.setTooltip ("A drum fill at the end of every few bars, then a crash");
    drumFillBox.onChange = [this]
    {
        const int every[] = { 0, 2, 4, 8 };
        rec.drums().setFillEvery (every[juce::jlimit (0, 3, drumFillBox.getSelectedId() - 1)]);
        markDirty();
    };

    const char* swings[] = { "Straight", "Light swing", "Med. swing", "Shuffle" };
    for (int i = 0; i < 4; ++i) drumSwingBox.addItem (swings[i], i + 1);
    drumSwingBox.setSelectedId (1, juce::dontSendNotification);
    drumSwingBox.setTooltip ("How far the off-beats are pushed late");
    drumSwingBox.onChange = [this]
    {
        const float feels[] = { 0.0f, 0.10f, 0.20f, 0.33f };
        rec.drums().setSwing (feels[juce::jlimit (0, 3, drumSwingBox.getSelectedId() - 1)]);
        markDirty();
    };

    drumLevelBar = std::make_unique<LevelBar>();
    drumLevelBar->value = 2.5f;
    drumLevelBar->resetValue = 2.5f;
    drumLevelBar->onChange = [this] (float v) { rec.drums().setLevel (v); markDirty(); };
    drumLevelBar->setTooltip ("How loud the drums are (double-click for the starting level)");

    for (auto* c : std::initializer_list<juce::Component*> { &drumsButton, &drumPatternBox, &drumFillBox, &drumSwingBox, drumLevelBar.get() })
        addAndMakeVisible (*c);

    // The keys: a chord for every bar, played as a piano, an electric piano, an organ or a pad.
    keysButton.setClickingTogglesState (true);
    keysButton.getProperties().set ("chip", true);
    keysButton.setTooltip ("A keyboard player that plays the chord of each bar along with the song. It is heard but never recorded on a track");
    keysButton.onClick = [this] { rec.keys().setOn (keysButton.getToggleState()); markDirty(); };

    for (int i = 0; i < amp::fx::Keys::soundCount; ++i) keysSoundBox.addItem (amp::fx::Keys::soundName (i), i + 1);
    keysSoundBox.setSelectedId (2, juce::dontSendNotification);
    keysSoundBox.setTooltip ("The keyboard sound");
    keysSoundBox.onChange = [this] { rec.keys().setSound (juce::jmax (0, keysSoundBox.getSelectedId() - 1)); markDirty(); };

    for (int i = 0; i < 12; ++i) keysKeyBox.addItem (amp::fx::Keys::rootName (i), i + 1);
    keysKeyBox.setSelectedId (1, juce::dontSendNotification);
    keysKeyBox.setTooltip ("The key of the chord progression (choosing a key writes the chords again, over any you changed by hand)");
    keysProgressionBox.setTooltip ("The chords, bar by bar, repeating to the end of the song (click a bar in the strip to change one by hand)");

    for (int i = 0; i < amp::fx::Keys::progressionCount; ++i) keysProgressionBox.addItem (amp::fx::Keys::progression (i).name, i + 1);
    keysProgressionBox.setSelectedId (1, juce::dontSendNotification);

    const auto rewriteChords = [this]
    {
        rec.keys().fillProgression (juce::jmax (0, keysKeyBox.getSelectedId() - 1), juce::jmax (0, keysProgressionBox.getSelectedId() - 1));
        markDirty();
    };
    keysKeyBox.onChange = rewriteChords;
    keysProgressionBox.onChange = rewriteChords;

    for (int i = 0; i < amp::fx::Keys::styleCount; ++i) keysStyleBox.addItem (amp::fx::Keys::styleName (i), i + 1);
    keysStyleBox.setSelectedId (1, juce::dontSendNotification);
    keysStyleBox.setTooltip ("How the chords are played");
    keysStyleBox.onChange = [this] { rec.keys().setStyle (juce::jmax (0, keysStyleBox.getSelectedId() - 1)); markDirty(); };

    keysLevelBar = std::make_unique<LevelBar>();
    keysLevelBar->value = 2.5f;
    keysLevelBar->resetValue = 2.5f;
    keysLevelBar->onChange = [this] (float v) { rec.keys().setLevel (v); markDirty(); };
    keysLevelBar->setTooltip ("How loud the keys are (double-click for the starting level)");

    for (auto* c : std::initializer_list<juce::Component*> { &keysButton, &keysSoundBox, &keysKeyBox, &keysProgressionBox, &keysStyleBox, keysLevelBar.get() })
        addAndMakeVisible (*c);

    tempoStep = std::make_unique<Stepper> (p.apvts, "metro.bpm", "Tempo", [] (int v) { return juce::String (v) + " BPM"; });
    tempoStep->setTooltip ("The tempo of the song. Takes are kept at the tempo they were made at, so change it before recording");

    barsStep = std::make_unique<Step> ("Song length", [this] { const int b = rec.getBars(); return juce::String (b) + (b == 1 ? " bar" : " bars"); },
                                       [this] (int by)
                                       {
                                           if (rec.getState() != Multitrack::Stopped) return;
                                           const int most = rec.isReady() ? rec.maxBars (rec.getTempo()) : 64;
                                           rec.setBars (juce::jlimit (1, std::min (64, most), rec.getBars() + by));
                                           loopTo = juce::jlimit (1, rec.getBars(), loopTo);
                                           loopFrom = juce::jlimit (0, loopTo - 1, loopFrom);
                                           rec.setLoop (loopButton.getToggleState(), loopFrom, loopTo);
                                           markDirty();
                                       });
    loopFromStep = std::make_unique<Step> ("Loop from bar", [this] { return juce::String (loopFrom + 1); },
                                           [this] (int by)
                                           {
                                               if (rec.getState() != Multitrack::Stopped) return;
                                               loopFrom = juce::jlimit (0, loopTo - 1, loopFrom + by);
                                               rec.setLoop (loopButton.getToggleState(), loopFrom, loopTo);
                                               markDirty();
                                           });
    loopToStep = std::make_unique<Step> ("Loop to bar", [this] { return juce::String (loopTo); },
                                         [this] (int by)
                                         {
                                             if (rec.getState() != Multitrack::Stopped) return;
                                             loopTo = juce::jlimit (loopFrom + 1, rec.getBars(), loopTo + by);
                                             rec.setLoop (loopButton.getToggleState(), loopFrom, loopTo);
                                             markDirty();
                                         });
    nudgeStep = std::make_unique<Step> ("Sync nudge", [this] { return (nudgeMs > 0.0f ? "+" : "") + juce::String (juce::roundToInt (nudgeMs)) + " ms"; },
                                        [this] (int by)
                                        {
                                            nudgeMs = juce::jlimit (-30.0f, 80.0f, nudgeMs + (float) by);
                                            rec.setLatencySamples (syncSamples());
                                            markDirty();
                                        });
    loopFromStep->setTooltip ("Where the loop starts");
    loopToStep->setTooltip ("The last bar of the loop");
    nudgeStep->setTooltip ("If your recordings sound late against the click, raise this (a few milliseconds at a time); if early, lower it. "
                           "The audio device's own delay is already taken out");
    barsStep->setTooltip ("How many bars long the song is (the memory holds about two minutes)");

    for (auto* s : { (juce::Component*) tempoStep.get(), (juce::Component*) barsStep.get(), (juce::Component*) loopFromStep.get(),
                     (juce::Component*) loopToStep.get(), (juce::Component*) nudgeStep.get() })
        addAndMakeVisible (*s);

    startTimerHz (30);
}

RecorderPanel::~RecorderPanel()
{
    stopTimer();

    if (dirty && opened && rec.getState() == Multitrack::Stopped)
        saveNow();
}

float RecorderPanel::deviceMs() const
{
   #if SHRED_HAS_STANDALONE_HOLDER
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        if (auto* device = holder->deviceManager.getCurrentAudioDevice())
            if (device->getCurrentSampleRate() > 0.0)
                return (float) ((device->getInputLatencyInSamples() + device->getOutputLatencyInSamples()) * 1000.0 / device->getCurrentSampleRate());
   #endif

    return 0.0f;
}

int RecorderPanel::syncSamples() const
{
    return juce::jmax (0, juce::roundToInt ((deviceMs() + nudgeMs) * (float) rec.sampleRate() / 1000.0f));
}

void RecorderPanel::ensureOpen()
{
    if (opened || failed)
        return;

    if (! processor.openRecorder())
    {
        failed = true;
        return;
    }

    opened = true;
    recorder::Settings s;

    if (recorder::load (rec, s))
    {
        if (auto* tempo = processor.apvts.getParameter ("metro.bpm"))
            tempo->setValueNotifyingHost (tempo->convertTo0to1 (s.tempo));

        rec.setBars (std::min (s.bars, rec.maxBars (s.tempo)));
        loopTo = juce::jlimit (1, rec.getBars(), s.loopEnd);
        loopFrom = juce::jlimit (0, loopTo - 1, s.loopStart);
        loopButton.setToggleState (s.loop, juce::dontSendNotification);
        countInButton.setToggleState (s.countIn, juce::dontSendNotification);
        clickButton.setToggleState (s.clickDuring, juce::dontSendNotification);
        nudgeMs = s.nudgeMs;
        rec.setClickVolume (s.clickVolume);
        clickBar->value = s.clickVolume;
        showDrumSettings (s);
        showKeysSettings (s);

        for (int t = 0; t < numTracks; ++t)
        {
            rec.setLevel (t, s.levels[t]);
            rec.setMute (t, s.mutes[t]);
            level[t]->value = s.levels[t];
            muteButton[t].setToggleState (s.mutes[t], juce::dontSendNotification);
        }

        rec.setCountIn (s.countIn);
        rec.setClickDuring (s.clickDuring);
    }
    else
    {
        loopTo = 4;
        rec.keys().fillProgression (0, 0);
        rec.keys().setSound (amp::fx::Keys::Rhodes);
        countInButton.setToggleState (true, juce::dontSendNotification);
        clickButton.setToggleState (true, juce::dontSendNotification);
        rec.setBars (8);
    }

    rec.setLoop (loopButton.getToggleState(), loopFrom, loopTo);
    rec.setLatencySamples (syncSamples());
    refreshPeaks (true);
}

void RecorderPanel::visibilityChanged()
{
    if (isVisible())
        ensureOpen();
}

void RecorderPanel::markDirty()
{
    dirty = true;
    dirtyTicks = 0;
}

void RecorderPanel::fillDrumSettings (recorder::Settings& s) const
{
    s.drumsOn = rec.drums().getOn();
    s.drumPattern = rec.drums().getPattern();
    s.drumFill = rec.drums().getFillEvery();
    s.drumSwing = rec.drums().getSwing();
    s.drumLevel = rec.drums().getLevel();
}

void RecorderPanel::showDrumSettings (const recorder::Settings& s)
{
    auto& d = rec.drums();
    d.setOn (s.drumsOn);
    d.setPattern (s.drumPattern);
    d.setFillEvery (s.drumFill);
    d.setSwing (s.drumSwing);
    d.setLevel (s.drumLevel);
    drumsButton.setToggleState (s.drumsOn, juce::dontSendNotification);
    drumPatternBox.setSelectedId (s.drumPattern + 1, juce::dontSendNotification);
    const int fillItem = s.drumFill <= 0 ? 1 : s.drumFill <= 2 ? 2 : s.drumFill <= 4 ? 3 : 4;
    drumFillBox.setSelectedId (fillItem, juce::dontSendNotification);
    const float feels[] = { 0.0f, 0.10f, 0.20f, 0.33f };
    int best = 1;
    for (int k = 0; k < 4; ++k) if (std::abs (feels[k] - s.drumSwing) < std::abs (feels[best - 1] - s.drumSwing)) best = k + 1;
    drumSwingBox.setSelectedId (best, juce::dontSendNotification);
    drumLevelBar->value = s.drumLevel;
}

void RecorderPanel::fillKeysSettings (recorder::Settings& s) const
{
    auto& k = rec.keys();
    s.keysOn = k.getOn();
    s.keysSound = k.getSound();
    s.keysStyle = k.getStyle();
    s.keysKey = k.getKey();
    s.keysProgression = k.getProgression();
    s.keysLevel = k.getLevel();
    for (int b = 0; b < amp::fx::Keys::maxBars; ++b) s.chords[b] = k.getChord (b);
}

void RecorderPanel::showKeysSettings (const recorder::Settings& s)
{
    auto& k = rec.keys();
    k.setOn (s.keysOn);
    k.setSound (s.keysSound);
    k.setStyle (s.keysStyle);
    k.setKey (s.keysKey);
    k.setProgression (s.keysProgression);
    k.setLevel (s.keysLevel);
    for (int b = 0; b < amp::fx::Keys::maxBars; ++b) k.setChord (b, s.chords[b]);
    keysButton.setToggleState (s.keysOn, juce::dontSendNotification);
    keysSoundBox.setSelectedId (s.keysSound + 1, juce::dontSendNotification);
    keysKeyBox.setSelectedId (s.keysKey + 1, juce::dontSendNotification);
    keysProgressionBox.setSelectedId (s.keysProgression + 1, juce::dontSendNotification);
    keysStyleBox.setSelectedId (s.keysStyle + 1, juce::dontSendNotification);
    keysLevelBar->value = s.keysLevel;
}

void RecorderPanel::chordMenu (int bar)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Bar " + juce::String (bar + 1));
    menu.addItem (1, "No chord", true, rec.keys().getChord (bar) == 0);

    for (int root = 0; root < 12; ++root)
    {
        juce::PopupMenu sub;

        for (int q = 0; q < amp::fx::Keys::qualityCount; ++q)
        {
            const int code = amp::fx::Keys::code (root, q);
            sub.addItem (100 + code, juce::String (amp::fx::Keys::rootName (root)) + amp::fx::Keys::qualityName (q) + "   " + amp::fx::Keys::qualityLongName (q), true, rec.keys().getChord (bar) == code);
        }

        menu.addSubMenu (amp::fx::Keys::rootName (root), sub);
    }

    menu.addSeparator();
    menu.addItem (2, "Copy this chord to the bars after it");

    juce::Component::SafePointer<RecorderPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options(), [safe, bar] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        auto& k = safe->rec.keys();

        if (result == 1) k.setChord (bar, 0);
        else if (result == 2) { for (int b = bar + 1; b < amp::fx::Keys::maxBars; ++b) k.setChord (b, k.getChord (bar)); }
        else k.setChord (bar, result - 100);

        safe->markDirty();
        safe->repaint();
    });
}

void RecorderPanel::saveNow()
{
    recorder::Settings s;
    fillDrumSettings (s);
    fillKeysSettings (s);
    s.tempo = rec.getTempo();
    s.bars = rec.getBars();
    s.loop = loopButton.getToggleState();
    s.loopStart = loopFrom;
    s.loopEnd = loopTo;
    s.countIn = countInButton.getToggleState();
    s.clickDuring = clickButton.getToggleState();
    s.nudgeMs = nudgeMs;
    s.clickVolume = rec.getClickVolume();

    for (int t = 0; t < numTracks; ++t)
    {
        s.levels[t] = rec.getLevel (t);
        s.mutes[t] = rec.getMute (t);
    }

    const auto error = recorder::save (rec, s);
    dirty = false;

    if (error.isNotEmpty())
        say (error);
}

void RecorderPanel::say (const juce::String& text)
{
    message = text;
    messageTicks = 30 * 8;
    repaint();
}

void RecorderPanel::pressPlay()
{
    if (! opened)
        return;

    rec.command (Multitrack::Play);
}

void RecorderPanel::pressRecord()
{
    if (! opened || rec.getState() != Multitrack::Stopped)
        return;

    if (rec.getArmed() < 0)
    {
        // No track armed: take the first empty one (or the first).
        int pick = 0;

        for (int t = 0; t < numTracks; ++t)
            if (! rec.hasAudio (t)) { pick = t; break; }

        rec.arm (pick);
    }

    rec.setLatencySamples (syncSamples());
    rec.setTempo ((double) processor.apvts.getRawParameterValue ("metro.bpm")->load());
    rec.backup (rec.getArmed());
    rec.command (Multitrack::Record);
}

bool RecorderPanel::handleKey (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();
    const bool plain = ! mods.isAnyModifierKeyDown();

    // Undo the last take (Ctrl or Cmd + Z); when there is nothing to undo here the editor's own undo gets the key.
    if (mods.isCommandDown() && ! mods.isShiftDown() && ! mods.isAltDown() && (code == 'Z' || code == 'z'))
    {
        if (opened && rec.canUndo() && rec.getState() == Multitrack::Stopped && rec.undo())
        {
            markDirty();
            return true;
        }

        return false;
    }

    if (! opened || ! plain)
        return false;

    const auto state = rec.getState();
    const bool stopped = state == Multitrack::Stopped;

    if (code == juce::KeyPress::spaceKey)
    {
        if (stopped) pressPlay(); else rec.command (Multitrack::Stop);
        return true;
    }

    if (code == 'R' || code == 'r')
    {
        if (stopped) pressRecord(); else if (rec.isRecording() || state == Multitrack::CountIn) rec.command (Multitrack::Stop);
        return true;
    }

    if (code == juce::KeyPress::escapeKey)
    {
        if (stopped)
            return false;

        rec.command (Multitrack::Stop);
        return true;
    }

    if (code == juce::KeyPress::homeKey || code == juce::KeyPress::returnKey)
    {
        rec.command (Multitrack::Rewind);
        return true;
    }

    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        if (stopped)
        {
            const double bar = rec.barSamplesFor (rec.getTempo());
            const double at = std::round ((double) rec.getPosition() / bar) + (code == juce::KeyPress::rightKey ? 1.0 : -1.0);
            rec.seek ((int64_t) std::llround (juce::jlimit (0.0, (double) rec.getBars() - 1.0, at) * bar));
        }

        return true;
    }

    const auto toggle = [] (juce::TextButton& b) { b.setToggleState (! b.getToggleState(), juce::dontSendNotification); if (b.onClick) b.onClick(); };

    if (code == 'L' || code == 'l') { toggle (loopButton);    return true; }
    if (code == 'C' || code == 'c') { toggle (clickButton);   return true; }
    if (code == 'I' || code == 'i') { toggle (countInButton); return true; }

    if (code >= '1' && code <= '4')
    {
        if (stopped)
            armButton[code - '1'].onClick();

        return true;
    }

    if (code == 'M' || code == 'm' || code == 'S' || code == 's')
    {
        const int t = rec.getArmed();

        if (t >= 0)
            toggle (code == 'M' || code == 'm' ? muteButton[t] : soloButton[t]);

        return true;
    }

    return false;
}

//==============================================================================
juce::Rectangle<float> RecorderPanel::laneArea (int track) const
{
    return { laneLeft, firstTrackTop + (float) track * (trackHeight + 6.0f), laneRight - laneLeft, trackHeight };
}

void RecorderPanel::refreshPeaks (bool all)
{
    if (! opened)
        return;

    const int cols = juce::jmax (1, (int) (laneRight - laneLeft));
    const int64_t span = std::max<int64_t> (1, rec.songSamples());

    for (int t = 0; t < numTracks; ++t)
    {
        auto& lane = lanes[t];
        const auto version = rec.version (t);

        if (! all && lane.version == version && lane.cols == cols && lane.span == span)
            continue;

        lane.peaks.assign ((size_t) cols, 0.0f);
        lane.version = version;
        lane.cols = cols;
        lane.span = span;
        const int64_t used = rec.usedFrames (t);

        if (used <= 0)
            continue;

        const float* left = rec.channel (t, 0);
        const float* right = rec.channel (t, 1);

        for (int c = 0; c < cols; ++c)
        {
            const int64_t a = span * c / cols, b = std::min (used, std::max (a + 1, span * (c + 1) / cols));
            float pk = 0.0f;

            for (int64_t i = a; i < b; ++i)
                pk = std::max (pk, std::max (std::abs (left[i]), std::abs (right[i])));

            lane.peaks[(size_t) c] = pk;
        }
    }
}

void RecorderPanel::timerCallback()
{
    if (! isVisible())
        return;

    if (! opened)
    {
        ensureOpen();
        repaint();
        return;
    }

    rec.setTempo ((double) processor.apvts.getRawParameterValue ("metro.bpm")->load());

    if (++latencyTicks >= 30)
    {
        latencyTicks = 0;
        const float ms = deviceMs();

        if (std::abs (ms - shownDeviceMs) > 0.01f)
            shownDeviceMs = ms;

        rec.setLatencySamples (syncSamples());
    }

    const auto state = rec.getState();
    const bool running = state != Multitrack::Stopped;
    const bool recording = rec.isRecording();

    playButton.setToggleState (state == Multitrack::Playing && ! recording, juce::dontSendNotification);
    recordButton.setToggleState (recording || (state == Multitrack::CountIn), juce::dontSendNotification);
    recordButton.setButtonText (state == Multitrack::CountIn ? "Count-in" : "Record");

    for (int t = 0; t < numTracks; ++t)
    {
        armButton[t].setToggleState (rec.getArmed() == t, juce::dontSendNotification);
        armButton[t].setEnabled (! running);
        clearButton[t].setEnabled (! running && rec.hasAudio (t));
        meterShown[t] = std::max (meterShown[t] * 0.85f, rec.takeMeter (t));
    }

    rewindButton.setEnabled (! running);
    undoButton.setEnabled (! running && rec.canUndo());
    mixButton.setEnabled (! running);
    barsStep->setEnabled (! running);
    loopFromStep->setEnabled (! running);
    loopToStep->setEnabled (! running);

    if (wasRecording && ! recording)
        markDirty();

    wasRecording = recording;

    if (dirty && ! running && ++dirtyTicks > 45)
        saveNow();

    if (messageTicks > 0 && --messageTicks == 0)
        message = {};

    refreshPeaks (false);
    repaint();
}

void RecorderPanel::seekFromMouse (const juce::MouseEvent& e)
{
    if (! opened || rec.getState() != Multitrack::Stopped)
        return;

    const float x = juce::jlimit (laneLeft, laneRight, e.position.x);
    const double span = (double) rec.songSamples();
    const double beat = span / (double) (rec.getBars() * Multitrack::beatsPerBar);
    const double at = (double) (x - laneLeft) / (double) (laneRight - laneLeft) * span;
    rec.seek ((int64_t) std::llround (std::round (at / beat) * beat));
}

void RecorderPanel::mouseDown (const juce::MouseEvent& e)
{
    if (opened && keysLane.contains (e.position))
    {
        draggingSeek = false;
        const int bar = (int) ((e.position.x - keysLane.getX()) / (keysLane.getWidth() / (float) rec.getBars()));

        if (bar >= 0 && bar < rec.getBars())
            chordMenu (bar);

        return;
    }

    draggingSeek = e.position.x >= laneLeft && e.position.x <= laneRight && e.position.y >= rulerArea.getY() && e.position.y <= firstTrackTop + 4.0f * (trackHeight + 6.0f);

    if (draggingSeek)
        seekFromMouse (e);
}

void RecorderPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingSeek)
        seekFromMouse (e);
}

//==============================================================================
void RecorderPanel::resized()
{
    transportArea = { 0.0f, 0.0f, (float) getWidth(), 126.0f };
    timeArea = { 14.0f, 8.0f, 148.0f, 40.0f };

    float x = 170.0f;
    const auto put = [&] (juce::Component& c, int w) { c.setBounds ((int) x, 8, w, 40); x += (float) w + 8.0f; };
    put (rewindButton, 46);
    put (stopButton, 60);
    put (playButton, 84);
    put (recordButton, 104);
    x += 14.0f;
    put (loopButton, 76);
    put (countInButton, 100);
    put (clickButton, 76);
    x += 14.0f;
    put (undoButton, 72);
    put (mixButton, 106);
    clickBar->setBounds (1026, 18, 110, 32);

    const auto step = [] (juce::Component& c, int x0) { c.setBounds (x0, 54, 176, 66); };
    step (*tempoStep, 14);
    step (*barsStep, 200);
    step (*loopFromStep, 386);
    step (*loopToStep, 572);
    step (*nudgeStep, 758);

    rulerArea = { laneLeft, 132.0f, laneRight - laneLeft, 20.0f };
    // The backing strips (drums and keys) sit between the ruler and the four tracks.
    const float backingTop = 156.0f, stripHeight = 96.0f, keysTop = backingTop + stripHeight + 4.0f;
    backingHead = { 0.0f, backingTop, laneLeft - 6.0f, stripHeight };
    backingLane = { laneLeft, backingTop, laneRight - laneLeft, stripHeight };
    keysHead = { 0.0f, keysTop, laneLeft - 6.0f, stripHeight };
    keysLane = { laneLeft, keysTop, laneRight - laneLeft, stripHeight };
    // Three rows of 26 in each head, captions drawn in the gaps the boxes leave (see drawBacking and drawKeys).
    const int r1 = (int) backingTop + 7, r2 = (int) backingTop + 36, r3 = (int) backingTop + 65, h = 26;
    drumsButton.setBounds (12, r1, 70, h);
    drumPatternBox.setBounds (90, r1, 244, h);
    drumFillBox.setBounds (46, r2, 118, h);
    drumSwingBox.setBounds (214, r2, 120, h);
    drumLevelBar->setBounds (54, r3, 280, h);
    const int k1 = (int) keysTop + 7, k2 = (int) keysTop + 36, k3 = (int) keysTop + 65;
    keysButton.setBounds (12, k1, 70, h);
    keysSoundBox.setBounds (90, k1, 244, h);
    keysKeyBox.setBounds (44, k2, 62, h);
    keysProgressionBox.setBounds (160, k2, 174, h);
    keysStyleBox.setBounds (50, k3, 130, h);
    keysLevelBar->setBounds (230, k3, 104, h);

    firstTrackTop = keysTop + stripHeight + 6.0f;
    trackHeight = ((float) getHeight() - firstTrackTop - 3.0f * 6.0f) / 4.0f;

    for (int t = 0; t < numTracks; ++t)
    {
        const float top = firstTrackTop + (float) t * (trackHeight + 6.0f);
        armButton[t].setBounds (44, (int) top + 4, 64, 28);
        muteButton[t].setBounds (114, (int) top + 4, 36, 28);
        soloButton[t].setBounds (156, (int) top + 4, 36, 28);
        clearButton[t].setBounds (274, (int) top + 6, 60, 24);
        level[t]->setBounds (12, (int) (top + trackHeight) - 30, 224, 26);
    }
}

void RecorderPanel::paint (juce::Graphics& g)
{
    // The transport.
    fd::drawQuietPanel (g, transportArea.reduced (0.5f));

    if (failed)
    {
        g.setColour (fd::cream());
        g.setFont (fd::font (fd::Face::SemiBold, 18.0f));
        g.drawFittedText (processor.recorderRateChanged() ? "The sample rate changed since the Recorder was opened. Restart the app to use it again."
                                                          : "The Recorder could not get the memory it needs.",
                          getLocalBounds().withTop (150), juce::Justification::centred, 2);
        return;
    }

    if (! opened)
        return;

    g.setColour (fd::goldHi());
    g.setFont (juce::Font (juce::FontOptions ("Consolas", 30.0f, juce::Font::bold)));
    const auto state = rec.getState();
    const double rate = rec.sampleRate();

    if (state == Multitrack::CountIn)
        g.drawText ("Count-in", timeArea, juce::Justification::centredLeft, false);
    else
        g.drawText (clockText ((double) rec.getPosition() / rate), timeArea, juce::Justification::centredLeft, false);

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
    g.drawText ("Click volume  " + juce::String (rec.getClickVolume(), 1), juce::Rectangle<float> (1026.0f, 3.0f, 112.0f, 16.0f), juce::Justification::centredLeft, false);

    // What the sync is: the device's own figure, plus the nudge.
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::Medium, 12.0f));
    const auto syncText = "Sync: " + juce::String (shownDeviceMs, 1) + " ms from the audio device" + (nudgeMs != 0.0f ? ", nudged " + juce::String (nudgeMs, 0) + " ms" : juce::String());
    g.drawFittedText (syncText, juce::Rectangle<int> (948, 58, 190, 36), juce::Justification::topLeft, 3);

    if (message.isNotEmpty())
    {
        g.setColour (fd::emberText());
        g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
        g.drawFittedText (message, juce::Rectangle<int> (948, 94, 190, 30), juce::Justification::topLeft, 2);
    }

    // The ruler: a number at every bar, a tick at every beat; the loop in gold.
    const int bars = rec.getBars();
    const float laneW = laneRight - laneLeft;
    const float barW = laneW / (float) bars;

    if (rec.getLoopOn())
    {
        g.setColour (fd::gold().withAlpha (0.28f));
        g.fillRect (laneLeft + barW * (float) loopFrom, rulerArea.getY(), barW * (float) (loopTo - loopFrom), rulerArea.getHeight());
    }

    g.setFont (fd::font (fd::Face::SemiBold, 11.5f));

    for (int b = 0; b <= bars * 4; ++b)
    {
        const float bx = laneLeft + laneW * (float) b / (float) (bars * 4);
        const bool bar = b % 4 == 0;
        g.setColour (fd::creamDim().withAlpha (bar ? 0.8f : 0.35f));
        g.drawVerticalLine ((int) bx, rulerArea.getBottom() - (bar ? 14.0f : 6.0f), rulerArea.getBottom());

        if (bar && b < bars * 4 && (bars <= 16 || (b / 4) % 2 == 0))
            g.drawText (juce::String (b / 4 + 1), juce::Rectangle<float> (bx + 3.0f, rulerArea.getY(), 30.0f, 14.0f), juce::Justification::centredLeft, false);
    }

    const float songW = laneW;
    const double span = (double) std::max<int64_t> (1, rec.songSamples());
    const float playX = laneLeft + songW * (float) ((double) rec.getPosition() / span);

    drawBacking (g, barW);
    drawKeys (g, barW);

    // The tracks.
    for (int t = 0; t < numTracks; ++t)
    {
        const auto lane = laneArea (t);
        const float top = lane.getY();
        const bool armed = rec.getArmed() == t;
        const bool recordingThis = armed && rec.isRecording();
        const juce::Rectangle<float> head { 0.0f, top, laneLeft - 6.0f, trackHeight };

        g.setColour (juce::Colour (0xff0b0907));
        g.fillRoundedRectangle (head, 8.0f);
        g.fillRoundedRectangle (lane, 8.0f);
        g.setColour (armed ? recRed.withAlpha (0.9f) : fd::gold().withAlpha (0.35f));
        g.drawRoundedRectangle (head.reduced (0.5f), 8.0f, armed ? 1.6f : 1.0f);
        g.drawRoundedRectangle (lane.reduced (0.5f), 8.0f, armed ? 1.6f : 1.0f);

        if (recordingThis)
        {
            g.setColour (recRed.withAlpha (0.12f));
            g.fillRoundedRectangle (lane, 8.0f);
        }

        g.setColour (fd::gold());
        g.setFont (fd::font (fd::Face::Bold, 22.0f));
        g.drawText (juce::String (t + 1), juce::Rectangle<float> (12.0f, top + 3.0f, 24.0f, 30.0f), juce::Justification::centredLeft, false);

        if (! rec.hasAudio (t) && ! recordingThis)
        {
            g.setColour (fd::creamDim().withAlpha (0.55f));
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText (armed ? "Armed: press Record to play in" : "Empty", lane.reduced (14.0f, 0.0f), juce::Justification::centredLeft, false);
        }

        // A meter under the level.
        const float m = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (meterShown[t], -60.0f) + 60.0f) / 60.0f);
        const juce::Rectangle<float> meter (246.0f, top + trackHeight - 20.0f, 88.0f, 6.0f);
        g.setColour (juce::Colour (0xff1d170c));
        g.fillRoundedRectangle (meter, 3.0f);
        g.setColour (m > 0.95f ? recRed : juce::Colour (0xff3ee67a));
        g.fillRoundedRectangle (meter.withWidth (meter.getWidth() * m), 3.0f);

        // Waveform.
        g.saveState();
        g.reduceClipRegion (lane.toNearestInt().reduced (2));
        const auto& peaks = lanes[t].peaks;
        const float mid = lane.getCentreY(), half = trackHeight * 0.5f - 8.0f;
        g.setColour (recordingThis ? recRed : fd::gold().withAlpha (0.9f));

        for (size_t c = 0; c < peaks.size(); ++c)
        {
            const float h = std::pow (std::min (1.0f, peaks[c]), 0.6f) * half;

            if (h > 0.4f)
                g.fillRect (laneLeft + (float) c, mid - h, 1.0f, h * 2.0f);
        }

        g.restoreState();

        if (rec.getLoopOn())
        {
            g.setColour (fd::gold().withAlpha (0.10f));
            g.fillRect (laneLeft + barW * (float) loopFrom, top, barW * (float) (loopTo - loopFrom), trackHeight);
        }
    }

    // The playhead over the ruler and the lanes.
    g.setColour (recRed);
    g.fillRect (playX - 1.0f, rulerArea.getY(), 2.0f, firstTrackTop + 4.0f * (trackHeight + 6.0f) - 6.0f - rulerArea.getY());
    juce::Path head;
    head.addTriangle (playX - 6.0f, rulerArea.getY(), playX + 6.0f, rulerArea.getY(), playX, rulerArea.getY() + 9.0f);
    g.fillPath (head);
}

/** A small dim word to the left of a control in a strip's head. */
static void caption (juce::Graphics& g, const juce::String& text, float x, float y, float w)
{
    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
    g.drawText (text, juce::Rectangle<float> (x, y, w, 26.0f), juce::Justification::centredLeft, false);
}

void RecorderPanel::drawBacking (juce::Graphics& g, float barW)
{
    const bool on = rec.drums().getOn();
    const float fade = on ? 1.0f : 0.4f;

    g.setColour (juce::Colour (0xff0b0907));
    g.fillRoundedRectangle (backingHead, 8.0f);
    g.fillRoundedRectangle (backingLane, 8.0f);
    g.setColour (fd::gold().withAlpha (0.35f));
    g.drawRoundedRectangle (backingHead.reduced (0.5f), 8.0f, 1.0f);
    g.drawRoundedRectangle (backingLane.reduced (0.5f), 8.0f, 1.0f);

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
    caption (g, "Fill", 12.0f, backingHead.getY() + 36.0f, 32.0f);
    caption (g, "Swing", 170.0f, backingHead.getY() + 36.0f, 42.0f);
    caption (g, "Level", 12.0f, backingHead.getY() + 65.0f, 40.0f);

    // What the drummer will play, bar by bar: hats at the top, snare, kick at the bottom; fill bars and the crash after them marked.
    g.saveState();
    g.reduceClipRegion (backingLane.toNearestInt().reduced (2));
    const int bars = rec.getBars();
    const int p = rec.drums().getPattern();
    const int every = rec.drums().getFillEvery();
    const float rowTop = backingLane.getY() + 12.0f, rowH = (backingLane.getHeight() - 24.0f) / 3.0f;

    for (int b = 0; b < bars; ++b)
    {
        const float bx = backingLane.getX() + barW * (float) b;
        const bool fillBar = every > 0 && (b % every) == every - 1;
        const bool crashBar = every > 0 && b >= 1 && (b % every) == 0;

        if (fillBar)
        {
            g.setColour (fd::gold().withAlpha (0.10f * fade));
            g.fillRect (bx + barW * 0.75f, backingLane.getY() + 3.0f, barW * 0.25f, backingLane.getHeight() - 6.0f);
        }

        if (barW >= 22.0f)
        {
            for (int s = 0; s < 16; ++s)
            {
                const float sx = bx + barW * ((float) s + 0.5f) / 16.0f;
                const float w = juce::jlimit (1.0f, 4.0f, barW / 24.0f);
                float hat = 0.0f;
                for (int v : { (int) amp::fx::Drums::HatClosed, (int) amp::fx::Drums::HatOpen, (int) amp::fx::Drums::Ride }) hat = std::max (hat, amp::fx::Drums::cell (p, v, s));
                const float snare = fillBar && s >= 12 ? (s == 12 || s == 15 ? 0.95f : 0.7f) : amp::fx::Drums::cell (p, amp::fx::Drums::Snare, s);
                const float kick = fillBar && s >= 12 ? (s == 12 ? 1.0f : 0.0f) : amp::fx::Drums::cell (p, amp::fx::Drums::Kick, s);

                if (fillBar && s >= 12) hat = 0.0f;
                if (hat > 0.0f)   { g.setColour (fd::creamDim().withAlpha (0.35f + 0.5f * hat)); g.fillRect (sx - w * 0.5f, rowTop + 2.0f, w, rowH - 6.0f); }
                if (snare > 0.0f) { g.setColour (fd::cream().withAlpha (0.35f + 0.6f * snare)); g.fillRect (sx - w * 0.5f, rowTop + rowH + 2.0f, w, rowH - 6.0f); }
                if (kick > 0.0f || (crashBar && s == 0)) { g.setColour (fd::gold().withAlpha ((0.35f + 0.6f * std::max (kick, 0.5f)) * fade)); g.fillRect (sx - w * 0.5f, rowTop + 2.0f * rowH + 2.0f, w, rowH - 6.0f); }
            }
        }
        else
        {
            g.setColour (fd::gold().withAlpha (0.22f * fade));
            g.fillRect (bx + 1.0f, rowTop, juce::jmax (1.0f, barW - 2.0f), rowH * 3.0f - 4.0f);
        }

        if (crashBar && barW >= 22.0f)
        {
            g.setColour (fd::cream().withAlpha (0.8f * fade));
            g.fillEllipse (bx + 2.0f, backingLane.getY() + 3.0f, 5.0f, 5.0f);
        }
    }

    if (! on)
    {
        g.setColour (fd::creamDim().withAlpha (0.9f));
        g.setFont (fd::font (fd::Face::Medium, 13.0f));
        g.drawText ("Drums are off. Turn them on to hear the beat below play along with the song.", backingLane.reduced (14.0f, 0.0f), juce::Justification::centredLeft, false);
    }

    if (rec.getLoopOn())
    {
        g.setColour (fd::gold().withAlpha (0.10f));
        g.fillRect (backingLane.getX() + barW * (float) loopFrom, backingLane.getY(), barW * (float) (loopTo - loopFrom), backingLane.getHeight());
    }

    g.restoreState();
}

void RecorderPanel::drawKeys (juce::Graphics& g, float barW)
{
    const bool on = rec.keys().getOn();
    const float fade = on ? 1.0f : 0.45f;

    g.setColour (juce::Colour (0xff0b0907));
    g.fillRoundedRectangle (keysHead, 8.0f);
    g.fillRoundedRectangle (keysLane, 8.0f);
    g.setColour (fd::gold().withAlpha (0.35f));
    g.drawRoundedRectangle (keysHead.reduced (0.5f), 8.0f, 1.0f);
    g.drawRoundedRectangle (keysLane.reduced (0.5f), 8.0f, 1.0f);

    g.setColour (fd::creamDim());
    g.setFont (fd::font (fd::Face::SemiBold, 11.5f));
    caption (g, "Key", 12.0f, keysHead.getY() + 36.0f, 30.0f);
    caption (g, "Chords", 112.0f, keysHead.getY() + 36.0f, 46.0f);
    caption (g, "Style", 12.0f, keysHead.getY() + 65.0f, 36.0f);
    caption (g, "Level", 188.0f, keysHead.getY() + 65.0f, 40.0f);

    g.saveState();
    g.reduceClipRegion (keysLane.toNearestInt().reduced (2));
    const int bars = rec.getBars();
    g.setFont (fd::font (fd::Face::SemiBold, barW >= 44.0f ? 16.0f : 12.0f));

    for (int b = 0; b < bars; ++b)
    {
        const int chord = rec.keys().getChord (b);
        const auto cell = juce::Rectangle<float> (keysLane.getX() + barW * (float) b + 2.0f, keysLane.getY() + 8.0f, juce::jmax (2.0f, barW - 4.0f), keysLane.getHeight() - 16.0f);

        if (chord > 0)
        {
            g.setColour (fd::gold().withAlpha (0.20f * fade));
            g.fillRoundedRectangle (cell, 5.0f);
            g.setColour (fd::gold().withAlpha (0.55f * fade));
            g.drawRoundedRectangle (cell.reduced (0.5f), 5.0f, 1.0f);

            if (barW >= 26.0f)
            {
                g.setColour (fd::goldHi().withAlpha (fade));
                g.drawText (juce::String (amp::fx::Keys::rootName (amp::fx::Keys::rootOf (chord))) + amp::fx::Keys::qualityName (amp::fx::Keys::qualityOf (chord)), cell, juce::Justification::centred, false);
            }
        }
        else
        {
            g.setColour (fd::creamDim().withAlpha (0.25f));
            g.drawRoundedRectangle (cell.reduced (0.5f), 5.0f, 1.0f);
        }
    }

    if (rec.getLoopOn())
    {
        g.setColour (fd::gold().withAlpha (0.10f));
        g.fillRect (keysLane.getX() + barW * (float) loopFrom, keysLane.getY(), barW * (float) (loopTo - loopFrom), keysLane.getHeight());
    }

    g.restoreState();
}

void RecorderPanel::fillForPicture (bool recordingOnTrackTwo)
{
    ensureOpen();

    if (! opened)
        return;

    demo = true;
    rec.setBars (8);
    rec.setTempo (100.0);
    const auto rate = rec.sampleRate();
    const int frames = (int) (rate * 60.0 / 100.0 * 4.0 * 8.0);
    juce::Random random (7);

    for (int t = 0; t < numTracks; ++t)
    {
        float* left = rec.channelForLoad (t, 0);
        float* right = rec.channelForLoad (t, 1);

        if (left == nullptr || t == 3)
            continue;

        const int from = t == 2 ? frames / 2 : 0;
        const int to = t == 1 && recordingOnTrackTwo ? (int) (frames * 0.41) : frames;

        for (int i = from; i < to; ++i)
        {
            const double phase = (double) i / rate;
            const double strum = std::fmod (phase * (t == 0 ? 2.5 : 1.3) + 0.17 * t, 1.0);    // a pluck every so often, dying away
            const float env = (float) std::exp (-strum * (t == 0 ? 3.0 : 1.6)) * (0.45f + 0.5f * (float) std::pow (std::sin (phase * 1.3 + t), 2.0));
            left[i] = right[i] = env * (random.nextFloat() * 2.0f - 1.0f);
        }

        rec.noteLoaded (t, to);
    }

    recorder::Settings demoDrums;
    demoDrums.drumsOn = true;
    demoDrums.drumPattern = 1;
    demoDrums.drumFill = 4;
    demoDrums.drumSwing = 0.0f;
    showDrumSettings (demoDrums);
    recorder::Settings demoKeys;
    demoKeys.keysOn = true;
    demoKeys.keysSound = amp::fx::Keys::Rhodes;
    demoKeys.keysStyle = 6;
    demoKeys.keysKey = 9;
    demoKeys.keysProgression = 0;
    amp::fx::Keys progression;
    progression.fillProgression (9, 0);
    for (int b = 0; b < amp::fx::Keys::maxBars; ++b) demoKeys.chords[b] = progression.getChord (b);
    showKeysSettings (demoKeys);

    rec.arm (1);
    refreshPeaks (true);
}
}
