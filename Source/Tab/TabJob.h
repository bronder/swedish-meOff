// Runs the tab engine on a thread of its own, for the Tab page. No JUCE in here (the page owns the messages to the screen).
// One analysis at a time; start() returns at once; the callbacks come from the working thread.
#pragma once
#include "TabEngine.h"
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace tab
{
struct JobInput
{
    std::wstring videoPath;
    std::string modelsFolder;                 // holds basic_pitch.onnx, hand_detector.onnx, hand_landmarks_detector.onnx
    std::vector<float> mono;                  // the clean guitar sound
    int sampleRate = 44100;
    NeckMarks neck;
    double videoSeconds = 0.0;                // for the progress estimate
};

struct JobOutcome
{
    std::optional<TabResult> result;          // empty when cancelled or failed
    bool cancelled = false;
    std::string error;                        // a sentence for the person, empty when fine
};

class Job
{
public:
    using Progress = std::function<void (const std::string& stage, double fraction)>;
    using Done = std::function<void (JobOutcome&&)>;

    ~Job() { cancel(); join(); }

    bool running() const { return busy.load(); }
    void start (JobInput input, Progress onProgress, Done onDone);
    void cancel() { stopFlag.store (true); }

private:
    void join() { if (worker.joinable()) worker.join(); }
    std::atomic<bool> stopFlag { false }, busy { false };
    std::thread worker;
};

// Plain helper for tests: the same run, on the calling thread.
JobOutcome runJob (const JobInput&, const Job::Progress&, const std::atomic<bool>* cancel);
}
