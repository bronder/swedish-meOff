// Renders the stage screen: the main screen, then a pedal, the amp, the cab, the EQ and the tuner opened large over it. One PNG each.
#include "PluginEditor.h"
#include "UI/RecordWindow.h"
#include "UI/Pages.h"
#include "NamLibrary.h"
#include "Tone3000.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include "UI/Stage.h"

#include <iostream>
#include <map>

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

// The offscreen editor is never "showing": a control counts as visible when it and its parents up to the editor are.
bool visibleInEditor (juce::Component* c)
{
    for (; c != nullptr && dynamic_cast<juce::AudioProcessorEditor*> (c) == nullptr; c = c->getParentComponent())
        if (! c->isVisible())
            return false;

    return c != nullptr;
}

void settle (int ms = 120) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    // SHRED_IMPORT_PACKS=<folder>: copies every .nam under the folder into the real NAM library (TONE3000 pack folders keep their creator, licence and type), then stops.
    if (const auto packs = juce::SystemStats::getEnvironmentVariable ("SHRED_IMPORT_PACKS", {}); packs.isNotEmpty())
    {
        int already = 0;
        const int added = namlib::importFolder (juce::File (packs), already);
        std::cout << "imported " << added << ", already there " << already << "; library now has " << namlib::scan().size() << " profiles\n";
        return 0;
    }

    // SHRED_T3K_FACE_SHOT=<out.png>: the NAM unit's display with a profile that came from TONE3000 (a copy of one real profile, a made-up note and a made-up picture in a temp folder).
    if (const auto outPath = juce::SystemStats::getEnvironmentVariable ("SHRED_T3K_FACE_SHOT", {}); outPath.isNotEmpty())
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_t3k_face");
        folder.deleteRecursively();
        folder.createDirectory();
        _putenv_s ("SHRED_NAM_LIBRARY", folder.getFullPathName().toRawUTF8());   // the profile is already "in the library": nothing is copied anywhere real
        const auto source = juce::File (juce::SystemStats::getEnvironmentVariable ("SHRED_T3K_FACE_MODEL", {}));
        const auto model = folder.getChildFile ("Face Test.nam");
        source.copyFileTo (model);
        model.withFileExtension ("t3k.json").replaceWithText ("{\"creator\":\"Tester\",\"title\":\"Face Test Amp\",\"license\":\"t3k\",\"tone_id\":\"1\"}");
        juce::Image picture (juce::Image::RGB, 120, 120, true);
        {
            juce::Graphics g (picture);
            g.setGradientFill (juce::ColourGradient (juce::Colours::darkorange, 0, 0, juce::Colours::darkred, 120, 120, false));
            g.fillAll();
            g.setColour (juce::Colours::white);
            g.drawEllipse (30, 30, 60, 60, 4.0f);
        }
        {
            juce::FileOutputStream out (tone3000::imageFor (model));
            juce::PNGImageFormat().writeImageToStream (picture, out);
        }
        auto faceProcessor = std::make_unique<AmpProcessor>();
        faceProcessor->setPlayConfigDetails (1, 2, 48000.0, 256);
        faceProcessor->loadNamProfile (0, model);

        for (int i = 0; i < 40 && ! faceProcessor->nam.status (0).loaded; ++i)
            settle (250);

        ui::NamFace face (*faceProcessor, [] (int, const juce::File&) {});
        face.setSize (1100, 200);
        settle (400);
        std::cout << "t3k face: picture readable " << juce::ImageFileFormat::loadFrom (tone3000::imageFor (model)).isValid() << ", ";
        std::cout << "t3k face: loaded " << faceProcessor->nam.status (0).loaded << '\n';
        save (face, juce::File (outPath), 1.0f);
        return 0;
    }

    // SHRED_REAL_LIBRARY_SHOT=<out.png> [SHRED_SHOT_SECTION=n SHRED_SHOT_FOLDER=name]: a picture of the real library window (nothing in it is changed), and how long a scan takes.
    if (const auto outPath = juce::SystemStats::getEnvironmentVariable ("SHRED_REAL_LIBRARY_SHOT", {}); outPath.isNotEmpty())
    {
        auto realProcessor = std::make_unique<AmpProcessor>();   // on the heap: it is too big for main's stack frame
        auto& processor = *realProcessor;
        processor.setPlayConfigDetails (1, 2, 48000.0, 256);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int n = namlib::scan().size();
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        namlib::scan();
        const auto t2 = juce::Time::getMillisecondCounterHiRes();
        std::cout << "scan of " << n << " profiles: first " << juce::String (t1 - t0, 0) << " ms, again " << juce::String (t2 - t1, 0) << " ms\n";
        {
            std::map<juce::String, int> perGain, perHow;
            for (const auto& e : namlib::scan())
                if (e.gear == "amp" || e.gear == "ampcab")
                {
                    ++perGain[e.gain.isEmpty() ? juce::String ("Not sorted") : e.gain];
                    ++perHow[e.gainHow];
                }
            for (const auto& kv : perGain) std::cout << "gain folder " << kv.first << ": " << kv.second << "\n";
            for (const auto& kv : perHow) std::cout << "  decided by " << kv.first << ": " << kv.second << "\n";
            int local = 0, labelled = 0, withTone = 0;
            for (const auto& e : namlib::scan()) { const bool copy = e.licence.contains ("ToneGrid local copy"); local += copy; labelled += (copy && e.amp.contains ("ToneGrid")); withTone += (copy && e.toneId.isNotEmpty()); }
            std::cout << "ToneGrid local copies: " << local << ", with the label still in the folder name " << labelled << ", counted as an installed pack " << withTone << "\n";
        }
        auto lib = ui::makeNamLibraryWindow (processor, [] (int, const juce::File&) {}, [] { return 0; });
        auto* c = lib->getContentComponent();
        settle (400);

        if (auto* probe = dynamic_cast<ui::NamLibraryProbe*> (c))
            probe->showSection (juce::SystemStats::getEnvironmentVariable ("SHRED_SHOT_SECTION", "0").getIntValue(), juce::SystemStats::getEnvironmentVariable ("SHRED_SHOT_FOLDER", {}));

        settle (400);
        save (*c, juce::File (outPath), 1.0f);
        if (juce::SystemStats::getEnvironmentVariable ("SHRED_SHOT_RECOMMENDED", {}).isNotEmpty())
        {
            auto rec = ui::makeRecommendedPacksWindow (processor, [] (const juce::String&, bool) {}, [] { return juce::String(); });
            settle (800);
            save (*rec->getContentComponent(), juce::File (outPath).withFileExtension ("recommended.png"), 1.0f);
        }
        return 0;
    }

    // The pictures never touch the real NAM library: it is pointed at a folder of fake profiles of every kind.
    const auto libraryFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_stage_shot_library");
    libraryFolder.deleteRecursively();
    {
        const auto fake = [&] (const char* folder, const char* name, const char* gearType, const char* noteGear)
        {
            const auto dir = libraryFolder.getChildFile (folder);
            dir.createDirectory();
            const auto f = dir.getChildFile (name);
            f.replaceWithText (juce::String ("{\"version\":\"0.5.4\",\"metadata\":{\"name\":\"x\"") + (gearType[0] ? juce::String (",\"gear_type\":\"") + gearType + "\"" : juce::String()) + "},\"architecture\":\"WaveNet\",\"config\":{},\"weights\":[0.1,0.2]}");
            if (noteGear[0]) f.withFileExtension ("t3k.json").replaceWithText (juce::String ("{\"creator\":\"Maker\",\"gear\":\"") + noteGear + "\"}");
        };
        fake ("Marshall JCM800", "crunch.nam", "amp_cab", "");
        fake ("Marshall JCM800", "clean.nam", "amp", "");
        fake ("Fender Deluxe", "rig.nam", "", "full-rig");
        fake ("Tube Screamer", "od.nam", "pedal", "");
        fake ("Mystery Box", "who.nam", "", "");
        fake ("Studio Thing", "desk.nam", "studio", "");
    }
    _putenv_s ("SHRED_NAM_LIBRARY", libraryFolder.getFullPathName().toRawUTF8());
    const auto irFolderForShots = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_stage_shot_irs");
    irFolderForShots.deleteRecursively();
    _putenv_s ("SHRED_IR_FOLDER", irFolderForShots.getFullPathName().toRawUTF8());
    const auto presetFolderForShots = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_shots_presets");
    presetFolderForShots.deleteRecursively();
    _putenv_s ("SHRED_PRESET_FOLDER", presetFolderForShots.getFullPathName().toRawUTF8());   // the checks never touch the real presets
    const auto windowFolderForShots = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_stage_shot_windows");
    windowFolderForShots.deleteRecursively();
    windowFolderForShots.createDirectory();
    _putenv_s ("SHRED_WINDOW_FOLDER", windowFolderForShots.getFullPathName().toRawUTF8());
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

    // "recorder" as the fourth argument: only the Recorder page, with made-up takes on the tracks.
    if (argc > 4 && juce::String (argv[4]) == "recorder")
    {
        amp->showTab (0);
        amp->openTool (4);
        amp->getRecorderPanel().fillForPicture (true);
        settle (400);
        save (*editor, folder.getChildFile ("recorder.png"), scale);
        return 0;
    }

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

    // Color turned up (Tube at 6), on the built-in head and the NAM unit.
    {
        const auto set = [&] (const char* id, float v) { auto* q = processor.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("color.mode", 1.0f);
        set ("color.amount", 6.0f);
        amp->showTab (1);
        settle();
        save (*editor, folder.getChildFile ("amp_color.png"), scale);
        set ("color.mode", 2.0f);
        set ("color.amount", 3.0f);
        settle();
        save (*editor, folder.getChildFile ("amp_color_exciter.png"), scale);
        set ("color.mode", 0.0f);
        set ("color.amount", 0.0f);
        settle();
    }

    // A pedal's own page, and a tool, open over the tab.
    amp->showTab (0);

    for (int block : { (int) blocks::Amp, (int) blocks::Gate, (int) blocks::Comp, (int) blocks::Boost, (int) blocks::Drive, (int) blocks::Trem, (int) blocks::Chorus, (int) blocks::Flanger, (int) blocks::Mod, (int) blocks::Delay, (int) blocks::Reverb })
    {
        amp->selectBlock (block);
        settle();
        save (*editor, folder.getChildFile (juce::String (blocks::info (block).shortName).toLowerCase() + "_page.png"), scale);

        if (block == blocks::Chorus)
        {
            // The Chorus page with the pedal on and a type picked: the response picture follows the type (Triple, then Wide with Tone 4).
            const auto setP = [&] (const char* id, float v) { auto* q = processor.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            setP ("chorus.on", 1.0f);
            setP ("chorus.type", 2.0f);
            settle();
            save (*editor, folder.getChildFile ("chorus_triple_page.png"), scale);
            setP ("chorus.type", 4.0f);
            setP ("chorus.tone", 4.0f);
            settle();
            save (*editor, folder.getChildFile ("chorus_wide_tone_page.png"), scale);
            setP ("chorus.type", 0.0f);
            setP ("chorus.tone", 10.0f);
            setP ("chorus.on", 0.0f);
            settle();
        }

        amp->closeOverlay();
    }

    amp->openTool (1);
    settle();
    save (*editor, folder.getChildFile ("tuner.png"), scale);
    amp->closeOverlay();
    for (int tool : { 2, 3 })
    {
        amp->openTool (tool);
        settle();
        save (*editor, folder.getChildFile (juce::String (tool == 2 ? "metronome" : "midi") + ".png"), scale);
        amp->closeOverlay();
    }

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
        std::vector<juce::Component*> bar;
        find (find, amp, "Source bar", bar);
        std::cout << "source bar present: " << (bar.size() == 1 ? "ok" : "FAIL") << " (source before " << src0 << ")\n";
    }

    // The strip's NAM buttons with a real profile in each channel: click Built-in -> NAM -> Built-in and measure what the processor outputs.
    {
        const juce::File dir (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads/NAM"));
        const auto one = dir.getChildFile ("Marshall JMP Superlead 100W 1959/Marshall JMP Superlead 100W 1959.nam");
        const auto two = dir.getChildFile ("Marshall YJM100/Marshall YJM100 (Boost off, P. 4, B. 0, M. 6, T. 5, Volume I at 10).nam");
        processor.loadNamProfile (0, one);
        processor.loadNamProfile (1, two);

        for (int i = 0; i < 40 && ! (processor.nam.status (0).loaded && processor.nam.status (1).loaded); ++i)
            settle (250);

        std::cout << "profiles loaded: " << processor.nam.status (0).loaded << " " << processor.nam.status (1).loaded << '\n';
        amp->showTab (1);
        settle();

        std::vector<juce::Component*> bar;
        const auto walk = [&] (auto&& self, juce::Component* c) -> void
        {
            if (c->getTitle() == "Source bar") bar.push_back (c);
            for (auto* ch : c->getChildren()) self (self, ch);
        };
        walk (walk, amp);

        // A click on the bar: channel 0/1, source built-in (0) or NAM (1).
        const auto clickBar = [&] (int ch, int side)
        {
            if (bar.empty()) return;
            const float x = (float) ch * 588.0f + 160.0f + (float) side * 194.0f + 97.0f;
            const auto src = juce::Desktop::getInstance().getMainMouseSource();
            const juce::Point<float> pos { x, 23.0f };
            bar[0]->mouseDown (juce::MouseEvent (src, pos, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, bar[0], bar[0], juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false));
            settle (700);
        };

        const auto level = [&] (int channel)
        {
            if (auto* p = processor.apvts.getParameter ("channel")) p->setValueNotifyingHost (channel == 1 ? 1.0f : 0.0f);
            double sum = 0.0; double zc = 0.0; int n = 0;
            juce::Random rnd (7);

            for (int b = 0; b < 400; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                for (int i = 0; i < 256; ++i)
                {
                    const float x = 0.2f * std::sin ((float) (b * 256 + i) * 0.0612f) + 0.05f * (rnd.nextFloat() - 0.5f);
                    buf.setSample (0, i, x); buf.setSample (1, i, x);
                }
                juce::MidiBuffer midi;
                processor.processBlock (buf, midi);
                if (b >= 200) for (int i = 0; i < 256; ++i) { const float y = buf.getSample (0, i); sum += (double) y * y; ++n; if (i > 0 && (y > 0) != (buf.getSample (0, i - 1) > 0)) zc += 1; }
            }
            return std::pair<double, double> { std::sqrt (sum / n), zc / n };
        };

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto param = ch == 0 ? "amp.source1" : "amp.source2";
            const auto setBtn = [&] (bool wantNam) { clickBar (ch, wantNam ? 1 : 0); };
            setBtn (false);
            const auto a = level (ch);
            const float srcA = processor.apvts.getRawParameterValue (param)->load();
            const bool gold0 = ! amp->isShowingNamUnit();
            setBtn (true);
            const bool nam1Shown = amp->isShowingNamUnit() && gold0;
            save (*editor, folder.getChildFile (ch == 0 ? "nam_ch1.png" : "nam_ch2.png"), scale);
            if (ch == 0)
            {
                // What the TONE3000 flow says is shown on the NAM unit itself (the Stage), with the button turned into Cancel.
                std::function<ui::NamFace* (juce::Component&)> find = [&find] (juce::Component& c) -> ui::NamFace*
                {
                    if (auto* f = dynamic_cast<ui::NamFace*> (&c)) return f;
                    for (auto* child : c.getChildren()) if (auto* r = find (*child)) return r;
                    return nullptr;
                };

                if (auto* face = find (*editor))
                {
                    face->setBrowseStatus ("Opening TONE3000 in your browser...", true);
                    save (*editor, folder.getChildFile ("nam_browsing.png"), scale);
                    face->setBrowseStatus ({}, false);
                }
            }
            const auto b = level (ch);
            const float srcB = processor.apvts.getRawParameterValue (param)->load();
            setBtn (false);
            const bool nam2Shown = amp->isShowingNamUnit();
            const auto c = level (ch);
            const float srcC = processor.apvts.getRawParameterValue (param)->load();
            std::cout << "channel " << ch + 1 << ": unit shown while on NAM: " << (nam1Shown ? "NAM" : "gold") << " / after back: " << (nam2Shown ? "NAM" : "gold") << ";  source " << srcA << " -> " << srcB << " -> " << srcC
                      << "   rms " << a.first << " / " << b.first << " / " << c.first
                      << "   zero-crossing rate " << a.second << " / " << b.second << " / " << c.second
                      << ((srcA < 0.5f && srcB > 0.5f && srcC < 0.5f && std::abs (a.first - b.first) > 0.002 && std::abs (a.first - c.first) < 0.002 * 3) ? "  ok" : "  CHECK") << (nam1Shown && ! nam2Shown ? "   picture ok" : "   PICTURE CHECK") << '\n';
        }

        processor.clearNamProfile (0);
        processor.clearNamProfile (1);
        clickBar (0, 1);
        save (*editor, folder.getChildFile ("nam_empty.png"), scale);
        clickBar (0, 0);
        save (*editor, folder.getChildFile ("builtin_ch1.png"), scale);

        if (auto* p = processor.apvts.getParameter ("channel")) p->setValueNotifyingHost (0.0f);
        processor.clearNamProfile (0);
        processor.clearNamProfile (1);
        settle();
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


    // The pedals' own looks: every pedal on, a different width each, every control reachable and working, at a big and a small window.
    {
        for (int b : { (int) blocks::Gate, (int) blocks::Comp, (int) blocks::Boost, (int) blocks::Drive, (int) blocks::Trem, (int) blocks::Chorus, (int) blocks::Flanger, (int) blocks::Mod, (int) blocks::Delay, (int) blocks::Reverb })
            if (auto* p = processor.apvts.getParameter (blocks::info (b).onId))
                p->setValueNotifyingHost (1.0f);

        processor.setChainOrder (blocks::defaultOrder());   // gate, comp, boost, drive, amp, cab, eq, trem, mod, delay, reverb
        amp->showTab (0);
        settle();
        save (*editor, folder.getChildFile ("pedals_pre.png"), scale);
        amp->showTab (4);
        settle();
        save (*editor, folder.getChildFile ("pedals_post.png"), scale);

        // The big type selectors that open from each pedal's type name (Down arrow opens it).
        {
            const auto openSelector = [&] (int tab, const char* title, const char* file)
            {
                amp->showTab (tab);
                settle();
                std::function<juce::Component* (juce::Component&)> find = [&] (juce::Component& c) -> juce::Component*
                {
                    if (c.getTitle() == title && visibleInEditor (&c)) return &c;
                    for (auto* k : c.getChildren()) if (auto* r = find (*k)) return r;
                    return nullptr;
                };

                if (auto* c = find (*editor))
                {
                    const bool handled = c->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
                    std::cout << title << " handled " << handled << " modal " << juce::ModalComponentManager::getInstance()->getNumModalComponents() << "\n";
                    auto& desktop = juce::Desktop::getInstance();
                    std::cout << title << " selector: found " << typeid (*c).name() << " " << c->getWidth() << "x" << c->getHeight() << ", " << desktop.getNumComponents() << " windows\n";

                    for (int i = 0; i < desktop.getNumComponents(); ++i)
                        if (auto* w = desktop.getComponent (i))
                            if (w != editor.get() && w->getWidth() > 20 && w->getWidth() < 700)
                                save (*w, folder.getChildFile (juce::String (file) + ".png"), scale);

                    juce::Desktop::getInstance().getComponent (0);
                    for (int i = desktop.getNumComponents() - 1; i >= 0; --i)
                        if (auto* w = desktop.getComponent (i))
                            if (dynamic_cast<juce::CallOutBox*> (w) != nullptr)
                                w->exitModalState (0);

                    settle (200);
                }
                else
                    std::cout << "FAIL: no " << title << " found\n";
            };

            for (int b : { (int) blocks::Chorus, (int) blocks::Reverb, (int) blocks::Delay })
                if (auto* p = processor.apvts.getParameter (blocks::info (b).onId)) p->setValueNotifyingHost (1.0f);
            openSelector (4, "Reverb type", "selector_reverb");
            openSelector (4, "Delay type", "selector_delay");
            openSelector (4, "Chorus type", "selector_chorus");
        }

        std::vector<juce::Component*> all;
        const auto walk = [&] (auto&& self, juce::Component* c) -> void
        {
            all.push_back (c);
            for (auto* ch : c->getChildren()) self (self, ch);
        };

        // Every pedal's footswitch flips its own on/off parameter (and back); the page it is on is shown first.
        int footOk = 0, footTotal = 0;

        for (int b : { (int) blocks::Gate, (int) blocks::Comp, (int) blocks::Boost, (int) blocks::Drive })
        {
            amp->showTab (0);
            settle();
            all.clear();
            walk (walk, amp);

            for (auto* c : all)
                if (c->getTitle() == juce::String (blocks::info (b).name) + " on or off" && visibleInEditor (c))
                {
                    auto* button = dynamic_cast<juce::Button*> (c);
                    auto* param = processor.apvts.getRawParameterValue (blocks::info (b).onId);
                    const float before = param->load();
                    button->triggerClick();
                    settle (60);
                    const bool flipped = (param->load() > 0.5f) != (before > 0.5f);
                    button->triggerClick();
                    settle (60);
                    ++footTotal;
                    footOk += (flipped && (param->load() > 0.5f) == (before > 0.5f)) ? 1 : 0;
                }
        }

        for (int b : { (int) blocks::Trem, (int) blocks::Chorus, (int) blocks::Flanger, (int) blocks::Mod, (int) blocks::Delay, (int) blocks::Reverb })
        {
            amp->showTab (4);
            settle();
            all.clear();
            walk (walk, amp);

            for (auto* c : all)
                if (c->getTitle() == juce::String (blocks::info (b).name) + " on or off" && visibleInEditor (c))
                {
                    auto* button = dynamic_cast<juce::Button*> (c);
                    auto* param = processor.apvts.getRawParameterValue (blocks::info (b).onId);
                    const float before = param->load();
                    button->triggerClick();
                    settle (60);
                    const bool flipped = (param->load() > 0.5f) != (before > 0.5f);
                    button->triggerClick();
                    settle (60);
                    ++footTotal;
                    footOk += (flipped && (param->load() > 0.5f) == (before > 0.5f)) ? 1 : 0;
                }
        }

        std::cout << "pedal footswitches: " << footOk << " of " << footTotal << (footOk == 10 && footTotal == 10 ? " ok" : " FAIL") << '\n';

        // The delay's second switch (tempo mode) and the modulation selector (a click on each of the three lamps).
        amp->showTab (4);
        settle();
        all.clear();
        walk (walk, amp);
        bool tempoOk = false, modOk = false, modSelectorFound = false;

        for (auto* c : all)
        {
            if (c->getTitle() == "Delay tempo mode" && visibleInEditor (c))
            {
                auto* sync = processor.apvts.getRawParameterValue ("delay.sync");
                const float before = sync->load();
                dynamic_cast<juce::Button*> (c)->triggerClick();
                settle (60);
                tempoOk = (sync->load() > 0.5f) != (before > 0.5f);
                save (*editor, folder.getChildFile ("pedals_post_tempo.png"), scale);
                dynamic_cast<juce::Button*> (c)->triggerClick();
                settle (60);
            }

            if (c->getTitle() == "Modulation type")
                modSelectorFound = true;   // the old three-way selector is gone: chorus, flanger and phaser are pedals of their own
        }

        modOk = ! modSelectorFound;
        std::cout << "delay tempo switch: " << (tempoOk ? "ok" : "FAIL") << "   no modulation selector: " << (modOk ? "ok" : "FAIL") << '\n';

        // All eight on one side of the amp, at the biggest and at a small window: every card inside the board, none on top of another.
        for (int widthTest : { width, 760 })
        {
            editor->setSize (widthTest, widthTest * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();

            for (int b : { (int) blocks::Gate, (int) blocks::Comp, (int) blocks::Boost, (int) blocks::Drive, (int) blocks::Trem, (int) blocks::Chorus, (int) blocks::Flanger, (int) blocks::Mod, (int) blocks::Delay, (int) blocks::Reverb })
                processor.setChainOrder (blocks::moved (processor.getChainOrder(), b, blocks::Amp));

            amp->showTab (0);
            settle (250);
            auto& board = amp->getBoard();
            bool inside = true, apart = true;
            juce::Rectangle<int> last;
            const auto area = board.getLocalBounds();
            std::vector<juce::Rectangle<int>> rects;

            for (int b : { (int) blocks::Gate, (int) blocks::Comp, (int) blocks::Boost, (int) blocks::Drive, (int) blocks::Trem, (int) blocks::Chorus, (int) blocks::Flanger, (int) blocks::Mod, (int) blocks::Delay, (int) blocks::Reverb })
                rects.push_back (board.getCardBounds (b));

            for (size_t i = 0; i < rects.size(); ++i)
            {
                inside = inside && ! rects[i].isEmpty() && area.contains (rects[i]);

                for (size_t j = i + 1; j < rects.size(); ++j)
                    apart = apart && ! rects[i].intersects (rects[j]);
            }

            std::cout << "all eight before the amp at width " << widthTest << ": inside " << (inside ? "ok" : "FAIL") << ", apart " << (apart ? "ok" : "FAIL") << '\n';
            save (*editor, folder.getChildFile ("pedals_pre_all_" + juce::String (widthTest) + ".png"), scale);
        }

        editor->setSize (width, width * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        processor.setChainOrder (blocks::defaultOrder());
        settle();
    }


    // The reverb's Shimmer: a long tail with Shimmer at its strongest must die away (no runaway), stay finite, and run in real time at a 64-sample buffer.
    // With SHRED_DRY_WAV (a dry guitar take) and SHIMMER_CLIPS (a folder) it also writes level-matched listening clips.
    {
        const auto setKnob = [&] (const char* id, float value)
        {
            if (auto* p = processor.apvts.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (value));
        };

        const auto restart = [&]
        {
            processor.releaseResources();
            processor.setPlayConfigDetails (1, 2, 48000.0, 64);
            processor.prepareToPlay (48000.0, 64);
        };

        const auto rig = [&] (float shimmer)
        {
            setKnob ("reverb.on", 1.0f);
            setKnob ("room", 5.0f);
            setKnob ("reverb.decay", 6.0f);
            setKnob ("reverb.size", 5.5f);
            setKnob ("reverb.tone", 5.0f);
            setKnob ("reverb.shimmer", shimmer);
            setKnob ("channel", 1.0f);
        };

        // Run `input` (mono, 48 kHz) through the processor in 64-sample blocks; returns the stereo output and the time it took.
        const auto run = [&] (const std::vector<float>& input, double& seconds)
        {
            juce::AudioBuffer<float> out (2, (int) input.size());
            juce::AudioBuffer<float> block (2, 64);
            juce::MidiBuffer midi;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();

            for (size_t at = 0; at + 64 <= input.size(); at += 64)
            {
                block.clear();
                for (int i = 0; i < 64; ++i)
                    block.setSample (0, i, input[at + (size_t) i]);

                processor.processBlock (block, midi);

                for (int c = 0; c < 2; ++c)
                    out.copyFrom (c, (int) at, block, c, 0, 64);
            }

            seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
            return out;
        };

        const auto rmsOf = [] (const juce::AudioBuffer<float>& b, double from, double to)
        {
            double sum = 0.0; int n = 0;
            for (int i = (int) (from * 48000.0); i < juce::jmin (b.getNumSamples(), (int) (to * 48000.0)); ++i, ++n)
                sum += (double) b.getSample (0, i) * b.getSample (0, i);
            return std::sqrt (sum / juce::jmax (1, n));
        };

        // A burst, then twelve seconds of silence, with the longest, biggest room and Shimmer at 10.
        std::vector<float> burst (48000 * 14, 0.0f);
        juce::Random rnd (7);
        for (int i = 0; i < 6000; ++i)
            burst[(size_t) i] = 0.3f * std::sin ((float) i * 0.07f) * (rnd.nextFloat() * 0.4f + 0.6f);

        double secs = 0.0, secsOff = 0.0;
        restart();
        rig (10.0f);
        setKnob ("reverb.decay", 10.0f);
        setKnob ("reverb.size", 10.0f);
        setKnob ("room", 10.0f);
        const auto tail = run (burst, secs);
        double peak = 0.0;
        for (int i = 0; i < tail.getNumSamples(); ++i) peak = juce::jmax (peak, (double) std::abs (tail.getSample (0, i)));
        const double early = rmsOf (tail, 3.0, 6.0), late = rmsOf (tail, 10.0, 13.0);
        std::cout << "shimmer 10, longest tail: peak " << peak << ", rms 3-6 s " << early << ", 10-13 s " << late
                  << (std::isfinite (peak) && peak < 1.5 && late < early ? "  ok (dies away)" : "  FAIL (does not die away)") << '\n';

        restart();
        rig (0.0f);
        run (burst, secsOff);
        restart();
        rig (10.0f);
        run (burst, secs);
        std::cout << "shimmer cost at a 64-sample buffer: off " << (secsOff / 14.0 * 100.0) << " % of real time, shimmer 10 " << (secs / 14.0 * 100.0) << " %\n";

        for (int vo : { 0, 1, 2, 3 })
        {
            processor.setShimmerVoicing (vo);
            restart();
            rig (10.0f);
            setKnob ("reverb.decay", 10.0f);
            setKnob ("reverb.size", 10.0f);
            setKnob ("room", 10.0f);
            double sv = 0.0;
            const auto tl = run (burst, sv);
            double pk = 0.0;
            for (int i = 0; i < tl.getNumSamples(); ++i) pk = juce::jmax (pk, (double) std::abs (tl.getSample (0, i)));
            const double e1 = rmsOf (tl, 3.0, 6.0), l1 = rmsOf (tl, 10.0, 13.0);
            std::cout << "voicing " << vo << " shimmer 10 longest tail: peak " << pk << ", rms 3-6 s " << e1 << ", 10-13 s " << l1 << ", cost " << (sv / 14.0 * 100.0) << " %"
                      << (std::isfinite (pk) && pk < 1.5 && l1 < e1 ? "  ok" : "  FAIL (does not die away)") << '\n';
        }

        // The shimmer's own knobs, at every corner of their range, with the longest tail: each must still die away.
        {
            int worst = 0; double worstPeak = 0.0, worstLate = 0.0, worstEarly = 1.0;
            bool allOk = true;

            for (int combo = 0; combo < 16; ++combo)
            {
                restart();
                rig (10.0f);
                setKnob ("reverb.decay", 10.0f);
                setKnob ("reverb.size", 10.0f);
                setKnob ("room", 10.0f);
                setKnob ("reverb.shdelay", (combo & 1) ? 10.0f : 0.0f);
                setKnob ("reverb.shswell", (combo & 2) ? 10.0f : 0.0f);
                setKnob ("reverb.shtone",  (combo & 4) ? 10.0f : 0.0f);
                setKnob ("reverb.shlow",   (combo & 8) ? 10.0f : 0.0f);
                double sv = 0.0;
                const auto tl = run (burst, sv);
                double pk = 0.0;
                for (int i = 0; i < tl.getNumSamples(); ++i) pk = juce::jmax (pk, (double) std::abs (tl.getSample (0, i)));
                const double e1 = rmsOf (tl, 3.0, 6.0), l1 = rmsOf (tl, 10.0, 13.0);
                const bool ok = std::isfinite (pk) && pk < 1.5 && l1 < e1;
                allOk = allOk && ok;
                if (pk > worstPeak) { worstPeak = pk; worst = combo; }
                worstLate = juce::jmax (worstLate, l1 / juce::jmax (1.0e-12, e1));
                std::cout << "  shimmer knobs delay " << ((combo & 1) ? 10 : 0) << " swell " << ((combo & 2) ? 10 : 0) << " tone " << ((combo & 4) ? 10 : 0) << " low " << ((combo & 8) ? 10 : 0)
                          << ": peak " << pk << ", rms 3-6 s " << e1 << ", 10-13 s " << l1 << (ok ? "  ok" : "  FAIL (does not die away)") << '\n';
            }
            (void) worst; (void) worstEarly;
            std::cout << "shimmer knob corners: " << (allOk ? "all ok" : "FAIL") << ", highest peak " << worstPeak << ", worst late/early " << worstLate << '\n';

            // The Delay knob holds the shimmer back: with it up, the first half second carries far less of the shimmer than with it at 0.
            const auto early = [&] (float delayKnob, float shimmerAmount)
            {
                restart();
                rig (shimmerAmount);
                setKnob ("reverb.shdelay", delayKnob);
                setKnob ("reverb.shswell", 10.0f);
                double sv = 0.0;
                return run (burst, sv);
            };
            const auto none = early (0.0f, 0.0f), d0 = early (0.0f, 10.0f), d10 = early (10.0f, 10.0f);
            const auto diffRms = [&] (const juce::AudioBuffer<float>& a, double from, double to)
            {
                double sum = 0.0; int n = 0;
                for (int i = (int) (from * 48000.0); i < (int) (to * 48000.0); ++i, ++n)
                    sum += std::pow ((double) a.getSample (0, i) - none.getSample (0, i), 2.0);
                return std::sqrt (sum / juce::jmax (1, n));
            };
            // The difference from no shimmer at all has an early part that does not depend on the Delay knob (turning Shimmer on changes the early reverb a little), so the test looks at the shape: with the knob at 10 the shimmer is still growing after 1 s, with the knob at 0 it has died away by then.
            const double a0 = diffRms (d0, 0.6, 0.8), a10 = diffRms (d10, 0.6, 0.8), b0 = diffRms (d0, 1.0, 1.6), b10 = diffRms (d10, 1.0, 1.6);
            std::cout << "shimmer delay: 0.6-0.8 s " << a0 << " at 0, " << a10 << " at 10; 1.0-1.6 s " << b0 << " at 0, " << b10 << " at 10"
                      << (b10 > b0 * 2.0 && b10 * a0 > 3.0 * b0 * a10 ? "  ok (blooms late: later/earlier is much higher with the knob up than at 0)" : "  FAIL") << '\n';

            // Where the shimmer shows up in time, in 0.1 s steps (the difference from no shimmer at all, as RMS), with the Delay knob at 0 and at 10.
            std::cout << "shimmer delay by 0.1 s: ";
            for (int w = 0; w < 16; ++w)
                std::cout << juce::String (diffRms (d0, 0.1 * w, 0.1 * (w + 1)) * 1.0e6, 0) << "/" << juce::String (diffRms (d10, 0.1 * w, 0.1 * (w + 1)) * 1.0e6, 0) << " ";
            std::cout << "(millionths, knob 0 / knob 10)\n";

            for (const char* id : { "reverb.shdelay", "reverb.shswell", "reverb.shtone", "reverb.shlow" })
                if (auto* p = processor.apvts.getParameter (id))
                    p->setValueNotifyingHost (p->getDefaultValue());
        }

        processor.setShimmerVoicing (3);
        const juce::String dryPath = juce::SystemStats::getEnvironmentVariable ("SHRED_DRY_WAV", {});
        const juce::String clipFolder = juce::SystemStats::getEnvironmentVariable ("SHIMMER_CLIPS", {});

        if (dryPath.isNotEmpty() && clipFolder.isNotEmpty())
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (dryPath)));

            if (reader != nullptr)
            {
                const int want = (int) juce::jmin ((juce::int64) (reader->sampleRate * 14.0), reader->lengthInSamples);
                juce::AudioBuffer<float> raw (juce::jmax (1, (int) reader->numChannels), want);
                reader->read (&raw, 0, want, 0, true, true);
                std::vector<float> dry ((size_t) (48000 * 14 + 48000 * 4), 0.0f);

                if (std::abs (reader->sampleRate - 48000.0) < 1.0)
                    for (int i = 0; i < want && i < 48000 * 14; ++i) dry[(size_t) i] = raw.getSample (0, i);
                else
                {
                    juce::LagrangeInterpolator resampler;
                    std::vector<float> src ((size_t) want);
                    for (int i = 0; i < want; ++i) src[(size_t) i] = raw.getSample (0, i);
                    resampler.process (reader->sampleRate / 48000.0, src.data(), dry.data(), 48000 * 14);
                }

                juce::File (clipFolder).createDirectory();
                struct Variant { const char* name; float shimmer; int voicing; };
                const Variant variants[] = { { "A current shimmer", 5.0f, 0 }, { "B Glass", 5.0f, 1 }, { "C Pad", 5.0f, 2 }, { "D Dream", 5.0f, 3 }, { "E reverb only", 0.0f, 1 } };

                for (int sound = 0; sound < 2; ++sound)
                {
                    std::vector<juce::AudioBuffer<float>> clips;

                    for (const auto& v : variants)
                    {
                        processor.setShimmerVoicing (v.voicing);
                        restart();
                        rig (v.shimmer);
                        setKnob ("channel", sound == 0 ? 0.0f : 1.0f);
                        setKnob (sound == 0 ? "gain1" : "gain2", sound == 0 ? 3.0f : 8.5f);
                        double t = 0.0;
                        clips.push_back (run (dry, t));
                    }

                    // Level-match every clip on the playing (the first 14 s) to the first (the current shimmer), then one shared gain so the loudest peak is -3 dBFS.
                    const double target = rmsOf (clips[0], 0.0, 14.0);
                    double loudest = 0.0;

                    for (auto& c : clips)
                    {
                        c.applyGain ((float) (target / juce::jmax (1.0e-9, rmsOf (c, 0.0, 14.0))));
                        loudest = juce::jmax (loudest, (double) c.getMagnitude (0, c.getNumSamples()));
                    }

                    const float shared = (float) (0.7079 / juce::jmax (1.0e-9, loudest));

                    for (size_t k = 0; k < clips.size(); ++k)
                    {
                        clips[k].applyGain (shared);
                        const auto file = juce::File (clipFolder).getChildFile (juce::String (sound == 0 ? "clean - " : "lead - ") + variants[k].name + ".wav");
                        file.deleteFile();
                        std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
                        juce::WavAudioFormat wav;
                        if (stream != nullptr)
                            if (std::unique_ptr<juce::AudioFormatWriter> writer { wav.createWriterFor (stream.get(), 48000.0, 2, 24, {}, 0) })
                            {
                                stream.release();
                                writer->writeFromAudioSampleBuffer (clips[k], 0, clips[k].getNumSamples());
                            }

                        std::cout << "clip " << file.getFileName() << ": peak " << clips[k].getMagnitude (0, clips[k].getNumSamples()) << ", rms of the playing " << rmsOf (clips[k], 0.0, 14.0) << '\n';
                    }
                }

                processor.setShimmerVoicing (3);
            }
        }

        processor.releaseResources();
        processor.setPlayConfigDetails (1, 2, 48000.0, 256);
        processor.prepareToPlay (48000.0, 256);
    }

    {
        // The Record window (sound only, then the video options with a test picture) and the NAM library, as pictures.
        ui::RecordWindow rec (processor);
        for (int video = 0; video < 2; ++video)
        {
            const auto img = rec.snapshot (video != 0);
            const auto f = folder.getChildFile (video ? "record_video.png" : "record.png");
            f.deleteFile();
            std::unique_ptr<juce::FileOutputStream> out (f.createOutputStream());
            juce::PNGImageFormat().writeImageToStream (img, *out);
        }

        auto lib = ui::makeNamLibraryWindow (processor, [] (int, const juce::File&) {}, [] { return 0; });
        if (lib != nullptr && lib->getContentComponent() != nullptr)
        {
            auto* c = lib->getContentComponent();
            c->setBounds (0, 0, c->getWidth() > 0 ? c->getWidth() : 700, c->getHeight() > 0 ? c->getHeight() : 600);
            settle();
            save (*c, folder.getChildFile ("nam_library.png"), 1.0f);
            if (auto* probe = dynamic_cast<ui::NamLibraryProbe*> (c))
            {
                const int all = probe->numProfilesShown();
                probe->setSearch ("zzzzqqqqxx");
                const int none = probe->numProfilesShown();
                probe->setSearch ({});
                const int again = probe->numProfilesShown();
                std::cout << "library window: search narrows to nothing and back: " << (none == 0 && again == all ? "ok" : "FAIL") << " (" << all << " profiles shown)\n";

                // The sidebar's parts: amps (amp and amp + cab), pedals, type not set, favourites, and a folder inside a part.
                probe->showSection (1, {});
                const int amps = probe->numProfilesShown();
                probe->showSection (2, {});
                const int pedals = probe->numProfilesShown();
                probe->showSection (3, {});
                const int unset = probe->numProfilesShown();
                probe->showSection (1, "Marshall JCM800");
                const int folderRows = probe->numProfilesShown();
                probe->showSection (4, {});
                const int cabs = probe->numProfilesShown();
                probe->setFavoritesOnly (true);
                const int favs = probe->numProfilesShown();
                probe->showSection (0, {});
                int wantAmps = 0, wantPedals = 0, wantUnset = 0, wantFolder = 0;

                for (const auto& e : namlib::scan())
                {
                    if (e.gear == "amp" || e.gear == "ampcab") { ++wantAmps; wantFolder += e.amp == "Marshall JCM800" ? 1 : 0; }
                    else if (e.gear == "pedal") ++wantPedals;
                    else if (e.gear.isEmpty()) ++wantUnset;
                }

                const bool okParts = all == wantAmps + wantPedals + wantUnset && amps == wantAmps && pedals == wantPedals && unset == wantUnset && folderRows == wantFolder && cabs == 0 && favs == 0 && probe->numProfilesShown() == all;
                std::cout << "library window sidebar: " << all << " profiles = " << amps << " amps, " << pedals << " pedals, " << unset << " not set; folder " << folderRows << ", cabinets " << cabs << ", favourites " << favs << (okParts ? " ok" : " FAIL") << '\n';
                {
                    // The window's own mouse handlers, driven with mouse events (a drag of the divider; a click on a section). Going through the operating
                    // system's mouse is not repeatable here: it competes with the real cursor.
                    const auto mouse = juce::Desktop::getInstance().getMainMouseSource();
                    const auto event = [&] (juce::Point<float> at, juce::Point<float> from, bool down, bool dragged)
                    {
                        return juce::MouseEvent (mouse, at, down ? juce::ModifierKeys().withFlags (juce::ModifierKeys::leftButtonModifier) : juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                 c, c, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, dragged);
                    };
                    const auto drag = [&] (juce::Point<int> from, int dx)
                    {
                        const auto f = from.toFloat();
                        c->mouseMove (event (f, f, false, false));
                        c->mouseDown (event (f, f, true, false));
                        c->mouseDrag (event (f.translated ((float) dx * 0.5f, 0.0f), f, true, true));
                        c->mouseDrag (event (f.translated ((float) dx, 0.0f), f, true, true));
                        c->mouseUp (event (f.translated ((float) dx, 0.0f), f, false, true));
                    };
                    probe->showSection (1, {});
                    settle (100);
                    const int w0 = probe->sidebarWidth();
                    drag (probe->dividerCentre(), 90);
                    const int w1 = probe->sidebarWidth();
                    drag (probe->dividerCentre(), -60);
                    const int w2 = probe->sidebarWidth();
                    const auto saved = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_stage_shot_windows").getChildFile ("window_nam_library_side.txt").loadFileAsString().trim().getIntValue();
                    const int rowsOpen = probe->numSidebarRows();
                    probe->clickSidebar ("Amps");
                    const int rowsClosed = probe->numSidebarRows();
                    probe->clickSidebar ("Amps");
                    const int rowsAgain = probe->numSidebarRows();
                    const auto at = probe->sidebarRowCentre ("Amps");
                    std::cout << "  (sidebar row \"Amps\" is at " << at.x << "," << at.y << ")\n";
                    std::cout << "library window mouse: divider " << w0 << " -> " << w1 << " (dragged 90 right) -> " << w2 << " (60 left), remembered " << saved
                              << "; the Amps section has " << rowsOpen << " rows open, " << rowsClosed << " after a click, " << rowsAgain << " after another"
                              << ((w1 - w0 >= 80 && w1 - w0 <= 100 && w1 - w2 >= 50 && saved == w2 && rowsClosed < rowsOpen && rowsAgain == rowsOpen) ? " ok" : " FAIL") << '\n';
                    probe->showSection (0, {});
                }
                {
                    // The player's own IRs (files directly in the IR folder) are in Cabinets, and the cab page's Load button opens this window on them for a slot.
                    const auto mine = AmpProcessor::irFolder().getChildFile ("My Test IR.wav");
                    AmpProcessor::irFolder().createDirectory();
                    {
                        juce::WavAudioFormat wavFormat;
                        std::unique_ptr<juce::AudioFormatWriter> writer (wavFormat.createWriterFor (new juce::FileOutputStream (mine), 48000.0, 1, 16, {}, 0));
                        juce::AudioBuffer<float> ir (1, 2048);
                        ir.clear();
                        ir.setSample (0, 0, 0.8f);
                        writer->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
                    }
                    ui::showCabinetsInNamLibrary (*lib, 1);
                    settle (200);
                    const int cabsNow = probe->numProfilesShown();
                    probe->selectProfile ("My Test IR");
                    probe->toggleFavoriteOfSelected();
                    const bool starred = processor.isFavouritePreset (-2, mine.getFullPathName());
                    probe->selectProfile ("My Test IR");
                    probe->toggleFavoriteOfSelected();
                    const bool unstarred = ! processor.isFavouritePreset (-2, mine.getFullPathName());
                    std::cout << "library window cabinets: the star is the cab page's favourite " << ((starred && unstarred) ? "ok" : "FAIL") << '\n';
                    probe->selectProfile ("My Test IR");
                    probe->loadSelectedInto (1);
                    const bool loadedIn2 = processor.savedIrFile (1) == mine;
                    probe->selectProfile ("My Test IR");
                    probe->trashSelectedProfiles();
                    settle (200);
                    const bool gone = ! mine.existsAsFile() && processor.savedIrFile (1) != mine;
                    std::cout << "library window cabinets: your own IR listed (" << cabsNow << " shown), loaded into Cab 2 " << (loadedIn2 ? "yes" : "no") << ", removed to the Recycle Bin " << (gone ? "yes" : "no")
                              << ((cabsNow >= 1 && loadedIn2 && gone) ? " ok" : " FAIL") << '\n';
                    probe->showSection (0, {});
                }
            }
        }
    }

    {
        // The chorus, the flanger and the phaser are pedals of their own: an old saved rig (one Modulation block with a mode) moves to the right pedal,
        // and the new knobs (flanger Manual and Feedback, phaser Feedback) change the sound.
        const auto knob = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const auto val = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        bool migrated = true;
        static const char* const names[3] = { "chorus", "flanger", "mod" };

        for (int mode = 0; mode < 3; ++mode)
        {
            AmpProcessor old;
            old.apvts.getParameter ("mod.on")->setValueNotifyingHost (1.0f);
            knob (old, "mod.rate", 2.5f); knob (old, "mod.depth", 8.0f); knob (old, "mod.mix", 3.0f);
            old.setChainOrder (blocks::moved (old.getChainOrder(), blocks::Mod, blocks::Comp));
            juce::MemoryBlock state;
            old.getStateInformation (state);
            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
            {
                const auto id = tree.getChild (i).getProperty ("id").toString();

                if (id.startsWith ("chorus.") || id.startsWith ("flanger.") || id == "mod.feedback")
                    tree.removeChild (i, nullptr);
                else if (id == "mod.mode")
                    tree.getChild (i).setProperty ("value", (float) mode, nullptr);
            }

            auto oldXml = tree.createXml();
            juce::MemoryBlock saved;
            AmpProcessor::copyXmlToBinary (*oldXml, saved);
            AmpProcessor loaded;
            loaded.setStateInformation (saved.getData(), (int) saved.getSize());
            const std::string mine = names[mode];
            const bool away = mode != 2;
            const auto order = loaded.getChainOrder();
            const bool here = away ? blocks::indexOf (order, mode == 0 ? blocks::Chorus : blocks::Flanger) == blocks::indexOf (order, blocks::Mod) - 1
                                   : blocks::indexOf (order, blocks::Mod) == blocks::indexOf (order, blocks::Comp) - 1;
            migrated = migrated && val (loaded, (mine + ".on").c_str()) > 0.5f && std::abs (val (loaded, (mine + ".rate").c_str()) - 2.5f) < 0.05f
                       && std::abs (val (loaded, (mine + ".depth").c_str()) - 8.0f) < 0.05f && std::abs (val (loaded, (mine + ".mix").c_str()) - (mode == 0 ? 10.0f * amp::fx::chorusMixKnobFor (0.3f) : 3.0f)) < 0.05f   // the chorus's Mix moves to its curve
                       && (val (loaded, "mod.on") < 0.5f) == away && here;
        }

        std::cout << "old rigs move to the right modulation pedal: " << (migrated ? "ok" : "FAIL") << '\n';

        // The Chorus's Mix is on a curve now. A rig or block preset saved without it moves its Mix to the knob setting that gives what it gave; one that has it is left alone.
        {
            bool curveOk = true;
            float oldMix[3] = { 2.0f, 6.0f, 10.0f };

            for (float m : oldMix)
            {
                AmpProcessor old;
                knob (old, "chorus.mix", m);
                juce::MemoryBlock state;
                old.getStateInformation (state);
                auto tree = juce::ValueTree::fromXml (*AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()));

                for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                {
                    const auto id = tree.getChild (i).getProperty ("id").toString();
                    if (id == "chorus.curve" || id == "chorus.type" || id == "chorus.tone")
                        tree.removeChild (i, nullptr);
                }

                auto oldXml = tree.createXml();
                juce::MemoryBlock saved;
                AmpProcessor::copyXmlToBinary (*oldXml, saved);
                AmpProcessor loaded;
                loaded.setStateInformation (saved.getData(), (int) saved.getSize());
                const float want = 10.0f * amp::fx::chorusMixKnobFor (m * 0.1f);
                curveOk = curveOk && std::abs (val (loaded, "chorus.mix") - want) < 0.06f   // the knob moves in steps of 0.1 && val (loaded, "chorus.curve") > 0.5f
                          && std::abs (amp::fx::chorusMixAmount (val (loaded, "chorus.mix") * 0.1f) - m * 0.1f) < 0.01f;

                // the new rig saved again is left as it is
                juce::MemoryBlock again;
                loaded.getStateInformation (again);
                AmpProcessor reloaded;
                reloaded.setStateInformation (again.getData(), (int) again.getSize());
                curveOk = curveOk && std::abs (val (reloaded, "chorus.mix") - val (loaded, "chorus.mix")) < 0.001f;
            }

            AmpProcessor fresh;
            curveOk = curveOk && val (fresh, "chorus.curve") > 0.5f && std::abs (val (fresh, "chorus.mix") - 5.0f) < 0.001f;
            std::cout << "the Chorus's Mix curve: old rigs move over and keep their amount, new ones are left alone: " << (curveOk ? "ok" : "FAIL") << '\n';
        }

        // Does turning a knob change the sound?
        const auto render = [&] (const char* prefix, const char* what, float value)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 64);
            p.prepareToPlay (48000.0, 64);
            knob (p, "gain1", 0.0f);
            p.apvts.getParameter ((std::string (prefix) + ".on").c_str())->setValueNotifyingHost (1.0f);
            knob (p, (std::string (prefix) + ".mix").c_str(), 10.0f);
            knob (p, (std::string (prefix) + ".depth").c_str(), 0.0f);
            knob (p, (std::string (prefix) + "." + what).c_str(), value);
            std::vector<float> out;
            juce::AudioBuffer<float> block (2, 64);
            juce::MidiBuffer midi;

            for (int b = 0; b < 750; ++b)
            {
                block.clear();
                for (int i = 0; i < 64; ++i)
                    block.setSample (0, i, 0.2f * std::sin (6.2831853f * 220.0f * (float) (b * 64 + i) / 48000.0f) + 0.1f * std::sin (6.2831853f * 1370.0f * (float) (b * 64 + i) / 48000.0f));
                p.processBlock (block, midi);

                if (b >= 300)
                    for (int i = 0; i < 64; ++i)
                        out.push_back (block.getSample (0, i));
            }

            return out;
        };
        const auto gap = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            double g = 0.0;
            for (size_t i = 0; i < a.size(); ++i) g = std::max (g, (double) std::abs (a[i] - b[i]));
            return g;
        };
        const bool manualOk = gap (render ("flanger", "manual", 0.0f), render ("flanger", "manual", 9.0f)) > 0.01;
        const bool flFbOk = gap (render ("flanger", "feedback", 0.0f), render ("flanger", "feedback", 9.0f)) > 0.01;
        const bool phFbOk = gap (render ("mod", "feedback", 0.0f), render ("mod", "feedback", 9.0f)) > 0.01;
        const bool chorusOk = gap (render ("chorus", "mix", 0.0f), render ("chorus", "mix", 10.0f)) > 0.01;
        std::cout << "modulation knobs change the sound: flanger manual " << (manualOk ? "ok" : "FAIL") << ", flanger feedback " << (flFbOk ? "ok" : "FAIL")
                  << ", phaser feedback " << (phFbOk ? "ok" : "FAIL") << ", chorus mix " << (chorusOk ? "ok" : "FAIL") << '\n';
    }

    {
        // The reverb's types: the room is exactly what it was; each other type is finite, at unit energy, and sounds different from the room and from the others.
        bool same = amp::makeRoomImpulse (48000.0, 1) == amp::makeRoomImpulse (48000.0, 1, 0.5f, 0.5f, 0.5f, 0), sane = true, apart = true;
        std::vector<std::vector<float>> irs;

        for (int t = 0; t < amp::roomTypeCount; ++t)
        {
            auto ir = amp::makeRoomImpulse (48000.0, 1, 0.5f, 0.5f, 0.5f, t);
            double e = 0.0;

            for (float v : ir) { sane = sane && std::isfinite (v); e += (double) v * v; }

            sane = sane && std::abs (e - 1.0) < 0.01 && ir.size() > 1000;
            irs.push_back (std::move (ir));
        }

        for (int a = 0; a < amp::roomTypeCount; ++a)
            for (int b = a + 1; b < amp::roomTypeCount; ++b)
            {
                double diff = 0.0;

                for (size_t i = 0; i < std::min (irs[(size_t) a].size(), irs[(size_t) b].size()); ++i)
                    diff = std::max (diff, (double) std::abs (irs[(size_t) a][i] - irs[(size_t) b][i]));

                apart = apart && diff > 0.01;
            }

        // Through the processor: the type changes the tail.
        const auto tail = [&] (int type)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 64);
            p.prepareToPlay (48000.0, 64);
            auto* q = p.apvts.getParameter ("reverb.type");
            q->setValueNotifyingHost (q->convertTo0to1 ((float) type));
            juce::AudioBuffer<float> block (2, 64);
            juce::MidiBuffer midi;
            double sum = 0.0;

            for (int b = 0; b < 1500; ++b)   // a second of sound, then the tail; the builder thread hands the new impulse over within a fraction of a second
            {
                block.clear();
                if (b < 1000) for (int i = 0; i < 64; ++i) block.setSample (0, i, 0.3f * std::sin (6.2831853f * 440.0f * (float) (b * 64 + i) / 48000.0f));
                p.processBlock (block, midi);
                juce::Thread::sleep (1);

                if (b >= 1250)   // a fifth of a second after the input stops
                    for (int i = 0; i < 64; ++i) sum += (double) block.getSample (0, i) * block.getSample (0, i);
            }

            return sum;
        };
        const double room = tail (0), cathedral = tail (3);
        std::cout << "reverb types: room unchanged " << (same ? "ok" : "FAIL") << ", all finite at unit energy " << (sane ? "ok" : "FAIL") << ", all different " << (apart ? "ok" : "FAIL")
                  << ", cathedral rings longer than room in the processor " << (cathedral > room * 1.2 ? "ok" : "FAIL") << " (" << cathedral << " vs " << room << ")\n";
    }

    {
        // The delay's types. Run a click through it (left side only) and look at where the repeats come out.
        const auto run = [] (bool pingPong, bool analog, bool leftOnly)
        {
            amp::fx::Delay d;
            d.prepare (48000.0, 512, 2);
            amp::fx::DelayParams p;
            p.timeMs = 100.0f; p.feedback = 0.5f; p.mix = 1.0f; p.tone = 1.0f; p.pingPong = pingPong; p.analog = analog;
            d.setParams (p);
            d.reset();
            std::vector<float> l (48000, 0.0f), r (48000, 0.0f);
            l[0] = 1.0f;
            if (! leftOnly) r[0] = 1.0f;
            for (int i = 0; i < 48000; i += 500) { float* ch[2] = { l.data() + i, r.data() + i }; d.process (ch, 2, 500); }
            return std::make_pair (l, r);
        };
        const auto peak = [] (const std::vector<float>& v, int from, int to) { float m = 0.0f; for (int i = from; i < to; ++i) m = std::max (m, std::abs (v[(size_t) i])); return m; };
        const int t1 = 4800, t2 = 9600;   // the first and second repeat
        const auto st = run (false, false, true), mono = run (false, false, false), an = run (false, true, false), pp = run (true, false, false);
        bool stereoOk = peak (st.first, t1 - 5, t1 + 5) > 0.3f && peak (st.second, t1 - 5, t1 + 80) < 1.0e-4f;                     // left in, left repeats only
        bool monoOk = std::abs (peak (mono.first, t1 - 5, t1 + 5) - peak (mono.second, t1 - 5, t1 + 5)) < 1.0e-5f && peak (mono.first, t1 - 5, t1 + 5) > 0.3f;   // same on both sides
        bool pingOk = peak (pp.first, t1 - 5, t1 + 5) > 0.3f && peak (pp.second, t1 - 5, t1 + 5) < 1.0e-4f && peak (pp.second, t2 - 5, t2 + 5) > 0.1f;
        double diff = 0.0; for (int i = 0; i < 48000; ++i) diff = std::max (diff, (double) std::abs (an.first[(size_t) i] - mono.first[(size_t) i]));
        bool analogOk = diff > 0.01 && peak (an.first, t2 - 100, t2 + 100) > 0.05f && peak (an.first, 0, 20) < 1.5f;
        float analogLoud = peak (an.first, 0, 48000);
        std::cout << "delay types: stereo " << (stereoOk ? "ok" : "FAIL") << ", mono input same both sides " << (monoOk ? "ok" : "FAIL") << ", ping pong " << (pingOk ? "ok" : "FAIL")
                  << ", analog differs and repeats " << (analogOk ? "ok" : "FAIL") << " (peak " << analogLoud << ")\n";
    }

    // Reset the chain: pedals off and off the board, amp dials at noon, EQ flat, cab and levels alone, and one Undo brings it all back.
    {
        const auto get = [&] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
        const auto set = [&] (const char* id, float v) { if (auto* p = processor.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        set ("gain1", 8.0f); set ("volume2", 2.0f); set ("treble", 7.0f); set ("eq.b3", 8.0f); set ("input.level", 3.0f); set ("channel", 1.0f);
        for (int b : { (int) blocks::Drive, (int) blocks::Delay, (int) blocks::Reverb })
            if (auto* p = processor.apvts.getParameter (blocks::info (b).onId)) p->setValueNotifyingHost (1.0f);
        processor.flushRigHistory (true);
        const auto cabBefore = processor.apvts.getRawParameterValue ("cab")->load();
        processor.resetChain();
        settle();
        bool pedalsGone = true;
        for (int b = 0; b < blocks::Count; ++b)
            if (blocks::info (b).movable && blocks::info (b).onId != nullptr && (get (blocks::info (b).onId) > 0.5f || amp->getBoard().isOnBoard (b)))
                pedalsGone = false;
        const bool noon = get ("gain1") == 5.0f && get ("volume2") == 5.0f && get ("treble") == 5.0f && get ("gain2") == 5.0f && get ("volume1") == 5.0f;
        const bool flat = get ("eq.b3") == 5.0f && get ("eq.b9") == 5.0f;
        const bool kept = get ("input.level") == 3.0f && get ("channel") > 0.5f && get ("cab") == cabBefore;
        amp->showTab (0);
        settle();
        save (*editor, folder.getChildFile ("after_reset.png"), scale);
        processor.undoRig();
        settle();
        const bool back = get ("gain1") == 8.0f && get ("volume2") == 2.0f && get ("eq.b3") == 8.0f && get ("drive.on") > 0.5f && amp->getBoard().isOnBoard (blocks::Drive);
        std::cout << "reset chain: pedals off the board " << (pedalsGone ? "ok" : "FAIL") << ", dials at noon " << (noon ? "ok" : "FAIL") << ", EQ flat " << (flat ? "ok" : "FAIL")
                  << ", cab/levels/channel kept " << (kept ? "ok" : "FAIL") << ", one Undo restores " << (back ? "ok" : "FAIL") << '\n';
        save (*editor, folder.getChildFile ("after_undo_reset.png"), scale);
    }

    // The pop-up menus, drawn as the app draws them: the pedal picker, a pedal's right-click menu and a drop-down.
    {
        const auto popups = [&] (const juce::String& name)
        {
            settle (350);
            auto& desktop = juce::Desktop::getInstance();
            std::cout << name << ": " << desktop.getNumComponents() << " windows\n";
            int n = 0;

            for (int i = 0; i < desktop.getNumComponents(); ++i)
                if (auto* c = desktop.getComponent (i))
                    if (c->getWidth() > 20 && c != editor.get())
                        save (*c, folder.getChildFile (name + (n++ ? juce::String (n) : juce::String()) + ".png"), scale);

            juce::PopupMenu::dismissAllActiveMenus();
            settle (200);
        };

        amp->showTab (0);
        settle();
        amp->getBoard().showAddMenu (true);
        popups ("menu_add");
        amp->getBoard().showCardMenu (blocks::Drive);
        popups ("menu_card");

        amp->selectBlock (blocks::Reverb);
        settle();
        std::function<juce::ComboBox* (juce::Component&)> findBox = [&] (juce::Component& c) -> juce::ComboBox*
        {
            if (auto* b = dynamic_cast<juce::ComboBox*> (&c)) if (visibleInEditor (b)) return b;
            for (auto* k : c.getChildren()) if (auto* r = findBox (*k)) return r;
            return nullptr;
        };
        if (auto* box = findBox (*editor))
        {
            box->showPopup();
            popups ("menu_combo");
        }
        else
            std::cout << "FAIL: no drop-down found\n";

        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle ("Delete preset")
                                          .withMessage ("Delete the preset \"Scott 2\"? This can't be undone.").withButton ("Delete", 1).withButton ("Keep", 0), [] (int) {});
        popups ("alert_delete");

        auto* ask = new juce::AlertWindow ("Save preset", "Name for the preset (an existing name is replaced):", juce::MessageBoxIconType::NoIcon);
        ask->addTextEditor ("name", "Singing Lead", {});
        ask->addButton ("Save", 1);
        ask->addButton ("Cancel", 0);
        ask->enterModalState (true, nullptr, true);
        popups ("alert_save");

        amp->getHistoryBar().askBeforeReset();
        popups ("alert_reset");
    }

    // The input and output meters with a known signal: a 1 kHz sine at -20 dBFS must read 0.667 on the -60..0 dB scale at the very next tick,
    // full scale reads 1.0, and after the signal stops the reading falls by 0.015 a tick (about 27 dB a second) and reaches zero.
    {
        amp->tickForTest();   // flush any earlier peak
        amp->tickForTest();
        for (const auto& [id, v] : std::initializer_list<std::pair<const char*, float>> { { "input.level", 0.0f }, { "output.level", 0.0f }, { "channel", 0.0f }, { "volume1", 7.5f }, { "gain1", 5.0f } })
            if (auto* p = processor.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
        for (int b = 0; b < blocks::Count; ++b)
            if (blocks::info (b).movable && blocks::info (b).onId != nullptr)
                if (auto* p = processor.apvts.getParameter (blocks::info (b).onId)) p->setValueNotifyingHost (0.0f);
        juce::MidiBuffer midi;
        int phase = 0;
        float lastOut = 0.0f;
        const auto feed = [&] (float amplitude, int blocks)
        {
            for (int b = 0; b < blocks; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int n = 0; n < 256; ++n)
                    buf.setSample (0, n, amplitude * std::sin (juce::MathConstants<float>::twoPi * (float) ((phase++) % 48) / 48.0f));
                processor.processBlock (buf, midi);
                lastOut = juce::jmax (lastOut, buf.getMagnitude (0, 256));
            }
        };

        feed (0.1f, 8);
        amp->tickForTest();
        const float rose = amp->shownInputLevel();
        const bool okRise = std::abs (rose - 2.0f / 3.0f) < 0.012f;
        const bool okOut = amp->shownOutputLevel() > 0.3f;

        for (int i = 0; i < 10; ++i) amp->tickForTest();
        const float fell = rose - amp->shownInputLevel();
        const bool okFall = std::abs (fell - 0.15f) < 0.004f;

        feed (1.0f, 8);
        amp->tickForTest();
        const bool okFull = amp->shownInputLevel() > 0.99f;

        int ticks = 0;
        while (amp->shownInputLevel() > 0.0f && ticks < 200) { amp->tickForTest(); ++ticks; }
        const bool okZero = ticks > 60 && ticks < 72;

        const auto area = amp->getTopBar().laddersArea();
        const int dx = amp->getTopBar().getWidth() - 1200;
        const bool okArea = area.getX() <= 792 + dx && area.getRight() >= 936 + dx + 72 && area.getRight() <= amp->getTopBar().getWidth() && area.getY() <= 28 && area.getBottom() >= 44;
        std::cout << "meters: -20 dB reads " << rose << (okRise ? " ok" : " FAIL") << ", buffer peak after block " << lastOut << ", output " << amp->shownOutputLevel() << (okOut ? "ok" : "FAIL")
                  << ", fall per 10 ticks " << fell << (okFall ? " ok" : " FAIL") << ", full scale " << (okFull ? "ok" : "FAIL")
                  << ", back to zero in " << ticks << " ticks" << (okZero ? " ok" : " FAIL") << ", redraw area covers the ladders at this width " << (okArea ? "ok" : "FAIL") << '\n';
    }

    // The audio settings dialog JUCE opens (wording and look only; no device is opened here).
    {
        juce::AudioDeviceManager deviceManager;
        juce::AudioDeviceSelectorComponent selector (deviceManager, 0, 2, 0, 2, true, true, true, false);
        selector.setSize (560, 520);
        ui::fd::dressAudioSettings (selector);
        settle (200);
        save (selector, folder.getChildFile ("audio_settings.png"), scale);
    }

    // The NAM library: each profile's type, the player's own choice winning, and the window opening on the loaded profile.
    {
        const auto gearOf = [] (const char* model)
        {
            for (const auto& e : namlib::scan())
                if (e.model == model) return e.gear;
            return juce::String ("?");
        };
        const bool okTypes = gearOf ("crunch") == "ampcab" && gearOf ("clean") == "amp" && gearOf ("rig") == "ampcab" && gearOf ("od") == "pedal" && gearOf ("who").isEmpty() && gearOf ("desk").isEmpty();
        const auto who = libraryFolder.getChildFile ("Mystery Box").getChildFile ("who.nam");
        namlib::setGear (who, "pedal");
        const bool okSet = gearOf ("who") == "pedal";
        namlib::setGear (who, "");
        const bool okClear = gearOf ("who").isEmpty();
        std::cout << "nam library types: read from the file and TONE3000 " << (okTypes ? "ok" : "FAIL") << ", set by you " << (okSet ? "ok" : "FAIL") << ", cleared " << (okClear ? "ok" : "FAIL") << '\n';

        // A TONE3000 pack folder (one amp pack, one cabinet pack) imports with its creator, licence, type and the model names, and a second import adds nothing.
        const auto packs = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_stage_shot_packs");
        packs.deleteRecursively();
        const auto ampPack = packs.getChildFile ("Amp Pack (123)");
        const auto cabPack = packs.getChildFile ("Cab Pack (456)");
        ampPack.createDirectory();
        cabPack.createDirectory();
        ampPack.getChildFile ("a.nam").replaceWithText ("{\"version\":\"0.5.4\",\"metadata\":{},\"architecture\":\"WaveNet\",\"config\":{},\"weights\":[0.1]}");
        ampPack.getChildFile (".tonegrid-tone3000.json").replaceWithText ("{\"title\":\"Test Amp: Lead?\",\"creator\":\"Some Maker\",\"license\":\"t3k\",\"gear\":\"amp-cab\",\"tone_id\":123,\"url\":\"https://example.invalid/tones/123\",\"models\":[{\"file\":\"a.nam\",\"name\":\"Lead - bright\"}]}");
        cabPack.getChildFile ("c.wav").replaceWithText ("RIFFxxxxWAVEfake");
        cabPack.getChildFile (".tonegrid-cabinet.json").replaceWithText ("{\"title\":\"Test Cab 4x12\",\"creator\":\"Cab Maker\",\"license\":\"t3k\",\"gear\":\"cab\",\"tone_id\":\"456\",\"source\":\"https://example.invalid/tones/456\",\"models\":[{\"file\":\"c.wav\",\"name\":\"Close SM57\"}]}");
        int already = 0;
        const int added = namlib::importFolder (packs, already);
        int already2 = 0;
        const int addedAgain = namlib::importFolder (packs, already2);
        bool amp = false, cab = false;

        for (const auto& e : namlib::scan())
        {
            amp = amp || (e.model == "Lead - bright" && e.creator == "Some Maker" && e.licence == "t3k" && e.gear == "ampcab" && e.amp == juce::File::createLegalFileName ("Test Amp: Lead?") && e.source.contains ("tones/123"));
            cab = cab || (e.model == "Close SM57" && e.creator == "Cab Maker" && e.gear == "cab" && e.amp == "Test Cab 4x12" && e.file.isAChildOf (namlib::cabinetRoot()));
        }

    {
        // Downloading a cabinet pack and then again (a local file stands in for TONE3000's model_url; the real service is not contacted).
        juce::File wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_fake_download.wav");
        wav.replaceWithText ("RIFF-not-really-audio");
        tone3000::Tone tone;
        tone.id = "99901"; tone.title = "Test Cabs"; tone.creator = "Tester"; tone.licence = "t3k"; tone.gear = "cab"; tone.format = "ir";
        tone3000::Choice choice;
        choice.modelName = "Close 1"; choice.url = juce::URL (wav).toString (true);
        tone3000::Session session;
        int status = 0;
        const auto alive = std::make_shared<std::atomic<bool>> (true);
        const bool first = session.downloadModel (tone, choice, "token", status, alive);
        juce::File found;
        int copies = 0;
        for (const auto& e : namlib::scan()) if (e.toneId == "99901") { found = e.file; ++copies; }
        const bool isCab = copies == 1 && found.hasFileExtension ("wav") && found.isAChildOf (namlib::cabinetRoot());
        namlib::setFavorite (found, true);
        namlib::setGain (found, "Lead");
        wav.replaceWithText ("RIFF-second-download");
        const bool second = session.downloadModel (tone, choice, "token", status, alive);
        int copies2 = 0; bool fav = false; juce::int64 size = 0;
        for (const auto& e : namlib::scan()) if (e.toneId == "99901") { ++copies2; fav = e.favorite; size = e.file.getSize(); }
        const auto url = tone3000::authorizeUrlForTone ("id", "http://127.0.0.1/cb", "c", "s", "cab", "99901", "ir").toString (true);
        const bool urlOk = url.contains ("prompt=load_tone") && url.contains ("tone_id=99901") && url.contains ("format=ir") && url.contains ("gears=cab");
        std::cout << "cabinet pack download (sample data): first " << (first ? "ok" : "no") << ", in Cabinet packs " << (isCab ? "yes" : "no") << ", again gives " << copies2
                  << " file, favourite kept " << (fav ? "yes" : "no") << ", size " << size << ", address " << (urlOk ? "right" : "wrong")
                  << ((first && second && isCab && copies2 == 1 && fav && size == 20 && urlOk) ? " ok" : " FAIL") << '\n';
        found.deleteFile(); tone3000::noteFor (found).deleteFile(); wav.deleteFile();
    }
        std::cout << "nam library packs: imported " << added << ", again " << addedAgain << " (already " << already2 << "), amp pack keeps its details " << (amp ? "ok" : "FAIL")
                  << ", cabinet pack keeps its details " << (cab ? "ok" : "FAIL") << ((added == 2 && addedAgain == 0 && already2 == 2) ? " ok" : " FAIL") << '\n';
        packs.deleteRecursively();
        for (const auto& e : namlib::scan())
            if (e.model == "Lead - bright" || e.model == "Close SM57") { e.file.deleteFile(); e.file.withFileExtension ("t3k.json").deleteFile(); }

        auto window = ui::makeNamLibraryWindow (processor, [] (int, const juce::File&) {}, [] { return 0; });
        settle (400);
        save (*window->getContentComponent(), folder.getChildFile ("nam_library.png"), scale);
        window.reset();
    }

    {
        // The preset manager (its own folder: the real presets are never touched).
        processor.savePreset (-1, "Alpha");
        processor.savePreset (-1, "Beta");
        processor.savePreset (-1, "Gamma");
        auto window = ui::makeNamLibraryWindow (processor, [] (int, const juce::File&) {}, [] { return 0; });
        ui::showPresetsInNamLibrary (*window);
        settle (300);
        auto* probe = dynamic_cast<ui::NamLibraryProbe*> (window->getContentComponent());
        const bool listed = probe != nullptr && probe->presetsShown() == 3;
        probe->presetsDo ("Gamma", 4);   // up
        const auto order1 = processor.listPresets (-1).joinIntoString (",");
        processor.loadPreset (-1, "Alpha");
        const auto stepped = processor.stepRigPreset (1).message;   // the arrows follow the manager's order
        probe->presetsDo ("Beta", 0);    // star
        probe->presetsRename ("Beta", "Delta");
        const auto names = processor.listPresets (-1);
        const bool renamed = names.contains ("Delta") && ! names.contains ("Beta") && processor.isFavouritePreset (-1, "Delta") && ! processor.isFavouritePreset (-1, "Beta")
                             && names.joinIntoString (",") == "Alpha,Gamma,Delta";
        processor.loadPreset (-1, "Delta");
        const bool same = ! processor.rigPresetEdited ("Delta") && processor.currentRigPreset() == "Delta";
        probe->presetsDo ("Alpha", 3);   // copy
        const bool copied = processor.listPresets (-1).joinIntoString (",") == "Alpha,Alpha copy,Gamma,Delta";
        probe->presetsShow (1);
        settle (200);
        const bool factoryShown = probe->presetsShown() == (int) AmpProcessor::factoryPresetNames().size();
        probe->presetsDo (AmpProcessor::factoryPrefix + AmpProcessor::factoryPresetNames()[0], 3);   // copy a factory one
        const bool factoryCopied = processor.listPresets (-1).contains (AmpProcessor::factoryPresetNames()[0] + " copy");
        probe->presetsShow (0);
        settle (200);
        probe->presetsSearch ("gamma", 1);
        const bool searched = probe->presetsShown() == 1;
        probe->presetsSearch ("", 1);
        save (*window->getContentComponent(), folder.getChildFile ("presets_mine.png"), scale);
        probe->presetsShow (1);
        settle (200);
        save (*window->getContentComponent(), folder.getChildFile ("presets_factory.png"), scale);
        std::cout << "preset manager: lists " << (listed ? "ok" : "FAIL") << ", order after Up " << order1 << ", the arrow steps to " << stepped << ", rename keeps star and order "
                  << (renamed ? "ok" : "FAIL") << ", renamed one loads unchanged " << (same ? "ok" : "FAIL") << ", copy sits under the original " << (copied ? "ok" : "FAIL")
                  << ", factory group " << (factoryShown ? "ok" : "FAIL") << ", factory copy is yours " << (factoryCopied ? "ok" : "FAIL") << ", search " << (searched ? "ok" : "FAIL")
                  << ((listed && order1 == "Alpha,Gamma,Beta" && stepped == "Gamma" && renamed && same && copied && factoryShown && factoryCopied && searched) ? " ok" : " FAIL") << '\n';
        window.reset();
    }

    std::cout << "board: " << (amp->getBoard().isOnBoard (blocks::Drive) ? "drive on board" : "drive missing") << '\n';
    editor.reset();
    processor.releaseResources();
    return 0;
}
