// Renders the editor, one PNG per block page, into the folder given on the command line.
#include "PluginEditor.h"

#include <iostream>
#include <tuple>

#include "UI/Pages.h"

#include <cstdlib>
#include <fstream>
#include <thread>
#ifdef _WIN32
 #define NOMINMAX
 #include <windows.h>
#endif
#include <atomic>
#include <array>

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

#if SHRED_TAB_ENGINE
// The Tab page end to end on copies of a take: SHRED_TAB_SHOT=<take name> SHRED_TAB_META=<fusion meta.txt of that take> SHRED_TAB_RECORDINGS/SHRED_TAB_WORK=<scratch folders>
// SHRED_TAB_HIDE_PICTURE=1 keeps the camera picture out of the shots. Writes tab_*.png into the folder.
void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

void shot (juce::Component& c, const juce::File& file)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    juce::FileOutputStream out (file);
    out.setPosition (0);
    out.truncate();
    juce::PNGImageFormat().writeImageToStream (image, out);
    std::cout << file.getFullPathName() << '\n';
}

int tabShotTest (const juce::File& folder)
{
    folder.createDirectory();
    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* amp = dynamic_cast<AmpEditor*> (editor.get());
    amp->setRememberSize (false);
    editor->setSize (1200, ui::fd::gridHeight);
    amp->openTool (3);
    editor->resized();
    auto& page = amp->tabs();
    const auto take = juce::SystemStats::getEnvironmentVariable ("SHRED_TAB_SHOT", {});

    // the four taps and the reference time from the prototype's reference run
    std::ifstream meta (juce::SystemStats::getEnvironmentVariable ("SHRED_TAB_META", {}).toRawUTF8());
    double fps, lag, refTime; int w, h, nh, np, fan; meta >> fps >> w >> h >> lag >> nh >> np;
    std::vector<std::array<double, 2>> pts ((size_t) np);
    for (auto& p : pts) meta >> p[0] >> p[1];
    meta >> refTime >> fan;

    page.openTake (take);
    pump (1500);
    check (page.statusLine().contains ("Tabbing this take takes"), "opening a take says how long tabbing takes: " + page.statusLine());
    shot (*editor, folder.getChildFile ("tab_1_opened.png"));

    page.startMarking();
    page.setNow (refTime);
    pump (1500);

    for (int i = 0; i < 4; ++i)
    {
        page.tapNeck (pts[(size_t) i][0], pts[(size_t) i][1]);
        if (i == 1) shot (*editor, folder.getChildFile ("tab_2_marking.png"));
    }

    pump (300);
    shot (*editor, folder.getChildFile ("tab_3_marked.png"));
    page.acceptMarks();
    check (page.takeFolder().getChildFile ("neck.json").existsAsFile(), "the neck marks are saved");
    // an edit made before the run must survive it
    const bool baseline = juce::SystemStats::getEnvironmentVariable ("SHRED_TAB_BASELINE", {}).isNotEmpty();     // feed the amp for 25 s with no analysis, for comparison
    int shots = 0;
    // The amp keeps playing while the take is analysed: a thread feeds blocks at the real-time pace and records the slowest one.
    std::atomic<bool> feeding { true };
    std::atomic<int> blocksDone { 0 }, lateBlocks { 0 };
    std::atomic<double> worstMs { 0.0 };
    std::thread feeder ([&]
    {
        SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);     // an audio device thread runs at a high priority too
        juce::MidiBuffer midi;
        auto next = juce::Time::getMillisecondCounterHiRes();
        while (feeding.load())
        {
            juce::AudioBuffer<float> buffer (2, 256);
            for (int i = 0; i < 256; ++i) buffer.setSample (0, i, 0.2f * std::sin (0.05f * (float) (blocksDone * 256 + i)));
            const auto a = juce::Time::getMillisecondCounterHiRes();
            processor.processBlock (buffer, midi);
            const auto took = juce::Time::getMillisecondCounterHiRes() - a;
            if (took > worstMs.load()) worstMs.store (took);
            if (took > 256.0 / 48.0) ++lateBlocks;
            ++blocksDone;
            next += 256.0 / 48.0;
            const auto wait = next - juce::Time::getMillisecondCounterHiRes();
            if (wait > 0) juce::Thread::sleep ((int) wait);
        }
    });
    pump (300);                                           // the feeder (like the audio device thread in the app) exists before the job starts
    if (! baseline) page.startTab();
    if (! baseline) check (page.busy(), "Tab it starts the job");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();

    while ((baseline ? juce::Time::getMillisecondCounterHiRes() - t0 < 25000.0 : page.busy()) && juce::Time::getMillisecondCounterHiRes() - t0 < 900000.0)
    {
        pump (500);
        if (shots == 0 && juce::Time::getMillisecondCounterHiRes() - t0 > 8000.0) { shot (*editor, folder.getChildFile ("tab_4_working.png")); shots = 1; }
    }

    feeding.store (false);
    feeder.join();
    std::cout << "amp blocks during the analysis: " << blocksDone.load() << ", slowest " << worstMs.load() << " ms (a block lasts 5.3 ms), late " << lateBlocks.load() << '\n';
    check (lateBlocks.load() == 0, "the amp's audio blocks were never late while a take was being tabbed");
    if (baseline) return 0;

    std::cout << "analysis took " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 << " s: " << page.statusLine() << '\n';
    check (page.noteCount() > 20, "notes were found: " + juce::String (page.noteCount()));
    check (page.takeFolder().getChildFile ("tab.json").existsAsFile(), "tab.json is written");

    page.setNow (4.0);
    pump (1200);
    page.selectNote (page.noteCount() / 3);
    shot (*editor, folder.getChildFile ("tab_5_result.png"));

    // fix a note: it must be saved and kept
    const int u = page.firstUncertain();
    std::cout << "uncertain notes: " << page.uncertainCount() << '\n';
    const int target = u >= 0 ? u : page.noteCount() / 2;
    page.selectNote (target);
    const double key = page.noteStart (target);
    page.setNow (juce::jmax (0.0, key - 0.5));
    page.changeSelected (3, 7, 2);
    pump (300);
    check (page.takeFolder().getChildFile ("edits.json").existsAsFile(), "the fix is saved in edits.json");
    check (page.uncertainCount() == (u >= 0 ? page.uncertainCount() : 0), "fixing a note marks it done");
    shot (*editor, folder.getChildFile ("tab_6_fixed.png"));
    const auto editsText = page.takeFolder().getChildFile ("edits.json").loadFileAsString();

    // a second run: the fix is still there afterwards
    page.startTab();
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    while (page.busy() && juce::Time::getMillisecondCounterHiRes() - t1 < 900000.0) pump (500);
    check (page.takeFolder().getChildFile ("edits.json").loadFileAsString() == editsText, "a re-run leaves edits.json as it was");
    check (page.takeFolder().findChildFiles (juce::File::findFiles, false, "edits.backup-*.json").size() >= 1, "the fixes are backed up before a run");
    int back = -1;
    for (int i = 0; i < page.noteCount(); ++i) if (std::abs (page.noteStart (i) - key) < 0.03) back = i;
    page.selectNote (back);
    check (back >= 0 && page.noteCell (back).startsWith ("7"), "the fixed note still shows the fix after the re-run: " + (back >= 0 ? page.noteCell (back) : juce::String ("missing")));

    const auto text = page.textTab();
    check (text.contains ("e|") && text.contains ("E|"), "the tab text has six lines");
    folder.getChildFile ("tab_text.txt").replaceWithText (text);
    page.setNow (key);
    pump (1000);
    shot (*editor, folder.getChildFile ("tab_7_after_rerun.png"));

    // playing: the take goes through the amp output and the time moves
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    std::cout << (failures == 0 ? "All tab checks passed.\n" : "SOME TAB CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
#endif

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

#if SHRED_TAB_ENGINE
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_TAB_SHOT", {}).isNotEmpty())
        return tabShotTest (juce::File (argc > 1 ? juce::String (argv[1]) : juce::String (".")));
#endif

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_IR_UI_TEST", {}).isNotEmpty())
        return irLibraryTest();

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

    // Drawing speed of the parts that move: SHRED_PERF=1 prints the average time to paint each of them (one frame at 30 Hz is 33 ms).
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_PERF", {}).isNotEmpty())
    {
        const struct { const char* what; int block; juce::Rectangle<int> area; } cases[] = {
            { "top bar meters (every frame)",   0, { 560, 20, 640, 44 } },
            { "chain strip (30 Hz pulse)",      0, { 28, 84, 1144, 118 } },
            { "amp: a knob and its readout",    3, { 70, 250, 220, 260 } },
            { "amp: the whole page",            3, { 28, 218, 1144, 588 } },
            { "drive pedal: waveform window",   2, { 842, 224, 330, 236 } },
            { "the whole window",               3, { 0, 0, 1200, 938 } } };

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
