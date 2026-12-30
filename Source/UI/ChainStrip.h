/*
    ChainStrip.h -- the signal chain drawn as two rows of blocks, in order: the top row is the
    input and every block up to and including the amp, the bottom row the blocks after the amp
    and the output (the signal wraps from the end of the top row to the start of the bottom).
    Click a block to open its page, click its light to switch it on or off, drag an effect to
    move it, within a row or across the amp (it lands in the other row). The amp and the
    cabinet stay where they are.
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

    /** Where a block's tile is (empty if it has none) and which row it is in (0 above the amp's end, 1 below); for the checks. */
    juce::Rectangle<int> getTileBounds (int block) const;
    int getRowOf (int block) const;

    void paint (juce::Graphics&) override;
    void resized() override { layoutItems(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    static constexpr int inputItem = -1, outputItem = -2;
    static constexpr float rowTop[2] = { 26.0f, 112.0f }, rowHeight = 62.0f, margin = 28.0f, gapMin = 16.0f, tileMax = 112.0f;

    struct Item
    {
        int block;
        juce::Rectangle<int> bounds;
        int row = 0;                       // 0 up to and including the amp, 1 after it
    };

    void layoutItems();
    juce::Array<juce::Point<float>> wrapWire() const;   // the wire from the end of the top row to the start of the bottom one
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
