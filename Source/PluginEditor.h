/*
    PluginEditor.h -- the front panel: a strip per channel (gain and volume),
    the channel switch, the tone row the two channels share, and the cabinet.
*/
#pragma once

#include "PluginProcessor.h"

class AmpEditor : public juce::AudioProcessorEditor,
                  private juce::ChangeListener,
                  private juce::Timer
{
public:
    explicit AmpEditor (AmpProcessor&);
    ~AmpEditor() override;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void layoutChannel (juce::Rectangle<int> area, juce::Label& title, juce::Slider& gain, juce::Slider& volume);
    void chooseIrFile();
    void showIrName();
    void scanIrFolder();               // refills the list when files have come or gone
    void irListChanged();
    void timerCallback() override { scanIrFolder(); }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { scanIrFolder(); }

    AmpProcessor& processor;
    juce::AudioProcessorValueTreeState& params;

    juce::ToggleButton channel2;
    juce::Label channel1Title { {}, "CHANNEL 1   CLEAN" },
               channel2Title { {}, "CHANNEL 2   GAIN" },
               toneTitle    { {}, "TONE  AND  ROOM" };

    juce::Slider gain1, volume1, gain2, volume2, bass, mid, treble, presence, room;
    juce::Label bassLabel { {}, "BASS" }, midLabel { {}, "MID" }, trebleLabel { {}, "TREBLE" },
                presenceLabel { {}, "PRESENCE" }, roomLabel { {}, "ROOM" };

    juce::ToggleButton cabinet;
    juce::TextButton loadIr { "Load IR..." }, builtinIr { "Built-in" };
    juce::ComboBox irList;
    juce::Array<juce::File> irFiles;   // what the list offers, in order; item ids are index + firstFileId
    bool updatingIrList = false;
    std::unique_ptr<juce::FileChooser> fileChooser;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gain1Attachment, volume1Attachment,
        gain2Attachment, volume2Attachment, bassAttachment, midAttachment, trebleAttachment, presenceAttachment, roomAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> channelAttachment, cabinetAttachment;

    juce::Rectangle<int> channel1Area, channel2Area, toneArea, cabinetArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpEditor)
};
