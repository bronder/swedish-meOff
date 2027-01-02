/*
    HistoryBar.h -- Undo, Redo and Reset, in the top bar.

    Undo and Redo step through what you changed in the rig (the knobs, switches, order of the blocks, cabinet files).
    The metronome and the other tools are not part of it.
*/
#pragma once

#include "../PluginProcessor.h"

namespace ui
{
class HistoryBar : public juce::Component,
                   private juce::ChangeListener,
                   private juce::Timer
{
public:
    explicit HistoryBar (AmpProcessor& p) : processor (p)
    {
        undoButton.setTooltip ("Undo the last change to the rig (Ctrl+Z). The metronome and tools are not included.");
        redoButton.setTooltip ("Redo (Ctrl+Y or Ctrl+Shift+Z)");
        resetButton.setTooltip ("Reset the chain: takes every pedal off both boards and puts the amp dials of both channels at 12 o'clock with the EQ flat. The cab, profiles and levels stay. Undo brings it all back.");
        resetButton.onClick = [this] { askBeforeReset(); };
        undoButton.onClick = [this] { processor.undoRig(); refresh(); };
        redoButton.onClick = [this] { processor.redoRig(); refresh(); };

        for (auto* b : { &undoButton, &redoButton, &resetButton })
            addAndMakeVisible (*b);

        processor.historyBroadcaster.addChangeListener (this);
        refresh();
        startTimerHz (6);
    }

    ~HistoryBar() override
    {
        stopTimer();
        processor.historyBroadcaster.removeChangeListener (this);
    }

    void refresh()
    {
        undoButton.setEnabled (processor.canUndoRig());
        redoButton.setEnabled (processor.canRedoRig());
    }

    void resized() override
    {
        // Undo and Redo, then Reset, left to right, 34 high.
        auto r = getLocalBounds().withSizeKeepingCentre (getWidth(), 34);
        undoButton.setBounds (r.removeFromLeft (62));
        r.removeFromLeft (4);
        redoButton.setBounds (r.removeFromLeft (62));
        r.removeFromLeft (16);
        resetButton.setBounds (r.removeFromLeft (66));
    }

    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" }, resetButton { "Reset" };

    // Reset puts a lot back at once, so it asks first. Cancel is the default for Return and Escape; the sound keeps playing while the box is open.
    void askBeforeReset()
    {
        auto* box = new juce::AlertWindow ("Reset everything to default?",
                                           "This takes every pedal off both boards and puts the amp's Gain, Volume, Bass, Middle, Treble and Presence on both channels at 12 o'clock, "
                                           "the EQ flat, the NAM Input at 0 dB, and Color and Space off. The pedals go back in their original order.\n\n"
                                           "It leaves alone each pedal's own settings (including the Chorus type), your cabinet and IR files, your NAM profiles, the Input and Output levels, and your saved presets.\n\n"
                                           "Undo brings it all back.",
                                           juce::MessageBoxIconType::QuestionIcon);
        box->addButton ("Reset", 1);
        box->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
        box->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<HistoryBar> (this)] (int result)
        {
            if (result == 1 && safe != nullptr)
            {
                safe->processor.resetChain();
                safe->refresh();
            }
        }), true);
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override { refresh(); }

    AmpProcessor& processor;
};
}
