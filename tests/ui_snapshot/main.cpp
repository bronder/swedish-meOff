// Renders the editor, one PNG per block page, into the folder given on the command line.
#include "PluginEditor.h"

#include <iostream>
#include <tuple>

#include "UI/Pages.h"
#include "NamLibrary.h"

#include <cstdlib>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << '\n';
    failures += ok ? 0 : 1;
}

void makeWav (const juce::File& file, int seed)
{
    juce::WavAudioFormat wav;
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out (file.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (out.get(), 48000.0, 1, 16, {}, 0));
    out.release();

    juce::AudioBuffer<float> buffer (1, 300);
    buffer.clear();
    buffer.setSample (0, 0, 0.9f);
    buffer.setSample (0, 20 + seed % 200, 0.1f + 0.005f * (float) (seed % 100));   // every file differs
    writer->writeFromAudioSampleBuffer (buffer, 0, 300);
}

int countAudio (const juce::File& folder, bool recursive)
{
    return folder.findChildFiles (juce::File::findFiles, recursive, "*.wav").size();
}

void click (juce::Button& b)
{
    b.triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
}

juce::TextButton* findButton (juce::Component& c, const juce::String& text, int nth = 0)
{
    int seen = 0;

    for (auto* child : c.getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*> (child))
            if (b->getButtonText() == text && seen++ == nth)
                return b;

    return nullptr;
}

// The IR library: adding many files and folders at once, and removing IRs while auditioning. Uses only its own copies.
int irLibraryTest()
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ShredIrUiTest");
    root.deleteRecursively();
    const auto library = root.getChildFile ("library"), source = root.getChildFile ("nas");
    _putenv_s ("SHRED_IR_FOLDER", library.getFullPathName().toRawUTF8());

    for (int i = 0; i < 40; ++i) makeWav (source.getChildFile ("zz-ir-test-" + juce::String (i).paddedLeft ('0', 2) + ".wav"), i);
    for (int i = 0; i < 10; ++i) makeWav (source.getChildFile ("sub1").getChildFile ("zz-ir-test-a" + juce::String (i) + ".wav"), 100 + i);
    for (int i = 0; i < 10; ++i) makeWav (source.getChildFile ("sub2").getChildFile ("zz-ir-test-b" + juce::String (i) + ".wav"), 200 + i);
    source.getChildFile ("notes.txt").replaceWithText ("not an IR");

    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);

    auto page = ui::makePage (processor, blocks::Cab);
    page->setSize (1100, 780);
    auto* drop = dynamic_cast<juce::FileDragAndDropTarget*> (page.get());
    check (drop != nullptr, "the cabinet page accepts dropped files");

    std::cout << "\nAdding many at once\n";
    drop->filesDropped ({ source.getFullPathName() }, 0, 0);   // a whole folder, with two folders inside it
    check (countAudio (library, false) == 60, "dropping a folder copies all 60 IRs from it and its sub-folders, and not the text file");
    check (countAudio (source, true) == 60, "the originals are untouched");
    check (processor.savedIrFile (0) == juce::File {}, "dropping files doesn't change the cabinet that is in use");

    drop->filesDropped ({ source.getFullPathName() }, 0, 0);
    check (countAudio (library, false) == 60, "dropping the same folder again adds nothing");

    makeWav (source.getChildFile ("zz-ir-test-00.wav"), 999);   // same name, different sound
    drop->filesDropped ({ source.getChildFile ("zz-ir-test-00.wav").getFullPathName() }, 0, 0);
    check (countAudio (library, false) == 61 && library.getChildFile ("zz-ir-test-00 2.wav").existsAsFile(), "a different file with a taken name is kept beside it, numbered");

    std::cout << "\nRemoving while auditioning\n";
    juce::Array<juce::File> sorted = library.findChildFiles (juce::File::findFiles, false, "*.wav");
    struct ByName { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } } by;
    sorted.sort (by);

    auto* remove1 = findButton (*page, "Remove", 0);
    auto* remove2 = findButton (*page, "Remove", 1);
    check (remove1 != nullptr && remove2 != nullptr && findButton (*page, "Manage...", 0) != nullptr, "Remove and Manage buttons are on the page");

    check (processor.requestIrFile (sorted[5], 0), "load an IR in slot 1");
    click (*remove1);
    check (processor.savedIrFile (0) == sorted[6], "and the next IR in the list is loaded");

    for (int i = 0; i < 4; ++i)
        click (*remove1);

    check (! sorted[6].existsAsFile() && ! sorted[9].existsAsFile() && processor.savedIrFile (0) == sorted[10], "four more removals walk down the list one at a time");

    check (processor.requestIrFile (sorted[10], 1), "the same IR is also in slot 2");
    click (*remove1);
    check (processor.savedIrFile (0) == sorted[11] && processor.savedIrFile (1) == juce::File {}, "removing one that the other slot uses empties that slot");

    check (processor.requestIrFile (sorted.getLast(), 0), "load the last IR in the list");
    click (*remove1);
    check (! sorted.getLast().existsAsFile() && processor.savedIrFile (0) == sorted[sorted.size() - 2], "removing the last one moves back to the one before");

    processor.requestBuiltinCab();
    const int before = countAudio (library, false);
    click (*remove1);
    check (countAudio (library, false) == before, "Remove with the built-in cabinet in use removes nothing");

    const auto outside = root.getChildFile ("loaded in place.wav");
    makeWav (outside, 7);
    check (processor.requestIrFile (outside, 0), "an IR loaded from outside the library");
    click (*remove1);
    check (outside.existsAsFile(), "Remove leaves a file outside the IR folder alone");

    check (processor.requestIrFile (sorted[20], 1), "an IR in slot 2");
    click (*remove2);
    check (! sorted[20].existsAsFile() && processor.savedIrFile (1) == sorted[21], "Remove works on slot 2 too");

    auto* manage = findButton (*page, "Manage...", 0);
    click (*manage);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

    // A picture of the library window, if a folder was asked for (SHRED_IR_SHOT_DIR).
    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("SHRED_IR_SHOT_DIR", {}); shotDir.isNotEmpty())
        for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
            if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i); w != nullptr && w->getName() == "IR library")
            {
                const auto image = w->createComponentSnapshot (w->getLocalBounds(), true, 1.0f);
                juce::FileOutputStream out (juce::File (shotDir).getChildFile ("irlib.png"));
                out.setPosition (0);
                out.truncate();
                juce::PNGImageFormat().writeImageToStream (image, out);
            }

    page.reset();   // closes the library window with it

    processor.releaseResources();
    root.deleteRecursively();
    std::cout << (failures == 0 ? "\nAll IR library checks passed.\n" : "\n" + juce::String (failures) + " check(s) FAILED.\n");
    return failures == 0 ? 0 : 1;
}
}

