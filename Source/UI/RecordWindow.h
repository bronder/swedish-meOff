/*
    RecordWindow.h -- the recording window: opened by the Record button, it has its own big Record / Stop button,
    a countdown, a level meter, the time and size of the take, and the take's file once it is saved. Recording itself
    is the processor's job (a WAV of the mixed output); this is only the front of it.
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

    /** Shows the window (centred on `near` the first time) and brings it to the front. */
    void bringUp (juce::Component* near);

    /** The level the meter shows, 0..1 on a decibel scale. */
    void setLevel (float level);

    void closeButtonPressed() override;

    /** For the screenshot tool: the window's contents as a picture. */
    juce::Image snapshot();

private:
    fd::Look look;
    RecordPanel* panel = nullptr;
    bool placed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RecordWindow)
};
}
