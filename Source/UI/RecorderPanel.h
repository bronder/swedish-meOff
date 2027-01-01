/*
    RecorderPanel.h -- the Recorder page: a four-track recorder on the output (the whole rig, as you hear it). Arm a track, press Record,
    play along to the click and what you play is kept; the other tracks play with you. Tracks can be looped over a few bars, muted,
    soloed, levelled, cleared and undone, and are kept between runs. Takes are lined up against the click using the audio
    device's own latency figures plus a nudge of the player's.
*/
#pragma once

#include "Pages.h"

namespace recorder { struct Settings; }

namespace ui
{
class RecorderPanel : public Page,
                      private juce::Timer
{
public:
    explicit RecorderPanel (AmpProcessor&);
    ~RecorderPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    /** The keys of the page (the editor hands them over while the page is open): Space plays and stops, R records (and stops), Escape stops, Home or Enter goes to the start,
        Left and Right move a bar while stopped, L loop, C click, I count-in, 1 to 4 arm a track, M and S mute and solo the armed track, Ctrl+Z undoes the last take.
        True when the key was used. */
    bool handleKey (const juce::KeyPress&);
    juce::TextButton& playToggle() { return playButton; }
    juce::TextButton& loopToggle() { return loopButton; }
    juce::TextButton& clickToggle() { return clickButton; }
    juce::TextButton& countInToggle() { return countInButton; }
    juce::TextButton& muteToggle (int t) { return muteButton[t]; }
    juce::TextButton& soloToggle (int t) { return soloButton[t]; }

    /** For the screenshot tool: takes the memory and fills the tracks with made-up playing, and puts the playhead in bar 5. */
    void fillForPicture (bool recordingOnTrackTwo);

private:
    class Step;
    class LevelBar;

    void timerCallback() override;
    void ensureOpen();
    void pressRecord();
    void pressPlay();
    void refreshPeaks (bool all);
    void markDirty();
    void saveNow();
    void seekFromMouse (const juce::MouseEvent&);
    juce::Rectangle<float> laneArea (int track) const;
    void say (const juce::String&);
    void fillDrumSettings (recorder::Settings&) const;
    void showDrumSettings (const recorder::Settings&);
    void drawBacking (juce::Graphics&, float barW);
    void drawKeys (juce::Graphics&, float barW);
    void fillKeysSettings (recorder::Settings&) const;
    void showKeysSettings (const recorder::Settings&);
    void chordMenu (int bar);
    int syncSamples() const;
    float deviceMs() const;

    AmpProcessor& processor;
    amp::fx::Multitrack& rec;

    juce::TextButton rewindButton { "|<" }, stopButton { "Stop" }, playButton { "Play" }, recordButton { "Record" },
                     loopButton { "Loop" }, countInButton { "Count-in" }, clickButton { "Click" }, undoButton { "Undo" }, mixButton { "Save mix" };
    juce::TextButton drumsButton { "Drums" };
    juce::ComboBox drumPatternBox, drumFillBox, drumSwingBox;
    std::unique_ptr<LevelBar> drumLevelBar, keysLevelBar;
    juce::TextButton keysButton { "Keys" };
    juce::ComboBox keysSoundBox, keysKeyBox, keysProgressionBox, keysStyleBox;
    juce::TextButton armButton[4], muteButton[4], soloButton[4], clearButton[4];
    std::unique_ptr<LevelBar> level[4], clickBar;
    std::unique_ptr<Stepper> tempoStep;
    std::unique_ptr<Step> barsStep, loopFromStep, loopToStep, nudgeStep;

    struct Lane { std::vector<float> peaks; uint32_t version = 0xffffffffu; int cols = 0; int64_t span = 0; };
    Lane lanes[4];
    float meterShown[4] {};
    juce::String message;
    int messageTicks = 0;
    bool opened = false, failed = false, dirty = false, wasRecording = false, demo = false;
    int dirtyTicks = 0, latencyTicks = 0;
    float shownDeviceMs = 0.0f;
    float nudgeMs = 0.0f;
    int loopFrom = 0, loopTo = 4;     // bars, 0-based, end exclusive
    juce::Rectangle<float> transportArea, rulerArea, timeArea, backingHead, backingLane, keysHead, keysLane;
    float laneLeft = 350.0f, laneRight = 1136.0f, firstTrackTop = 160.0f, trackHeight = 100.0f;
    bool draggingSeek = false;
};
}
