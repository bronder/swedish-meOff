#include "RecordWindow.h"

#include "../Normalize.h"
#include "../Video/CameraFeed.h"
#include "../Video/CameraControls.h"
#include "../Video/CameraCanvas.h"
#include "../Video/VideoRecorder.h"

namespace ui
{
namespace
{
constexpr int leftWidth = 440, rightWidth = 500, panelHeight = 744;

juce::String sizeText (double bytes)
{
    return bytes < 1024.0 * 1024.0 * 1000.0 ? juce::String (bytes / (1024.0 * 1024.0), 1) + " MB"
                                            : juce::String (bytes / (1024.0 * 1024.0 * 1024.0), 2) + " GB";
}

// Turns a finished take up (see Normalize.h): the WAV, and the video's soundtrack if there is a video. Runs on a worker thread.
// Returns what to tell the user; `gainDb` is how much it was turned up (0 if not).
juce::String normalizeTake (const juce::File& wav, const juce::File& mp4, double& gainDb)
{
    gainDb = 0.0;
    const auto measured = shred::measureTake (wav);

    if (measured.gainDb <= 0.0)
        return measured.note;

    juce::String videoProblem;

    if (mp4.existsAsFile())
    {
        const auto louder = mp4.getSiblingFile (mp4.getFileNameWithoutExtension() + " (louder).mp4");
        louder.deleteFile();
        const auto error = shred::Mp4Writer::remuxWithSound (mp4, wav, measured.gainDb, louder);

        if (error.isEmpty() && louder.getSize() > 0 && mp4.deleteFile() && louder.moveFileTo (mp4))
            videoProblem = {};
        else
        {
            louder.deleteFile();
            videoProblem = "The video's sound couldn't be turned up (" + (error.isEmpty() ? juce::String ("the file couldn't be replaced") : error) + "), so the video is as it was recorded.";
        }
    }

    const auto wavError = shred::applyGainToWav (wav, measured.gainDb);

    if (wavError.isNotEmpty())
        return wavError + " " + videoProblem;

    gainDb = measured.gainDb;
    return videoProblem;
}

juce::File settingsFile() { return AmpProcessor::recordingFolder().getParentDirectory().getChildFile ("record.txt"); }

void caption (juce::Graphics& g, const juce::String& text, int x, int y)
{
    g.setColour (fd::panelInk().withAlpha (0.8f));
    g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.04f));
    g.drawText (text, juce::Rectangle<int> (x, y, 120, 16), juce::Justification::centredLeft, false);
}
}

