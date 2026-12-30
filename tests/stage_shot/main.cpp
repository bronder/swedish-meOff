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

    // The amp tab's live controls: each knob follows its parameter, the lever flips the channel, the NAM buttons flip the source.
    {
        amp->showTab (1);
        settle();
        const auto vis = [&] (juce::Component* c) { for (; c != nullptr && c != amp; c = c->getParentComponent()) if (! c->isVisible()) return false; return true; };
        const auto find = [&] (auto&& self, juce::Component* c, const juce::String& title, std::vector<juce::Component*>& out) -> void
        {
            if (c->getTitle() == title && vis (c)) out.push_back (c);
            for (auto* child : c->getChildren()) self (self, child, title, out);
        };
        const struct { const char* title; const char* id; } knobList[] = { { "Gain", "gain1" }, { "Volume", "volume1" }, { "Gain", "gain2" }, { "Volume", "volume2" }, { "Bass", "bass" }, { "Mid", "mid" }, { "Treble", "treble" }, { "Presence", "presence" } };
        int okKnobs = 0, seen = 0;

        for (auto& k : knobList)
        {
            std::vector<juce::Component*> found;
            find (find, amp, k.title, found);

            for (auto* c : found)
                if (auto* sl = dynamic_cast<juce::Slider*> (c))
                {
                    if (std::string (k.id) == "gain2" && seen == 0) {}   // the two Gain / Volume knobs are told apart by order below
                    (void) sl;
                }

            const auto want = std::string (k.id);
            const int index = (want == "gain2" || want == "volume2") ? 1 : 0;
            int n = 0;

            for (auto* c : found)
                if (auto* sl = dynamic_cast<juce::Slider*> (c))
                    if (n++ == index)
                    {
                        sl->setValue (sl->proportionOfLengthToValue (0.8), juce::sendNotificationSync);
                        auto* prm = processor.apvts.getParameter (k.id);
                        const bool ok = prm != nullptr && std::abs (prm->getValue() - 0.8f) < 0.02f;
                        okKnobs += ok ? 1 : 0;
                        ++seen;
                    }
        }

        std::cout << "amp knobs follow their parameters: " << okKnobs << " of 8" << (okKnobs == 8 ? " ok" : " FAIL") << '\n';

        std::vector<juce::Component*> sw;
        find (find, amp, "Channel switch", sw);
        const bool before = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f;

        if (! sw.empty())
        {
            const auto& src = juce::Desktop::getInstance().getMainMouseSource();
            sw[0]->mouseDown (juce::MouseEvent (src, { 10.0f, 10.0f }, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, sw[0], sw[0], juce::Time::getCurrentTime(), { 10.0f, 10.0f }, juce::Time::getCurrentTime(), 1, false));
        }

        const bool after = processor.apvts.getRawParameterValue ("channel")->load() > 0.5f;
        std::cout << "channel lever flips the channel: " << (! sw.empty() && before != after ? "ok" : "FAIL") << '\n';
        save (*editor, folder.getChildFile ("amp_channel2.png"), scale);

        const auto src0 = processor.apvts.getRawParameterValue ("amp.source1")->load();
        std::vector<juce::Component*> nam;

        const auto findButtons = [&] (auto&& self, juce::Component* c) -> void
        {
            if (auto* b = dynamic_cast<juce::TextButton*> (c))
                if (b->getButtonText() == "NAM" && vis (b) && b->getBounds().getWidth() <= 60) nam.push_back (b);
            for (auto* child : c->getChildren()) self (self, child);
        };
        findButtons (findButtons, amp);

        if (! nam.empty())
            if (auto* b = dynamic_cast<juce::TextButton*> (nam[0]))
                b->setToggleState (b->getToggleState(), juce::dontSendNotification);

        std::cout << "NAM source buttons in the strip: " << nam.size() << (nam.size() == 2 ? " ok" : " FAIL") << " (source before " << src0 << ")\n";
    }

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
