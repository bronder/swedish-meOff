#include "TabPage.h"

#if SHRED_TAB_ENGINE
#include "Geometry.h"
#include <cmath>

namespace ui
{
using namespace fd;

namespace
{
const char* const stringNames[6] = { "low E", "A", "D", "G", "B", "high e" };
const char* const letters = "EADGBe";

juce::File homeFolder() { return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim"); }

juce::File envFolder (const char* name, const juce::File& fallback)
{
    const auto v = juce::SystemStats::getEnvironmentVariable (name, {});
    return v.isNotEmpty() ? juce::File (v) : fallback;
}

void groupPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, const juce::String& small)
{
    drawNineSlice (g, "gold_panel", r);
    drawHeading (g, r.reduced (16.0f, 6.0f).withHeight (30.0f), title, small, true, 22.0f);
}
}

juce::File TabPage::workRoot() { return envFolder ("SHRED_TAB_WORK", homeFolder().getChildFile ("TabWork")); }
juce::File TabPage::recordingsRoot() { return envFolder ("SHRED_TAB_RECORDINGS", AmpProcessor::recordingFolder()); }
int TabPage::openMidi (int s) { static const int m[6] = { 40, 45, 50, 55, 59, 64 }; return m[juce::jlimit (0, 5, s)]; }

juce::String TabPage::fmtTime (double t)
{
    t = juce::jmax (0.0, t);
    const int m = (int) (t / 60.0);
    return juce::String (m) + ":" + juce::String (t - m * 60.0, 1).paddedLeft ('0', 4);
}

juce::String TabPage::positionName (int s, int f) { return juce::String (stringNames[juce::jlimit (0, 5, s)]) + " fret " + juce::String (f); }

//==============================================================================
TabPage::TabPage (AmpProcessor& p) : processor (p)
{
    for (auto* c : std::initializer_list<juce::Component*> { &licencesButton, &takeBox, &stringBox, &fingerBox, &tabButton, &markButton, &saveButton, &cancelButton, &playButton, &loopButton,
                                                              &slowButton, &midButton, &fullButton, &fretDown, &fretUp, &rightButton, &hearButton, &removeButton,
                                                              &undoButton, &addButton, &undoTapButton, &useTapsButton, &stopMarkButton, &scrub })
        addAndMakeVisible (*c);

    takeBox.setTextWhenNothingSelected ("Pick a take");
    licencesButton.setTooltip ("Open the folder with the licence notices for the note model, the hand models, ONNX Runtime and OpenCV");
    licencesButton.onClick = [] { auto d = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getChildFile ("licenses"); if (d.isDirectory()) d.startAsProcess(); };
    takeBox.onChange = [this] { const int i = takeBox.getSelectedId() - 1; if (i >= 0 && i < (int) takeNames.size()) openTake (takeNames[(size_t) i]); };

    for (int s = 5; s >= 0; --s)
        stringBox.addItem (juce::String (stringNames[s]) + " string", 6 - s);

    fingerBox.addItem ("Open (no finger)", 1);
    fingerBox.addItem ("Index finger (1)", 2);
    fingerBox.addItem ("Middle finger (2)", 3);
    fingerBox.addItem ("Ring finger (3)", 4);
    fingerBox.addItem ("Little finger (4)", 5);
    fingerBox.addItem ("Finger not known", 6);

    stringBox.onChange = [this] { if (selected >= 0 && stringBox.isEnabled()) { const auto& n = notes[(size_t) selected]; const int s = 6 - stringBox.getSelectedId(); if (s != n.string) changeSelected (s, n.fret, n.finger); } };
    fingerBox.onChange = [this] { if (selected >= 0 && fingerBox.isEnabled()) { const auto& n = notes[(size_t) selected]; const int id = fingerBox.getSelectedId(); const int f = id == 6 ? -1 : id - 1; if (f != n.finger) changeSelected (n.string, n.fret, f); } };
    fretDown.onClick = [this] { if (selected >= 0) changeSelected (notes[(size_t) selected].string, juce::jmax (0, notes[(size_t) selected].fret - 1), notes[(size_t) selected].finger); };
    fretUp.onClick = [this] { if (selected >= 0) changeSelected (notes[(size_t) selected].string, juce::jmin (24, notes[(size_t) selected].fret + 1), notes[(size_t) selected].finger); };
    rightButton.onClick = [this] { if (selected >= 0) confirmNote (selected); };
    hearButton.onClick = [this] { hearSelected(); };
    removeButton.onClick = [this] { if (selected >= 0) removeSelected (! notes[(size_t) selected].removed); };
    undoButton.onClick = [this] { undoSelected(); };
    addButton.onClick = [this] { addNote(); };
    tabButton.onClick = [this] { startTab(); };
    cancelButton.onClick = [this] { job.cancel(); status = "Stopping..."; repaint(); };
    markButton.onClick = [this] { startMarking(); };
    saveButton.onClick = [this] { saveText(); };
    playButton.onClick = [this] { togglePlay(); };
    loopButton.setClickingTogglesState (true);
    loopButton.getProperties().set ("chip", true);
    loopButton.onClick = [this] { loopOn = loopButton.getToggleState(); if (processor.takes().isPlaying()) { processor.takes().play (false); togglePlay(); } };
    for (auto* b : { &slowButton, &midButton, &fullButton }) { b->setClickingTogglesState (true); b->setRadioGroupId (77); }
    fullButton.setToggleState (true, juce::dontSendNotification);
    slowButton.onClick = [this] { applySpeed (0.5f); };
    midButton.onClick = [this] { applySpeed (0.75f); };
    fullButton.onClick = [this] { applySpeed (1.0f); };
    slowButton.setTooltip ("Slower playback works like slowing a tape: the pitch drops too.");
    midButton.setTooltip ("Slower playback works like slowing a tape: the pitch drops too.");
    loopButton.setTooltip ("Plays the picked note and a little either side over and over (the whole take if no note is picked).");
    undoTapButton.onClick = [this] { if (! taps.empty()) { taps.pop_back(); buildOverlay(); updateControls(); repaint(); } };
    useTapsButton.onClick = [this]
    {
        if (taps.size() < 4) return;
        neckPts = taps; neckRef = markRef; marking = false;
        saveNeck (neckPts, neckRef); hasNeck = true;
        status = "The neck is marked. Press Tab it.";
        updateControls(); repaint();
    };
    stopMarkButton.onClick = [this] { marking = false; taps.clear(); overlayLines.clear(); if (hasNeck) { taps = neckPts; buildOverlay(); } status = {}; updateControls(); repaint(); };

    scrub.setSliderStyle (juce::Slider::LinearHorizontal);
    scrub.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    scrub.setRange (0.0, 1.0, 0.0);
    scrub.setColour (juce::Slider::thumbColourId, juce::Colour (0xffd6b25e));
    scrub.setColour (juce::Slider::trackColourId, juce::Colour (0xff6b4e14));
    scrub.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050505));
    scrub.onDragStart = [this] { scrubbing = true; };
    scrub.onDragEnd = [this] { scrubbing = false; };
    scrub.onValueChange = [this] { if (scrubbing) setNow (scrub.getValue()); };

    for (auto* b : { &tabButton }) b->getProperties().set ("accent", true);
    refreshTakes();
    updateControls();
    startTimerHz (30);
}