//==============================================================================
class RecordPanel : public juce::Component,
                    private juce::Timer
{
public:
    std::function<void (int, int, bool)> onWantsSize;   // width, height, video

    explicit RecordPanel (AmpProcessor& p) : processor (p)
    {
        loadSettings();

        recordButton.getProperties().set ("dot", true);
        recordButton.onClick = [this] { recordPressed(); };
        recordButton.setTooltip ("Start or stop recording (Space)");

        normalizeChip.getProperties().set ("chip", true);
        normalizeChip.setClickingTogglesState (true);
        normalizeChip.setToggleState (normalize, juce::dontSendNotification);
        normalizeChip.onClick = [this] { normalize = normalizeChip.getToggleState(); saveSettings(); };
        normalizeChip.setTooltip ("After the take, turn it up to a good listening level with one fixed gain (never clipping, never turning it down). "
                                  "Your Output knob and what you hear are not touched.");

        clickChip.getProperties().set ("chip", true);
        clickChip.setClickingTogglesState (true);
        clickChip.setToggleState (clickKeep, juce::dontSendNotification);
        clickChip.onClick = [this] { clickKeep = clickChip.getToggleState(); processor.setClickDuringTake (clickKeep); saveSettings(); };
        clickChip.setTooltip ("Keep the click going while you record, at the same tempo and in step with the count-in. You hear it; it is never in the take, the video's sound or the clean guitar file.");

        clickSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        clickSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        clickSlider.setRange (0.0, 10.0, 0.5);
        clickSlider.setDoubleClickReturnValue (true, 7.0);
        clickSlider.setValue (clickVol, juce::dontSendNotification);
        clickSlider.setColour (juce::Slider::thumbColourId, juce::Colour (0xff17100a));
        clickSlider.setColour (juce::Slider::trackColourId, juce::Colour (0xff050505));
        clickSlider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050505));
        clickSlider.onValueChange = [this] { clickVol = clickSlider.getValue(); processor.setClickVolume ((float) clickVol); saveSettings(); repaint (clickArea); };
        clickSlider.setTooltip ("How loud the count-in clicks (and the click while recording) are. You can change it at any moment. The Metronome page has its own Click level; this one is separate. Double-click for 7.");
        processor.setClickVolume ((float) clickVol);
        processor.setClickDuringTake (clickKeep);

        for (auto* chip : { &audioChip, &videoChip })
        {
            chip->getProperties().set ("chip", true);
            chip->setClickingTogglesState (true);
            chip->setRadioGroupId (4801);
        }

        audioChip.setToggleState (! videoMode, juce::dontSendNotification);
        videoChip.setToggleState (videoMode, juce::dontSendNotification);
        audioChip.onClick = [this] { setVideoMode (false); };
        videoChip.onClick = [this] { setVideoMode (true); };
        audioChip.setTooltip ("Record the amp's sound to a WAV file");
        videoChip.setTooltip ("Record the webcam, with the amp's sound as the soundtrack, to an MP4 file (a WAV of the take is kept too)");


        bpmSlider.setSliderStyle (juce::Slider::LinearBar);
        bpmSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        bpmAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "metro.bpm", bpmSlider);
        bpmSlider.onValueChange = [this] { repaint (bpmArea); };
        bpmSlider.setVisible (false);

        tempoDown.onClick = [this] { bpmSlider.setValue (juce::roundToInt (bpmSlider.getValue()) - 1.0); };
        tempoUp.onClick = [this] { bpmSlider.setValue (juce::roundToInt (bpmSlider.getValue()) + 1.0); };
        tapButton.onClick = [this] { tap(); };
        tempoDown.setTooltip ("Slower by one beat per minute");
        tempoUp.setTooltip ("Faster by one beat per minute");
        tapButton.setTooltip ("Tap the beat to set the tempo. It is the metronome's tempo too.");

        folderButton.onClick = [] { AmpProcessor::recordingFolder().createDirectory(); AmpProcessor::recordingFolder().revealToUser(); };
        showButton.onClick = [this] { lastTake.revealToUser(); };
        playButton.onClick = [this] { lastTake.startAsProcess(); };
        folderButton.setTooltip ("Open the folder where recordings are kept");

        cameraChoice.onChange = [this] { assignCamera (selected, cameraChoice.getSelectedId() - 1); };
        cameraChoice.setTooltip ("The camera for the picture selected on the canvas");

        addButton.onClick = [this] { addCamera(); };
        removeButton.onClick = [this] { removeCamera(); };
        forwardButton.onClick = [this] { moveSelected (+1); };
        backButton.onClick = [this] { moveSelected (-1); };
        addButton.setTooltip ("Put another camera on the canvas, as a small picture you can move and resize");
        removeButton.setTooltip ("Take the selected camera off the canvas");
        forwardButton.setTooltip ("Bring the selected picture in front of the others");
        backButton.setTooltip ("Send the selected picture behind the others");
        for (auto* b : { &addButton, &removeButton, &forwardButton, &backButton })
            addChildComponent (b);

        qualityChoice.addItem ("Full HD (1080p)", 3);
        qualityChoice.addItem ("HD (720p)", 1);
        qualityChoice.addItem ("Standard (480p)", 2);
        qualityChoice.setSelectedId (quality == 2 ? 3 : quality == 1 ? 1 : 2, juce::dontSendNotification);
        qualityChoice.onChange = [this]
        {
            const int id = qualityChoice.getSelectedId();
            quality = id == 3 ? 2 : id == 1 ? 1 : 0;
            cameraChanged();
        };
        qualityChoice.setTooltip ("The picture size asked of the camera. Standard makes smaller files.");

        rateChoice.addItem ("30 fps", 1);
        rateChoice.addItem ("60 fps", 2);
        rateChoice.setSelectedId (fps >= 60 ? 2 : 1, juce::dontSendNotification);
        rateChoice.onChange = [this] { fps = rateChoice.getSelectedId() == 2 ? 60 : 30; cameraChanged(); };
        rateChoice.setTooltip ("Pictures a second. 60 shows quick playing more clearly but needs a camera set to 60 (for the Insta360 Link 2, "
                               "turn on High Frame Rate in Link Controller) and a faster PC. A camera that can't do it stays at 30.");

        syncSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        syncSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        syncSlider.setRange (-200.0, 300.0, 5.0);
        syncSlider.setDoubleClickReturnValue (true, 0.0);
        syncSlider.setValue (syncMs, juce::dontSendNotification);
        syncSlider.setColour (juce::Slider::thumbColourId, juce::Colour (0xff17100a));
        syncSlider.setColour (juce::Slider::trackColourId, juce::Colour (0xff050505));
        syncSlider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050505));
        syncSlider.onValueChange = [this] { syncMs = syncSlider.getValue(); saveSettings(); repaint (syncArea); };
        syncSlider.setTooltip ("Nudge the picture later (+) or earlier (-) against the sound. Double-click for 0.");

        // Pan, tilt and zoom, shown only for the axes the open camera says it has.
        static const char* const axisTips[] = { "Turn the camera left or right", "Tilt the camera up or down", "Zoom in or out" };

        for (int a = 0; a < shred::CameraControls::numAxes; ++a)
        {
            auto& sl = moveSlider[a];
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            sl.setColour (juce::Slider::thumbColourId, juce::Colour (0xff17100a));
            sl.setColour (juce::Slider::trackColourId, juce::Colour (0xff050505));
            sl.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050505));
            sl.setTooltip (juce::String (axisTips[a]) + ". Double-click to put it back in the middle.");
            sl.onValueChange = [this, a]
            {
                if (! settingMoveSliders)
                    controls.set ((shred::CameraControls::Axis) a, (long) std::lround (moveSlider[a].getValue()));

                repaint (moveArea);
            };
            addChildComponent (sl);
        }

        centreButton.setTooltip ("Put the camera back to straight ahead and no zoom");
        centreButton.onClick = [this] { centreCamera(); };
        addChildComponent (centreButton);

        for (auto* c : { (juce::Component*) &recordButton, (juce::Component*) &audioChip, (juce::Component*) &videoChip,
                         (juce::Component*) &tempoDown, (juce::Component*) &tempoUp,
                         (juce::Component*) &tapButton, (juce::Component*) &folderButton, (juce::Component*) &showButton,
                         (juce::Component*) &playButton, (juce::Component*) &cameraChoice, (juce::Component*) &qualityChoice, (juce::Component*) &rateChoice,
                         (juce::Component*) &syncSlider, (juce::Component*) &bpmSlider, (juce::Component*) &normalizeChip,
                         (juce::Component*) &clickSlider, (juce::Component*) &clickChip })
            addAndMakeVisible (c);

        bpmSlider.setVisible (false);
        showButton.setVisible (false);
        playButton.setVisible (false);

        fillCameraList();
        buildSources();
        applyMode();
        setWantsKeyboardFocus (true);
        startTimerHz (30);
    }

    ~RecordPanel() override
    {
        stopTimer();

        if (state == State::Recording)
            finishRecording();
        else if (state == State::CountIn)
            cancelCountIn();

        closeAllFeeds();
    }

    void setLevel (float v) { level = v; }
    bool busy() const { return state != State::Idle && state != State::Processing; }

    void stopNow()
    {
        if (state == State::Recording)
            finishRecording();
        else if (state == State::CountIn)
            cancelCountIn();

        state = State::Idle;
        refreshButtons();
    }

    // The screenshot tool: video options on, with a test picture instead of a camera.
    void showDemo (bool video, int start)
    {
        demo = video;
        videoMode = video;
        audioChip.setToggleState (! video, juce::dontSendNotification);
        videoChip.setToggleState (video, juce::dontSendNotification);
        cameraChoice.clear (juce::dontSendNotification);
        cameraChoice.addItem ("Wide camera", 1);
        cameraChoice.addItem ("Hand camera", 2);
        sources.clear();
        sources.push_back (std::make_unique<Source>());
        sources.back()->place.camera = 0;
        sources.push_back (std::make_unique<Source>());
        sources.back()->place = shred::cornerPlacement (1);
        selected = 1;
        cameraChoice.setSelectedId (2, juce::dontSendNotification);

        juce::Image picture (juce::Image::RGB, 1280, 720, true);
        juce::Graphics g (picture);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c3340), 0.0f, 0.0f, juce::Colour (0xff12151b), 0.0f, 720.0f, false));
        g.fillAll();
        g.setColour (juce::Colour (0xff3a4252));
        g.fillEllipse (500.0f, 150.0f, 280.0f, 280.0f);
        g.fillRoundedRectangle (360.0f, 450.0f, 560.0f, 400.0f, 120.0f);
        demoPicture = picture;
        juce::Image second (juce::Image::RGB, 1280, 720, true);
        {
            juce::Graphics g2 (second);
            g2.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a3a2c), 0.0f, 0.0f, juce::Colour (0xff1c1510), 0.0f, 720.0f, false));
            g2.fillAll();
            g2.setColour (juce::Colour (0xff6b5440));
            g2.fillRoundedRectangle (300.0f, 260.0f, 700.0f, 200.0f, 90.0f);   // a hand on the strings, as a shape
            g2.setColour (juce::Colour (0xff8a7058));
            for (int i = 0; i < 4; ++i)
                g2.fillRoundedRectangle (420.0f + (float) i * 130.0f, 160.0f, 46.0f, 190.0f, 22.0f);
        }
        demoPicture2 = second;
        applyMode();
        updateMoveWidgets();
        stopTimer();
    }

    void resized() override
    {
        recordButton.setBounds (24, 388, leftWidth - 48, 56);
        audioChip.setBounds (24, 118, 140, 34);
        videoChip.setBounds (172, 118, 170, 34);
        tempoDown.setBounds (100, 502, 40, 34);
        tempoUp.setBounds (264, 502, 40, 34);
        tapButton.setBounds (316, 502, 100, 34);
        bpmArea = { 144, 502, 116, 34 };
        clickSlider.setBounds (100, 548, leftWidth - 100 - 24 - 74, 30);
        clickArea = { leftWidth - 24 - 62, 552, 62, 22 };
        clickChip.setBounds (24, 600, 280, 30);
        normalizeChip.setBounds (24, 642, 200, 30);
        folderButton.setBounds (24, getHeight() - 54, 128, 32);
        showButton.setBounds (162, getHeight() - 54, 128, 32);
        playButton.setBounds (300, getHeight() - 54, 116, 32);

        // The picture takes all the room the window gives it (16:9, as the canvas is); the controls under it move down with it.
        rw = videoMode ? juce::jmax (rightWidth, getWidth() - leftWidth) : rightWidth;
        const int availW = rw - 48, availH = juce::jmax (254, getHeight() - (panelHeight - 254));
        const int pw = juce::jmin (availW, availH * 16 / 9), ph = pw * 9 / 16;
        dy = ph - 254;

        const int rx = leftWidth + 12;
        const int rateW = 96, qualityW = 150, right = rx + rw - 36;
        rateChoice.setBounds (right - rateW, 52, rateW, 32);
        qualityChoice.setBounds (right - rateW - 6 - qualityW, 52, qualityW, 32);
        cameraChoice.setBounds (rx + 12, 52, right - rateW - 6 - qualityW - 6 - (rx + 12), 32);
        previewArea = { rx + 12 + (availW - pw) / 2, 96, pw, ph };
        addButton.setBounds (rx + 12, 358 + dy, 112, 30);
        removeButton.setBounds (rx + 130, 358 + dy, 96, 30);
        forwardButton.setBounds (rx + 232, 358 + dy, 96, 30);
        backButton.setBounds (rx + 334, 358 + dy, 96, 30);
        syncSlider.setBounds (rx + 80, 402 + dy, rw - 48 - 68 - 70, 28);
        syncArea = { rx + 12, 396 + dy, rw - 48, 40 };

        for (int a = 0; a < shred::CameraControls::numAxes; ++a)
            moveSlider[a].setBounds (rx + 80, 616 + dy + a * 32, rw - 48 - 68 - 70, 28);

        centreButton.setBounds (rx + rw - 36 - 90, 580 + dy, 90, 26);
        moveArea = { rx + 12, 576 + dy, rw - 48, 130 };

        if (videoMode && ! demo && getWidth() > 0)
        {
            videoSize = { getWidth(), getHeight() };
            sizeDirty = true;
        }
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
        g.fillAll (juce::Colour (0xff050404));
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (fd::image ("win_bg"), getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
        drawPlate (g, juce::Rectangle<float> (12.0f, 12.0f, (float) leftWidth - 24.0f, (float) getHeight() - 24.0f));

        g.setColour (fd::panelInk());
        fd::drawGrenze (g, "Record", juce::Rectangle<float> (24.0f, 22.0f, 300.0f, 34.0f), 30.0f);

        g.setColour (fd::panelInk().withAlpha (0.8f));
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.drawFittedText ("The mixed sound of the amp, as it leaves the Output level (the metronome click is not recorded).",
                          { 24, 56, leftWidth - 48, 34 }, juce::Justification::topLeft, 2);

        caption (g, "SOURCE", 24, 100);
        caption (g, "LEVEL", 24, 166);
        drawLadder (g, { 24.0f, 186.0f, (float) leftWidth - 48.0f, 20.0f });
        caption (g, "COUNT-IN", 24, 466);
        g.setColour (fd::panelInk());
        g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
        g.drawText ("4 clicks at this tempo, then it records", juce::Rectangle<int> (130, 458, leftWidth - 150, 32), juce::Justification::centredLeft, false);
        caption (g, "TEMPO", 24, 510);
        caption (g, "CLICK", 24, 556);
        fd::drawReadout (g, clickArea.toFloat(), juce::String (clickVol, 1), 14.0f);
        g.setColour (juce::Colour (0xff3d2e0e));
        g.setFont (fd::font (fd::Face::Medium, 11.5f));
        g.drawText ("Volume of the recording click. The Metronome page has its own.", juce::Rectangle<int> (24, 580, leftWidth - 48, 16), juce::Justification::centredLeft, false);

        // The tempo, shared with the metronome.
        fd::drawReadout (g, bpmArea.toFloat(), juce::String (juce::roundToInt (bpmSlider.getValue())) + " BPM", 15.0f);

        // The time and size, in a glass window.
        const auto glass = juce::Rectangle<float> (24.0f, 224.0f, (float) leftWidth - 48.0f, 148.0f);   // the time window
        fd::drawGlass (g, glass);
        const auto upper = glass.withTrimmedBottom (34.0f);
        const auto lower = glass.withTop (glass.getBottom() - 36.0f);

        if (state == State::Countdown)
        {
            const int left3 = juce::jmax (1, (int) std::ceil ((countdownEnd - (double) juce::Time::getMillisecondCounter()) / 1000.0));
            g.setColour (juce::Colours::white);
            g.setFont (fd::font (fd::Face::Display, 78.0f));
            g.drawText (juce::String (left3), upper, juce::Justification::centred, false);
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText ("Get ready...", lower, juce::Justification::centred, false);
        }
        else if (state == State::CountIn)
        {
            const int beat = processor.getMetronomeBeat();
            g.setColour (juce::Colours::white);
            g.setFont (fd::font (fd::Face::Display, 78.0f));
            g.drawText (beat > 0 ? juce::String (beat) : juce::String ("-"), upper, juce::Justification::centred, false);
            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText ("Count-in  \xc2\xb7  the take starts on the beat after the fourth click", lower, juce::Justification::centred, false);
        }
        else
        {
            const bool live = state == State::Recording;
            const double seconds = live ? processor.getRecordedSeconds() : lastSeconds;
            const int whole = (int) seconds;
            const auto time = whole >= 3600 ? juce::String::formatted ("%d:%02d:%02d", whole / 3600, (whole / 60) % 60, whole % 60)
                                            : juce::String::formatted ("%d:%02d", whole / 60, whole % 60);

            g.setColour (live ? juce::Colour (0xffff6a4a) : juce::Colours::white.withAlpha (0.92f));
            g.setFont (fd::font (fd::Face::Display, 64.0f));
            g.drawText (time, upper, juce::Justification::centred, false);

            g.setColour (fd::creamDim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            const double wavBytes = seconds * processor.getSampleRate() * 6.0;
            const double bytes = live ? (recorder != nullptr ? (double) recorder->getFile().getSize() + wavBytes : wavBytes)
                                      : (double) lastBytes;
            g.drawText (live ? juce::String (recorder != nullptr ? "Recording video  \xc2\xb7  " : "Recording  \xc2\xb7  ") + sizeText (bytes)
                             : (lastTake != juce::File() ? "Last take  \xc2\xb7  " + sizeText (bytes) : juce::String ("Ready")),
                        lower, juce::Justification::centred, false);
        }

        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.setColour (errorText ? fd::enamelRed() : juce::Colour (0xff3d2e0e));
        g.drawFittedText (statusText.isEmpty() ? "Recordings are kept in " + AmpProcessor::recordingFolder().getFullPathName() : statusText,
                          { 24, 684, leftWidth - 48, 46 }, juce::Justification::topLeft, 2);

        if (videoMode)
            paintCamera (g);
    }

private:
    enum class State { Idle, Countdown, CountIn, Recording, Processing };

    void drawPlate (juce::Graphics& g, juce::Rectangle<float> r)
    {
        fd::drawNineSlice (g, "gold_panel", r);
    }

    void paintCamera (juce::Graphics& g)
    {
        drawPlate (g, juce::Rectangle<float> ((float) leftWidth + 0.0f, 12.0f, (float) rw - 12.0f, (float) getHeight() - 24.0f));
        const int rx = leftWidth + 12;

        g.setColour (fd::panelInk());
        fd::drawGrenze (g, "Camera", juce::Rectangle<float> ((float) rx + 12.0f, 18.0f, 200.0f, 34.0f), 30.0f);

        paintCanvas (g);

        caption (g, "SYNC", rx + 12, 408 + dy);
        g.setColour (fd::panelInk());
        g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
        g.drawText ((syncMs > 0 ? "+" : "") + juce::String (juce::roundToInt (syncMs)) + " ms",
                    juce::Rectangle<int> (rx + rw - 48 - 62 + 12, 402 + dy, 62, 28), juce::Justification::centredRight, false);

        g.setColour (fd::panelInk().withAlpha (0.8f));
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        const auto note = rateNote();

        if (note.isNotEmpty())
        {
            g.setColour (fd::panelInk());
            g.drawText (note, juce::Rectangle<int> (rx + 12, 440 + dy, rw - 48, 18), juce::Justification::centredLeft, false);
            g.setColour (fd::panelInk().withAlpha (0.8f));
        }

        g.drawFittedText ("Drag a picture on the canvas to move it, or a corner to resize it. The picture and the sound share one clock: "
                          "if the picture runs late or early, clap once in front of a camera, check the take, and nudge Sync.",
                          { rx + 12, 462 + dy, rw - 48, 56 }, juce::Justification::topLeft, 4);

        if (controlsShown)
        {
            caption (g, "POSITION", rx + 12, 586 + dy);
            static const char* const names[] = { "PAN", "TILT", "ZOOM" };

            for (int a = 0; a < shred::CameraControls::numAxes; ++a)
            {
                if (! demo && ! controls.range ((shred::CameraControls::Axis) a).supported)
                    continue;

                const int y = 616 + dy + a * 32;
                caption (g, names[a], rx + 12, y + 6);
                const auto v = juce::roundToInt (moveSlider[a].getValue());
                const auto text = a == shred::CameraControls::zoom ? (moveSlider[a].getMinimum() == 100.0 ? juce::String (v / 100.0, 1) + "x" : juce::String (v))
                                                                   : juce::String (v) + juce::String::fromUTF8 ("\xc2\xb0");
                g.setColour (fd::panelInk());
                g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
                g.drawText (text, juce::Rectangle<int> (rx + rw - 48 - 62 + 12, y, 62, 28), juce::Justification::centredRight, false);
            }
        }

        g.setColour (juce::Colour (0xff3d2e0e));
        g.drawFittedText ("The video is saved as an MP4 (H.264 video, AAC sound) with the amp's sound as the soundtrack, "
                          "and a lossless 24-bit WAV of the same take is kept next to it.",
                          { rx + 12, 522 + dy, rw - 48, 52 }, juce::Justification::topLeft, 3);
    }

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
            g.setColour (on ? (hot ? juce::Colour (0xffe8321c) : juce::Colour (0xfff8ecc0)) : juce::Colour (0xff17100a));
            g.fillRoundedRectangle (cell, 2.0f);
        }
    }

    //==========================================================================
    void loadSettings()
    {
        juce::StringPairArray values;

        for (const auto& line : juce::StringArray::fromLines (settingsFile().loadFileAsString()))
            if (line.contains ("="))
                values.set (line.upToFirstOccurrenceOf ("=", false, false).trim(), line.fromFirstOccurrenceOf ("=", false, false).trim());

        videoMode = values["mode"] == "video";
        normalize = values["normalize"] != "0";
        clickVol = juce::jlimit (0.0, 10.0, values.containsKey ("clickvol") ? values["clickvol"].getDoubleValue() : 7.0);
        clickKeep = values["clickkeep"] == "1";
        cameraName = values["camera"];
        layoutText = values["cameras"];
        quality = values["quality"] == "fullhd" ? 2 : values["quality"] == "standard" ? 0 : 1;
        fps = values["fps"].getIntValue() >= 60 ? 60 : 30;
        syncMs = juce::jlimit (-200.0, 300.0, values["sync"].getDoubleValue());
        videoSize = { values["width"].getIntValue(), values["height"].getIntValue() };
    }

    void saveSettings()
    {
        if (demo)
            return;

        settingsFile().getParentDirectory().createDirectory();
        settingsFile().replaceWithText ("mode=" + juce::String (videoMode ? "video" : "audio") + "\nnormalize=" + juce::String (normalize ? 1 : 0) + "\nclickvol=" + juce::String (clickVol, 1) + "\nclickkeep=" + juce::String (clickKeep ? 1 : 0)
                                        + "\ncamera=" + cameraName + "\ncameras=" + layoutText + "\nquality=" + (quality == 2 ? "fullhd" : quality == 1 ? "hd" : "standard") + "\nfps=" + juce::String (fps)
                                        + "\nsync=" + juce::String (syncMs) + "\nwidth=" + juce::String (videoSize.x) + "\nheight=" + juce::String (videoSize.y) + "\n");
    }

    void fillCameraList()
    {
        cameraChoice.clear (juce::dontSendNotification);
        const auto names = cameraLabels();

        for (int i = 0; i < names.size(); ++i)
            cameraChoice.addItem (names[i], i + 1);

        if (names.isEmpty())
        {
            cameraChoice.setTextWhenNothingSelected ("No camera found");
            cameraChoice.setEnabled (false);
            return;
        }

        const int saved = names.indexOf (cameraName);
        cameraIndex = saved >= 0 ? saved : 0;
        cameraChoice.setSelectedId (cameraIndex + 1, juce::dontSendNotification);
        cameraName = names[cameraIndex];
    }

    // Two cameras can have the same name (a webcam often lists itself twice), so a later one gets a number.
    static juce::StringArray cameraLabels()
    {
        const auto raw = shred::CameraFeed::cameras();
        juce::StringArray labels;

        for (int i = 0; i < raw.size(); ++i)
        {
            int sameBefore = 0;

            for (int j = 0; j < i; ++j)
                if (raw[j] == raw[i])
                    ++sameBefore;

            labels.add (sameBefore == 0 ? raw[i] : raw[i] + " (" + juce::String (sameBefore + 1) + ")");
        }

        return labels;
    }

    void setVideoMode (bool video)
    {
        if (state != State::Idle)
        {
            audioChip.setToggleState (! videoMode, juce::dontSendNotification);
            videoChip.setToggleState (videoMode, juce::dontSendNotification);
            return;
        }

        videoMode = video;
        saveSettings();

        for (auto& src : sources)
            src->attempted = false;

        applyMode();
    }

    // Audio only stays compact. Video opens with a big picture (or the size it was last given), kept within the screen.
    juce::Point<int> wantedSize() const
    {
        if (! videoMode)
            return { leftWidth, panelHeight };

        auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                      ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea : juce::Rectangle<int> (0, 0, 1600, 900);
        const int maxW = juce::jmax (leftWidth + rightWidth, area.getWidth() - 40), maxH = juce::jmax (panelHeight, area.getHeight() - 80);
        juce::Point<int> size = videoSize.x >= leftWidth + rightWidth && videoSize.y >= panelHeight ? videoSize
                                                                                                     : juce::Point<int> (leftWidth + 820, panelHeight + 180);
        return { juce::jmin (size.x, maxW), juce::jmin (size.y, maxH) };
    }

    void applyMode()
    {
        for (auto* c : { (juce::Component*) &cameraChoice, (juce::Component*) &qualityChoice, (juce::Component*) &rateChoice, (juce::Component*) &syncSlider,
                         (juce::Component*) &addButton, (juce::Component*) &removeButton, (juce::Component*) &forwardButton,
                         (juce::Component*) &backButton })
            c->setVisible (videoMode);

        if (! videoMode)
            closeAllFeeds();

        updateMoveWidgets();

        const auto size = wantedSize();

        if (onWantsSize != nullptr)
            onWantsSize (size.x, size.y, videoMode);

        setSize (size.x, size.y);
        refreshButtons();
    }

    void cameraChanged()
    {
        if (state != State::Idle)
            return;

        closeAllFeeds();
        saveSettings();
        updateMoveWidgets();
    }

    //==========================================================================
    // The canvas: the cameras that are on it, in drawing order (the last is in front).
    struct Source
    {
        shred::Placement place;
        std::unique_ptr<shred::CameraFeed> feed = std::make_unique<shred::CameraFeed>();
        bool attempted = false;
        float aspect = 16.0f / 9.0f;
        juce::String message;
    };

    std::vector<shred::Placement> currentLayout() const
    {
        std::vector<shred::Placement> out;

        for (const auto& src : sources)
            out.push_back (src->place);

        return out;
    }

    void buildSources()
    {
        sources.clear();
        const auto labels = cameraLabels();

        if (labels.isEmpty())
            return;

        for (const auto& p : shred::layoutFromText (layoutText, labels))
        {
            sources.push_back (std::make_unique<Source>());
            sources.back()->place = p;
        }

        if (sources.empty())
        {
            sources.push_back (std::make_unique<Source>());
            sources.back()->place.camera = juce::jlimit (0, labels.size() - 1, cameraIndex);
        }

        selected = 0;
        showSelectedCamera();
    }

    void showSelectedCamera()
    {
        if (selected >= 0 && selected < (int) sources.size())
            cameraChoice.setSelectedId (sources[(size_t) selected]->place.camera + 1, juce::dontSendNotification);

        updateCanvasButtons();
        updateMoveWidgets();
    }

    void layoutChanged()
    {
        layoutText = shred::layoutToText (currentLayout(), cameraLabels());

        if (recorder != nullptr)
            recorder->setLayout (currentLayout());

        saveSettings();
        repaint();
    }

    void closeAllFeeds()
    {
        for (auto& src : sources)
        {
            src->feed->setCallback ({});
            src->feed->close();
            src->attempted = false;
        }

        updateMoveWidgets();
    }

    shred::CameraFeed* selectedFeed() const
    {
        return selected >= 0 && selected < (int) sources.size() ? sources[(size_t) selected]->feed.get() : nullptr;
    }

    // Changes which camera the selected picture shows; a camera is on the canvas once, so its old user gets this one's camera.
    void assignCamera (int sourceIndex, int camera)
    {
        if (state != State::Idle || sourceIndex < 0 || sourceIndex >= (int) sources.size() || camera < 0)
            return;

        auto& mine = *sources[(size_t) sourceIndex];

        if (mine.place.camera == camera)
            return;

        for (auto& other : sources)
            if (other.get() != &mine && other->place.camera == camera)
            {
                other->place.camera = mine.place.camera;
                other->feed->setCallback ({});
                other->feed->close();
                other->attempted = false;
            }

        mine.place.camera = camera;
        mine.feed->setCallback ({});
        mine.feed->close();
        mine.attempted = false;
        mine.message = {};
        layoutChanged();
        updateMoveWidgets();
    }

    void addCamera()
    {
        if (state != State::Idle)
            return;

        const int total = cameraLabels().size();

        for (int cam = 0; cam < total; ++cam)
        {
            bool used = false;

            for (auto& src : sources)
                used = used || src->place.camera == cam;

            if (! used)
            {
                sources.push_back (std::make_unique<Source>());
                sources.back()->place = sources.size() == 1 ? shred::Placement { cam, 0.0f, 0.0f, 1.0f, true } : shred::cornerPlacement (cam);
                selected = (int) sources.size() - 1;
                statusText = {};
                layoutChanged();
                showSelectedCamera();
                return;
            }
        }

        statusText = total == 0 ? "No camera found." : "Every camera is already on the canvas.";
        errorText = false;
        repaint();
    }

    void removeCamera()
    {
        if (state != State::Idle || sources.size() < 2 || selected < 0 || selected >= (int) sources.size())
            return;

        sources[(size_t) selected]->feed->setCallback ({});
        sources[(size_t) selected]->feed->close();
        sources.erase (sources.begin() + selected);
        selected = juce::jmin (selected, (int) sources.size() - 1);
        layoutChanged();
        showSelectedCamera();
    }

    void moveSelected (int direction)
    {
        const int other = selected + direction;

        if (selected < 0 || other < 0 || other >= (int) sources.size())
            return;

        std::swap (sources[(size_t) selected], sources[(size_t) other]);
        selected = other;
        layoutChanged();
        updateCanvasButtons();
    }

    void updateCanvasButtons()
    {
        const bool idle = state == State::Idle;
        addButton.setEnabled (idle && (int) sources.size() < cameraLabels().size());
        removeButton.setEnabled (idle && sources.size() > 1);
        forwardButton.setEnabled (selected >= 0 && selected + 1 < (int) sources.size());
        backButton.setEnabled (selected > 0);
    }

    float aspectOf (Source& src)
    {
        const auto picture = demo ? demoPicture : src.feed->newest();

        if (picture.isValid() && picture.getHeight() > 0)
            src.aspect = (float) picture.getWidth() / (float) picture.getHeight();

        return src.aspect;
    }

    juce::Rectangle<float> canvasRect() const { return previewArea.toFloat(); }

    juce::Rectangle<float> rectOf (Source& src) { return shred::placementRect (src.place, aspectOf (src), canvasRect()); }

    void paintCanvas (juce::Graphics& g)
    {
        const auto canvas = canvasRect();
        g.setColour (juce::Colour (0xff070605));
        g.fillRoundedRectangle (canvas, 8.0f);

        {
            juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (previewArea);
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            bool anyPicture = false;

            for (size_t i = 0; i < sources.size(); ++i)
            {
                auto& src = *sources[i];
                const auto picture = demo ? (i == 0 ? demoPicture : demoPicture2) : src.feed->newest();
                const auto r = rectOf (src);

                if (picture.isValid())
                {
                    g.drawImage (picture, r, juce::RectanglePlacement::stretchToFit);
                    anyPicture = true;
                }
                else
                {
                    g.setColour (juce::Colour (0xff12151a));
                    g.fillRect (r);
                    g.setColour (fd::creamDim());
                    g.setFont (fd::font (fd::Face::Medium, 12.5f));
                    g.drawFittedText (src.message.isNotEmpty() ? src.message : juce::String ("No picture yet"), r.reduced (8.0f).toNearestInt(), juce::Justification::centred, 3);
                }
            }

            if (sources.empty() && ! anyPicture)
            {
                g.setColour (fd::creamDim());
                g.setFont (fd::font (fd::Face::Medium, 14.0f));
                g.drawFittedText (cameraMessage.isNotEmpty() ? cameraMessage : juce::String ("No camera found. Plug one in and switch to Audio only and back."),
                                  previewArea.reduced (20), juce::Justification::centred, 3);
            }

            if (selected >= 0 && selected < (int) sources.size())
            {
                const auto r = rectOf (*sources[(size_t) selected]);
                g.setColour (fd::goldHi());
                g.drawRect (r, 2.0f);

                for (const auto& c : { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() })
                    g.fillRect (juce::Rectangle<float> (9.0f, 9.0f).withCentre (c));
            }
        }

        g.setColour (fd::gold().withAlpha (0.8f));
        g.drawRoundedRectangle (canvas.reduced (0.5f), 8.0f, 1.0f);
    }

    //==========================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = Drag::None;

        if (! videoMode || sources.empty() || ! previewArea.contains (e.getPosition()))
            return;

        const auto pos = e.position;

        // A corner of the selected picture starts a resize from the opposite corner.
        if (selected >= 0 && selected < (int) sources.size())
        {
            const auto r = rectOf (*sources[(size_t) selected]);
            const juce::Point<float> corners[] = { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() };

            for (int c = 0; c < 4; ++c)
                if (corners[c].getDistanceFrom (pos) <= 11.0f)
                {
                    drag = Drag::Resize;
                    dragCorner = c;
                    dragAnchor = corners[3 - c];   // the opposite corner
                    takeFreePlacement (*sources[(size_t) selected], r);
                    return;
                }
        }

        for (int i = (int) sources.size() - 1; i >= 0; --i)
        {
            const auto r = rectOf (*sources[(size_t) i]);

            if (r.contains (pos))
            {
                selected = i;
                cameraChoice.setSelectedId (sources[(size_t) i]->place.camera + 1, juce::dontSendNotification);
                updateCanvasButtons();
                updateMoveWidgets();
                drag = Drag::Move;
                dragGrab = pos - r.getTopLeft();
                takeFreePlacement (*sources[(size_t) i], r);
                repaint (previewArea);
                return;
            }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag == Drag::None || selected < 0 || selected >= (int) sources.size())
            return;

        auto& src = *sources[(size_t) selected];
        const auto canvas = canvasRect();
        const float aspect = aspectOf (src);
        const auto pos = e.position;

        if (drag == Drag::Move)
        {
            const auto topLeft = pos - dragGrab;
            src.place.x = (topLeft.x - canvas.getX()) / canvas.getWidth();
            src.place.y = (topLeft.y - canvas.getY()) / canvas.getHeight();
        }
        else
        {
            const float width = juce::jmax (24.0f, std::abs (pos.x - dragAnchor.x));
            const float height = width / aspect;
            // corner 0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right
            const float left = (dragCorner == 0 || dragCorner == 2) ? dragAnchor.x - width : dragAnchor.x;
            const float top = (dragCorner == 0 || dragCorner == 1) ? dragAnchor.y - height : dragAnchor.y;
            src.place.w = width / canvas.getWidth();
            src.place.x = (left - canvas.getX()) / canvas.getWidth();
            src.place.y = (top - canvas.getY()) / canvas.getHeight();
        }

        shred::keepOnCanvas (src.place, aspect, canvas);
        layoutChangedLive();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (drag != Drag::None)
        {
            drag = Drag::None;
            layoutChanged();
        }
    }

    // While dragging, the recorder follows at once; the settings are written once, on release.
    void layoutChangedLive()
    {
        if (recorder != nullptr)
            recorder->setLayout (currentLayout());

        repaint (previewArea);
    }

    // The first camera starts "fitted"; touching it turns the fitted rectangle into a real, free one.
    void takeFreePlacement (Source& src, juce::Rectangle<float> r)
    {
        if (! src.place.fit)
            return;

        const auto canvas = canvasRect();
        src.place.fit = false;
        src.place.x = (r.getX() - canvas.getX()) / canvas.getWidth();
        src.place.y = (r.getY() - canvas.getY()) / canvas.getHeight();
        src.place.w = r.getWidth() / canvas.getWidth();
    }

    // The sliders follow the camera that is open: its own ranges, its own position. None when it has no such controls.
    void updateMoveWidgets()
    {
        const bool open = videoMode && (demo || (selectedFeed() != nullptr && selectedFeed()->isOpen()));
        openedIndex = selected >= 0 && selected < (int) sources.size() ? sources[(size_t) selected]->place.camera : 0;

        if (! open && controlsFor >= 0)
        {
            controls.close();
            controlsFor = -1;
        }

        if (open && ! demo && controlsFor != openedIndex)
        {
            controls.open (openedIndex);
            controlsFor = openedIndex;
        }

        if (open && demo && controlsFor != 0)
        {
            controlsFor = 0;
        }

        controlsShown = open && (demo || controls.any());
        settingMoveSliders = true;

        for (int a = 0; a < shred::CameraControls::numAxes; ++a)
        {
            const auto axis = (shred::CameraControls::Axis) a;
            const auto& r = controls.range (axis);
            const bool on = controlsShown && (r.supported || demo);

            if (r.supported)
            {
                moveSlider[a].setRange ((double) r.minimum, (double) r.maximum, (double) r.step);
                moveSlider[a].setDoubleClickReturnValue (true, (double) r.standard);
                moveSlider[a].setValue ((double) controls.read (axis), juce::dontSendNotification);
            }
            else if (demo)
            {
                moveSlider[a].setRange (a == 2 ? 100.0 : -90.0, a == 2 ? 400.0 : 90.0, 1.0);
                moveSlider[a].setValue (a == 2 ? 100.0 : 0.0, juce::dontSendNotification);
            }

            moveSlider[a].setVisible (on);
        }

        settingMoveSliders = false;
        centreButton.setVisible (controlsShown);
        repaint();
    }

    void centreCamera()
    {
        settingMoveSliders = true;

        for (int a = 0; a < shred::CameraControls::numAxes; ++a)
        {
            const auto axis = (shred::CameraControls::Axis) a;
            const auto& r = controls.range (axis);

            if (r.supported && controls.set (axis, r.standard))
                moveSlider[a].setValue ((double) r.standard, juce::dontSendNotification);
        }

        settingMoveSliders = false;
        repaint (moveArea);
    }

    void tap()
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
        bpmSlider.setValue (juce::jlimit (30.0, 300.0, 60000.0 / interval));
    }

    void refreshButtons()
    {
        recordButton.setButtonText (state == State::Recording ? "Stop" : (state == State::Countdown || state == State::CountIn) ? "Cancel" : "Record");
        recordButton.setEnabled (state != State::Processing);
        recordButton.setToggleState (state == State::Recording, juce::dontSendNotification);

        const bool idle = state == State::Idle;

        for (auto* c : { (juce::Component*) &audioChip, (juce::Component*) &videoChip,
                         (juce::Component*) &cameraChoice, (juce::Component*) &qualityChoice, (juce::Component*) &rateChoice, (juce::Component*) &normalizeChip })
            c->setEnabled (idle && (c != &cameraChoice || shred::CameraFeed::cameras().size() > 0));

        updateCanvasButtons();
        const bool haveTake = lastTake != juce::File() && lastTake.existsAsFile();
        showButton.setVisible (haveTake && idle);
        playButton.setVisible (haveTake && idle);
        repaint();
    }

    void recordPressed()
    {
        if (state == State::Processing)
        {
            return;
        }
        else if (state == State::Recording)
        {
            finishRecording();
        }
        else if (state == State::Countdown)
        {
            state = State::Idle;
        }
        else if (state == State::CountIn)
        {
            cancelCountIn();
        }
        else
        {
            statusText = {};
            errorText = false;

            if (videoMode && ! demo && videoNotReady().isNotEmpty())
            {
                statusText = videoNotReady();
                errorText = true;
            }
            else
            {
                beginRecording (true);   // always the four clicks, so you can come in on the beat
            }
        }

        refreshButtons();
    }

    // The pictures a second the file is made at: what was asked, but never more than the slowest camera on the canvas really sends.
    int recordingRate() const
    {
        int rate = fps;

        for (const auto& src : sources)
            if (src->feed->isOpen())
                rate = juce::jmin (rate, src->feed->fpsInUse());

        return juce::jmax (30, rate);
    }

    // Under the canvas: the size and rate the take will really be recorded at, and which camera holds it back.
    juce::String rateNote() const
    {
        if (demo)
            return {};

        const auto labels = cameraLabels();
        const int w = quality == 2 ? 1920 : quality == 1 ? 1280 : 960, h = quality == 2 ? 1080 : quality == 1 ? 720 : 540;
        bool anyOpen = false;

        for (const auto& src : sources)
            if (src->feed->isOpen())
                anyOpen = true;

        if (! anyOpen)
            return {};

        const auto nameOf = [&] (const Source& src)
        {
            return juce::isPositiveAndBelow (src.place.camera, labels.size()) ? labels[src.place.camera] : juce::String ("A camera");
        };

        const auto head = "Recording " + juce::String (w) + " x " + juce::String (h) + " at " + juce::String (recordingRate()) + " fps";

        for (const auto& src : sources)
            if (src->feed->isOpen() && fps > 30 && src->feed->fpsInUse() < fps)
                return head + ". " + nameOf (*src) + " can't do " + juce::String (fps) + " fps here.";

        for (const auto& src : sources)
        {
            if (! src->feed->isOpen())
                continue;

            const auto picture = src->feed->newest();

            if (picture.isValid() && quality > 0 && picture.getHeight() < (quality == 2 ? 1000 : 700))
                return head + ". " + nameOf (*src) + " is only sending " + juce::String (picture.getWidth()) + " x " + juce::String (picture.getHeight()) + ".";
        }

        return head + ".";
    }

    // Empty when every camera on the canvas is sending pictures; otherwise what is wrong.
    juce::String videoNotReady()
    {
        if (sources.empty())
            return "No camera found.";

        const auto labels = cameraLabels();

        for (auto& src : sources)
        {
            const auto name = juce::isPositiveAndBelow (src->place.camera, labels.size()) ? labels[src->place.camera] : juce::String ("A camera");

            if (! src->feed->isOpen())
                return name + " isn't ready. " + src->message;

            if (src->feed->framesSeen() == 0)
                return "Waiting for the first picture from " + name + "...";
        }

        return {};
    }

    void beginRecording (bool countIn)
    {
        statusText = {};
        errorText = false;
        const bool wantVideo = videoMode && ! sources.empty() && videoNotReady().isEmpty();
        const auto wav = processor.startRecording (countIn ? 4 : 0, wantVideo);

        if (wav == juce::File())
        {
            statusText = "Couldn't start recording. Is there room to write in " + AmpProcessor::recordingFolder().getFullPathName() + "?";
            errorText = true;
            state = State::Idle;
            return;
        }

        if (wantVideo)
        {
            const auto mp4 = wav.withFileExtension ("mp4");
            auto rec = std::make_shared<shred::VideoRecorder> (processor);
            rec->setPictureDelay (0.1 + syncMs / 1000.0);
            rec->setFrameRate (recordingRate());
            std::vector<std::pair<int, juce::Image>> seeds;

            for (auto& src : sources)
                seeds.push_back ({ src->place.camera, src->feed->newest() });

            const auto error = mp4.existsAsFile() ? juce::String ("A file with that name exists.")
                                                  : rec->start (mp4, quality == 2 ? 1920 : quality == 1 ? 1280 : 960, quality == 2 ? 1080 : quality == 1 ? 720 : 540, currentLayout(), seeds);

            if (error.isEmpty())
            {
                recorder = rec;

                for (auto& src : sources)
                {
                    const int camera = src->place.camera;
                    src->feed->setCallback ([rec, camera] (const juce::Image& image) { rec->pushFrame (camera, image, rec->tapSeconds()); });
                }
            }
            else
            {
                statusText = "The video couldn't start (" + error + ") so only the sound is being recorded.";
                errorText = true;
            }
        }

        state = countIn ? State::CountIn : State::Recording;
    }

    void cancelCountIn()
    {
        processor.cancelCountIn();
        endVideo (true);
        state = State::Idle;
        statusText = "Cancelled.";
        errorText = false;
    }

    // Closes the video file (deleting it if `discard`). Returns an error text, or empty.
    juce::String endVideo (bool discard)
    {
        if (recorder == nullptr)
            return {};

        for (auto& src : sources)
            src->feed->setCallback ({});

        const auto file = recorder->getFile();
        auto error = recorder->stop();

        if (recorder->hasFailed() && error.isEmpty())
            error = "Some of the video couldn't be written.";

        recorder.reset();

        if (discard)
            file.deleteFile();

        return error;
    }

    void finishRecording()
    {
        lastSeconds = processor.getRecordedSeconds();
        const bool hadVideo = recorder != nullptr;
        const auto mp4 = hadVideo ? recorder->getFile() : juce::File();
        statusText = hadVideo ? "Saving the video..." : juce::String();
        processor.stopRecording();
        const auto error = endVideo (false);
        const auto wav = processor.getLastRecording();
        state = State::Idle;
        errorText = error.isNotEmpty();

        if (hadVideo && error.isEmpty() && mp4.existsAsFile())
        {
            lastTake = mp4;
            statusText = "Saved: " + mp4.getFileName() + "  (and the WAV and clean guitar)";
        }
        else
        {
            lastTake = wav;
            statusText = error.isNotEmpty() ? "The video wasn't saved properly: " + error + " The WAV is saved: " + wav.getFileName()
                                            : "Saved: " + wav.getFileName();
        }

        lastBytes = lastTake.getSize();

        if (normalize && wav.existsAsFile() && lastSeconds > 0.5)
            startNormalizing (wav, hadVideo && error.isEmpty() ? mp4 : juce::File());
    }

    void startNormalizing (const juce::File& wav, const juce::File& mp4)
    {
        state = State::Processing;
        statusText = "Turning the take up to a good level...";
        errorText = false;
        std::weak_ptr<int> alive = life;

        juce::Thread::launch ([this, alive, wav, mp4]
        {
            double gain = 0.0;
            const auto message = normalizeTake (wav, mp4, gain);

            juce::MessageManager::callAsync ([this, alive, wav, mp4, gain, message]
            {
                if (alive.lock() == nullptr)
                    return;   // the window has gone; the files are finished either way

                const auto keep = mp4.existsAsFile() ? mp4 : wav;
                lastBytes = keep.getSize();
                state = State::Idle;
                errorText = message.containsIgnoreCase ("couldn't");
                statusText = "Saved: " + keep.getFileName() + (mp4.existsAsFile() ? "  (and the WAV and clean guitar)" : "")
                             + (gain > 0.0 ? "  \xc2\xb7  turned up " + juce::String (gain, 1) + " dB" : juce::String())
                             + (message.isNotEmpty() ? "\n" + message : juce::String());
                refreshButtons();
            });
        });
    }

    void timerCallback() override
    {
        if (sizeDirty && ! juce::Desktop::getInstance().getMainMouseSource().isDragging())
        {
            sizeDirty = false;
            saveSettings();
        }

        shown = juce::jmax (level, shown - 0.034f);

        if (state == State::Countdown && (double) juce::Time::getMillisecondCounter() >= countdownEnd)
        {
            beginRecording (false);
            refreshButtons();
        }
        else if (state == State::CountIn)
        {
            if (processor.isRecording())
            {
                state = State::Recording;
                refreshButtons();
            }
            else if (! processor.isCountingIn())
            {
                endVideo (true);
                state = State::Idle;
                refreshButtons();
            }
        }
        else if (state == State::Recording && ! processor.isRecording())
        {
            finishRecording();   // stopped from outside (a new sample rate, for instance)
            refreshButtons();
        }

        serviceCamera();
        repaint();
    }

    // The camera is opened when the window is showing in video mode, and closed when it is hidden or the mode is audio.
    void serviceCamera()
    {
        if (demo)
            return;

        const bool shouldBeOn = videoMode && getTopLevelComponent()->isVisible();

        if (! shouldBeOn)
        {
            if (state != State::Recording && state != State::CountIn)
            {
                bool anyOpen = false;

                for (auto& src : sources)
                    anyOpen = anyOpen || src->feed->isOpen();

                if (anyOpen)
                    closeAllFeeds();
            }

            return;
        }

        if (sources.empty())
        {
            cameraMessage = shred::CameraFeed::cameras().isEmpty() ? "No camera found. Plug one in and switch to Audio only and back." : juce::String();
            return;
        }

        for (auto& src : sources)
            if (src->feed->isOpen() && src->feed->hasFailed() && state == State::Idle)
            {
                src->feed->close();
                src->message = "The camera stopped sending pictures.";
                src->attempted = true;
                updateMoveWidgets();
            }

        if (state == State::Idle)
        {
            // One camera is opened at a time; each opening is a short wait, so its message is painted first.
            for (auto& src : sources)
            {
                if (src->feed->isOpen() || src->attempted)
                    continue;

                if (openingTicks == 0)
                {
                    src->message = "Opening the camera...";
                    openingTicks = 2;
                    repaint (previewArea);
                    return;
                }

                if (--openingTicks > 0)
                    return;

                src->attempted = true;
                const auto names = shred::CameraFeed::cameras();

                if (names.isEmpty())
                    src->message = "No camera found.";
                else
                    src->message = src->feed->open (juce::jlimit (0, names.size() - 1, src->place.camera), quality, fps);

                if (src->feed->isOpen())
                {
                    src->message = "Waiting for the camera's first picture...";
                    updateMoveWidgets();
                }

                break;
            }
        }

        // The note under the canvas names the size and rate really in use; keep it current as cameras open and start sending.
        if (state == State::Idle && ++noteTicks >= 15)
        {
            noteTicks = 0;
            repaint (juce::Rectangle<int> (leftWidth + 24, 438 + dy, rw - 48, 22));
        }

        // The selected camera can move by itself (tracking), so keep the sliders honest about where it is, about once a second.
        if (selectedFeed() != nullptr && selectedFeed()->isOpen() && controlsShown && ++moveTicks >= 30)
        {
            moveTicks = 0;
            settingMoveSliders = true;

            for (int a = 0; a < shred::CameraControls::numAxes; ++a)
                if (controls.range ((shred::CameraControls::Axis) a).supported && ! moveSlider[a].isMouseButtonDown())
                    moveSlider[a].setValue ((double) controls.read ((shred::CameraControls::Axis) a), juce::dontSendNotification);

            settingMoveSliders = false;
        }
    }

    AmpProcessor& processor;
    juce::TextButton recordButton { "Record" }, audioChip { "Audio only" }, videoChip { "Video + audio" },
                     tempoDown { "-" }, tempoUp { "+" }, tapButton { "Tap" }, folderButton { "Open folder" },
                     showButton { "Show take" }, playButton { "Play take" };
    juce::ComboBox cameraChoice, qualityChoice, rateChoice;
    int fps = 30;
    juce::Slider bpmSlider, syncSlider, moveSlider[3];
    juce::TextButton centreButton { "Centre" };
    shred::CameraControls controls;
    juce::Rectangle<int> moveArea;
    bool controlsShown = false, settingMoveSliders = false;
    int controlsFor = -1, openedIndex = 0, moveTicks = 0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> bpmAttachment;
    juce::Rectangle<int> bpmArea, previewArea, syncArea;

    std::shared_ptr<int> life = std::make_shared<int> (0);
    juce::TextButton normalizeChip { "Normalize the take" };
    juce::TextButton clickChip { "Keep clicking while recording" };
    juce::Slider clickSlider;
    juce::Rectangle<int> clickArea;
    double clickVol = 7.0;
    bool clickKeep = false;
    bool normalize = true;
    std::vector<std::unique_ptr<Source>> sources;
    int selected = 0;
    enum class Drag { None, Move, Resize };
    Drag drag = Drag::None;
    int dragCorner = 0;
    juce::Point<float> dragGrab, dragAnchor;
    juce::String layoutText;
    juce::Image demoPicture2;
    juce::TextButton addButton { "Add camera" }, removeButton { "Remove" }, forwardButton { "Forward" }, backButton { "Back" };
    std::shared_ptr<shred::VideoRecorder> recorder;
    State state = State::Idle;
    int cameraIndex = 0;
    bool videoMode = false, demo = false, errorText = false;
    int rw = rightWidth, dy = 0;   // the right plate's width and how far the picture has pushed the controls below it down
    juce::Point<int> videoSize;   // the window size last used in video mode, kept in record.txt
    bool sizeDirty = false;
    int noteTicks = 0;
    int quality = 1;   // 0 standard (480p), 1 HD (720p), 2 Full HD (1080p)
    int openingTicks = 0;
    double countdownEnd = 0.0, lastSeconds = 0.0, syncMs = 0.0;
    juce::int64 lastBytes = 0;
    float level = 0.0f, shown = 0.0f;
    juce::File lastTake;
    juce::String statusText, cameraName, cameraMessage;
    juce::Image demoPicture;
    std::vector<double> taps;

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
    panel->onWantsSize = [this] (int w, int h, bool video)
    {
        // Audio only is a fixed size; with video the window can be dragged bigger and the picture grows with it.
        setResizable (video, false);
        setContentComponentSize (w, h);

        // The limits are for the whole window, title bar and frame included.
        if (video)
            setResizeLimits (leftWidth + rightWidth + (getWidth() - w), panelHeight + (getHeight() - h), 6000, 6000);
    };
}

RecordWindow::~RecordWindow()
{
    panel->onWantsSize = nullptr;
    panel->setLookAndFeel (nullptr);
}

void RecordWindow::bringUp (juce::Component* nearTo)
{
    if (! placed)
    {
        placed = true;

        if (nearTo != nullptr)
            centreAroundComponent (nearTo, getWidth(), getHeight());
        else
            centreWithSize (getWidth(), getHeight());
    }

    setVisible (true);
    toFront (true);
}

juce::Image RecordWindow::snapshot (bool video, int startChoice, int width, int height)
{
    panel->showDemo (video, startChoice);

    if (width > 0 && height > 0)
        panel->setSize (width, height);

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

    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RecordWindow> (this)]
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
