#include "RecordWindow.h"

namespace ui
{
namespace
{
constexpr int leftWidth = 440;

juce::String sizeText (double bytes)
{
    return bytes < 1024.0 * 1024.0 * 1000.0 ? juce::String (bytes / (1024.0 * 1024.0), 1) + " MB"
                                            : juce::String (bytes / (1024.0 * 1024.0 * 1024.0), 2) + " GB";
}
}

//==============================================================================
class RecordPanel : public juce::Component,
                    private juce::Timer
{
public:
    explicit RecordPanel (AmpProcessor& p) : processor (p)
    {
        recordButton.getProperties().set ("dot", true);
        recordButton.onClick = [this] { recordPressed(); };
        recordButton.setTooltip ("Start or stop recording (Space)");

        countdownChip.getProperties().set ("chip", true);
        countdownChip.setClickingTogglesState (true);
        countdownChip.setToggleState (true, juce::dontSendNotification);
        countdownChip.setTooltip ("Wait three seconds after pressing Record, so you can get to your guitar");

        folderButton.onClick = [] { AmpProcessor::recordingFolder().createDirectory(); AmpProcessor::recordingFolder().revealToUser(); };
        showButton.onClick = [this] { lastTake.revealToUser(); };
        playButton.onClick = [this] { lastTake.startAsProcess(); };
        folderButton.setTooltip ("Open the folder where recordings are kept");

        for (auto* b : { &recordButton, &countdownChip, &folderButton, &showButton, &playButton })
            addAndMakeVisible (*b);

        showButton.setVisible (false);
        playButton.setVisible (false);

        setWantsKeyboardFocus (true);
        setSize (leftWidth, 548);
        startTimerHz (30);
    }

    ~RecordPanel() override { stopTimer(); }

    void setLevel (float v) { level = v; }

    bool busy() const { return state != State::Idle; }

    void stopNow() { if (state == State::Recording) finishRecording(); else if (state == State::Countdown) state = State::Idle; refreshButtons(); }

    void resized() override
    {
        recordButton.setBounds (24, 352, leftWidth - 48, 56);
        countdownChip.setBounds (24, 420, 150, 30);
        folderButton.setBounds (24, 494, 128, 32);
        showButton.setBounds (162, 494, 128, 32);
        playButton.setBounds (300, 494, 116, 32);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::spaceKey)
        {
            recordPressed();
            return true;
        }

        return false;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0d0e11));
        const auto left = juce::Rectangle<float> (12.0f, 12.0f, (float) leftWidth - 24.0f, (float) getHeight() - 24.0f);
        g.setColour (juce::Colour (0xff15171b));
        g.fillRoundedRectangle (left, 12.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (left.reduced (0.5f), 12.0f, 1.0f);

        g.setColour (fd::ink());
        g.setFont (fd::font (fd::Face::Display, 22.0f, 0.02f));
        g.drawText ("Record", juce::Rectangle<float> (24.0f, 24.0f, 300.0f, 30.0f), juce::Justification::centredLeft, false);

        g.setColour (fd::dim());
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.drawFittedText ("The mixed sound of the amp, as it leaves the Output level (the metronome click is not recorded).",
                          { 24, 56, leftWidth - 48, 34 }, juce::Justification::topLeft, 2);

        // The level.
        g.setFont (fd::font (fd::Face::Bold, 11.5f));
        g.drawText ("LEVEL", juce::Rectangle<float> (24.0f, 108.0f, 80.0f, 16.0f), juce::Justification::centredLeft, false);
        drawLadder (g, { 24.0f, 130.0f, (float) leftWidth - 48.0f, 20.0f });

        // The time and size, in a glass window.
        auto glass = juce::Rectangle<float> (24.0f, 172.0f, (float) leftWidth - 48.0f, 156.0f);
        fd::drawNineSlice (g, "preset_bar_bg", glass);
        const auto glassBox = glass;

        if (state == State::Countdown)
        {
            const int left3 = juce::jmax (1, (int) std::ceil ((countdownEnd - (double) juce::Time::getMillisecondCounter()) / 1000.0));
            g.setColour (fd::emberHot());
            g.setFont (fd::font (fd::Face::Display, 84.0f));
            g.drawText (juce::String (left3), glassBox.withTrimmedBottom (20.0f), juce::Justification::centred, false);
            g.setColour (fd::dim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText ("Get ready...  press Cancel to stop", glassBox.withTop (glassBox.getBottom() - 36.0f), juce::Justification::centred, false);
        }
        else
        {
            const double seconds = state == State::Recording ? processor.getRecordedSeconds() : lastSeconds;
            const int whole = (int) seconds;
            const auto time = whole >= 3600 ? juce::String::formatted ("%d:%02d:%02d", whole / 3600, (whole / 60) % 60, whole % 60)
                                            : juce::String::formatted ("%d:%02d", whole / 60, whole % 60);
            const bool live = state == State::Recording;

            g.setColour (live ? fd::emberHot() : fd::ink().withAlpha (0.55f));
            g.setFont (fd::font (fd::Face::Display, 64.0f));
            g.drawText (time, glassBox.withTrimmedBottom (34.0f), juce::Justification::centred, false);

            g.setColour (fd::dim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            const double bytes = seconds * processor.getSampleRate() * 6.0;
            g.drawText (live ? "Recording  \xc2\xb7  " + sizeText (bytes) : (lastTake != juce::File() ? "Last take  \xc2\xb7  " + sizeText (bytes) : juce::String ("Ready")),
                        glassBox.withTop (glassBox.getBottom() - 38.0f), juce::Justification::centred, false);
        }

        // Where it goes / what was saved.
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.setColour (errorText ? juce::Colour (0xffff7a6b) : fd::label());
        g.drawFittedText (statusText.isEmpty() ? "Recordings are kept in " + AmpProcessor::recordingFolder().getFullPathName() : statusText,
                          { 24, 462, leftWidth - 48, 22 }, juce::Justification::topLeft, 1);
    }

private:
    enum class State { Idle, Countdown, Recording };

    void drawLadder (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const int segments = 40;
        const float pitch = r.getWidth() / (float) segments;
        const int lit = juce::roundToInt (shown * (float) segments);

        for (int i = 0; i < segments; ++i)
        {
            const auto cell = juce::Rectangle<float> (r.getX() + (float) i * pitch, r.getY(), pitch - 3.0f, r.getHeight());
            const bool on = i < lit;
            const bool hot = i >= segments - 4;
            g.setColour (on ? (hot ? fd::emberHot() : fd::ember()) : juce::Colour (0xff1a1c20));
            g.fillRoundedRectangle (cell, 2.0f);
        }
    }

    void refreshButtons()
    {
        recordButton.setButtonText (state == State::Recording ? "Stop" : state == State::Countdown ? "Cancel" : "Record");
        recordButton.setToggleState (state == State::Recording, juce::dontSendNotification);
        countdownChip.setEnabled (state == State::Idle);
        const bool haveTake = lastTake != juce::File() && lastTake.existsAsFile();
        showButton.setVisible (haveTake && state == State::Idle);
        playButton.setVisible (haveTake && state == State::Idle);
        repaint();
    }

    void recordPressed()
    {
        if (state == State::Recording)
        {
            finishRecording();
        }
        else if (state == State::Countdown)
        {
            state = State::Idle;
        }
        else if (countdownChip.getToggleState())
        {
            state = State::Countdown;
            countdownEnd = (double) juce::Time::getMillisecondCounter() + 3000.0;
            statusText = {};
        }
        else
        {
            beginRecording();
        }

        refreshButtons();
    }

    void beginRecording()
    {
        statusText = {};
        errorText = false;

        if (processor.startRecording() == juce::File())
        {
            statusText = "Couldn't start recording. Is there room to write in " + AmpProcessor::recordingFolder().getFullPathName() + "?";
            errorText = true;
            state = State::Idle;
            return;
        }

        state = State::Recording;
    }

    void finishRecording()
    {
        lastSeconds = processor.getRecordedSeconds();
        processor.stopRecording();
        lastTake = processor.getLastRecording();
        state = State::Idle;
        errorText = false;
        statusText = "Saved: " + lastTake.getFileName();
    }

    void timerCallback() override
    {
        shown = juce::jmax (level, shown - 0.034f);

        if (state == State::Countdown && (double) juce::Time::getMillisecondCounter() >= countdownEnd)
        {
            beginRecording();
            refreshButtons();
        }
        else if (state == State::Recording && ! processor.isRecording())
        {
            finishRecording();   // stopped from outside (a new sample rate, for instance)
            refreshButtons();
        }

        repaint();
    }

    AmpProcessor& processor;
    juce::TextButton recordButton { "Record" }, countdownChip { "3 s countdown" }, folderButton { "Open folder" },
                     showButton { "Show take" }, playButton { "Play take" };
    State state = State::Idle;
    double countdownEnd = 0.0, lastSeconds = 0.0;
    float level = 0.0f, shown = 0.0f;
    juce::File lastTake;
    juce::String statusText;
    bool errorText = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RecordPanel)
};