TabPage::~TabPage()
{
    stopTimer();
    job.cancel();
    processor.takes().play (false);
    processor.takes().unload();
    video.close();
}

void TabPage::visibilityChanged()
{
    if (isVisible())
        refreshTakes();
    else
        processor.takes().play (false);
}

void TabPage::refreshTakes()
{
    if (job.running())
        return;

    auto files = recordingsRoot().findChildFiles (juce::File::findFiles, false, "*.mp4");
    struct Newest { bool operator() (const juce::File& a, const juce::File& b) const { return a.getLastModificationTime() > b.getLastModificationTime(); } };
    std::sort (files.begin(), files.end(), Newest());
    takeNames.clear();
    takeBox.clear (juce::dontSendNotification);
    int id = 0, selectId = 0;

    for (const auto& f : files)
    {
        const auto name = f.getFileNameWithoutExtension();
        takeNames.push_back (name);
        auto shown = name.replace ("shred-meOff ", "").replace ("AmpSim ", "");
        const bool tabbed = workRoot().getChildFile (name).getChildFile ("tab.json").existsAsFile();
        takeBox.addItem ((tabbed ? juce::String (juce::CharPointer_UTF8 ("\xe2\x9c\x93 ")) : juce::String ("   ")) + shown, ++id);

        if (name == take)
            selectId = id;
    }

    takeBox.setSelectedId (selectId, juce::dontSendNotification);
}

double TabPage::duration() const
{
    return juce::jmax (video.duration(), processor.takes().lengthSeconds());
}

//==============================================================================
void TabPage::closeTake()
{
    processor.takes().play (false);
    processor.takes().unload();
    video.close();
    base.clear(); notes.clear(); edits.clear(); checklist.clear();
    selected = -1; now = 0.0; taps.clear(); overlayLines.clear(); neckPts.clear(); hasNeck = false; marking = false; editsReadOnly = false;
}

void TabPage::openTake (const juce::String& name)
{
    if (job.running())
        return;

    closeTake();
    take = name;
    status = {};
    const auto mp4 = recordingsRoot().getChildFile (name + ".mp4");

    if (! video.open (mp4))
        status = "This take has no video I can read.";

    const auto wav = recordingsRoot().getChildFile (name + ".wav");

    if (wav.existsAsFile())
        processor.takes().load (wav);

    scrub.setRange (0.0, juce::jmax (1.0, duration()), 0.0);
    scrub.setValue (0.0, juce::dontSendNotification);
    hasNeck = loadNeck();

    if (hasNeck)
    {
        taps = neckPts;
        buildOverlay();
    }

    loadEdits();
    loadResult();

    if (status.isEmpty() && video.isOpen())
    {
        const double secs = juce::jmax (1.0, video.duration()) * juce::jmax (1.0, video.fps()) * 0.075 * (video.width() * (double) video.height() / (1920.0 * 1080.0));
        status = "Tabbing this take takes about " + juce::String (juce::jmax (1, (int) std::ceil (secs / 60.0))) + " min on this computer. It uses a lot of the processor; the amp keeps playing.";
    }

    video.setTime (0.0);
    refreshTakes();
    updateControls();
    repaint();
}

bool TabPage::loadNeck()
{
    const auto v = juce::JSON::parse (takeFolder().getChildFile ("neck.json"));
    neckPts.clear();

    if (auto* pts = v.getProperty ("pts", {}).getArray())
        for (const auto& p : *pts)
            if (auto* xy = p.getArray(); xy != nullptr && xy->size() >= 2)
                neckPts.push_back ({ (double) (*xy)[0], (double) (*xy)[1] });

    neckRef = (double) v.getProperty ("refTime", 0.0);
    return neckPts.size() >= 4;
}

bool TabPage::saveNeck (const std::vector<std::array<double, 2>>& pts, double refTime) const
{
    takeFolder().createDirectory();
    juce::String s = "{\"pts\":[";

    for (size_t i = 0; i < pts.size(); ++i)
        s << (i ? "," : "") << "[" << juce::String (pts[i][0], 2) << "," << juce::String (pts[i][1], 2) << "]";

    s << "],\"refTime\":" << juce::String (refTime, 3) << ",\"fanFret\":0}";
    return takeFolder().getChildFile ("neck.json").replaceWithText (s);
}

void TabPage::loadResult()
{
    base.clear();
    const auto v = juce::JSON::parse (takeFolder().getChildFile ("tab.json"));

    if (auto* arr = v.getProperty ("notes", {}).getArray())
        for (const auto& j : *arr)
        {
            Note n;
            n.start = n.key = (double) j.getProperty ("start", 0.0);
            n.end = (double) j.getProperty ("end", n.start + 0.2);
            n.midi = (int) j.getProperty ("midi", 60);
            n.string = (int) j.getProperty ("string", 0);
            n.fret = (int) j.getProperty ("fret", 0);
            n.finger = (int) j.getProperty ("finger", -1);
            n.decided = (bool) j.getProperty ("decided", true);
            n.fingerSure = (bool) j.getProperty ("fingerSure", false);
            n.fromCamera = (bool) j.getProperty ("fromCamera", true);
            n.hidden = (bool) j.getProperty ("hidden", false);
            n.picked = (bool) j.getProperty ("picked", true);
            n.engine = true;

            if (auto* t = j.getProperty ("tech", {}).getArray())
                for (const auto& m : *t)
                    n.tech.push_back ({ m.getProperty ("type", "").toString(), (double) m.getProperty ("semis", 0.0), (bool) m.getProperty ("release", false) });

            base.push_back (n);
        }

    rebuildNotes();
}

