/*
    PluginProcessor.h -- the JUCE side of the amp: parameters, state, and the
    bridge from the host's audio buffers to the framework-free engine in
    dsp/AmpDSP.h.
*/
#pragma once

#include "Blocks.h"
#include "dsp/AmpDSP.h"
#include "dsp/fx/Boost.h"
#include "dsp/fx/CabSim.h"
#include "dsp/fx/Compressor.h"
#include "dsp/fx/Gate.h"
#include "dsp/fx/GateSet.h"
#include "dsp/fx/BarCounter.h"
#include "dsp/fx/Tremolo.h"
#include "dsp/fx/Multitrack.h"
#include "dsp/fx/PlayAlong.h"
#include "MidiControl.h"
#include "NamHost.h"
#include "dsp/fx/Modulation.h"
#include "dsp/fx/Delay.h"
#include "dsp/fx/Drive.h"
#include "dsp/fx/Pedals.h"
#include "dsp/fx/Pitch.h"
#include "dsp/fx/Eq10.h"
#include "dsp/fx/Eq7.h"
#include "dsp/fx/Wah.h"
#include "dsp/fx/Sustain.h"
#include "dsp/fx/PreDelay.h"
#include "dsp/fx/LowCut.h"
#include "dsp/fx/EqMeter.h"
#include "dsp/fx/Color.h"
#include "dsp/fx/Space.h"
#include "dsp/fx/RoomConvolver.h"
#include "dsp/fx/Doubler.h"
#include "dsp/fx/SpringReverb.h"
#include "dsp/fx/Limiter.h"
#include "dsp/fx/InputLevel.h"
#include "dsp/fx/Shimmer.h"
#include "dsp/fx/Metronome.h"
#include "dsp/fx/Tuner.h"

#include <atomic>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

class RigHistory;
class MidiPump;

class AmpProcessor : public juce::AudioProcessor
{
public:
    AmpProcessor();
    ~AmpProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    /** How much of the time a block has the processor is using, 0..1 and more (1 is the limit before the sound breaks up): a quick rise, a slow fall, read by the window's CPU readout. */
    float getCpuLoad() const { return cpuLoad.load(); }
    /** The lowest gain the output limiter used since the last call (1 = it did nothing), for the light beside its switch. Message thread. */
    float takeLimiterGain() { return limiterLowest.exchange (1.0f); }

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

