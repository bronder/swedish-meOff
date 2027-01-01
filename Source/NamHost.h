/*
    NamHost.h -- the two Neural Amp Modeler profile slots (one per amp channel): loads a .nam file on a worker thread, hands the finished model
    to the audio thread without a lock, and keeps the old model alive until the audio thread can no longer be using it. A file that fails to
    load leaves the old model in place and the reason in the slot's status.
*/
#pragma once

#include "dsp/AmpDSP.h"
#include "dsp/NamModel.h"

#include <atomic>
#include <limits>
#include <memory>
#include <vector>

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

class NamHost : private juce::Thread
{
public:
    struct Status
    {
        bool loaded = false, loading = false;
        juce::String name, gearType, error, path;
        double modelRate = 0.0;
        bool resampled = false, includesCab = false, hasLoudness = false;
        float loudnessDb = 0.0f;
        bool hasInputLevel = false;
        float inputLevelDbu = 0.0f;   // the level the profile was captured at, when its file says
    };

    NamHost();
    ~NamHost() override;

    /** The rate and block size the audio will run at; models already chosen are loaded again for it. */
    void prepare (double sampleRate, int maxBlock);

    void load (int slot, const juce::File& file);   // asynchronous; the status says when it is done
    void clear (int slot);                          // forget the file; the audio thread keeps the model until the next block ends
    Status status (int slot) const;

    // Audio thread.
    amp::ExternalStage* stage (int slot) { return &stages[(size_t) slot]; }
    bool hasModel (int slot) const { return stages[(size_t) slot].model.load (std::memory_order_acquire) != nullptr; }
    bool includesCab (int slot) const { return cabFlag[(size_t) slot].load (std::memory_order_acquire); }   // the profile in this slot says it already includes a speaker cabinet
    float levelMatchGain (int slot) const;
    /** The dBu a full-scale sine was at when the profile was captured, or NaN when the file does not say. */
    float inputLevelDbu (int slot) const { return captureLevel[(size_t) slot].load (std::memory_order_acquire); }
    void blockBegin() { busy.store (true, std::memory_order_release); }
    void blockEnd()   { busy.store (false, std::memory_order_release); counter.fetch_add (1); }

    juce::ChangeBroadcaster changed;   // sent from the worker when a load finishes (the broadcaster delivers it on the message thread)

private:
    struct Stage : amp::ExternalStage
    {
        std::atomic<shrednam::Model*> model { nullptr };
        void process (const float* in, float* out, int n) override;
        int latencySamples() const override;
    };

    struct Retired { shrednam::Model* model; std::uint64_t counter; bool wasBusy; };

    void run() override;
    void retire (shrednam::Model*);
    void collect (bool everything);

    std::array<Stage, 2> stages;
    std::atomic<bool> busy { false };
    std::array<std::atomic<bool>, 2> cabFlag { { false, false } };
    std::array<std::atomic<float>, 2> captureLevel { { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::quiet_NaN() } };
    std::atomic<std::uint64_t> counter { 0 };

    mutable juce::CriticalSection lock;
    std::array<Status, 2> statuses;
    std::array<juce::String, 2> wanted;       // the files the slots should hold
    std::array<bool, 2> pending { { false, false } };
    std::vector<Retired> retired;
    double rate = 48000.0;
    int block = 512;
};
