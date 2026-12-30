/*
    ChainStrip.h -- the signal chain drawn as one row in five labelled sections, in order: Before the amp, Amp, Cab, EQ and After the
    cab, with one wire from the In jack to the Out jack. The sections are a view over the chain order (blocks::Order), so saved rigs
    and orders load exactly as before. Click a block to open its page, click its lamp to switch it on or off, drag an effect to move
    it (within a section, or into another: it then shows a CUSTOM tag, because it is not where that kind of effect usually sits).
    The amp and the cabinet stay where they are.
*/
#pragma once

#include "../PluginProcessor.h"
#include "Look.h"

#include <array>
#include <functional>
#include <vector>

namespace ui
{
class ChainStrip : public juce::Component,
                   private juce::ChangeListener,
                   private juce::Timer
{
public:
    enum Section { Before, Amp, Cab, Eq, After, numSections };

    explicit ChainStrip (AmpProcessor&);
    ~ChainStrip() override;

    std::function<void (int block)> onSelect;
    void setSelected (int block) { selected = block; repaint(); }

    /** Where a block's tile is (empty if it has none), the section it is drawn in (-1 if none), and whether it carries the CUSTOM tag; for the checks. */
    juce::Rectangle<int> getTileBounds (int block) const;
    int getSectionOf (int block) const;
    bool isCustom (int block) const;
    juce::Rectangle<int> getSectionBounds (int section) const;   // empty if the section is not drawn (no EQ right after the cab)
    juce::Rectangle<int> getLampBounds (int block) const;
    juce::Rectangle<int> getPlusBounds (int section) const;   // the "+" that adds a hidden block back (empty if nothing is hidden for that section)

    /** What the menus do, public for the checks: hide a block (off, taken off the strip), put a hidden block into Before or After (on, at the end of that
        section), and tidy up (every block to its own side of the amp). */
    void hideBlock (int block);
    void addBlock (int block, int section);
    void tidyUp();
    void setModMode (int mode);   // 0 Chorus, 1 Flanger, 2 Phaser: the Mod tile's menu
    bool anyCustom() const;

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
        int section = -1;
        bool custom = false;
    };

    struct Group
    {
        int section;
        juce::Rectangle<int> bounds;
    };

    void layoutItems();
    int itemAt (juce::Point<int>) const;
    bool isOn (int block) const;
    juce::String subLabel (int block) const;
    juce::String nameOf (int block) const;
    int dropTarget (int& beforeBlock) const;   // the number of other blocks that would come before the dragged one, and the block it goes in front of (-1 = the end)
    void toggle (int block);
    bool isVisible (int block) const;
    std::vector<int> hiddenFor (int section) const;   // hidden, switched-off blocks that belong to Before or After
    void showMenu (juce::Point<int> where, int section, int block);
    void changeListenerCallback (juce::ChangeBroadcaster*) override { layoutItems(); repaint(); }
    void timerCallback() override;   // the wires carry a moving pulse; also notices blocks switching on or off, which can show or hide a tile

    AmpProcessor& processor;
    std::vector<Item> items;
    std::vector<Group> groups;
    int selected = blocks::Amp;
    std::array<juce::Rectangle<int>, numSections> plusBounds {};
    int layoutSignature = -1;

    int pressed = -3;                     // the block the mouse went down on
    bool dragging = false;
    juce::Point<int> dragPoint, downPoint;
};
}
