// Renders the stage screen: the main screen, then a pedal, the amp, the cab, the EQ and the tuner opened large over it. One PNG each.
#include "PluginEditor.h"

#include <iostream>

namespace
{
void save (juce::Component& c, const juce::File& file, float scale)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out (file.createOutputStream());
    juce::PNGImageFormat().writeImageToStream (image, *out);
    std::cout << "wrote " << file.getFullPathName() << "  " << image.getWidth() << "x" << image.getHeight() << '\n';
}

void settle (int ms = 120) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File folder (argc > 1 ? juce::String (argv[1]) : juce::String ("."));
    folder.createDirectory();
    const int width = argc > 2 ? juce::String (argv[2]).getIntValue() : 1200;
    const float scale = argc > 3 ? juce::String (argv[3]).getFloatValue() : 1.0f;

    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* amp = dynamic_cast<AmpEditor*> (editor.get());
    amp->setRememberSize (false);
    editor->setSize (width, width * ui::fd::gridHeight / ui::fd::gridWidth);
    editor->resized();
    settle();

    // Some pedals on, so the board shows both looks.
    for (const char* id : { "drive.on", "reverb.on", "delay.on", "gate.on" })
        if (auto* p = processor.apvts.getParameter (id))
            p->setValueNotifyingHost (1.0f);

    settle();

    // The five tabs.
    struct Tab { const char* name; int tab; };

    for (const Tab& t : { Tab { "amp", 1 }, Tab { "pre", 0 }, Tab { "cab", 2 }, Tab { "eq", 3 }, Tab { "post", 4 } })
    {
        amp->showTab (t.tab);
        settle();
        save (*editor, folder.getChildFile (juce::String (t.name) + ".png"), scale);
    }

    // A pedal's own page, and a tool, open over the tab.
    amp->showTab (0);

    for (int block : { (int) blocks::Drive, (int) blocks::Delay })
    {
        amp->selectBlock (block);
        settle();
        save (*editor, folder.getChildFile (juce::String (blocks::info (block).shortName).toLowerCase() + "_page.png"), scale);
        amp->closeOverlay();
    }

    amp->openTool (1);
    settle();
    save (*editor, folder.getChildFile ("tuner.png"), scale);
    amp->closeOverlay();

    // Take a pedal off the board, put it back in front of the amp, and move another across: the board follows the chain order.
    auto& board = amp->getBoard();
    board.takeOff (blocks::Trem);
    settle();
    std::cout << "taken off: " << (! board.isOnBoard (blocks::Trem) ? "ok" : "FAIL") << '\n';
    save (*editor, folder.getChildFile ("pre_trem_off.png"), scale);
    board.putBack (blocks::Trem, true);
    settle();
    std::cout << "put back before the amp: " << (board.isOnBoard (blocks::Trem) && board.isBeforeAmp (blocks::Trem) ? "ok" : "FAIL") << '\n';
    processor.setChainOrder (blocks::moved (processor.getChainOrder(), blocks::Reverb, blocks::Gate));
    settle();
    std::cout << "reverb moved to the front: " << (board.isBeforeAmp (blocks::Reverb) ? "ok" : "FAIL") << '\n';
    save (*editor, folder.getChildFile ("pre_moved.png"), scale);
    amp->showTab (4);
    settle();
    save (*editor, folder.getChildFile ("post_moved.png"), scale);

    std::cout << "board: " << (amp->getBoard().isOnBoard (blocks::Drive) ? "drive on board" : "drive missing") << '\n';
    editor.reset();
    processor.releaseResources();
    return 0;
}
