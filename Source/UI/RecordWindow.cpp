#include "RecordWindow.h"

#include "../Normalize.h"
#include "../Video/CameraFeed.h"
#include "../Video/CameraControls.h"
#include "../Video/VideoRecorder.h"

namespace ui
{
namespace
{
constexpr int leftWidth = 440, rightWidth = 500, panelHeight = 704;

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
    g.setColour (fd::dim());
    g.setFont (fd::font (fd::Face::Bold, 11.5f, 0.04f));
    g.drawText (text, juce::Rectangle<int> (x, y, 120, 16), juce::Justification::centredLeft, false);
}
}

//==============================================================================
class RecordPanel : public juce::Component,
                    private juce::Timer
{
public:
    std::function<void (int, int)> onWantsSize;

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

        startChoice.addItem ("Straight away", 1);
        startChoice.addItem ("3-second countdown", 2);
        startChoice.addItem ("4-beat count-in (clicks)", 3);
        startChoice.setSelectedId (startId, juce::dontSendNotification);
        startChoice.onChange = [this] { startId = startChoice.getSelectedId(); saveSettings(); repaint(); };
        startChoice.setTooltip ("What happens when you press Record. The count-in clicks are not recorded.");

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

        cameraChoice.onChange = [this] { cameraIndex = juce::jmax (0, cameraChoice.getSelectedId() - 1); cameraName = cameraChoice.getText(); cameraChanged(); };
        qualityChoice.addItem ("HD (up to 720p)", 1);
        qualityChoice.addItem ("Standard (up to 480p)", 2);
        qualityChoice.setSelectedId (hd ? 1 : 2, juce::dontSendNotification);
        qualityChoice.onChange = [this] { hd = qualityChoice.getSelectedId() == 1; cameraChanged(); };
        qualityChoice.setTooltip ("The picture size asked of the camera. Standard makes smaller files.");

        syncSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        syncSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        syncSlider.setRange (-200.0, 300.0, 5.0);
        syncSlider.setDoubleClickReturnValue (true, 0.0);
        syncSlider.setValue (syncMs, juce::dontSendNotification);
        syncSlider.setColour (juce::Slider::thumbColourId, fd::ember());
        syncSlider.setColour (juce::Slider::trackColourId, fd::ember().withAlpha (0.55f));
        syncSlider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff1f2227));
        syncSlider.onValueChange = [this] { syncMs = syncSlider.getValue(); saveSettings(); repaint (syncArea); };
        syncSlider.setTooltip ("Nudge the picture later (+) or earlier (-) against the sound. Double-click for 0.");

        // Pan, tilt and zoom, shown only for the axes the open camera says it has.
        static const char* const axisTips[] = { "Turn the camera left or right", "Tilt the camera up or down", "Zoom in or out" };

        for (int a = 0; a < shred::CameraControls::numAxes; ++a)
        {
            auto& sl = moveSlider[a];
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            sl.setColour (juce::Slider::thumbColourId, fd::ember());
            sl.setColour (juce::Slider::trackColourId, fd::ember().withAlpha (0.55f));
            sl.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff1f2227));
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
                         (juce::Component*) &startChoice, (juce::Component*) &tempoDown, (juce::Component*) &tempoUp,
                         (juce::Component*) &tapButton, (juce::Component*) &folderButton, (juce::Component*) &showButton,
                         (juce::Component*) &playButton, (juce::Component*) &cameraChoice, (juce::Component*) &qualityChoice,
                         (juce::Component*) &syncSlider, (juce::Component*) &bpmSlider, (juce::Component*) &normalizeChip })
            addAndMakeVisible (c);

        bpmSlider.setVisible (false);
        showButton.setVisible (false);
        playButton.setVisible (false);

        fillCameraList();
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

        feed.setCallback ({});
        feed.close();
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
        startId = start > 0 ? start : startId;
        startChoice.setSelectedId (startId, juce::dontSendNotification);
        audioChip.setToggleState (! video, juce::dontSendNotification);
        videoChip.setToggleState (video, juce::dontSendNotification);
        cameraChoice.clear (juce::dontSendNotification);
        cameraChoice.addItem ("Integrated Webcam", 1);
        cameraChoice.setSelectedId (1, juce::dontSendNotification);

        juce::Image picture (juce::Image::RGB, 1280, 720, true);
        juce::Graphics g (picture);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c3340), 0.0f, 0.0f, juce::Colour (0xff12151b), 0.0f, 720.0f, false));
        g.fillAll();
        g.setColour (juce::Colour (0xff3a4252));
        g.fillEllipse (500.0f, 150.0f, 280.0f, 280.0f);
        g.fillRoundedRectangle (360.0f, 450.0f, 560.0f, 400.0f, 120.0f);
        demoPicture = picture;
        applyMode();
        updateMoveWidgets();
        stopTimer();
    }

    void resized() override
    {
        recordButton.setBounds (24, 388, leftWidth - 48, 56);
        audioChip.setBounds (24, 118, 140, 34);
        videoChip.setBounds (172, 118, 170, 34);
        startChoice.setBounds (100, 458, leftWidth - 124, 32);
        tempoDown.setBounds (100, 502, 40, 34);
        tempoUp.setBounds (264, 502, 40, 34);
        tapButton.setBounds (316, 502, 100, 34);
        bpmArea = { 144, 502, 116, 34 };
        normalizeChip.setBounds (24, 548, 200, 30);
        folderButton.setBounds (24, 650, 128, 32);
        showButton.setBounds (162, 650, 128, 32);
        playButton.setBounds (300, 650, 116, 32);

        const int rx = leftWidth + 12;
        cameraChoice.setBounds (rx + 12, 52, 286, 32);
        qualityChoice.setBounds (rx + 306, 52, rightWidth - 36 - 306, 32);
        previewArea = { rx + 12, 96, rightWidth - 48, 254 };
        syncSlider.setBounds (rx + 80, 362, rightWidth - 48 - 68 - 70, 28);
        syncArea = { rx + 12, 356, rightWidth - 48, 40 };

        for (int a = 0; a < shred::CameraControls::numAxes; ++a)
            moveSlider[a].setBounds (rx + 80, 576 + a * 32, rightWidth - 48 - 68 - 70, 28);

        centreButton.setBounds (rx + rightWidth - 36 - 90, 540, 90, 26);
        moveArea = { rx + 12, 536, rightWidth - 48, 130 };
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
        drawPlate (g, juce::Rectangle<float> (12.0f, 12.0f, (float) leftWidth - 24.0f, (float) getHeight() - 24.0f));

        g.setColour (fd::ink());
        g.setFont (fd::font (fd::Face::Display, 22.0f, 0.02f));
        g.drawText ("Record", juce::Rectangle<float> (24.0f, 24.0f, 300.0f, 30.0f), juce::Justification::centredLeft, false);

        g.setColour (fd::dim());
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.drawFittedText ("The mixed sound of the amp, as it leaves the Output level (the metronome click is not recorded).",
                          { 24, 56, leftWidth - 48, 34 }, juce::Justification::topLeft, 2);

        caption (g, "SOURCE", 24, 100);
        caption (g, "LEVEL", 24, 166);
        drawLadder (g, { 24.0f, 186.0f, (float) leftWidth - 48.0f, 20.0f });
        caption (g, "START", 24, 466);
        caption (g, "TEMPO", 24, 510);

        // The tempo, shared with the metronome.
        fd::drawReadout (g, bpmArea.toFloat(), juce::String (juce::roundToInt (bpmSlider.getValue())) + " BPM", 15.0f);

        // The time and size, in a glass window.
        const auto glass = juce::Rectangle<float> (24.0f, 224.0f, (float) leftWidth - 48.0f, 148.0f);
        fd::drawNineSlice (g, "preset_bar_bg", glass);
        const auto upper = glass.withTrimmedBottom (34.0f);
        const auto lower = glass.withTop (glass.getBottom() - 36.0f);

        if (state == State::Countdown)
        {
            const int left3 = juce::jmax (1, (int) std::ceil ((countdownEnd - (double) juce::Time::getMillisecondCounter()) / 1000.0));
            g.setColour (fd::emberHot());
            g.setFont (fd::font (fd::Face::Display, 78.0f));
            g.drawText (juce::String (left3), upper, juce::Justification::centred, false);
            g.setColour (fd::dim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            g.drawText ("Get ready...", lower, juce::Justification::centred, false);
        }
        else if (state == State::CountIn)
        {
            const int beat = processor.getMetronomeBeat();
            g.setColour (fd::emberHot());
            g.setFont (fd::font (fd::Face::Display, 78.0f));
            g.drawText (beat > 0 ? juce::String (beat) : juce::String ("-"), upper, juce::Justification::centred, false);
            g.setColour (fd::dim());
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

            g.setColour (live ? fd::emberHot() : fd::ink().withAlpha (0.55f));
            g.setFont (fd::font (fd::Face::Display, 64.0f));
            g.drawText (time, upper, juce::Justification::centred, false);

            g.setColour (fd::dim());
            g.setFont (fd::font (fd::Face::Medium, 13.0f));
            const double wavBytes = seconds * processor.getSampleRate() * 6.0;
            const double bytes = live ? (recorder != nullptr ? (double) recorder->getFile().getSize() + wavBytes : wavBytes)
                                      : (double) lastBytes;
            g.drawText (live ? juce::String (recorder != nullptr ? "Recording video  \xc2\xb7  " : "Recording  \xc2\xb7  ") + sizeText (bytes)
                             : (lastTake != juce::File() ? "Last take  \xc2\xb7  " + sizeText (bytes) : juce::String ("Ready")),
                        lower, juce::Justification::centred, false);
        }

        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.setColour (errorText ? juce::Colour (0xffff7a6b) : fd::label());
        g.drawFittedText (statusText.isEmpty() ? "Recordings are kept in " + AmpProcessor::recordingFolder().getFullPathName() : statusText,
                          { 24, 592, leftWidth - 48, 46 }, juce::Justification::topLeft, 2);

        if (videoMode)
            paintCamera (g);
    }

private:
    enum class State { Idle, Countdown, CountIn, Recording, Processing };

    void drawPlate (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff15171b));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
    }

    void paintCamera (juce::Graphics& g)
    {
        drawPlate (g, juce::Rectangle<float> ((float) leftWidth + 0.0f, 12.0f, (float) rightWidth - 12.0f, (float) getHeight() - 24.0f));
        const int rx = leftWidth + 12;

        g.setColour (fd::ink());
        g.setFont (fd::font (fd::Face::Display, 22.0f, 0.02f));
        g.drawText ("Camera", juce::Rectangle<float> ((float) rx + 12.0f, 20.0f, 200.0f, 30.0f), juce::Justification::centredLeft, false);

        const auto preview = previewArea.toFloat();
        g.setColour (juce::Colour (0xff07080a));
        g.fillRoundedRectangle (preview, 8.0f);

        const auto picture = demo ? demoPicture : feed.newest();

        if (picture.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            g.drawImage (picture, preview.reduced (2.0f), juce::RectanglePlacement::centred);
        }
        else
        {
            g.setColour (fd::dim());
            g.setFont (fd::font (fd::Face::Medium, 14.0f));
            g.drawFittedText (cameraMessage.isNotEmpty() ? cameraMessage : juce::String ("No picture yet"), previewArea.reduced (20), juce::Justification::centred, 3);
        }

        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (preview.reduced (0.5f), 8.0f, 1.0f);

        caption (g, "SYNC", rx + 12, 368);
        g.setColour (fd::emberText());
        g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
        g.drawText ((syncMs > 0 ? "+" : "") + juce::String (juce::roundToInt (syncMs)) + " ms",
                    juce::Rectangle<int> (rx + rightWidth - 48 - 62 + 12, 362, 62, 28), juce::Justification::centredRight, false);

        g.setColour (fd::dim());
        g.setFont (fd::font (fd::Face::Medium, 12.5f));
        g.drawFittedText ("The picture and the sound are tied to one clock. If the picture still runs late or early, clap once in front of "
                          "the camera, check the take, and nudge this to match. The camera is on only while this window is open.",
                          { rx + 12, 404, rightWidth - 48, 56 }, juce::Justification::topLeft, 4);

        if (controlsShown)
        {
            caption (g, "POSITION", rx + 12, 546);
            static const char* const names[] = { "PAN", "TILT", "ZOOM" };

            for (int a = 0; a < shred::CameraControls::numAxes; ++a)
            {
                if (! demo && ! controls.range ((shred::CameraControls::Axis) a).supported)
                    continue;

                const int y = 576 + a * 32;
                caption (g, names[a], rx + 12, y + 6);
                const auto v = juce::roundToInt (moveSlider[a].getValue());
                const auto text = a == shred::CameraControls::zoom ? (moveSlider[a].getMinimum() == 100.0 ? juce::String (v / 100.0, 1) + "x" : juce::String (v))
                                                                   : juce::String (v) + juce::String::fromUTF8 ("\xc2\xb0");
                g.setColour (fd::emberText());
                g.setFont (fd::font (fd::Face::SemiBold, 13.0f));
                g.drawText (text, juce::Rectangle<int> (rx + rightWidth - 48 - 62 + 12, y, 62, 28), juce::Justification::centredRight, false);
            }
        }

        g.setColour (fd::label());
        g.drawFittedText ("The video is saved as an MP4 (H.264 video, AAC sound) with the amp's sound as the soundtrack, "
                          "and a lossless 24-bit WAV of the same take is kept next to it.",
                          { rx + 12, 478, rightWidth - 48, 56 }, juce::Justification::topLeft, 4);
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
            g.setColour (on ? (hot ? fd::emberHot() : fd::ember()) : juce::Colour (0xff1a1c20));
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
        startId = juce::jlimit (1, 3, values.containsKey ("start") ? values["start"].getIntValue() : 2);
        normalize = values["normalize"] != "0";
        cameraName = values["camera"];
        hd = values["quality"] != "standard";
        syncMs = juce::jlimit (-200.0, 300.0, values["sync"].getDoubleValue());
    }

    void saveSettings()
    {
        settingsFile().getParentDirectory().createDirectory();
        settingsFile().replaceWithText ("mode=" + juce::String (videoMode ? "video" : "audio") + "\nnormalize=" + juce::String (normalize ? 1 : 0) + "\nstart=" + juce::String (startId)
                                        + "\ncamera=" + cameraName + "\nquality=" + (hd ? "hd" : "standard")
                                        + "\nsync=" + juce::String (syncMs) + "\n");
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
        cameraAttempted = false;
        applyMode();
    }

    void applyMode()
    {
        for (auto* c : { (juce::Component*) &cameraChoice, (juce::Component*) &qualityChoice, (juce::Component*) &syncSlider })
            c->setVisible (videoMode);

        if (! videoMode)
        {
            feed.setCallback ({});
            feed.close();
            cameraMessage = {};
        }

        updateMoveWidgets();

        if (onWantsSize != nullptr)
            onWantsSize (videoMode ? leftWidth + rightWidth : leftWidth, panelHeight);

        setSize (videoMode ? leftWidth + rightWidth : leftWidth, panelHeight);
        refreshButtons();
    }

    void cameraChanged()
    {
        if (state != State::Idle)
            return;

        feed.close();
        cameraAttempted = false;
        saveSettings();
        updateMoveWidgets();
    }

    // The sliders follow the camera that is open: its own ranges, its own position. None when it has no such controls.
    void updateMoveWidgets()
    {
        const bool open = videoMode && (feed.isOpen() || demo);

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

        for (auto* c : { (juce::Component*) &audioChip, (juce::Component*) &videoChip, (juce::Component*) &startChoice,
                         (juce::Component*) &cameraChoice, (juce::Component*) &qualityChoice, (juce::Component*) &normalizeChip })
            c->setEnabled (idle && (c != &cameraChoice || shred::CameraFeed::cameras().size() > 0));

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

            if (videoMode && ! demo && (! feed.isOpen() || feed.framesSeen() == 0))
            {
                statusText = feed.isOpen() ? "Waiting for the camera's first picture..." : "The camera isn't ready. " + cameraMessage;
                errorText = true;
            }
            else if (startId == 2)
            {
                state = State::Countdown;
                countdownEnd = (double) juce::Time::getMillisecondCounter() + 3000.0;
            }
            else
            {
                beginRecording (startId == 3);
            }
        }

        refreshButtons();
    }

    void beginRecording (bool countIn)
    {
        statusText = {};
        errorText = false;
        const bool wantVideo = videoMode && feed.isOpen() && feed.framesSeen() > 0;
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
            const auto error = mp4.existsAsFile() ? juce::String ("A file with that name exists.") : rec->start (mp4, feed.newest());

            if (error.isEmpty())
            {
                recorder = rec;
                feed.setCallback ([rec] (const juce::Image& image) { rec->pushFrame (image, rec->tapSeconds()); });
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

        feed.setCallback ({});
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
            statusText = "Saved: " + mp4.getFileName() + "  (and the WAV)";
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
                statusText = "Saved: " + keep.getFileName() + (mp4.existsAsFile() ? "  (and the WAV)" : "")
                             + (gain > 0.0 ? "  \xc2\xb7  turned up " + juce::String (gain, 1) + " dB" : juce::String())
                             + (message.isNotEmpty() ? "\n" + message : juce::String());
                refreshButtons();
            });
        });
    }

    void timerCallback() override
    {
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
            if (feed.isOpen() && state != State::Recording && state != State::CountIn)
            {
                feed.setCallback ({});
                feed.close();
                cameraAttempted = false;
                updateMoveWidgets();
            }

            return;
        }

        if (feed.isOpen() && feed.hasFailed() && state == State::Idle)
        {
            feed.close();
            cameraMessage = "The camera stopped sending pictures.";
            cameraAttempted = true;
        }

        if (! feed.isOpen() && ! cameraAttempted && state == State::Idle)
        {
            if (openingTicks == 0)
            {
                cameraMessage = "Opening the camera...";
                openingTicks = 2;   // let the message paint before the (short) wait of opening it
                return;
            }

            if (--openingTicks > 0)
                return;

            cameraAttempted = true;
            const auto names = shred::CameraFeed::cameras();

            if (names.isEmpty())
                cameraMessage = "No camera found. Plug one in and switch to Audio only and back.";
            else
            {
                openedIndex = juce::jlimit (0, names.size() - 1, cameraIndex);
                cameraMessage = feed.open (openedIndex, hd);
            }

            if (feed.isOpen())
            {
                cameraMessage = "Waiting for the camera's first picture...";
                updateMoveWidgets();
            }
        }

        // The camera can move by itself (tracking), so keep the sliders honest about where it is, about once a second.
        if (feed.isOpen() && controlsShown && ++moveTicks >= 30)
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
    juce::ComboBox startChoice, cameraChoice, qualityChoice;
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
    bool normalize = true;
    shred::CameraFeed feed;
    std::shared_ptr<shred::VideoRecorder> recorder;
    State state = State::Idle;
    int cameraIndex = 0;
    bool videoMode = false, hd = true, cameraAttempted = false, demo = false, errorText = false;
    int startId = 2, openingTicks = 0;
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
    panel->onWantsSize = [this] (int w, int h) { setContentComponentSize (w, h); };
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

juce::Image RecordWindow::snapshot (bool video, int startChoice)
{
    panel->showDemo (video, startChoice);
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