        /** Which shimmer is used: 0 the first one, 1 Glass, 2 Pad, 3 Dream. */
    void setShimmerVoicing (int v) { shimmerVoicing = v; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // Keep in step with PRODUCT_NAME in CMakeLists.txt.
    const juce::String getName() const override { return "shred-meOff"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // For the editor: switch the cabinet to an IR file, or back to the built-in
    // one. Both read the disk or build the IR on the calling thread and hand the
    // result to the audio thread, which alone may touch the convolution.
    // requestIrFile returns false if the file can't be used, and leaves the
    // cabinet as it was.
    bool requestIrFile (const juce::File& file, int slot = 0);
    void requestBuiltinCab();
    void clearSecondIr();          // empties slot 2

    // The folder whose audio files the editor lists next to the built-in cabinet:
    // AmpSim/IRs in the user's home folder (not Documents, which is often synced to the cloud). Drop a file in to add a cabinet.
    static juce::File irFolder();

    // Space (on the Cab page): where a room of your own goes, and which room is in use (0 none, 1 your file, 2 the one ToneGrid installed, 3 the built-in room).
    static juce::File spaceRoomFile();
    int getSpaceRoomSource() const { return spaceRoomSourceKind.load(); }

    // What the IR file chooser should offer: the audio formats this build can decode.
    static juce::String irFilePatterns();

    // Removing IRs from the library. Only a file directly inside irFolder() is ever touched (never the original it was copied
    // from); it goes to the Windows Recycle Bin, so a slip can be undone there. A slot that was using it falls back to the
    // built-in cabinet (slot 1) or to empty (slot 2). Returns false, with a reason, if the file isn't one of the library's.
    bool deleteIrFile (const juce::File& file, juce::String& problem);
    juce::File savedIrFile (int slot = 0) const;   // the IR file in a slot, or an empty File for the built-in cabinet / empty slot
    // The saved presets (rig and cabinet) that point at this IR; they fall back to the built-in cabinet when loaded.
    juce::StringArray presetsUsingIr (const juce::File& file) const;

    // Tells the editor when the cabinet's IR has changed. Callbacks arrive on the message thread.
    juce::ChangeBroadcaster irBroadcaster;

    // Where the chosen IR file is remembered in the plugin's state.
    static const juce::Identifier cabIrProperty;
    static const juce::Identifier cabIr2Property;   // the file in the second slot, if any

    // The order of the blocks in the signal chain. Saved in the state (as text, so it is not an automatable
    // parameter) and read by the audio thread through an atomic. setChainOrder ignores an order that breaks
    // the rules (see Blocks.h). The change broadcaster tells the editor, on the message thread.
    // What the gate's page draws (the loudest input sample of the last block and the lowest gain it was given, in dB, and
    // where it opens). Safe to call from the message thread; only meaningful while the gate is on.
    float getGateInputDb() const { return gate.getInputDb(); }
    float getGateGainDb() const  { return gate.getGainDb(); }
    float getGateOpenDb() const  { return gate.getOpenDb(); }

    // What the tremolo's page draws: where in its cycle it is (0..1) and the lowest gain of the last block, and the cycles a second now (the Rate knob, or a tempo and a note).
    float getTremoloPhase() const { return tremolo.getPhase(); }
    float getTremoloGain() const  { return tremolo.getGain(); }
    float getTremoloHz() const    { return tremoloHz.load(); }
    /** The sweep's cycles a second for the phaser (Mod), Chorus or Flanger now: the Rate knob, or a tempo and a note in tempo mode (for the page). */
    float getModulationHz (int block) const { const int s = modSlot (block); return s < 0 ? 0.0f : modulationHz[s].load(); }
    /** Where the wah's filter sits now, 0 (heel) to 1 (toe): the Pedal knob plus whatever Auto adds (for the page). */
    float getWahPosition() const  { return wahPosition.load(); }
    /** A tap of the tempo from the keyboard (the T key): the Metronome's tempo and the Delay's tempo follow, as for MIDI control change 31. Returns the tempo, or 0 on a first tap. Message thread. */
    double tapTempoFromKeyboard();

    /** The sustainer's live numbers, for its page: the level it hears and the gain it applies, in dB. */
    /** How far the Compressor pulled the level down in the last block (dB, 0 or more; 0 while it is off), for the meter on its page. */
    float getCompReductionDb() const { return compReductionDb.load(); }
    float getSustainLevelDb() const { return sustainLevelDb.load(); }
    float getSustainGainDb() const  { return sustainGainDb.load(); }

    // The modulation block's sweep position (0..1), for its page.
    float getModulationPhase (int block = blocks::Mod) const { return block == blocks::Chorus ? chorus.getPhase() : block == blocks::Flanger ? flanger.getPhase() : modulation.getPhase(); }

    blocks::Order getChainOrder() const;
    void setChainOrder (const blocks::Order&);
    juce::ChangeBroadcaster chainBroadcaster;
    static const juce::Identifier chainOrderProperty;

    // Blocks the user has taken off the strip (a saved list of block keys; none by default). Hiding a block switches it off; a hidden block
    // that is on (a loaded preset, MIDI) is drawn anyway, so nothing audible is ever out of sight.
    int getHiddenMask() const;

    // Reset the chain: every pedal off and taken off the board, the amp's dials (both channels) at 12 o'clock, the EQ flat. The cab, loaded
    // profiles, input and output levels and saved presets are left alone. It is one step for Undo.
    void resetChain();
    void setBlockHidden (int block, bool hidden);
    static const juce::Identifier hiddenBlocksProperty;

    // Neural Amp Modeler profiles, one per amp channel (0 = channel 1, 1 = channel 2). The file is saved with the rig as the property namPath1 / namPath2;
    // the parameters amp.source1 / amp.source2 choose between the built-in preamp and the profile, amp.match levels profiles to a common loudness.
    NamHost nam;
    std::unique_ptr<juce::Timer> namSelfTest;   // see the end of the constructor
    /** True while the channel in use plays a profile that includes its own cabinet (or the player chose no cab): the Cab block is then bypassed. */
    bool cabBypassedByProfile() const;
    void loadNamProfile (int channel, const juce::File&);
    juce::ChangeBroadcaster namLibraryBroadcaster;   // a profile was added to the NAM library (or one was removed)
    void clearNamProfile (int channel);
    static const juce::Identifier namPathProperty1, namPathProperty2;
    static const juce::Identifier rigPresetProperty;   // the whole-rig preset last loaded or saved, so it can be shown as selected after a restart

    juce::String currentRigPreset() const { return apvts.state.getProperty (rigPresetProperty).toString(); }
    /** True when the rig no longer matches the saved preset of that name (knobs, cabinet files or chain order changed). */
    bool rigPresetEdited (const juce::String& name) const;

    // Loudest sample since the editor last asked, for its level meters.
    float takeInputPeak()  { return inputPeak.exchange (0.0f); }
    /** The loudest raw sample of the guitar (before the Input level) since the last call, for the clip lamp. */
    float takeRawInputPeak() { return rawInputPeak.exchange (0.0f); }

    // "Set level": listen to the raw guitar for a few seconds, then set the Input level so the loudest peak lands where the rig was
    // voiced (amp::fx::InputLevel). The audio thread only measures; pollInputLevel() (the editor's timer) does the setting.
    static constexpr double inputLevelListenSeconds = 5.0;
    void startInputLevel();
    void cancelInputLevel()  { levelListening.store (false); levelSamplesLeft.store (0); }
    bool isListeningForLevel() const { return levelListening.load(); }
    float inputLevelSecondsLeft() const { return rate > 0.0 ? (float) (levelSamplesLeft.load() / rate) : 0.0f; }
    /** Call from the message thread. When the listening has finished it decides, sets the knob and returns true (result is then the outcome). */
    bool pollInputLevel (amp::fx::InputLevel::Result& result);

    // The Gate page's "Set threshold": two seconds of quiet, then the gate's Threshold goes 6 dB above the loudest noise heard
    // (amp::fx::GateSet). The audio thread only keeps the peak of what reaches the chain (after the Input level, where the gate
    // sits in the default order) while it listens; nothing runs the rest of the time.
    static constexpr double gateListenSeconds = 2.0;
    void startGateListen();
    void cancelGateListen()  { gateListening.store (false); gateSamplesLeft.store (0); }
    bool isListeningForGate() const { return gateListening.load(); }
    float gateListenSecondsLeft() const { return rate > 0.0 ? (float) (gateSamplesLeft.load() / rate) : 0.0f; }
    /** Call from the message thread. When the listening has finished it decides, sets the Threshold knob and returns true. */
    bool pollGateListen (amp::fx::GateSet::Result& result);
    // The delay's time as it is playing now, in ms, and the host's tempo (0 when there is none). For the pedal page.
    float getDelayMs() const { return delayMs.load(); }
    double getHostBpm() const { return hostBpm.load(); }

    // Presets are files in the AmpSim/Presets folder of the user's home: the whole rig (every knob, switch, the order of the
    // blocks and the chosen IRs) in "Rig", or one block's settings in a folder named for the block (a block preset leaves the
    // block's on/off switch alone). `block` is a blocks::Id, or -1 for the whole rig. Call these on the message thread.
    struct PresetResult { bool ok = false; juce::String message; };   // message: the error, or a warning when ok

    static juce::File presetRoot();   // AmpSim/Presets in the home folder (SHRED_PRESET_FOLDER points it somewhere else; the checks use that)
    static juce::File presetFolder (int block);
    static juce::File presetOrderFile();
    static juce::File favouritesFilePath();
    juce::StringArray listPresets (int block) const;
    PresetResult savePreset (int block, const juce::String& name);
    PresetResult loadPreset (int block, const juce::String& name);
    bool deletePreset (int block, const juce::String& name);

    // The rig presets that come with the app (see FactoryPresets.h). They are not files: they cannot be deleted, saving over a name makes an ordinary
    // preset of your own, and the loaded one is remembered as "factory:<name>" so it can be shown as selected (and as edited). Loading one is a normal
    // whole-rig load that leaves the input and output levels and the metronome alone, and uses the built-in cabinet.
    static juce::StringArray factoryPresetNames();
    static juce::String factoryPresetAbout (const juce::String& name);
    static const juce::String factoryPrefix;       // "factory:"
    PresetResult loadFactoryPreset (const juce::String& name);

    // Favourites and stepping (the preset picker's star and arrows, and MIDI control change 44 and 45). A favourite is a preset you marked; the list is kept in
    // AmpSim/Presets/favourites.txt, one "rig|Name" (or "rig|factory:Name", or "<block key>|Name") per line, and a name with no preset behind it is ignored.
    // Stepping goes to the next or previous preset of the whole-rig list (your own, then the factory ones), round the end; once you have marked any rig
    // favourites it steps through those only. With no preset loaded yet, next is the first and previous the last. Message thread only.
    juce::StringArray favouritePresets (int block) const;                            // the ones that still exist, in list order (own first; "factory:" ones last for the rig)
    bool isFavouritePreset (int block, const juce::String& name) const;
    juce::StringArray favouriteNames (int block) const;   // all of a block's favourites in one read (-2 is the cabinet IRs, by full path)
    void setFavouritePreset (int block, const juce::String& name, bool favourite);
    PresetResult stepRigPreset (int direction);                                       // +1 next, -1 previous; the name of the one loaded is in PresetResult::message when ok

    // The preset manager (the Presets section of the library window). Your own whole-rig presets keep the order you give them (AmpSim/Presets/order.txt, one "rig|Name" a line;
    // ones it does not name follow in name order), and the arrows step through them in that order. The factory ones keep theirs.
    struct RigPresetInfo
    {
        bool valid = false;
        int channel = 0;            // 0 or 1: the channel the preset plays
        bool nam = false;           // that channel plays a NAM profile (and has one named)
        juce::String namPath;       // the profile's file, as saved
        float gain = 0.0f;          // the channel's Gain knob (0..10)
    };
    RigPresetInfo rigPresetInfo (const juce::String& name) const;                    // a name, or "factory:Name"
    PresetResult renameRigPreset (const juce::String& from, const juce::String& to); // your own presets only; favourites and the loaded one follow the new name
    PresetResult duplicateRigPreset (const juce::String& name);                      // a copy of yours (or of a factory one) as "<name> copy"; its name is in PresetResult::message when ok
    void moveRigPreset (const juce::String& name, int delta);                        // one of yours up (-1) or down (+1) the order
    juce::ChangeBroadcaster presetBroadcaster;   // a preset was loaded: pages that hold values outside the parameters may refresh

    // Undo / redo of the whole rig (every knob, switch, the order of the blocks and the chosen IRs; the metronome
    // and the other tools are left out, so undoing never changes the click). 
    // A change is one step once the knobs have been still for a third of a second. Message thread only.
    bool canUndoRig() const;
    bool canRedoRig() const;
    bool undoRig();
    bool redoRig();
    // MIDI control (see MidiControl.h): the audio thread queues what it reads, the message thread applies it (the editor does not need to be open).
    void applyMidiActions();                    // the plugin's own timer calls this; tests call it directly
    int getMidiMessageCount() const { return midiCount.load(); }
    juce::String getLastMidiText() const;       // what the last control did: "CC 20 = 127: Compressor on", for the MIDI page
    juce::String getLastMidiMessage() const;    // the last message of any kind: "CC 20 = 127"

    // MIDI learn: pick what to teach (a control number from MidiControl.h's list), then move a control on the device; the next control change it sends does that job from then on.
    // The table is kept in a file (midiMapFile) shared by every copy of the plugin on the computer.
    struct MidiTarget { int cc; juce::String label; };
    static std::vector<MidiTarget> midiTargets();             // everything that can be taught, in the order the MIDI page lists them
    static juce::String midiTargetLabel (int cc);             // "Wah on or off", "Tap tempo", ...
    static juce::File midiMapFile();
    void startMidiLearn (int targetCc);
    void cancelMidiLearn() { learnTarget.store (-1); }
    int getMidiLearnTarget() const { return learnTarget.load(); }
    std::vector<std::pair<int, int>> getMidiMappings() const;   // (the number your device sends, what it does), in number order
    void clearMidiMap();
    void clearMidiMapping (int incoming);
    void flushRigHistory (bool force = false); // makes a pending change a step (the editor's timer does this; tests call it directly)
    void resetRigHistory();                    // forget all steps and slots: the rig as it is now is the start
    juce::ChangeBroadcaster historyBroadcaster; // steps or the slot changed

    // The EQ page's band meters: ten peaks since the last call.
    void takeEqBandPeaks (float (&out)[amp::fx::eqBands]) { eqMeter.take (out); }

    // The tuner listens to the raw guitar while it is open, and the output is muted meanwhile.
    void setTunerOpen (bool open) { tunerOpen.store (open); }
    amp::fx::TunerReading getTuner() const { return tuner.read(); }
    void setTunerReferenceHz (float hz) { tuner.setReferenceHz (hz); }

    // The metronome: tempo, beats and level are parameters (metro.*); it runs only when started here, and is never saved as running.
    void setMetronomeRunning (bool run) { metroRunning.store (run); }
    bool isMetronomeRunning() const { return metroRunning.load(); }
    int getMetronomeBeat() const { return metronome.getBeat(); }
    int getTrainerBar() const { return metronome.getTrainerBar(); }       // 1-based, 0 when stopped or the trainer is off
    int getMetronomeDropoutPosition() const { return metronome.getDropoutPosition(); }   // place in the play/silent cycle, 0 when it is off or stopped
    float getMetronomeBpm() const { return metronome.getCurrentBpm(); }   // the tempo being clicked now, 0 when stopped

    // The recording click: the four count-in clicks and, if wanted, the same click kept going during the take. The volume (0..10) is its own,
    // apart from the metronome page's Click level. Heard on the output only, never in the take, the video's sound or the clean guitar file.
    void setClickVolume (float volume) { clickVolume.store (juce::jlimit (0.0f, 10.0f, volume)); }
    float getClickVolume() const { return clickVolume.load(); }
    void setClickDuringTake (bool keepGoing) { clickDuringTake.store (keepGoing); }
    bool getClickDuringTake() const { return clickDuringTake.load(); }

    // Recording the mixed output (after the output level, without the metronome) to a WAV file, written off the audio thread.
    // startRecording returns the file, or an empty File if it couldn't start. Never overwrites an earlier take.
    static juce::File recordingFolder();
    // countInBeats > 0 starts the metronome's clicks first (not recorded) and begins the take on the beat after the last
    // click, to the sample; isRecording() turns true then. withTap also feeds the same audio to a FIFO for the video
    // recorder (pullAudioTap), starting at the same sample.
    juce::File startRecording (int countInBeats = 0, bool withTap = false);
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    bool isCountingIn() const { return countInActive.load(); }
    /** Cancels a count-in that has not begun the take, and deletes the empty file. */
    void cancelCountIn();

    // The audio tap: what the take hears, in order, for the video file. Samples handed over so far = tapSamples().
    int pullAudioTap (float* left, float* right, int maxSamples);
    juce::int64 tapSamples() const { return tapPushed.load(); }
    bool tapOverflowed() const { return tapOverflow.load(); }
    double currentSampleRate() const { return rate; }
    double getRecordedSeconds() const { return rate > 0.0 ? (double) recordedSamples.load() / rate : 0.0; }
    juce::File getLastRecording() const { const juce::ScopedLock lock (recordingInfoLock); return lastRecordingFile; }

    // Every take also keeps the raw guitar (before the input level, the effects and the amp) as "<take> (clean guitar).wav":
    // mono, 24-bit, same sample rate, starting and ending on the same samples as the take. Empty if it couldn't be made.
    juce::File getLastGuitarRecording() const { const juce::ScopedLock lock (recordingInfoLock); return lastGuitarFile; }

    float takeOutputPeak() { return outputPeak.exchange (0.0f); }

    // The four-track recorder. The audio memory (about 120 s of stereo a track) is taken the first time the recorder is opened; it is
    // sized for the sample rate of that moment, so after the rate changes the recorder is switched off until the app is restarted.
    amp::fx::Multitrack& recorder() { return multitrack; }

    // The play-along player (PlayAlong.h): a song or backing track to practise with, slowed down and looped. It is added to the output last, so it never goes through
    // the rig and is never in a take. Not part of a rig, a preset or the session.
    amp::fx::PlayAlong& getPlayAlong() { return playAlong; }
    juce::Result loadPlayAlongFile (const juce::File& file);   // message thread; reads, resamples to the current rate and hands the track over
    void clearPlayAlong();
    /** Play along's bar counter: the song's tempo, beats per bar and where beat 1 falls. Message thread only; put back to its start when a track is loaded or removed. */
    amp::fx::BarCounter& getBarCounter() { return barCounter; }
    /** Remembers the counter for the loaded track in a file beside the midi map (tempo, beat 1 and beats in a bar, per file path). */
    void rememberBarCounter (const juce::File& track);
    /** Puts the counter for a track back as it was last left; a track it has not seen gets the starting counter. Returns true when it knew the track. */
    bool recallBarCounter (const juce::File& track);
    void setBarCounterFile (const juce::File& file) { barCounterFile = file; barStoreLoaded = false; }
    juce::File barCounterFile;
    juce::File getPlayAlongFile() const { return playAlongFile; }
    const std::vector<float>& getPlayAlongPeaks() const { return playAlongPeaks; }   // 0..1, a picture of the track (message thread)
    static constexpr double maxPlayAlongSeconds = 600.0;
    bool openRecorder();                                   // true when the recorder can be used (memory taken, rate unchanged)
    bool recorderRateChanged() const { return multitrackRateOff; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

private:
    friend class RigHistory;
    friend class MidiPump;
    void applyState (const juce::ValueTree& loaded);
    juce::ValueTree factoryTree (const juce::String& name) const;   // the state a factory preset stands for (invalid if there is none)
    static juce::StringArray blockParameterIds (int block);
    void useSavedIr (double sampleRate);      // loads the IRs the state names (or the built-in one) into the cabinet
    void useBuiltinIr (double sampleRate);
    void sendIr (int slot, const juce::AudioBuffer<float>&);

    // One per effect block: the on/off crossfade and the dry copy it needs while fading.
    struct FxSlot
    {
        juce::SmoothedValue<float> mix;      // 0 = bypassed, 1 = running
        juce::AudioBuffer<float> dry;
        bool running = false;                // false means the effect holds no old sound

        // An effect that adds latency (the drive's oversampler) is matched on the bypass side by this delay, so the
        // on/off crossfade lines up and the total delay doesn't change with the switch.
        juce::AudioBuffer<float> history;    // the last samples that went in
        int latency = 0;
        int writePos = 0;
    };

    // The parameter handles of a block, looked up once.
    struct FxPtrs
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* knob[blocks::maxKnobs] {};
    };

    static void delayInto (FxSlot&, const float* const* in, float* const* out, int numChannels, int numSamples);

    template <class Effect>
    void runEffect (FxSlot&, Effect&, bool on, float* const* channels, int numChannels, int numSamples);
    void resetEffects();
    float knobValue (blocks::Id block, int index) const { return fxPtrs[block].knob[index]->load() * 0.1f; }
    bool blockOn (blocks::Id block) const { return fxPtrs[block].on != nullptr && fxPtrs[block].on->load() > 0.5f; }
    void processCabinet (float* const* channels, int numChannels, int numSamples);
    void processReverb (float* const* channels, int numChannels, int numSamples);

    // The reverb's impulse depends on its Decay, Size and Tone. A thread of its own rebuilds it a moment after a
    // knob stops moving, and the audio thread picks the new one up at the start of its next block.
    struct RoomBuilder : public juce::Thread
    {
        explicit RoomBuilder (AmpProcessor& p) : juce::Thread ("Room builder"), owner (p) {}
        void run() override;
        AmpProcessor& owner;
    };

    static std::unique_ptr<juce::AudioBuffer<float>> makeRoomBuffer (double sampleRate, float decay, float size, float tone, int type = 0);
    static std::unique_ptr<amp::fx::roomconv::Engine> makeRoomEngine (double sampleRate, float decay, float size, float tone, int type);
    void readRoomKnobs (float (&out)[4]) const;   // decay, size, tone (0..1) and the type (0..4)
    void applyPendingRoom (double sampleRate);

    std::unique_ptr<RoomBuilder> roomBuilder;
    juce::SpinLock roomLock;
    std::unique_ptr<amp::fx::roomconv::Engine> pendingRoom;   // built (spectra and all) on the builder thread
    std::atomic<double> roomRate { 0.0 };
    std::atomic<float> roomApplied[4] { 0.5f, 0.5f, 0.5f, 0.0f };   // the knob values (0..1) the loaded impulse was built for

    amp::fx::EqMeter eqMeter;
    amp::fx::Tuner tuner;
    amp::fx::Metronome metronome;
    amp::fx::Doubler doubler;
    amp::fx::Color color;   // after the cabinet: the amp's Color control (0 = not in the sound at all)
    amp::fx::Space space;   // after Color: a stereo room (0 = not in the sound at all)
    std::atomic<int> spaceRoomSourceKind { 0 };
    void prepareSpace (double sampleRate, int maxBlock);
    amp::fx::OutputLimiter limiter;
    amp::fx::Multitrack multitrack;
    amp::fx::PlayAlong playAlong;
    juce::File playAlongFile;
    std::vector<float> playAlongPeaks;
    double playAlongLoadedRate = 0.0;
    bool multitrackRateOff = false;
    std::atomic<float> clickVolume { 7.0f };
    std::atomic<bool> clickDuringTake { false };
    std::atomic<bool> takeStartedWithCountIn { false };
    std::atomic<bool> tunerOpen { false }, metroRunning { false };
    std::atomic<float>* metroBpm = nullptr, * metroBeats = nullptr, * metroLevel = nullptr, * metroAccent = nullptr;
    std::atomic<float>* metroTrainer = nullptr, * metroStep = nullptr, * metroEvery = nullptr, * metroTop = nullptr;
    std::atomic<float>* metroSubdiv = nullptr, * metroDropout = nullptr, * metroPlayBars = nullptr, * metroSilentBars = nullptr;
    juce::SmoothedValue<float> tunerMute { 1.0f };

    juce::TimeSliceThread recordThread { "shred-meOff recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer, guitarWriter;
    juce::SpinLock writerLock;
    std::atomic<bool> recording { false };
    std::atomic<bool> countInActive { false }, countInRestart { false }, tapArmed { false }, tapOn { false }, tapOverflow { false };
    std::atomic<juce::int64> countInLeft { 0 }, tapPushed { 0 };
    int countInBeatsTotal = 4;
    static constexpr int tapSize = 1 << 19;
    juce::AbstractFifo tapFifo { tapSize };
    std::vector<float> tapLeft = std::vector<float> (tapSize), tapRight = std::vector<float> (tapSize);
    std::atomic<juce::int64> recordedSamples { 0 };
    double rate = 0.0;
    mutable juce::CriticalSection recordingInfoLock;
    juce::File lastRecordingFile, lastGuitarFile;
    juce::AudioBuffer<float> guitarCopy;           // the raw input of this block, for the take's guitar file

    amp::Amp engine;
    amp::fx::Gate gate;
    amp::fx::Tremolo tremolo;
    amp::fx::Modulation modulation;   // the phaser
    amp::fx::Modulation chorus, flanger;
    std::atomic<float>* modMode = nullptr;
    std::atomic<float> tremoloHz { 0.0f };
    static int modSlot (int block) { return block == blocks::Mod ? 0 : block == blocks::Chorus ? 1 : block == blocks::Flanger ? 2 : -1; }
    std::atomic<float> modulationHz[3] { { 0.0f }, { 0.0f }, { 0.0f } };
    std::atomic<float>* modSync[3] {}, * modHost[3] {}, * modDivision[3] {};
    void moveChorusMixToCurve();
    float modulationSyncHz (int slot) const;   // 0 unless the block is in tempo mode
    std::atomic<float> wahPosition { 0.5f };
    std::atomic<float> sustainLevelDb { -120.0f }, sustainGainDb { 0.0f }, compReductionDb { 0.0f };
    std::atomic<float> midiWahPedal { -1.0f };   // the expression pedal's last position (0..1) waiting for the message thread; negative when none
    std::atomic<float>* tremSync = nullptr, * tremHost = nullptr, * tremDivision = nullptr;
    amp::fx::Compressor compressor;
    amp::fx::Boost boost;
    amp::fx::Drive drive;
    amp::fx::Jade jade;
    amp::fx::Lemon lemon;
    amp::fx::Gilt gilt;
    amp::fx::Gnaw gnaw;
    amp::fx::Fuzz fuzz;
    amp::fx::Octave octave;
    amp::fx::Harmonizer harmonizer;
    amp::fx::Eq7 contour;
    amp::fx::Wah wah;
    amp::fx::Sustain sustainer;
    amp::fx::Eq10 eq;
    amp::fx::Delay delay;
    FxSlot slots[blocks::Count];
    FxPtrs fxPtrs[blocks::Count];
    std::atomic<float>* delayPingPong = nullptr, * delayMode = nullptr, * chorusType = nullptr, * delaySync = nullptr, * delayHost = nullptr, * delayTempo = nullptr, * delayDivision = nullptr;
    std::atomic<float> delayMs { 0.0f };
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<float>* inputLevelDb = nullptr, * outputLevelDb = nullptr;
    std::atomic<float>* doublerOn = nullptr, * doublerMs = nullptr;
    std::atomic<float>* colorAmount = nullptr, * colorMode = nullptr, * colorOn = nullptr, * spaceAmount = nullptr, * namIn1Db = nullptr, * namIn2Db = nullptr;
    std::atomic<float>* limiterOn = nullptr;
    std::atomic<float>* monoOn = nullptr;       // the bottom bar's Mono switch: both sides play the sum of the two
    juce::SmoothedValue<float> monoMix { 0.0f };   // 0 = stereo, 1 = mono (glides over 20 ms so the switch does not click)
    std::atomic<float> limiterLowest { 1.0f };   // the lowest limiter gain since the window last took it (1 = nothing limited)
    juce::SmoothedValue<float> inputGain { 1.0f }, outputGain { 1.0f };

    std::atomic<std::uint64_t> chainPacked { 0 };      // counts the orders published; the order the user wants is in orderRing at this count
    std::array<blocks::Order, 64> orderRing {};
    juce::CriticalSection orderLock;                   // one writer at a time (never taken on the audio thread)
    std::uint64_t activePacked = 0;                    // the count of the order the audio is running; follows after a short fade
    blocks::Order activeOrder {};
    void publishOrder (const blocks::Order&);
    bool orderFadingOut = false;
    juce::SmoothedValue<float> orderGain;
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }, rawInputPeak { 0.0f };
    std::atomic<float> levelRawPeak { 0.0f };          // the loudest raw sample while "Set level" listens
    std::atomic<long long> levelSamplesLeft { 0 };
    std::atomic<bool> levelListening { false };
    std::atomic<float> gateHeardPeak { 0.0f };         // the loudest sample that reached the chain while "Set threshold" listens
    std::atomic<long long> gateSamplesLeft { 0 };
    std::atomic<bool> gateListening { false };

    // Keeps the larger of the stored and new peak without losing one that the editor's read lands in the middle of.
    static void raisePeak (std::atomic<float>& store, float peak) noexcept
    {
        auto seen = store.load (std::memory_order_relaxed);

        while (peak > seen && ! store.compare_exchange_weak (seen, peak, std::memory_order_relaxed)) {}
    }

    amp::fx::CabSim cabSim;                        // the cabinet: two IR slots and the voicing after them
    amp::fx::RoomConvolver room;   // the reverb: a synthesised room, mixed in after the cabinet (a head block of 256 samples: cheaper, and the impulse is trimmed to match)

    juce::AudioBuffer<float> dryCopy;              // the amp's output, kept for the cabinet's on/off crossfade
    amp::fx::SpringReverb springReverb;   // the Spring type of the reverb (the other types are the convolution above)
    bool springActive = false;
    void runRoom (juce::dsp::AudioBlock<float> block, int numChannels);
    juce::AudioBuffer<float> roomWet;
    juce::SmoothedValue<float> roomLevel;         // wet gain; 0 means the room is bypassed
    bool roomRunning = false;
    amp::fx::ReverbLowCut roomLowCut[2];          // after the pre-delay: the room is not fed the low end (0 = a wire)
    amp::fx::PreDelay roomPreDelay[2];            // in front of the room: the dry note speaks before the room answers (0 = a wire)
    amp::fx::ShimmerVoice shimmerVoiceFx[2];      // the redesigned shimmer (voicings 1 to 3)
    std::atomic<int> shimmerVoicing { 3 };        // 0 is the first Shimmer, kept for comparison; 1 Glass, 2 Pad, 3 Dream
    std::vector<float> shimmerRing[2], shimmerHeardRing[2];   // what the shifter made, and the swelled copy you hear, each kept long enough for the Delay knob
    static constexpr unsigned shimmerRingMask = 131071u;
    juce::SmoothedValue<float> shimmerDelaySamples;
    float shimmerShapeKey[3] { -1.0f, -1.0f, -1.0f };
    unsigned shimmerTime = 0;
    juce::AudioBuffer<float> shimmerHeard;
    amp::fx::OctaveUp shimmerShift[2];            // the reverb's shimmer: its wet, an octave up, fed back into its input
    juce::AudioBuffer<float> shimmerFb;
    juce::SmoothedValue<float> shimmerGain;       // 0 is off, and the reverb is then exactly as it was before Shimmer existed
    bool shimmerRunning = false;
    juce::SmoothedValue<float> cabinetMix;        // 0 = cabinet off, 1 = on

    std::unique_ptr<RigHistory> rigHistory;        // after apvts, so it goes first: it listens to the state

    // MIDI: a queue from the audio thread to the message thread, and what the last message was.
    struct MidiItem { midictl::Action action; int status = 0, d1 = 0, d2 = 0; };
    static constexpr int midiFifoSize = 128;
    juce::AbstractFifo midiFifo { midiFifoSize };
    MidiItem midiItems[midiFifoSize];
    double midiClock = 0.0;                        // samples seen by processBlock, the clock the taps are stamped with
    std::atomic<int> midiCount { 0 }, midiLastStatus { 0 }, midiLastD1 { 0 }, midiLastD2 { 0 };
    std::atomic<float>* midiChannel = nullptr;
    midictl::CcRemap ccRemap;
    std::atomic<int> learnTarget { -1 }, learnedFrom { -1 };
    std::atomic<bool> learnDone { false };
    void loadMidiMap();
    void saveMidiMap() const;
    amp::fx::BarCounter barCounter;
    amp::fx::BarCounterStore barStore;
    bool barStoreLoaded = false;
    void loadBarStore();
    midictl::TapTempo midiTap;
    midictl::TapTempo keyTap;
    void processBlockInner (juce::AudioBuffer<float>&, juce::MidiBuffer&);
    std::atomic<float> cpuLoad { 0.0f };
    juce::String lastMidiResult;                   // message thread only (readable from the editor's thread too: it is the same one)
    std::unique_ptr<MidiPump> midiPump;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmpProcessor)
};
