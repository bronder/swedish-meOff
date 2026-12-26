// Renders the editor, one PNG per block page, into the folder given on the command line.
#include "PluginEditor.h"

#include <iostream>
#include <tuple>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File folder (argc > 1 ? juce::String (argv[1]) : juce::String ("."));
    folder.createDirectory();

    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);

    // Optional second argument: a chain order to show, as saved text (for example "amp,cab,drive,comp,reverb").
    if (argc > 2)
        processor.setChainOrder (blocks::fromString (argv[2]));

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* amp = dynamic_cast<AmpEditor*> (editor.get());
    amp->setRememberSize (false);
    const int scale = argc > 3 ? juce::String (argv[3]).getIntValue() : 1;
    const int width = argc > 4 ? juce::String (argv[4]).getIntValue() : 1200 * scale;
    editor->setSize (width, width * ui::fd::gridHeight / ui::fd::gridWidth);

    for (int block = 0; block < blocks::Count; ++block)
    {
        if (! blocks::info (block).ready)
            continue;

        amp->selectBlock (block);
        editor->resized();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile (juce::String (blocks::info (block).key) + ".png");
        juce::FileOutputStream out (file);
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
        std::cout << file.getFullPathName() << '\n';
    }

    amp->selectBlock (blocks::Amp);

    for (int tool = 1; tool <= 2; ++tool)
    {
        amp->openTool (tool);
        editor->resized();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile (tool == 1 ? "tuner.png" : "metronome.png");
        juce::FileOutputStream out (file);
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    // The tuner with a note playing: a low A, a little sharp, fed through the processor.
    amp->openTool (1);
    {
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;
        double phase = 0.0;

        for (int block = 0; block < 400; ++block)
        {
            for (int i = 0; i < 256; ++i, phase += 2.0 * juce::MathConstants<double>::pi * 110.8 / 48000.0)
                buffer.setSample (0, i, 0.3f * (float) std::sin (phase));

            buffer.clear (1, 0, 256);
            processor.processBlock (buffer, midi);
        }

        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        editor->resized();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile ("tuner_live.png");
        juce::FileOutputStream out (file);
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    // The recording window.
    {
        auto& window = amp->recordingWindow();
        window.setLevel (0.7f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        for (const auto& [name, video, start] : { std::tuple<const char*, bool, int> { "record.png", false, 2 }, { "record_video.png", true, 3 } })
        {
            const auto image = window.snapshot (video, start);
            juce::FileOutputStream out (folder.getChildFile (name));
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (image, out);
        }

        // The window dragged to other sizes: the smallest, a wide one and a tall one.
        for (const auto& [name, w, h] : { std::tuple<const char*, int, int> { "record_video_small.png", 940, 744 }, { "record_video_wide.png", 1700, 900 }, { "record_video_tall.png", 1100, 1000 } })
        {
            const auto image = window.snapshot (true, 3, w, h);
            juce::FileOutputStream out (folder.getChildFile (name));
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (image, out);
        }
    }

    amp->openTool (2);
    processor.setMetronomeRunning (false);
    amp->openTool (0);
    return 0;
}