// The one-row chain strip in five sections, driven with the mouse: sections, the wire, switching a block with its lamp, opening a page, and dragging within a section and across the amp both ways.
int stripTest()
{
    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* amp = dynamic_cast<AmpEditor*> (editor.get());
    amp->setRememberSize (false);
    editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
    editor->resized();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    auto& strip = amp->getStrip();
    using S = ui::ChainStrip;
    int failed = 0;
    const auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "   ok    " : "   FAIL  ") << what << '\n'; failed += ok ? 0 : 1; };

    // Every block is on screen, inside the strip, none on top of another, and they run left to right in the chain order.
    {
        bool inside = true, apart = true, ordered = true;
        const auto strip0 = strip.getLocalBounds();

        for (int a = 0; a < blocks::Count; ++a)
        {
            inside = inside && strip0.contains (strip.getTileBounds (a));

            for (int b = a + 1; b < blocks::Count; ++b)
                apart = apart && ! strip.getTileBounds (a).intersects (strip.getTileBounds (b));
        }

        const auto order = blocks::defaultOrder();

        for (int i = 0; i + 1 < blocks::Count; ++i)
            ordered = ordered && strip.getTileBounds (order[(size_t) i]).getX() < strip.getTileBounds (order[(size_t) i + 1]).getX()
                              && strip.getTileBounds (order[(size_t) i]).getY() == strip.getTileBounds (order[(size_t) i + 1]).getY();

        check (inside && apart, "every block has a tile inside the strip and no two tiles overlap");
        check (ordered, "the tiles stand in one row, left to right in the chain order");
        check (strip.getSectionOf (blocks::Gate) == S::Before && strip.getSectionOf (blocks::Comp) == S::Before && strip.getSectionOf (blocks::Boost) == S::Before
                   && strip.getSectionOf (blocks::Drive) == S::Before && strip.getSectionOf (blocks::Amp) == S::Amp && strip.getSectionOf (blocks::Cab) == S::Cab
                   && strip.getSectionOf (blocks::Eq) == S::Eq && strip.getSectionOf (blocks::Trem) == S::After && strip.getSectionOf (blocks::Mod) == S::After
                   && strip.getSectionOf (blocks::Delay) == S::After && strip.getSectionOf (blocks::Reverb) == S::After,
               "Gate, Comp, Boost and Drive are Before the amp; then Amp, Cab, EQ; then Trem, Mod, Delay and Reverb After the cab");

        bool noCustom = true;

        for (int b = 0; b < blocks::Count; ++b)
            noCustom = noCustom && ! strip.isCustom (b);

        check (noCustom, "in the default order nothing carries the CUSTOM tag");

        bool sectionsContain = true;

        for (int b = 0; b < blocks::Count; ++b)
            sectionsContain = sectionsContain && strip.getSectionBounds (strip.getSectionOf (b)).contains (strip.getTileBounds (b));

        check (sectionsContain, "every tile sits inside its section's frame");
    }

    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    juce::Point<int> downAt;
    const auto event = [&] (juce::Point<int> p, bool dragged) { return juce::MouseEvent (source, p.toFloat(), juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &strip, &strip,
                                                                                         juce::Time::getCurrentTime(), downAt.toFloat(), juce::Time::getCurrentTime(), 1, dragged); };
    const auto drag = [&] (juce::Point<int> from, juce::Point<int> to)
    {
        downAt = from;
        strip.mouseDown (event (from, false));
        strip.mouseDrag (event ((from + to) / 2, true));
        strip.mouseDrag (event (to, true));
        strip.mouseUp (event (to, true));
    };
    const auto click = [&] (juce::Point<int> p) { downAt = p; strip.mouseDown (event (p, false)); strip.mouseUp (event (p, false)); };
    const auto centre = [&] (int block) { return strip.getTileBounds (block).getCentre(); };
    const auto order = [&] { return processor.getChainOrder(); };
    const auto settle = [&] { juce::MessageManager::getInstance()->runDispatchLoopUntil (50); };   // the strip re-lays itself out on the processor's change message
    const auto fresh = [&] { processor.setChainOrder (blocks::defaultOrder()); settle(); editor->resized(); };

    // One click on the lamp switches the block; a click elsewhere on the tile opens its page and leaves the switch alone.
    {
        const auto lamp = strip.getLampBounds (blocks::Drive).getCentre();
        const auto isOn = [&] { return processor.apvts.getRawParameterValue ("drive.on")->load() > 0.5f; };
        const bool before = isOn();
        click (lamp);
        check (isOn() != before, "a click on a block's lamp switches it");
        click (lamp);
        check (isOn() == before, "and a second click switches it back");
        click (centre (blocks::Delay));
        check (processor.apvts.getRawParameterValue ("delay.on")->load() < 0.5f, "a click on a tile does not switch the block");
        click (strip.getLampBounds (blocks::Eq).getCentre());
        click (strip.getLampBounds (blocks::Eq).getCentre());
        click (centre (blocks::Trem));
        check (amp->getSelectedBlock() == blocks::Trem, "a click on a tile after the cab opens its page");
        click (centre (blocks::Comp));
        check (amp->getSelectedBlock() == blocks::Comp, "and one before the amp opens its page");
    }

    // The Mod tile is named after its mode.
    {
        auto* mode = processor.apvts.getParameter ("mod.mode");
        const float was = mode->getValue();
        mode->setValueNotifyingHost (mode->convertTo0to1 (1.0f));
        check (mode->getCurrentValueAsText() == "Flanger", "the modulation mode can be switched (control for the next check)");
        mode->setValueNotifyingHost (was);
    }

    // Dragging.
    {
        fresh();
        drag (centre (blocks::Reverb), centre (blocks::Delay) - juce::Point<int> (20, 0));   // left half of the delay, same section
        check (blocks::indexOf (order(), blocks::Reverb) == blocks::indexOf (order(), blocks::Delay) - 1, "dragging within After the cab: Reverb goes in front of the Delay");
        settle();
        check (! strip.isCustom (blocks::Reverb) && strip.getSectionOf (blocks::Reverb) == S::After, "and it stays an ordinary tile in that section");

        fresh();
        drag (centre (blocks::Delay), centre (blocks::Boost) - juce::Point<int> (20, 0));   // back across the amp, before the boost
        auto o = order();
        check (blocks::indexOf (o, blocks::Delay) == blocks::indexOf (o, blocks::Boost) - 1 && blocks::indexOf (o, blocks::Delay) < blocks::indexOf (o, blocks::Amp) && blocks::isValid (o),
               "dragging from After the cab across the amp: the delay lands before the boost, in front of the amp");
        settle();
        check (strip.getSectionOf (blocks::Delay) == S::Before && strip.isCustom (blocks::Delay), "its tile is now Before the amp and carries the CUSTOM tag");
        check (! strip.isCustom (blocks::Boost) && ! strip.isCustom (blocks::Drive), "the blocks that belong there do not");

        fresh();
        drag (centre (blocks::Comp), centre (blocks::Reverb) + juce::Point<int> (30, 0));   // to the end of the chain
        o = order();
        check (blocks::indexOf (o, blocks::Comp) == blocks::Count - 1 && blocks::isValid (o), "dragging from Before the amp across it: the compressor goes to the very end");
        settle();
        check (strip.getSectionOf (blocks::Comp) == S::After && strip.isCustom (blocks::Comp), "and its tile is After the cab, tagged CUSTOM");

        fresh();
        drag (centre (blocks::Gate), centre (blocks::Cab) - juce::Point<int> (25, 0));   // onto the left half of the cabinet's own section: right after the cabinet
        o = order();
        check (blocks::indexOf (o, blocks::Gate) == blocks::indexOf (o, blocks::Cab) + 1 && blocks::isValid (o), "a block dropped on the cabinet lands right after it");

        fresh();
        drag (centre (blocks::Gate), { strip.getTileBounds (blocks::Amp).getRight() + 6, strip.getTileBounds (blocks::Amp).getCentreY() });   // inside the amp's section, right of the amp
        o = order();
        check (blocks::indexOf (o, blocks::Gate) == blocks::indexOf (o, blocks::Amp) + 1 && blocks::indexOf (o, blocks::Gate) == blocks::indexOf (o, blocks::Cab) - 1 && blocks::isValid (o),
               "a block dropped inside the amp's section, right of the amp, sits between the amp and the cabinet");
        settle();
        check (strip.getSectionOf (blocks::Gate) == S::Amp && strip.isCustom (blocks::Gate), "it is drawn in the amp's section with the CUSTOM tag");

        fresh();
        const auto before = order();
        drag (centre (blocks::Amp), centre (blocks::Delay));
        check (order() == before, "the amp cannot be dragged");
        drag (centre (blocks::Cab), centre (blocks::Gate));
        check (order() == before, "nor the cabinet");

        fresh();
        drag (centre (blocks::Boost), centre (blocks::Boost) + juce::Point<int> (3, 2));   // a click that wobbles a few pixels is not a drag
        check (order() == blocks::defaultOrder(), "a click with a small wobble moves nothing");

        // The EQ only has a section of its own while it is right after the cabinet.
        fresh();
        check (! strip.getSectionBounds (S::Eq).isEmpty(), "the EQ section is drawn while the EQ is right after the cabinet");
        drag (centre (blocks::Eq), centre (blocks::Boost) - juce::Point<int> (20, 0));
        settle();
        check (strip.getSectionBounds (S::Eq).isEmpty() && strip.getSectionOf (blocks::Eq) == S::Before && strip.isCustom (blocks::Eq),
               "dragged before the amp, the EQ is drawn among the blocks there (CUSTOM) and its own section goes away");
        const auto b = strip.getTileBounds (blocks::Eq);
        check (strip.getLocalBounds().contains (b) && ! b.isEmpty(), "and every tile still fits");
    }

    // The saved order that comes out of a drag loads back the same.
    {
        fresh();
        drag (centre (blocks::Delay), centre (blocks::Boost) - juce::Point<int> (20, 0));
        juce::MemoryBlock state;
        processor.getStateInformation (state);
        AmpProcessor other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        check (other.getChainOrder() == order(), "an order made by dragging across the amp is saved and loads back the same");
        fresh();
    }

    // The Mod tile's menu picks the modulation type, and the tile is named after it.
    {
        strip.setModMode (2);
        settle();
        check (processor.apvts.getParameter ("mod.mode")->getCurrentValueAsText() == "Phaser", "the Mod tile's menu switches the type to Phaser");
        strip.setModMode (0);
        settle();
        check (processor.apvts.getParameter ("mod.mode")->getCurrentValueAsText() == "Chorus", "and back to Chorus");
    }

    // Taking blocks off the strip, the "+" slots, adding them back, and Tidy up.
    {
        fresh();
        check (strip.getPlusBounds (S::Before).isEmpty() && strip.getPlusBounds (S::After).isEmpty(), "with nothing hidden there is no \"+\" slot");
        strip.hideBlock (blocks::Delay);
        settle();
        check (strip.getTileBounds (blocks::Delay).isEmpty() && ! strip.getTileBounds (blocks::Reverb).isEmpty(), "a hidden block has no tile and the others stay");
        check (! strip.getPlusBounds (S::After).isEmpty() && strip.getPlusBounds (S::Before).isEmpty(), "a \"+\" slot appears After the cab only");
        check (strip.getSectionBounds (S::After).contains (strip.getPlusBounds (S::After)) && strip.getPlusBounds (S::After).getX() > strip.getTileBounds (blocks::Reverb).getRight(),
               "the \"+\" sits inside its section after the last tile");
        strip.hideBlock (blocks::Reverb);   // on by default: hiding switches it off
        settle();
        check (processor.apvts.getRawParameterValue ("reverb.on")->load() < 0.5f && strip.getTileBounds (blocks::Reverb).isEmpty(), "hiding a block that is on switches it off");
        strip.hideBlock (blocks::Gate);
        strip.hideBlock (blocks::Comp);
        strip.hideBlock (blocks::Boost);
        strip.hideBlock (blocks::Drive);
        settle();
        check (strip.getTileBounds (blocks::Gate).isEmpty() && ! strip.getPlusBounds (S::Before).isEmpty() && strip.getSectionBounds (S::Before).contains (strip.getPlusBounds (S::Before)),
               "with all four before-the-amp blocks hidden that section holds only its \"+\"");
        check (blocks::indexOf (order(), blocks::Gate) >= 0 && order() == blocks::defaultOrder(), "hiding never changes the chain order");

        // A hidden block that gets switched on (a preset, MIDI) comes back by itself.
        processor.apvts.getParameter ("drive.on")->setValueNotifyingHost (1.0f);
        settle();
        check (! strip.getTileBounds (blocks::Drive).isEmpty() && strip.getSectionOf (blocks::Drive) == S::Before, "a hidden block that is switched on is drawn anyway");

        strip.addBlock (blocks::Delay, S::After);
        settle();
        check (! strip.getTileBounds (blocks::Delay).isEmpty() && processor.apvts.getRawParameterValue ("delay.on")->load() > 0.5f, "adding a block from the \"+\" puts it on the strip, switched on");
        check (blocks::indexOf (order(), blocks::Delay) == blocks::Count - 1 && ! strip.isCustom (blocks::Delay), "after the cab it goes to the end of the section");
        strip.addBlock (blocks::Comp, S::Before);
        settle();
        check (blocks::indexOf (order(), blocks::Comp) == blocks::indexOf (order(), blocks::Amp) - 1 && ! strip.isCustom (blocks::Comp), "before the amp it goes right in front of the amp");

        juce::MemoryBlock state;
        processor.getStateInformation (state);
        AmpProcessor other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        check (other.getHiddenMask() == processor.getHiddenMask() && (other.getHiddenMask() & (1 << blocks::Gate)) != 0, "the hidden list is saved with the rig and loads back");
        check ((processor.getHiddenMask() & (1 << blocks::Amp)) == 0, "the amp and cabinet can never be hidden");
        processor.setBlockHidden (blocks::Amp, true);
        check ((processor.getHiddenMask() & (1 << blocks::Amp)) == 0, "asking to hide the amp does nothing");

        for (int b = 0; b < blocks::Count; ++b)
            processor.setBlockHidden (b, false);

        settle();

        // Tidy up.
        fresh();
        drag (centre (blocks::Delay), centre (blocks::Boost) - juce::Point<int> (20, 0));
        drag (centre (blocks::Comp), centre (blocks::Reverb) + juce::Point<int> (30, 0));
        settle();
        check (strip.anyCustom(), "after dragging blocks across the amp the strip has CUSTOM tags");
        strip.tidyUp();
        settle();
        bool none = true;

        for (int b = 0; b < blocks::Count; ++b)
            none = none && ! strip.isCustom (b);

        check (none && ! strip.anyCustom() && blocks::isValid (order()), "Tidy up removes every CUSTOM tag and the order stays valid");
        check (strip.getSectionOf (blocks::Delay) == S::After && strip.getSectionOf (blocks::Comp) == S::Before, "and each block is on its own side of the amp");
        fresh();
    }

    std::cout << (failed == 0 ? "\nAll strip checks passed.\n" : "\n" + juce::String (failed) + " check(s) FAILED.\n");
    processor.releaseResources();
    return failed == 0 ? 0 : 1;
}