void TabPage::loadEdits()
{
    edits.clear();
    editsReadOnly = false;
    const auto file = takeFolder().getChildFile ("edits.json");

    if (! file.existsAsFile())
        return;

    const auto v = juce::JSON::parse (file);
    auto* arr = v.getArray();

    if (arr == nullptr)
    {
        // Never overwrite what can't be read: set it aside and say so.
        file.moveFileTo (takeFolder().getChildFile ("edits.unreadable-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + ".json"));
        status = "The saved fixes for this take could not be read; the file was set aside in its folder.";
        return;
    }

    for (const auto& j : *arr)
    {
        Edit e;
        e.start = (double) j.getProperty ("start", 0.0);
        e.end = (double) j.getProperty ("end", e.start + 0.3);
        e.string = (int) j.getProperty ("string", 0);
        e.fret = (int) j.getProperty ("fret", 0);
        e.finger = (int) j.getProperty ("finger", -1);
        e.midi = (int) j.getProperty ("midi", openMidi (e.string) + e.fret);
        e.confirmed = (bool) j.getProperty ("confirmed", false);
        e.removed = (bool) j.getProperty ("removed", false);
        e.added = (bool) j.getProperty ("added", false);
        e.checked = (bool) j.getProperty ("checked", false);
        edits.push_back (e);
    }
}

void TabPage::saveEdits()
{
    if (editsReadOnly || take.isEmpty())
        return;

    juce::Array<juce::var> arr;

    for (const auto& e : edits)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("start", e.start);
        o->setProperty ("string", e.string);
        o->setProperty ("fret", e.fret);

        if (e.added)
        {
            o->setProperty ("added", true);
            o->setProperty ("end", e.end);
            o->setProperty ("midi", e.midi);
        }

        o->setProperty ("finger", e.finger);
        o->setProperty ("confirmed", e.confirmed);
        o->setProperty ("removed", e.removed);

        if (e.checked)
            o->setProperty ("checked", true);

        arr.add (juce::var (o));
    }

    takeFolder().createDirectory();
    juce::TemporaryFile temp (takeFolder().getChildFile ("edits.json"));
    temp.getFile().replaceWithText (juce::JSON::toString (juce::var (arr), false));
    temp.overwriteTargetFileWithTemporary();
}

//==============================================================================
void TabPage::rebuildNotes (double keepKey)
{
    if (keepKey < 0.0 && selected >= 0 && selected < (int) notes.size())
        keepKey = notes[(size_t) selected].key;

    notes = base;
    std::vector<bool> used (edits.size(), false);

    for (size_t k = 0; k < edits.size(); ++k)
    {
        const auto& e = edits[k];

        if (e.added)
        {
            Note n;
            n.start = n.key = e.start; n.end = e.end; n.midi = e.midi; n.string = e.string; n.fret = e.fret; n.finger = e.finger;
            n.added = true; n.confirmed = true; n.removed = e.removed; n.decided = true; n.fromCamera = true;
            notes.push_back (n);
            continue;
        }

        int best = -1; double bd = 0.03;

        for (size_t i = 0; i < base.size(); ++i)
            if (std::abs (base[i].start - e.start) <= bd) { bd = std::abs (base[i].start - e.start); best = (int) i; }

        if (best >= 0)
        {
            auto& n = notes[(size_t) best];
            n.changed = e.string != n.string || e.fret != n.fret || e.finger != n.finger;
            n.string = e.string; n.fret = e.fret; n.finger = e.finger;
            n.confirmed = e.confirmed; n.removed = e.removed; n.key = base[(size_t) best].start;
        }
        else
        {
            Note n;
            n.start = n.key = e.start; n.end = e.start + 0.3; n.string = e.string; n.fret = e.fret; n.finger = e.finger; n.midi = openMidi (e.string) + e.fret;
            n.orphan = true; n.confirmed = e.confirmed; n.removed = e.removed; n.checked = e.checked; n.decided = true;
            notes.push_back (n);
        }
    }

    std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    selected = -1;

    for (size_t i = 0; i < notes.size(); ++i)
        if (keepKey >= 0.0 && std::abs (notes[i].key - keepKey) < 1.0e-6) selected = (int) i;

    rebuildChecklist();
    updateControls();
    repaint();
}

TabPage::Edit& TabPage::editFor (const Note& n)
{
    for (auto& e : edits)
        if (e.added == n.added && std::abs (e.start - n.key) < 1.0e-6)
            return e;

    Edit e;
    e.start = n.key; e.end = n.end; e.string = n.string; e.fret = n.fret; e.finger = n.finger; e.midi = n.midi; e.added = n.added;
    edits.push_back (e);
    return edits.back();
}

void TabPage::changeSelected (int s, int f, int fi)
{
    if (selected < 0) return;
    const auto n = notes[(size_t) selected];
    auto& e = editFor (n);
    e.string = s; e.fret = f; e.finger = fi; e.confirmed = true; e.removed = false;

    if (e.added) e.midi = openMidi (s) + f;

    saveEdits();
    rebuildNotes (n.key);
    processor.takes().playNote (openMidi (s) + f);
}

void TabPage::confirmNote (int index)
{
    if (index < 0 || index >= (int) notes.size()) return;
    const auto n = notes[(size_t) index];
    auto& e = editFor (n);
    e.confirmed = true; e.checked = true;
    saveEdits();
    rebuildNotes (selected >= 0 ? notes[(size_t) selected].key : -1.0);
}

void TabPage::removeSelected (bool remove)
{
    if (selected < 0) return;
    const auto n = notes[(size_t) selected];
    auto& e = editFor (n);
    e.removed = remove; e.confirmed = true;
    saveEdits();
    rebuildNotes (n.key);
}

void TabPage::undoSelected()
{
    if (selected < 0) return;
    const auto n = notes[(size_t) selected];

    for (size_t i = 0; i < edits.size(); ++i)
        if (edits[i].added == n.added && std::abs (edits[i].start - n.key) < 1.0e-6) { edits.erase (edits.begin() + (long) i); break; }

    saveEdits();
    rebuildNotes (n.added || n.orphan ? -1.0 : n.key);
}

void TabPage::addNote()
{
    if (take.isEmpty()) return;
    Edit e;
    e.added = true; e.start = juce::jmax (0.0, now); e.end = e.start + 0.3; e.string = 5; e.fret = 0; e.finger = 0; e.midi = openMidi (5); e.confirmed = true;

    if (selected >= 0) { e.string = notes[(size_t) selected].string; e.fret = notes[(size_t) selected].fret; e.finger = notes[(size_t) selected].finger; e.midi = openMidi (e.string) + e.fret; }

    edits.push_back (e);
    saveEdits();
    rebuildNotes (e.start);
    status = "Added a note at " + fmtTime (e.start) + ". Set its string, fret and finger above.";
}

void TabPage::hearSelected()
{
    if (selected >= 0)
        processor.takes().playNote (openMidi (notes[(size_t) selected].string) + notes[(size_t) selected].fret);
}

void TabPage::selectNote (int i)
{
    selected = i >= 0 && i < (int) notes.size() ? i : -1;
    updateControls();
    repaint();
}

void TabPage::rebuildChecklist()
{
    checklist.clear();

    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        if (n.hidden) continue;
        juce::String text;

        if (n.orphan)
            text = "An earlier fix of yours (" + positionName (n.string, n.fret) + ") has no note here any more. Still right?";
        else if (n.engine && ! n.decided)
        {
            juce::StringArray opts;
            opts.add (positionName (n.string, n.fret));

            for (int s = 5; s >= 0 && opts.size() < 3; --s)
            {
                const int f = n.midi - openMidi (s);
                if (s != n.string && f >= 0 && f <= 20) opts.add (positionName (s, f));
            }

            text = "Not sure of the place: " + opts.joinIntoString (" or ");
        }
        else if (n.engine && ! n.fromCamera)
            text = "The hand was not seen on the neck: " + positionName (n.string, n.fret) + " is a guess from the pitch";

        if (text.isNotEmpty())
            checklist.push_back ({ (int) i, fmtTime (n.start) + "  " + text, n.confirmed || n.changed || n.removed || n.checked });
    }
}

