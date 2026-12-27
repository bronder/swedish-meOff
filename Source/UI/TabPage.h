/* TabPage -- the Tab page: pick a take, let the computer work out the tab from the sound and the video of the hand, watch the video with the tab
   moving underneath, and fix what it got wrong. Only built with the tab engine (SHRED_TAB_ENGINE).

   Files per take, in AmpSim/TabWork/<take name>/ (see docs/tab-engine-interface.md):
     neck.json   the four taps on the neck      tab.json   the engine's answer (replaced on every run)
     edits.json  the person's work: never replaced by a run, backed up before one, never dropped (a fix whose note moved shows up under "Please check"). */
#pragma once
#if SHRED_TAB_ENGINE

#include "Pages.h"
#include "TabVideo.h"
#include "../Tab/TabJob.h"
#include <array>

namespace ui
{
class TabPage : public Page, private juce::Timer
{
public:
    explicit TabPage (AmpProcessor&);
    ~TabPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // For the screenshot tool and the tests.
    void openTake (const juce::String& takeName);
    void setNow (double seconds);
    void startMarking();
    void startTab();
    void acceptMarks() { useTapsButton.onClick(); }
    bool busy() const { return job.running(); }
    int selectedIndex() const { return selected; }
    void changeSelected (int string, int fret, int finger);
    int uncertainCount() const { int n = 0; for (auto& c : checklist) n += ! c.done; return n; }
    int firstUncertain() const { for (auto& c : checklist) if (! c.done) return c.note; return -1; }
    double noteStart (int i) const { return notes[(size_t) i].start; }
    juce::String noteCell (int i) const { return cellText (notes[(size_t) i]); }
    void tapNeck (double x, double y);                      // picture pixels of the video
    juce::String statusLine() const { return status; }
    int noteCount() const { return (int) notes.size(); }
    void selectNote (int index);
    juce::File takeFolder() const { return workRoot().getChildFile (take); }
    juce::String textTab() const;

    static juce::File workRoot();
    static juce::File recordingsRoot();

private:
    struct Tech { juce::String type; double semis = 0; bool release = false; };
    struct Note
    {
        double start = 0, end = 0, key = 0;                 // key: the engine's start, which an edit is filed under
        int midi = 0, string = 0, fret = 0, finger = -1;
        bool decided = true, fingerSure = false, fromCamera = true, hidden = false, picked = true;
        bool engine = false, added = false, orphan = false, changed = false, confirmed = false, removed = false, checked = false;
        std::vector<Tech> tech;
    };
    struct Edit
    {
        double start = 0, end = 0;
        int string = 0, fret = 0, finger = -1, midi = 0;
        bool confirmed = false, removed = false, added = false, checked = false;
    };
    struct CheckItem { int note; juce::String text; bool done; };

    void timerCallback() override;
    void refreshTakes();
    void closeTake();
    void loadResult();
    void loadEdits();
    void saveEdits();
    void rebuildNotes (double keepKey = -1.0);
    Edit& editFor (const Note&);
    void confirmNote (int index);
    void removeSelected (bool remove);
    void undoSelected();
    void addNote();
    void hearSelected();
    void updateControls();
    void rebuildChecklist();
    void finishTab (tab::JobOutcome&&);
    void saveText();
    void togglePlay();
    void applySpeed (float s);
    double duration() const;
    double timeToX (double t) const { return playheadX() + (t - now) * pixelsPerSecond; }
    float playheadX() const;
    juce::Rectangle<float> pictureRect() const;
    bool saveNeck (const std::vector<std::array<double, 2>>& pts, double refTime) const;
    bool loadNeck();
    juce::String stageText (const juce::String& stage) const;
    static juce::String positionName (int string, int fret);
    juce::String cellText (const Note&) const;
    int noteAt (juce::Point<float>) const;
    static int openMidi (int string);
    static juce::String fmtTime (double seconds);

    AmpProcessor& processor;
    TabVideo video;
    tab::Job job;

    juce::ComboBox takeBox, stringBox, fingerBox;
    juce::TextButton licencesButton { "Licences" }, tabButton { "Tab it" }, markButton { "Mark the neck" }, saveButton { "Save tab (.txt)" }, cancelButton { "Cancel" },
                     playButton { "Play" }, loopButton { "Loop" }, slowButton { "0.5x" }, midButton { "0.75x" }, fullButton { "1x" },
                     fretDown { "-" }, fretUp { "+" }, rightButton { "Right" }, hearButton { "Hear it" }, removeButton { "Remove" },
                     undoButton { "Undo my change" }, addButton { "Add a note here" }, undoTapButton { "Undo last tap" }, useTapsButton { "Use these points" },
                     stopMarkButton { "Cancel" };
    juce::Slider scrub;

    std::vector<juce::String> takeNames;
    juce::String take, status;
    double now = 0.0, pixelsPerSecond = 200.0;
    bool scrubbing = false, marking = false, loopOn = false, hasNeck = false, recordingStopped = false;
    float speed = 1.0f;
    std::vector<std::array<double, 2>> taps;
    std::vector<std::array<double, 2>> neckPts;
    double neckRef = 0.0, markRef = 0.0;
    double progress = 0.0;
    juce::String stage;
    int imageWidthSeen = 0;

    std::vector<Note> base, notes;
    std::vector<std::array<double, 4>> overlayLines;      // fret and string lines over the marked picture, in picture pixels
    void buildOverlay();
    std::vector<Edit> edits;
    bool editsReadOnly = false;
    int selected = -1;
    std::vector<CheckItem> checklist;
    int checkScroll = 0;

    juce::Rectangle<float> videoGlass, tabGlass, checkRows;
    std::array<juce::Rectangle<float>, 8> rowRects {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TabPage)
};
}
#endif