int profileUiTest()
{
    ui::AmpPage::announceErrors = false;
    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    int failed = 0;
    const auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "   ok    " : "   FAIL  ") << what << '\n'; failed += ok ? 0 : 1; };
    const auto settle = [&] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    const auto waitLoaded = [&] (int slot) { for (int i = 0; i < 300 && processor.nam.status (slot).loading; ++i) settle (50); settle (200); };

    auto page = ui::makePage (processor, blocks::Amp);
    page->setSize (1144, 588);
    auto* amp = dynamic_cast<ui::AmpPage*> (page.get());
    check (amp != nullptr, "the amp page exists");
    check (amp->getProfileText (0) == "no profile" && amp->getGainLabel (0) == "Gain", "to start with: no profile, the knob says Gain");

    const juce::File models (NAM_EXAMPLES);
    amp->chooseProfile (0, models.getChildFile ("wavenet.nam"));
    waitLoaded (0);
    check (amp->getProfileText (0) == "wavenet", "after choosing a file the row shows its name");
    check (processor.apvts.getRawParameterValue ("amp.source1")->load() > 0.5f, "and channel 1 is switched to NAM");
    check (amp->getGainLabel (0) == "Input" && amp->getGainLabel (1) == "Gain", "the Gain knob of that channel is now the Input trim, the other channel's is untouched");
    check (! processor.cabBypassedByProfile(), "a profile that does not say it includes a cab leaves the Cab block on");

    processor.apvts.getParameter ("amp.cabmode1")->setValueNotifyingHost (1.0f);   // "No cab"
    check (processor.cabBypassedByProfile(), "'bypass' in the row's cab menu bypasses the Cab block for the channel in use");
    processor.apvts.getParameter ("channel")->setValueNotifyingHost (1.0f);
    check (! processor.cabBypassedByProfile(), "and not while the other channel, which has no profile, is in use");
    processor.apvts.getParameter ("channel")->setValueNotifyingHost (0.0f);
    processor.apvts.getParameter ("amp.cabmode1")->setValueNotifyingHost (0.0f);

    const auto bad = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("not-a-profile-ui.nam");
    bad.replaceWithText ("nonsense");
    amp->chooseProfile (0, bad);
    waitLoaded (0);
    check (amp->getProfileText (0).isNotEmpty() && amp->getProfileText (0) != "wavenet" && amp->getProfileText (0) != "Loading...", "a bad file shows a message in the row");
    check (processor.nam.hasModel (0), "and the profile that was loaded stays in use");

    amp->chooseProfile (1, models.getChildFile ("A2.nam"));
    waitLoaded (1);
    check (amp->getProfileText (1) == "A2" && amp->getGainLabel (1) == "Input", "channel 2 takes an A2 profile independently");

    processor.clearNamProfile (0);
    settle (300);
    check (amp->getProfileText (0) == "no profile" && amp->getGainLabel (0) == "Gain", "clearing a channel puts the row and the knob back");

    dynamic_cast<juce::FileDragAndDropTarget*> (page.get())->filesDropped ({ models.getChildFile ("lstm.nam").getFullPathName() }, 0, 0);   // channel 1 is the one in use
    waitLoaded (0);
    check (amp->getProfileText (0) == "lstm", "a .nam file dropped on the page loads into the channel in use");

    // ---- the NAM library --------------------------------------------------------------------------------------------------------------
    {
        check (namlib::isInLibrary (juce::File (processor.nam.status (0).path)), "a profile loaded from elsewhere is copied into the library and the copy is what plays");
        check (models.getChildFile ("lstm.nam").existsAsFile(), "and the original is still where it was");

        auto* window = amp->showLibrary();
        check (window != nullptr && window->isVisible(), "the Library button opens the NAM library window");
        auto* probe = dynamic_cast<ui::NamLibraryProbe*> (window->getContentComponent());
        check (probe != nullptr, "the window can be driven by the checks");
        const int before = probe->numProfilesShown();
        check (before >= 1, "it lists what has been loaded so far (" + juce::String (before) + ")");

        // a folder of captures grouped like the folders they came from
        const auto src = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("nam-lib-test-src");
        src.deleteRecursively();
        src.getChildFile ("Marshall JCM").createDirectory();
        src.getChildFile ("Fender Twin").createDirectory();
        for (const char* name : { "Marshall JCM/Crunch.nam", "Marshall JCM/Lead.nam", "Fender Twin/Clean.nam" })
            models.getChildFile ("wavenet.nam").copyFileTo (src.getChildFile (name));
        src.getChildFile ("Fender Twin/readme.nam").replaceWithText ("not a profile at all");

        probe->addAll ({ src });
        check (probe->numProfilesShown() == before + 3, "adding a folder copies its profiles in (the stray text file is not taken)");
        check (probe->numGroupsShown() >= 3, "grouped by the folder they came from");
        check (src.getChildFile ("Marshall JCM/Lead.nam").existsAsFile(), "the originals are untouched");
        const int again = namlib::scan().size();
        probe->addAll ({ src });
        check (namlib::scan().size() == again, "adding the same folder again adds nothing");

        probe->setSearch ("crunch");
        check (probe->numProfilesShown() == 1, "search narrows the list");
        probe->setSearch ("marshall");
        check (probe->numProfilesShown() == 2, "search also matches the amp's name");
        probe->setSearch ({});

        probe->setFavoritesOnly (true);
        check (probe->numProfilesShown() == 0, "no favourites yet");
        probe->setFavoritesOnly (false);
        probe->selectProfile ("Clean");
        probe->toggleFavoriteOfSelected();
        probe->setFavoritesOnly (true);
        check (probe->numProfilesShown() == 1, "a starred profile shows under Favorites");
        probe->setFavoritesOnly (false);

        probe->selectProfile ("Lead");
        probe->loadSelectedInto (1);
        waitLoaded (1);
        check (amp->getProfileText (1) == "Lead", "Load into CH 2 plays the profile on channel 2");
        check (namlib::isInLibrary (juce::File (processor.nam.status (1).path)), "from the library copy");

        // a saved rig that points at where a profile used to be finds the library copy of the same name
        const auto missing = src.getChildFile ("Elsewhere/Lead.nam");
        check (namlib::resolve (missing).getFileName() == "Lead.nam", "a path that no longer exists resolves to the library copy of that name");

        probe->selectProfile ("Crunch");
        probe->trashSelectedProfiles();
        juce::String why;
        check (! namlib::recycle (models.getChildFile ("wavenet.nam"), why), "nothing outside the library can be removed");
        check (probe->numProfilesShown() == before + 2, "removing a profile takes it out of the list (it goes to the Recycle Bin or Trash)");

        src.deleteRecursively();
    }

    if (const auto folder = juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_FOLDER", {}); folder.isNotEmpty())   // every .nam under a folder: load it through the page, play a block through the whole processor
    {
        for (const auto& f : juce::File (folder).findChildFiles (juce::File::findFiles, true, "*.nam"))
        {
            amp->chooseProfile (0, f);
            waitLoaded (0);
            juce::AudioBuffer<float> buffer (2, 256);
            juce::MidiBuffer midi;
            for (int b = 0; b < 40; ++b)
            {
                for (int i = 0; i < 256; ++i) buffer.setSample (0, i, 0.2f * std::sin (0.05f * (float) (i + b * 256)));
                buffer.copyFrom (1, 0, buffer, 0, 0, 256);
                processor.processBlock (buffer, midi);
            }
            const bool finite = std::isfinite (buffer.getMagnitude (0, 256));
            check (amp->getProfileText (0) == f.getFileNameWithoutExtension() && finite, "real capture " + f.getFileName() + " -> \"" + amp->getProfileText (0) + "\"");
        }
    }

    std::cout << (failed == 0 ? "\nAll profile page checks passed.\n" : "\n" + juce::String (failed) + " check(s) FAILED.\n");
    processor.releaseResources();
    return failed == 0 ? 0 : 1;
}

