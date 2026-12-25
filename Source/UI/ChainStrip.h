/*
    ChainStrip.h -- the signal chain drawn as a row of blocks, in order: input, every
    block, output. Click a block to open its page, click its light to switch it on or
    off, drag an effect to move it. The amp and the cabinet stay where they are.
*/
#pragma once

#include "../PluginProcessor.h"
#include "Look.h"

#include <functional>
#include <vector>

namespace ui
{
class ChainStrip : public juce::Component,
                   private juce::ChangeListener,
                   private juce::Timer
{
public:
    explicit ChainStrip (AmpProcessor&);
    ~ChainStrip() override;

    std::function<void (int block)> onSelect;
    void setSelected (int block) { selected = block; repaint(); }

    void paint (juce::Graphics&) override;
    void resized() override { layoutItems(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    static constexpr int inputItem = -1, outputItem = -2;

    struct Item
    {
        int block;
        juce::Rectangle<int> bounds;
    };

    void layoutItems();
    int itemAt (juce::Point<int>) const;
    juce::Rectangle<int> lightOf (const Item&) const;
    bool isOn (int block) const;
    juce::String subLabel (int block) const;
    int dropTarget (int& beforeBlock) const;   // the slot index the dragged block would take, and the block it goes before
    void toggle (int block);
    void changeListenerCallback (juce::ChangeBroadcaster*) override { layoutItems(); repaint(); }
    void timerCallback() override;

    AmpProcessor& processor;
    std::vector<Item> items;
    int selected = blocks::Amp;

    int pressed = -3;                     // the block the mouse went down on
    bool dragging = false;
    juce::Point<int> dragPoint, downPoint;
    juce::String lastSignature;
};
}