//==============================================================================
RecordWindow::RecordWindow (AmpProcessor& p)
    : juce::DocumentWindow ("shred-meOff \xe2\x80\x94 Record", juce::Colour (0xff0d0e11), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
{
    setUsingNativeTitleBar (true);
    panel = new RecordPanel (p);
    panel->setLookAndFeel (&look);
    setContentOwned (panel, true);
    setResizable (false, false);
}

RecordWindow::~RecordWindow()
{
    panel->setLookAndFeel (nullptr);
}

void RecordWindow::bringUp (juce::Component* near)
{
    if (! placed)
    {
        placed = true;

        if (near != nullptr)
            centreAroundComponent (near, getWidth(), getHeight());
        else
            centreWithSize (getWidth(), getHeight());
    }

    setVisible (true);
    toFront (true);
}

juce::Image RecordWindow::snapshot()
{
    return panel->createComponentSnapshot (panel->getLocalBounds(), true, 1.0f);
}

void RecordWindow::setLevel (float level)
{
    panel->setLevel (level);
}

void RecordWindow::closeButtonPressed()
{
    if (! panel->busy())
    {
        setVisible (false);
        return;
    }

    juce::MessageManager::callAsync ([this, safe = juce::Component::SafePointer<RecordWindow> (this)]
    {
        if (safe == nullptr)
            return;

        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Recording")
                                          .withMessage ("A recording is in progress. Stop it and save the take?")
                                          .withButton ("Stop and save", 1)
                                          .withButton ("Keep recording", 0),
                                      [safe] (int result)
                                      {
                                          if (safe != nullptr && result == 1)
                                          {
                                              safe->panel->stopNow();
                                              safe->setVisible (false);
                                          }
                                      });
    });
}
}