//==============================================================================
void TabPage::updateControls()
{
    const bool busy = job.running();
    const bool have = take.isNotEmpty() && video.isOpen();
    const bool sel = selected >= 0 && ! marking && ! busy;
    const bool hasNote = sel && ! notes.empty();
    const bool tabbed = ! base.empty();

    for (auto* c : std::initializer_list<juce::Component*> { &takeBox, &tabButton, &markButton, &saveButton })
        c->setVisible (! marking);

    takeBox.setEnabled (! busy && ! marking);
    tabButton.setEnabled (have && ! busy && ! marking && ! processor.isRecording());
    tabButton.setButtonText (tabbed ? "Tab it again" : "Tab it");
    markButton.setEnabled (have && ! busy && ! marking);
    markButton.setButtonText (hasNeck ? "Mark again" : "Mark the neck");
    saveButton.setEnabled (tabbed);
    cancelButton.setVisible (busy);
    undoTapButton.setVisible (marking);
    useTapsButton.setVisible (marking);
    stopMarkButton.setVisible (marking);
    useTapsButton.setEnabled (taps.size() >= 4);
    undoTapButton.setEnabled (! taps.empty());
    playButton.setEnabled (have && ! marking && processor.takes().isLoaded());
    for (auto* b : { &loopButton, &slowButton, &midButton, &fullButton }) b->setEnabled (playButton.isEnabled());
    scrub.setEnabled (have && ! busy);
    addButton.setEnabled (have && ! busy && ! marking);

    for (auto* c : std::initializer_list<juce::Component*> { &stringBox, &fingerBox, &fretDown, &fretUp, &rightButton, &hearButton, &removeButton, &undoButton })
        c->setEnabled (hasNote);

    if (hasNote)
    {
        const auto& n = notes[(size_t) selected];
        stringBox.setSelectedId (6 - n.string, juce::dontSendNotification);
        fingerBox.setSelectedId (n.finger < 0 ? 6 : n.finger + 1, juce::dontSendNotification);
        removeButton.setButtonText (n.removed ? "Bring back" : "Remove");
        undoButton.setEnabled (n.changed || n.added || n.orphan || n.removed || n.confirmed);
    }
    else
    {
        stringBox.setSelectedId (0, juce::dontSendNotification);
        fingerBox.setSelectedId (0, juce::dontSendNotification);
    }

    playButton.setButtonText (processor.takes().isPlaying() ? "Pause" : "Play");
}

void TabPage::resized()
{
    videoGlass = { 20, 12, 540, 320 };
    tabGlass = { 20, 428, 1104, 148 };
    scrub.setBounds (20, 336, 540, 18);
    takeBox.setBounds (20, 358, 232, 32);
    tabButton.setBounds (258, 358, 92, 32);
    markButton.setBounds (356, 358, 110, 32);
    saveButton.setBounds (472, 358, 88, 32);
    cancelButton.setBounds (470, 394, 90, 28);
    undoTapButton.setBounds (20, 358, 150, 32);
    useTapsButton.setBounds (178, 358, 180, 32);
    stopMarkButton.setBounds (366, 358, 100, 32);

    licencesButton.setBounds (1036, 22, 76, 24);
    playButton.setBounds (598, 50, 92, 34);
    loopButton.setBounds (696, 50, 72, 34);
    slowButton.setBounds (776, 50, 58, 34);
    midButton.setBounds (838, 50, 66, 34);
    fullButton.setBounds (908, 50, 46, 34);

    stringBox.setBounds (598, 176, 150, 32);
    fretDown.setBounds (770, 176, 34, 32);
    fretUp.setBounds (870, 176, 34, 32);
    fingerBox.setBounds (930, 176, 176, 32);
    rightButton.setBounds (598, 218, 70, 32);
    hearButton.setBounds (674, 218, 80, 32);
    removeButton.setBounds (760, 218, 86, 32);
    undoButton.setBounds (852, 218, 120, 32);
    addButton.setBounds (978, 218, 130, 32);
    updateControls();
}

//==============================================================================
float TabPage::playheadX() const { return tabGlass.getX() + 44.0f + 0.28f * (tabGlass.getWidth() - 44.0f); }

juce::Rectangle<float> TabPage::pictureRect() const
{
    const auto area = videoGlass.reduced (8.0f);
    const auto img = video.frame();
    const float aspect = img.isValid() ? (float) img.getWidth() / (float) img.getHeight() : (video.width() > 0 ? (float) video.width() / (float) video.height() : 16.0f / 9.0f);
    auto r = area;
    r.setHeight (juce::jmin (area.getHeight(), area.getWidth() / aspect));
    r.setWidth (r.getHeight() * aspect);
    return r.withCentre (area.getCentre());
}

