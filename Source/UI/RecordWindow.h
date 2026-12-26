/*
    RecordWindow.h -- the recording window: opened by the Record button, it has its own big Record / Stop button, a way
    to start (straight away, a 3-second countdown, or a 4-beat count-in at the metronome's tempo), a level meter, the
    time and size of the take, and the take's file once it is saved. It can record sound only, or video from a webcam
    with the amp's sound as the soundtrack. The camera is on only while this window is showing it.
*/
#pragma once

#include "Foundry.h"

namespace ui
{
class RecordPanel;

class RecordWindow : public juce::DocumentWindow
{
public:
    explicit RecordWindow (AmpProcessor&);
    ~RecordWindow() override;

    /** Shows the window (centred on `nearTo` the first time) and brings it to the front. */
    void bringUp (juce::Component* nearTo);

    /** The level the meter shows, 0..1 on a decibel scale. */
    void setLevel (float level);

    void closeButtonPressed() override;

    /** For the screenshot tool: the window's contents as a picture. `demo` fills it with a test camera picture and the video options. */
    juce::Image snapshot (bool video = false, int startChoice = 0, int width = 0, int height = 0);

private:
    fd::Look look;
    RecordPanel* panel = nullptr;
    bool placed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RecordWindow)
};
}
