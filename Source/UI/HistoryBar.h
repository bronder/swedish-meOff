/*
    HistoryBar.h -- Undo and Redo, and the A / B compare slots, at the right end of the tools bar.

    Undo and Redo step through what you changed in the rig (the knobs, switches, order of the blocks, cabinet files). A and B are two
    versions of the rig: pressing the other letter keeps this one as it is and loads that one, so you can flip between two settings
    while you play. The first time, B starts as a copy of A. "Copy to B" (or "Copy to A") makes the other slot a copy of this one.
    Each slot has its own Undo history. The metronome and the other tools are not part of it.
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
        aButton.setTooltip ("Slot A: one version of the rig. Press A or B to flip between two settings while you play.");
        bButton.setTooltip ("Slot B: another version of the rig. The first time, it starts as a copy of A.");
        copyButton.setTooltip ("Make the other slot a copy of this one (you can undo that in the other slot)");

        for (auto* b : { &aButton, &bButton })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (4711);
        }

        resetButton.setTooltip ("Reset the chain: takes every pedal off both boards and puts the amp dials of both channels at 12 o'clock with the EQ flat. The cab, profiles and levels stay. Undo brings it all back.");
        resetButton.onClick = [this] { processor.resetChain(); refresh(); };
        undoButton.onClick = [this] { processor.undoRig(); refresh(); };
        redoButton.onClick = [this] { processor.redoRig(); refresh(); };
        aButton.onClick = [this] { processor.switchRigSlot (0); refresh(); };
        bButton.onClick = [this] { processor.switchRigSlot (1); refresh(); };
        copyButton.onClick = [this] { processor.copyRigToOtherSlot(); refresh(); };

        for (auto* b : { &undoButton, &redoButton, &resetButton, &aButton, &bButton, &copyButton })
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
        const int slot = processor.getRigSlot();
        aButton.setToggleState (slot == 0, juce::dontSendNotification);
        bButton.setToggleState (slot == 1, juce::dontSendNotification);
        const auto text = slot == 0 ? "Copy to B" : "Copy to A";

        if (copyButton.getButtonText() != text)
            copyButton.setButtonText (text);
    }

    void resized() override
    {
        // The top bar's version: A and B, then Undo and Redo, left to right, 34 high. "Copy to B" lives in the bottom bar (it is moved there).
        auto r = getLocalBounds().withSizeKeepingCentre (getWidth(), 34);
        aButton.setBounds (r.removeFromLeft (38));
        r.removeFromLeft (4);
        bButton.setBounds (r.removeFromLeft (38));
        r.removeFromLeft (16);
        undoButton.setBounds (r.removeFromLeft (62));
        r.removeFromLeft (4);
        redoButton.setBounds (r.removeFromLeft (62));
        r.removeFromLeft (16);
        resetButton.setBounds (r.removeFromLeft (66));

        if (copyButton.getParentComponent() == this)
            copyButton.setBounds (r.removeFromLeft (4).withWidth (0));
    }

    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" }, resetButton { "Reset" }, aButton { "A" }, bButton { "B" }, copyButton { "Copy to B" };

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override { refresh(); }

    AmpProcessor& processor;
};
}