void TabPage::buildOverlay()
{
    overlayLines.clear();

    if (taps.size() < 4)
        return;

    try
    {
        tab::Calib calib (taps, markRef);
        const double a = calib.stringCoord (0.0), b = calib.stringCoord (1.0);
        auto vOf = [&] (double sc) { return (sc - a) / (b - a); };

        for (int f = 0; f <= 15; ++f)
        {
            const double u = 1.0 - std::pow (2.0, -(double) f / 12.0);
            const auto p = calib.toImage (u, 0.0), q = calib.toImage (u, 1.0);
            overlayLines.push_back ({ p[0], p[1], q[0], q[1] });
        }

        for (int s = 0; s < 6; ++s)
        {
            const double v = vOf ((double) s);
            const auto p = calib.toImage (0.0, v), q = calib.toImage (0.95, v);
            overlayLines.push_back ({ p[0], p[1], q[0], q[1] });
        }
    }
    catch (...) { overlayLines.clear(); }
}

void TabPage::startMarking()
{
    if (! video.isOpen()) return;
    processor.takes().play (false);
    marking = true;
    taps.clear(); overlayLines.clear();
    double t = 0.0; video.frame (&t);
    markRef = t;
    status = "Pause on a clear picture of the neck (use the slider), then tap the four corners.";
    updateControls(); repaint();
}

void TabPage::tapNeck (double x, double y)
{
    if (! marking || taps.size() >= 4) return;
    taps.push_back ({ x, y });

    if (taps.size() == 1) { double t = 0.0; video.frame (&t); markRef = t; }

    buildOverlay();
    updateControls(); repaint();
}

void TabPage::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;

    if (marking && pictureRect().contains (p) && video.width() > 0)
    {
        const auto r = pictureRect();
        tapNeck ((p.x - r.getX()) / r.getWidth() * video.width(), (p.y - r.getY()) / r.getHeight() * video.height());
        return;
    }

    if (tabGlass.contains (p) && ! job.running())
    {
        const int i = noteAt (p);

        if (i >= 0) { selectNote (i); setNow (notes[(size_t) i].start); }
        else setNow ((double) ((p.x - playheadX()) / (float) pixelsPerSecond) + now);

        return;
    }

    for (size_t r = 0; r < rowRects.size(); ++r)
    {
        const int idx = checkScroll + (int) r;

        if (idx >= (int) checklist.size() || ! rowRects[r].contains (p)) continue;
        const auto& item = checklist[(size_t) idx];
        const auto row = rowRects[r];

        if (p.x > row.getRight() - 62.0f)
            confirmNote (item.note);
        else if (p.x > row.getRight() - 124.0f)
        {
            selectNote (item.note);
            setNow (juce::jmax (0.0, notes[(size_t) item.note].start - 0.4));
            processor.takes().playNote (openMidi (notes[(size_t) item.note].string) + notes[(size_t) item.note].fret);
        }

        return;
    }
}

void TabPage::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (tabGlass.contains (e.position))      // the wheel over the tab zooms it
    {
        pixelsPerSecond = juce::jlimit (80.0, 500.0, pixelsPerSecond * (w.deltaY > 0 ? 1.15 : 1.0 / 1.15));
        repaint (tabGlass.toNearestInt());
        return;
    }

    if (e.position.x > 580.0f && e.position.y > 268.0f && e.position.y < 420.0f && ! checklist.empty())
    {
        checkScroll = juce::jlimit (0, juce::jmax (0, (int) checklist.size() - (int) rowRects.size()), checkScroll - (w.deltaY > 0 ? 1 : -1));
        repaint();
    }
}

int TabPage::noteAt (juce::Point<float> p) const
{
    int best = -1; float bd = 1.0e9f;

    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        if (n.hidden) continue;
        const float x = (float) timeToX (n.start), y = tabGlass.getY() + 24.0f + (float) (5 - n.string) * 20.0f;
        const auto chip = juce::Rectangle<float> (x - 14.0f, y - 10.0f, 28.0f, 20.0f);
        const float d = std::abs (p.x - x) + std::abs (p.y - y);
        if (chip.contains (p) && d < bd) { bd = d; best = (int) i; }
    }

    return best;
}

//==============================================================================
void TabPage::setNow (double seconds)
{
    now = juce::jlimit (0.0, juce::jmax (0.0, duration()), seconds);
    processor.takes().seek (now);
    video.setTime (now);

    if (! scrubbing)
        scrub.setValue (now, juce::dontSendNotification);

    repaint();
}

void TabPage::togglePlay()
{
    auto& p = processor.takes();

    if (p.isPlaying()) { p.play (false); updateControls(); return; }

    if (! p.isLoaded()) return;
    double from = 0.0, to = 0.0;

    if (loopOn)
    {
        if (selected >= 0) { from = juce::jmax (0.0, notes[(size_t) selected].start - 1.0); to = notes[(size_t) selected].start + 2.0; }
        else { from = 0.0; to = p.lengthSeconds(); }

        if (now < from || now > to) now = from;
    }
    else if (now >= duration() - 0.05)
        now = 0.0;

    p.setLoop (loopOn, from, to);
    p.seek (now);
    p.play (true);
    updateControls();
}

void TabPage::applySpeed (float s) { speed = s; processor.takes().setSpeed (s); }

void TabPage::timerCallback()
{
    auto& p = processor.takes();

    if (job.running() && processor.isRecording())
    {
        job.cancel();
        recordingStopped = true;
    }

    if (p.isPlaying())
    {
        now = p.positionSeconds();
        video.setTime (now);

        if (! scrubbing)
            scrub.setValue (now, juce::dontSendNotification);
    }
    else if (playButton.getButtonText() == "Pause")
        updateControls();

    if (p.isPlaying() || marking || job.running() || video.frame().isValid())
    {
        double ft = 0.0;
        video.frame (&ft);
        static double lastFrame = -1.0;
        const bool moved = p.isPlaying() || ft != lastFrame || marking;
        lastFrame = ft;

        if (moved)
        {
            repaint (videoGlass.toNearestInt().expanded (2));
            repaint (tabGlass.toNearestInt().expanded (2));
            repaint (940, 12, 190, 90);
        }
    }

    if (job.running())
        repaint (20, 394, 440, 30);

    if (! job.running() && tabButton.isEnabled() == processor.isRecording())
        updateControls();
}

//==============================================================================
juce::String TabPage::stageText (const juce::String& s) const
{
    if (s == "notes") return "Listening for the notes";
    if (s == "hands") return "Finding your hands in the video";
    if (s == "track") return "Following the neck through the video";
    if (s == "fuse") return "Working out strings, frets and fingers";
    return "Finishing";
}