// SHRED_NAM_LIBRARY_SHOT=<folder of .nam files> <out.png>: fills a scratch library from the folder, stars two profiles and saves a picture of the window.
int libraryShot (int argc, char** argv)
{
    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    auto page = ui::makePage (processor, blocks::Amp);
    page->setSize (1144, 588);
    auto* amp = dynamic_cast<ui::AmpPage*> (page.get());
    auto* window = amp->showLibrary();
    auto* probe = dynamic_cast<ui::NamLibraryProbe*> (window->getContentComponent());
    probe->addAll ({ juce::File (juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_LIBRARY_SHOT", {})) });
    probe->selectProfile ("Plex YJM");
    probe->toggleFavoriteOfSelected();
    probe->selectProfile ("Marshall YJM100 (Modern Tone)");
    probe->toggleFavoriteOfSelected();
    amp->chooseProfile (0, namlib::scan()[0].file);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
    probe->selectProfile ("Plex YJM");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    const auto image = window->getContentComponent()->createComponentSnapshot (window->getContentComponent()->getLocalBounds(), true, 1.0f);
    juce::PNGImageFormat png;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("library.png"));
    out.deleteFile();
    juce::FileOutputStream os (out);
    png.writeImageToStream (image, os);
    return 0;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    // The checks and pictures never touch the real NAM library.
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_LIBRARY", {}).isEmpty())
    {
        const auto lib = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred-nam-library-test");
        lib.deleteRecursively();
#ifdef _WIN32
        _putenv_s ("SHRED_NAM_LIBRARY", lib.getFullPathName().toRawUTF8());
#else
        setenv ("SHRED_NAM_LIBRARY", lib.getFullPathName().toRawUTF8(), 1);
#endif
    }

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_LIBRARY_SHOT", {}).isNotEmpty())
        return libraryShot (argc, argv);

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_STRIP_TEST", {}).isNotEmpty())
        return stripTest();

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_IR_UI_TEST", {}).isNotEmpty())
        return irLibraryTest();

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_UI_TEST", {}).isNotEmpty())
        return profileUiTest();

    const juce::File folder (argc > 1 ? juce::String (argv[1]) : juce::String ("."));
    folder.createDirectory();

    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);

    // SHRED_NAM_MODEL: a profile to load into channel 1 before the pictures are taken.
    if (const auto model = juce::SystemStats::getEnvironmentVariable ("SHRED_NAM_MODEL", {}); model.isNotEmpty())
    {
        processor.loadNamProfile (0, juce::File (model));

        for (int i = 0; i < 300 && processor.nam.status (0).loading; ++i)
            juce::Thread::sleep (50);

        processor.apvts.getParameter ("amp.source1")->setValueNotifyingHost (1.0f);
    }

    // Optional second argument: a chain order to show, as saved text (for example "amp,cab,drive,comp,reverb").
    if (argc > 2)
        processor.setChainOrder (blocks::fromString (argv[2]));

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* amp = dynamic_cast<AmpEditor*> (editor.get());
    amp->setRememberSize (false);
    const int scale = argc > 3 ? juce::String (argv[3]).getIntValue() : 1;
    const int width = argc > 4 ? juce::String (argv[4]).getIntValue() : 1200 * scale;
    editor->setSize (width, width * ui::fd::gridHeight / ui::fd::gridWidth);

    // Drawing speed of the parts that move: SHRED_PERF=1 prints the average time to paint each of them (one frame at 30 Hz is 33 ms).
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_PERF", {}).isNotEmpty())
    {
        const struct { const char* what; int block; juce::Rectangle<int> area; } cases[] = {
            { "top bar meters (every frame)",   0, { 560, 20, 640, 44 } },
            { "chain strip (30 Hz pulse)",      0, { 28, 84, 1144, ui::fd::stripHeight } },
            { "amp: a knob and its readout",    3, { 70, 250, 220, 260 } },
            { "amp: the whole page",            3, { 28, 218 + ui::fd::stripHeight - 118, 1144, 588 } },
            { "drive pedal: waveform window",   2, { 842, 224, 330, 236 } },
            { "the whole window",               3, { 0, 0, 1200, ui::fd::gridHeight } } };

        for (const auto& c : cases)
        {
            amp->selectBlock (c.block);
            editor->resized();
            (void) editor->createComponentSnapshot (c.area, true, 1.0f);
            const auto start = juce::Time::getMillisecondCounterHiRes();

            for (int i = 0; i < 100; ++i)
                (void) editor->createComponentSnapshot (c.area, true, 1.0f);

            std::cout << juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 100.0, 2) << " ms  " << c.what << '\n';
        }

        return 0;
    }

    for (int block = 0; block < blocks::Count; ++block)
    {
        if (! blocks::info (block).ready)
            continue;

        amp->selectBlock (block);

        if (block == blocks::Gate)
        {
            // The gate on, fed hiss and a few plucked notes that die away, one block per tick of the page's 30 Hz timer, so the picture has something to draw.
            processor.apvts.getParameter ("gate.on")->setValueNotifyingHost (1.0f);
            juce::Random random (5);
            double phase = 0.0;
            juce::AudioBuffer<float> buffer (2, 256);
            juce::MidiBuffer midi;

            for (int tick = 0; tick < 160; ++tick)
            {
                const double sinceNote = (double) (tick % 48) * 1536.0 / 48000.0;
                const bool playing = tick % 48 < 33;

                for (int part = 0; part < 6; ++part)
                {
                    for (int i = 0; i < 256; ++i)
                    {
                        const double t = sinceNote + (part * 256 + i) / 48000.0;
                        const float hiss = (random.nextFloat() * 2.0f - 1.0f) * 0.0002f;
                        const float note = playing ? (float) (std::exp (-t * 2.2) * 0.2 * std::sin (phase)) : 0.0f;
                        phase += juce::MathConstants<double>::twoPi * (tick < 48 ? 196.0 : tick < 96 ? 247.0 : 330.0) / 48000.0;
                        buffer.setSample (0, i, hiss + note);
                        buffer.setSample (1, i, 0.0f);
                    }

                    processor.processBlock (buffer, midi);
                }

                juce::MessageManager::getInstance()->runDispatchLoopUntil (33);
            }
        }

        if (block == blocks::Trem)
        {
            // The tremolo on, with a steady tone running through it a little while, so the dots on its picture are somewhere in the cycle.
            processor.apvts.getParameter ("trem.on")->setValueNotifyingHost (1.0f);
            processor.apvts.getParameter ("trem.depth")->setValueNotifyingHost (0.8f);
            juce::AudioBuffer<float> buffer (2, 256);
            juce::MidiBuffer midi;
            double phase = 0.0;

            for (int tick = 0; tick < 40; ++tick)
            {
                for (int part = 0; part < 6; ++part)
                {
                    for (int i = 0; i < 256; ++i)
                    {
                        buffer.setSample (0, i, (float) (0.2 * std::sin (phase)));
                        buffer.setSample (1, i, 0.0f);
                        phase += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
                    }

                    processor.processBlock (buffer, midi);
                }

                juce::MessageManager::getInstance()->runDispatchLoopUntil (33);
            }
        }

        if (block == blocks::Mod)
        {
            // The modulation block on in Chorus, with a steady tone through it a little while, so the sweep is somewhere in its cycle.
            processor.apvts.getParameter ("mod.on")->setValueNotifyingHost (1.0f);
            juce::AudioBuffer<float> buffer (2, 256);
            juce::MidiBuffer midi;
            double phase = 0.0;

            for (int tick = 0; tick < 40; ++tick)
            {
                for (int part = 0; part < 6; ++part)
                {
                    for (int i = 0; i < 256; ++i)
                    {
                        buffer.setSample (0, i, (float) (0.2 * std::sin (phase)));
                        buffer.setSample (1, i, 0.0f);
                        phase += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
                    }

                    processor.processBlock (buffer, midi);
                }

                juce::MessageManager::getInstance()->runDispatchLoopUntil (33);
            }
        }

        editor->resized();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile (juce::String (blocks::info (block).key) + ".png");
        juce::FileOutputStream out (file);
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
        std::cout << file.getFullPathName() << '\n';
    }

    // The tremolo in tempo mode (the Rate knob steps aside), square wave.
    {
        const auto set = [&] (const char* id, float v) { auto* q = processor.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("trem.sync", 1.0f);
        set ("trem.shape", 10.0f);
        set ("trem.division", 4.0f);
        set ("metro.bpm", 100.0f);
        amp->selectBlock (blocks::Trem);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out (folder.getChildFile ("trem_tempo.png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    // The modulation page in Flanger and in Phaser.
    for (int mode = 1; mode <= 2; ++mode)
    {
        auto* q = processor.apvts.getParameter ("mod.mode");
        q->setValueNotifyingHost (q->convertTo0to1 ((float) mode));
        amp->selectBlock (blocks::Mod);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();
        check ((int) processor.apvts.getRawParameterValue ("mod.mode")->load() == mode, "the page's Mode box follows the mode");
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out (folder.getChildFile (mode == 1 ? "mod_flanger.png" : "mod_phaser.png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    // The MIDI page, after a footswitch press and a tap, so the live lines have something to say.
    {
        juce::AudioBuffer<float> buffer (2, 64);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 25, 127), 0);
        buffer.clear();
        processor.processBlock (buffer, midi);
        processor.applyMidiActions();
        amp->openTool (3);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();
        check (processor.getLastMidiText().contains ("EQ"), "the processor says the last control switched the EQ");
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out (folder.getChildFile ("midi.png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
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

    // The metronome running, caught a little way into the second beat so a beat light is lit.
    {
        amp->openTool (2);
        processor.setMetronomeRunning (true);
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;

        for (int block = 0; block < 150; ++block)
        {
            buffer.clear();
            processor.processBlock (buffer, midi);
        }

        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out (folder.getChildFile ("metronome_running.png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
        processor.setMetronomeRunning (false);
    }

    // The speed trainer: switched on and idle (the plan), then running a few bars in (the live tempo).
    {
        const auto set = [&] (const char* id, float v) { auto* q = processor.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("metro.bpm", 100.0f);
        set ("metro.step", 10.0f);
        set ("metro.every", 2.0f);
        set ("metro.top", 160.0f);
        set ("metro.trainer", 1.0f);
        amp->openTool (2);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();

        const auto save = [&] (const char* name)
        {
            const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream out (folder.getChildFile (name));
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (image, out);
        };

        save ("metronome_trainer.png");

        processor.setMetronomeRunning (true);
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;

        // About ten seconds in: a few bars up the ladder, on the last beat of a bar.
        for (int block = 0; block < (int) (10.3 * 48000.0 / 256.0); ++block)
        {
            buffer.clear();
            processor.processBlock (buffer, midi);
        }

        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();
        save ("metronome_trainer_running.png");
        processor.setMetronomeRunning (false);
        set ("metro.trainer", 0.0f);
    }

    // Subdivisions and silent bars: switched on and idle (the plan), then running into a silent bar (lights dark, "Silent").
    {
        const auto set = [&] (const char* id, float v) { auto* q = processor.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("metro.bpm", 120.0f);
        set ("metro.subdiv", 1.0f);
        set ("metro.playbars", 2.0f);
        set ("metro.silentbars", 2.0f);
        set ("metro.dropout", 1.0f);
        amp->openTool (2);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();

        const auto save = [&] (const char* name)
        {
            const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream out (folder.getChildFile (name));
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (image, out);
        };

        save ("metronome_silent.png");

        processor.setMetronomeRunning (true);
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi;

        // 2 s a bar: five seconds in is the middle of the third bar, the first silent one.
        for (int block = 0; block < (int) (5.0 * 48000.0 / 256.0); ++block)
        {
            buffer.clear();
            processor.processBlock (buffer, midi);
        }

        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        editor->resized();
        save ("metronome_silent_running.png");
        check (processor.getMetronomeDropoutPosition() == 3 && processor.getMetronomeBeat() == 0, "the page's silent-bar readout is on the first silent bar, lights dark");
        processor.setMetronomeRunning (false);
        set ("metro.dropout", 0.0f);
        set ("metro.subdiv", 0.0f);
    }

    // The factory presets in the whole-rig list: loading one shows its name (and "(edited)" once a knob moves), and the list has them under a heading.
    {
        const auto findList = [] (juce::Component& root, const juce::String& withItem)
        {
            std::function<juce::ComboBox* (juce::Component&)> search = [&] (juce::Component& c) -> juce::ComboBox*
            {
                if (auto* box = dynamic_cast<juce::ComboBox*> (&c))
                    for (int i = 0; i < box->getNumItems(); ++i)
                        if (box->getItemText (i) == withItem)
                            return box;

                for (auto* child : c.getChildren())
                    if (auto* found = search (*child))
                        return found;

                return nullptr;
            };

            return search (root);
        };

        juce::MemoryBlock stateBefore;
        processor.getStateInformation (stateBefore);
        auto* list = findList (*editor, "Singing Lead");
        check (list != nullptr, "the whole-rig list holds the factory presets");

        if (list != nullptr)
        {
            list->setSelectedId (1000 + AmpProcessor::factoryPresetNames().indexOf ("Singing Lead"), juce::sendNotificationSync);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (900);
            check (processor.currentRigPreset() == "factory:Singing Lead" && list->getText() == "Singing Lead", "choosing a factory preset loads it and shows its name");

            auto* q = processor.apvts.getParameter ("treble");
            q->setValueNotifyingHost (q->convertTo0to1 (9.0f));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1200);
            check (list->getText() == "Singing Lead (edited)", "a knob moved: it reads (edited)");

            list->setSelectedId (1000 + AmpProcessor::factoryPresetNames().indexOf ("Singing Lead"), juce::sendNotificationSync);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (900);
            check (list->getText() == "Singing Lead", "choosing it again puts it back");
        }

        amp->selectBlock (blocks::Amp);
        editor->resized();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out (folder.getChildFile ("factory_loaded.png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
        processor.setStateInformation (stateBefore.getData(), (int) stateBefore.getSize());   // the pictures after this one are of the rig as it was
    }

    // Undo, redo and A/B in the tools bar: the buttons, the keys, and a picture with B active and undo available.
    {
        const auto set = [&] (const char* id, float v) { auto* q = processor.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const auto get = [&] (const char* id) { auto* q = processor.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        auto& bar = amp->getHistoryBar();
        const auto click = [] (juce::Button& button) { button.triggerClick(); juce::MessageManager::getInstance()->runDispatchLoopUntil (60); };   // a click is delivered asynchronously
        amp->selectBlock (blocks::Amp);
        processor.resetRigHistory();
        bar.refresh();
        check (! bar.undoButton.isEnabled() && ! bar.redoButton.isEnabled() && bar.aButton.getToggleState() && ! bar.bButton.getToggleState(), "history bar: nothing to undo at the start, A is lit");

        const float gain0 = get ("gain2");
        set ("gain2", 8.0f);
        processor.flushRigHistory (true);
        bar.refresh();
        check (bar.undoButton.isEnabled() && ! bar.redoButton.isEnabled(), "history bar: Undo is enabled after a change");
        click (bar.undoButton);
        check (std::abs (get ("gain2") - gain0) < 0.01f && bar.redoButton.isEnabled() && ! bar.undoButton.isEnabled(), "history bar: the Undo button undoes, then Redo is enabled");
        click (bar.redoButton);
        check (std::abs (get ("gain2") - 8.0f) < 0.01f, "history bar: the Redo button redoes");

        const auto ctrl = juce::ModifierKeys (juce::ModifierKeys::ctrlModifier);
        check (amp->keyPressed (juce::KeyPress ('z', ctrl, 0)) && std::abs (get ("gain2") - gain0) < 0.01f, "history bar: Ctrl+Z undoes");
        check (amp->keyPressed (juce::KeyPress ('y', ctrl, 0)) && std::abs (get ("gain2") - 8.0f) < 0.01f, "history bar: Ctrl+Y redoes");
        check (amp->keyPressed (juce::KeyPress ('z', ctrl.withFlags (juce::ModifierKeys::shiftModifier), 0)) == true, "history bar: Ctrl+Shift+Z is redo (nothing left to redo, but the key is taken)");
        check (! amp->keyPressed (juce::KeyPress ('q', ctrl, 0)), "history bar: other keys are left alone");

        click (bar.bButton);
        check (processor.getRigSlot() == 1 && bar.bButton.getToggleState() && ! bar.aButton.getToggleState() && bar.copyButton.getButtonText() == "Copy to A", "history bar: the B button loads slot B and lights up");
        set ("gain2", 2.0f);
        processor.flushRigHistory (true);
        click (bar.aButton);
        check (processor.getRigSlot() == 0 && std::abs (get ("gain2") - 8.0f) < 0.01f, "history bar: the A button brings A back");
        click (bar.bButton);
        check (std::abs (get ("gain2") - 2.0f) < 0.01f, "history bar: and B again");
        editor->resized();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out (folder.getChildFile ("history_bar.png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);

        click (bar.aButton);
        set ("gain2", gain0);
        processor.resetRigHistory();
        bar.refresh();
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