void TabPage::startTab()
{
    if (job.running() || take.isEmpty()) return;

    if (processor.isRecording()) { status = "The take is being recorded. Tab it when the recording has stopped."; repaint(); return; }

    if (! hasNeck) { startMarking(); return; }

    const auto clean = recordingsRoot().getChildFile (take + " (clean guitar).wav");

    if (! clean.existsAsFile()) { status = "This take has no clean guitar sound file, so it can't be tabbed."; repaint(); return; }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (clean));

    if (reader == nullptr || reader->lengthInSamples <= 0) { status = "The clean guitar file of this take could not be read."; repaint(); return; }

    tab::JobInput in;
    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
    reader->read (&buf, 0, (int) reader->lengthInSamples, 0, true, true);
    in.mono.assign ((size_t) buf.getNumSamples(), 0.0f);

    for (int c = 0; c < buf.getNumChannels(); ++c)
        for (int i = 0; i < buf.getNumSamples(); ++i)
            in.mono[(size_t) i] += buf.getSample (c, i) / (float) buf.getNumChannels();

    in.sampleRate = (int) reader->sampleRate;
    in.videoPath = recordingsRoot().getChildFile (take + ".mp4").getFullPathName().toWideCharPointer();
    in.videoSeconds = video.duration();
    in.neck.pts = neckPts;
    in.neck.refTime = neckRef;

    auto models = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getChildFile ("models");

    if (! models.getChildFile ("basic_pitch.onnx").existsAsFile())
        models = juce::File (juce::SystemStats::getEnvironmentVariable ("SHRED_TAB_MODELS", {}));

    if (! models.getChildFile ("basic_pitch.onnx").existsAsFile()) { status = "The tab models were not found next to the program (the models folder)."; repaint(); return; }

    in.modelsFolder = models.getFullPathName().toStdString();

    // The person's fixes are backed up before every run.
    const auto editsFile = takeFolder().getChildFile ("edits.json");

    if (editsFile.existsAsFile())
        editsFile.copyFileTo (takeFolder().getChildFile ("edits.backup-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + ".json"));

    processor.takes().play (false);
    progress = 0.0; stage = "notes"; recordingStopped = false; status = {};
    juce::Component::SafePointer<TabPage> self (this);
    job.start (std::move (in),
               [self] (const std::string& s, double f) { juce::MessageManager::callAsync ([self, s, f] { if (self != nullptr) { self->stage = s; self->progress = f; } }); },
               [self] (tab::JobOutcome&& o)
               {
                   auto shared = std::make_shared<tab::JobOutcome> (std::move (o));
                   juce::MessageManager::callAsync ([self, shared] { if (self != nullptr) self->finishTab (std::move (*shared)); });
               });
    updateControls();
    repaint();
}

void TabPage::finishTab (tab::JobOutcome&& o)
{
    if (o.result.has_value())
    {
        takeFolder().createDirectory();
        juce::TemporaryFile temp (takeFolder().getChildFile ("tab.json"));
        temp.getFile().replaceWithText (juce::String (tab::toJson (*o.result)));
        temp.overwriteTargetFileWithTemporary();
        loadResult();
        const int pc = o.result->frames > 0 ? 100 * o.result->framesTracked / o.result->frames : 0;
        status = juce::String ((int) notes.size()) + " notes found. The neck was followed in " + juce::String (pc) + "% of the video"
                 + (pc < 60 ? " (low: mark the neck again on a clearer picture)." : ".") + (checklist.empty() ? "" : " Please check the notes marked ?.");
    }
    else if (o.cancelled)
        status = recordingStopped ? "Stopped, because a recording started. Tab it again when you are done recording." : "Cancelled. Nothing was changed.";
    else
        status = o.error.empty() ? juce::String ("The take could not be tabbed.") : juce::String (o.error);

    refreshTakes();
    updateControls();
    repaint();
}

//==============================================================================
juce::String TabPage::cellText (const Note& n) const
{
    juce::String pre, core (n.fret), post;
    const juce::String half (juce::CharPointer_UTF8 ("\xc2\xbd"));

    for (const auto& t : n.tech)
    {
        if (t.type == "bend") post += "b" + (t.semis <= 0.75 ? half : t.semis <= 1.25 ? juce::String ("full") : juce::String (t.semis, 1)) + (t.release ? "r" : "");
        else if (t.type == "vibrato") post += "~";
        else if (t.type == "slide") { const int f0 = n.fret - (int) std::lround (t.semis); pre = (f0 >= 0 && f0 != n.fret ? juce::String (f0) : juce::String()) + (t.semis > 0 ? "/" : "\\"); }
        else if (t.type == "hammer") pre = "h";
        else if (t.type == "pull") pre = "p";
    }

    return pre + core + (n.decided || n.changed || n.confirmed || n.added || n.orphan ? "" : "?") + post;
}

juce::String TabPage::textTab() const
{
    juce::Array<const Note*> list;

    for (const auto& n : notes)
        if (! n.hidden && ! n.removed) list.add (&n);

    juce::String out;
    out << "Tab of " << take << "\n(? = not sure, h hammer-on, p pull-off, / \\ slide, b bend, r release, ~ vibrato)\n\n";

    for (int s0 = 0; s0 < list.size(); s0 += 10)
    {
        const int cnt = juce::jmin (10, list.size() - s0);
        out << "[" << (s0 / 10 + 1) << "] notes " << (s0 + 1) << "-" << (s0 + cnt) << " from " << juce::String (list[s0]->start, 1) << "s\n";
        int w = 2;

        for (int j = 0; j < cnt; ++j) w = juce::jmax (w, cellText (*list[s0 + j]).length() + 1);

        for (int st = 5; st >= 0; --st)
        {
            out << juce::String::charToString (st == 5 ? 'e' : letters[st]) << "|";

            for (int j = 0; j < cnt; ++j)
                out << (list[s0 + j]->string == st ? cellText (*list[s0 + j]) : juce::String()).paddedRight ('-', w);

            out << "|\n";
        }

        out << "\n";
    }

    return out;
}

void TabPage::saveText()
{
    const auto f = recordingsRoot().getChildFile (take + " (tab).txt");
    status = f.replaceWithText (textTab()) ? "Saved " + f.getFullPathName() : "The tab could not be saved there.";
    repaint();
}

//==============================================================================
void TabPage::paint (juce::Graphics& g)
{
    const auto plate = getLocalBounds();
    drawArt (g, "plate_bg", plate.toFloat());
    g.setColour (juce::Colour (0xff0d0b09));                                  // the inside of the plate is solid, so the panels on it are too
    g.fillRoundedRectangle (plate.toFloat().reduced (12.0f), 12.0f);

    for (const auto& c : { juce::Point<float> (14.0f, 14.0f), { (float) plate.getWidth() - 29.0f, 14.0f }, { 14.0f, (float) plate.getHeight() - 29.0f }, { (float) plate.getWidth() - 29.0f, (float) plate.getHeight() - 29.0f } })
        drawArt (g, "screw", juce::Rectangle<float> (c.x, c.y, 15.0f, 15.0f));

    // --- the video
    drawGlass (g, videoGlass);
    const auto pic = pictureRect();
    const auto img = video.frame();
    const bool hidePicture = juce::SystemStats::getEnvironmentVariable ("SHRED_TAB_HIDE_PICTURE", {}).isNotEmpty();

    if (img.isValid())
    {
        if (hidePicture)
        {
            g.setColour (juce::Colour (0xff1b1e23));
            g.fillRect (pic);
        }
        else
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (img, pic);
        }
    }
    else
    {
        g.setColour (creamDim());
        g.setFont (font (Face::SemiBold, 14.0f));
        g.drawText (take.isEmpty() ? "Pick a take below" : "No picture", videoGlass, juce::Justification::centred);
    }

    double ft = 0.0;
    video.frame (&ft);

    if (img.isValid() && video.width() > 0 && ! overlayLines.empty() && (marking || (hasNeck && std::abs (ft - neckRef) < 0.06)))
    {
        const float sx = pic.getWidth() / (float) video.width(), sy = pic.getHeight() / (float) video.height();
        g.saveState();
        g.reduceClipRegion (pic.toNearestInt());

        for (size_t i = 0; i < overlayLines.size(); ++i)
        {
            const auto& l = overlayLines[i];
            const bool fret = i < 16;
            g.setColour (fret ? goldHi().withAlpha (i == 0 || i == 12 ? 0.95f : 0.65f) : lampOn().withAlpha (0.55f));
            g.drawLine (pic.getX() + (float) l[0] * sx, pic.getY() + (float) l[1] * sy, pic.getX() + (float) l[2] * sx, pic.getY() + (float) l[3] * sy, fret && i == 12 ? 2.0f : 1.2f);
        }

        g.restoreState();
    }

    if (marking)
    {
        const float sx = pic.getWidth() / juce::jmax (1.0f, (float) video.width()), sy = pic.getHeight() / juce::jmax (1.0f, (float) video.height());

        for (size_t i = 0; i < taps.size(); ++i)
        {
            const float x = pic.getX() + (float) taps[i][0] * sx, y = pic.getY() + (float) taps[i][1] * sy;
            g.setColour (lampOn());
            g.fillEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
            g.setColour (juce::Colours::white);
            g.setFont (font (Face::SemiBold, 11.0f));
            g.drawText (juce::String ((int) i + 1), juce::Rectangle<float> (x + 6.0f, y - 18.0f, 14.0f, 14.0f), juce::Justification::centred, false);
        }

        static const char* const prompts[4] = { "Tap 1 of 4: the nut, on the thick (bass) string side", "Tap 2 of 4: the nut, on the thin (treble) string side",
                                                "Tap 3 of 4: the 12th fret wire, bass side", "Tap 4 of 4: the 12th fret wire, treble side" };
        g.setColour (juce::Colour (0xcc000000));
        g.fillRect (juce::Rectangle<float> (pic.getX(), pic.getBottom() - 26.0f, pic.getWidth(), 26.0f));
        g.setColour (cream());
        g.setFont (font (Face::SemiBold, 13.5f));
        g.drawText (taps.size() < 4 ? juce::String (prompts[taps.size()]) : juce::String ("Do the gold lines sit on the frets? Use these points, or undo a tap."),
                    juce::Rectangle<float> (pic.getX() + 8.0f, pic.getBottom() - 26.0f, pic.getWidth() - 16.0f, 26.0f), juce::Justification::centredLeft, false);
    }

    // --- status line
    g.setFont (font (Face::Medium, 13.0f));

    if (job.running())
    {
        const auto bar = juce::Rectangle<float> (20.0f, 396.0f, 440.0f, 16.0f);
        g.setColour (juce::Colour (0xff050505)); g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (gold());                    g.fillRoundedRectangle (bar.withWidth (juce::jmax (6.0f, bar.getWidth() * (float) progress)), 4.0f);
        g.setColour (cream());
        g.drawText (stageText (stage) + "  " + juce::String (juce::roundToInt (progress * 100.0)) + "%", bar, juce::Justification::centred, false);
        g.setColour (creamDim());
        g.setFont (font (Face::Medium, 12.0f));
        g.drawText ("This uses a lot of the processor. The amp keeps playing.", juce::Rectangle<float> (20.0f, 414.0f, 440.0f, 14.0f), juce::Justification::centredLeft, false);
    }
    else
    {
        g.setColour (cream());
        g.drawFittedText (status, 20, 396, 540, 30, juce::Justification::topLeft, 2);
    }

    // --- Play
    groupPanel (g, { 580, 12, 544, 92 }, "Play", {});
    g.setColour (panelInk());
    g.setFont (font (Face::SemiBold, 15.0f));
    g.drawText (fmtTime (now) + " of " + fmtTime (duration()), juce::Rectangle<float> (966.0f, 52.0f, 150.0f, 30.0f), juce::Justification::centredRight, false);

    // --- Fix a note
    groupPanel (g, { 580, 112, 544, 148 }, "Fix a note", selected < 0 ? "Pick a note in the tab" : "");

    if (selected >= 0 && selected < (int) notes.size())
    {
        const auto& n = notes[(size_t) selected];
        g.setColour (panelInk());
        g.setFont (font (Face::SemiBold, 13.5f));
        g.drawText (fmtTime (n.start) + "   " + positionName (n.string, n.fret) + (n.finger > 0 ? "   finger " + juce::String (n.finger) : juce::String())
                        + (n.removed ? "   (hidden)" : n.added ? "   (added by you)" : n.changed ? "   (changed by you)" : n.orphan ? "   (an earlier fix: check it)" : n.confirmed ? "   (right)" : n.decided ? "" : "   (not sure)"),
                    juce::Rectangle<float> (598.0f, 146.0f, 510.0f, 22.0f), juce::Justification::centredLeft, false);
        g.setFont (font (Face::SemiBold, 15.0f));
        g.drawText ("Fret " + juce::String (n.fret), juce::Rectangle<float> (806.0f, 176.0f, 62.0f, 32.0f), juce::Justification::centred, false);
    }

    // --- Please check
    int left = 0;
    for (const auto& c : checklist) left += ! c.done;

    groupPanel (g, { 580, 268, 544, 152 }, "Please check", juce::String (left) + (left == 1 ? " note" : " notes"));
    g.setFont (font (Face::Medium, 12.5f));

    for (size_t r = 0; r < rowRects.size(); ++r)
    {
        const int idx = checkScroll + (int) r;
        rowRects[r] = { 596.0f, 302.0f + (float) r * 26.0f, 512.0f, 24.0f };

        if (r >= 4 || idx >= (int) checklist.size()) { rowRects[r] = {}; continue; }

        const auto& c = checklist[(size_t) idx];
        const auto row = rowRects[r];
        g.setColour (juce::Colour (0x22000000));
        g.fillRoundedRectangle (row, 4.0f);
        g.setColour (c.done ? panelInk().withAlpha (0.45f) : panelInk());
        g.drawText ((c.done ? juce::String (juce::CharPointer_UTF8 ("\xe2\x9c\x93 ")) : juce::String()) + c.text, row.withTrimmedLeft (8.0f).withTrimmedRight (128.0f), juce::Justification::centredLeft, true);
        g.setColour (panelInk());
        g.drawText ("Fix", row.withTrimmedLeft (row.getWidth() - 124.0f).withWidth (60.0f), juce::Justification::centred, false);
        g.drawText ("Right", row.withTrimmedLeft (row.getWidth() - 62.0f), juce::Justification::centred, false);
    }

    if (checklist.empty())
    {
        g.setColour (panelInk().withAlpha (0.7f));
        g.drawText (base.empty() ? "Notes the computer is unsure of will be listed here." : "Nothing to check.", juce::Rectangle<float> (596.0f, 306.0f, 512.0f, 24.0f), juce::Justification::centredLeft, false);
    }

    // --- the tab
    drawGlass (g, tabGlass);
    g.saveState();
    g.reduceClipRegion (tabGlass.reduced (3.0f).toNearestInt());
    const float top = tabGlass.getY() + 24.0f;

    for (int s = 0; s < 6; ++s)
    {
        const float y = top + (float) (5 - s) * 20.0f;
        g.setColour (juce::Colour (0xff8a7440).withAlpha (0.8f));
        g.drawHorizontalLine ((int) y, tabGlass.getX() + 36.0f, tabGlass.getRight() - 8.0f);
        g.setColour (creamDim());
        g.setFont (font (Face::SemiBold, 13.0f));
        g.drawText (s == 5 ? "e" : juce::String::charToString (letters[s]), juce::Rectangle<float> (tabGlass.getX() + 12.0f, y - 9.0f, 20.0f, 18.0f), juce::Justification::centred, false);
    }

    g.reduceClipRegion (juce::Rectangle<float> (tabGlass.getX() + 38.0f, tabGlass.getY(), tabGlass.getWidth() - 40.0f, tabGlass.getHeight()).toNearestInt());

    const double t0 = now - (playheadX() - tabGlass.getX()) / pixelsPerSecond, t1 = now + (tabGlass.getRight() - playheadX()) / pixelsPerSecond;

    for (int sec = juce::jmax (0, (int) std::floor (t0)); sec <= (int) std::ceil (t1); ++sec)
    {
        const float x = (float) timeToX (sec);
        g.setColour (juce::Colour (0x22ffffff));
        g.drawVerticalLine ((int) x, top - 12.0f, top + 112.0f);
        g.setColour (creamDim().withAlpha (0.8f));
        g.setFont (font (Face::Medium, 11.0f));
        g.drawText (fmtTime (sec), juce::Rectangle<float> (x + 3.0f, tabGlass.getBottom() - 20.0f, 50.0f, 14.0f), juce::Justification::centredLeft, false);
    }

    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];

        if (n.hidden || n.end < t0 - 0.5 || n.start > t1 + 0.5) continue;
        const float x = (float) timeToX (n.start), x2 = (float) timeToX (n.end), y = top + (float) (5 - n.string) * 20.0f;
        const bool sounding = now >= n.start && now < juce::jmax (n.end, n.start + 0.15), sel = (int) i == selected;
        const float alpha = n.removed ? 0.3f : 1.0f;
        g.setColour (gold().withAlpha (0.4f * alpha));
        g.drawLine (x, y, juce::jmax (x + 8.0f, x2), y, 2.0f);
        const auto label = cellText (n);
        const float w = juce::jmax (24.0f, textWidth (font (Face::SemiBold, 13.0f), label) + 12.0f);
        const auto chip = juce::Rectangle<float> (x - w * 0.5f, y - 9.0f, w, 18.0f);
        g.setColour ((sounding ? juce::Colour (0xff4a1d12) : juce::Colour (0xff17100a)).withAlpha (alpha));
        g.fillRoundedRectangle (chip, 5.0f);

        if (! n.decided && ! n.changed && ! n.confirmed && ! n.added)
        {
            juce::Path outline, dashed;
            outline.addRoundedRectangle (chip.reduced (0.5f), 5.0f);
            const float dash[] = { 3.0f, 2.5f };
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dash, 2);
            g.setColour (ember().withAlpha (alpha));
            g.fillPath (dashed);
        }
        else if (sel || sounding)
        {
            g.setColour (sel ? goldHi() : lampOn());
            g.drawRoundedRectangle (chip, 5.0f, sel ? 2.0f : 1.5f);
        }

        g.setColour ((n.changed || n.confirmed || n.added ? goldHi() : cream()).withAlpha (alpha));
        g.setFont (font (Face::SemiBold, 13.0f));
        g.drawText (label, chip, juce::Justification::centred, false);

        if (n.finger > 0)
        {
            g.setColour ((n.fingerSure ? cream() : creamDim()).withAlpha (alpha * 0.9f));
            g.setFont (font (Face::Medium, 10.5f));
            g.drawText (juce::String (n.finger) + (n.fingerSure ? "" : "?"), juce::Rectangle<float> (chip.getRight() - 4.0f, chip.getY() - 9.0f, 16.0f, 12.0f), juce::Justification::centredLeft, false);
        }
    }

    g.setColour (lampOn());
    g.drawVerticalLine ((int) playheadX(), tabGlass.getY() + 4.0f, tabGlass.getBottom() - 4.0f);
    g.fillRect (playheadX() - 1.0f, tabGlass.getY() + 4.0f, 3.0f, tabGlass.getHeight() - 8.0f);
    g.restoreState();

    if (notes.empty())
    {
        g.setColour (creamDim());
        g.setFont (font (Face::SemiBold, 14.0f));
        g.drawText (take.isEmpty() ? "The tab appears here." : hasNeck ? "Press Tab it to work out the tab of this take." : "Mark the neck, then press Tab it.", tabGlass.reduced (60.0f, 0.0f), juce::Justification::centred, false);
    }
}
}
#endif
