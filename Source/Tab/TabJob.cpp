#include "TabJob.h"
#include "VideoReaderMF.h"
#include <windows.h>

// The engine's libraries start helper threads of their own (ONNX Runtime, OpenCV). While a job runs, every thread of this process that
// did not exist when it started is set to a low priority, so the amp's audio and the interface always come first.
#include <tlhelp32.h>
#include <set>
#include <chrono>
#include <algorithm>
namespace
{
std::set<DWORD> threadsNow()
{
    std::set<DWORD> ids;
    HANDLE snap = CreateToolhelp32Snapshot (TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return ids;
    THREADENTRY32 e { sizeof (e) };
    for (BOOL ok = Thread32First (snap, &e); ok; ok = Thread32Next (snap, &e))
        if (e.th32OwnerProcessID == GetCurrentProcessId()) ids.insert (e.th32ThreadID);
    CloseHandle (snap);
    return ids;
}

// The threads of the job also keep to the lower three quarters of the processors (at least one stays free), so the audio thread always finds a free core.
DWORD_PTR jobCores()
{
    SYSTEM_INFO si; GetSystemInfo (&si);
    const int n = (int) si.dwNumberOfProcessors;
    if (n < 2 || n > 63) return 0;
    const int use = std::max (1, n - std::max (1, n / 4));
    return (((DWORD_PTR) 1 << use) - 1);
}

void lowerNewThreads (const std::set<DWORD>& before)
{
    const DWORD_PTR cores = jobCores();
    for (const auto id : threadsNow())
        if (before.count (id) == 0)
            if (HANDLE h = OpenThread (THREAD_SET_INFORMATION, FALSE, id))
            {
                SetThreadPriority (h, THREAD_PRIORITY_LOWEST);
                if (cores != 0) SetThreadAffinityMask (h, cores);
                CloseHandle (h);
            }
}
}

namespace tab
{
namespace
{
struct MfSource : FrameSource
{
    MfSource (const std::wstring& p, int estimateFrames) : path (p), estimate (estimateFrames) { open(); }
    void open() { vr = std::make_unique<VideoReader> (path); }
    bool ok() const { return vr && vr->ok(); }
    int width() const override { return vr->width; }
    int height() const override { return vr->height; }
    double fps() const override { return vr->fps; }
    int frameCountEstimate() const override { return estimate; }
    bool rewind() override { open(); return vr->ok(); }
    bool next (const uint8_t*& rgb) override { if (! vr->read()) return false; rgb = vr->rgb.data(); return true; }
    std::wstring path; std::unique_ptr<VideoReader> vr; int estimate = 0;
};
}

JobOutcome runJob (const JobInput& in, const Job::Progress& progress, const std::atomic<bool>* cancel)
{
    JobOutcome out;

    try
    {
        MfSource probe (in.videoPath, 0);

        if (! probe.ok())
        {
            out.error = "The video of this take could not be opened.";
            return out;
        }

        const int estimate = std::max (1, (int) (in.videoSeconds * (probe.fps() > 1 ? probe.fps() : 30.0)));
        MfSource source (in.videoPath, estimate);
        const std::string d = in.modelsFolder + "/";
        EngineModels models { d + "basic_pitch.onnx", d + "hand_detector.onnx", d + "hand_landmarks_detector.onnx" };
        out.result = analyse (models, in.mono.data(), in.mono.size(), in.sampleRate, source, in.neck,
                              [&] (const char* stage, double f) { if (progress) progress (stage, f); }, cancel);
        out.cancelled = ! out.result.has_value();
    }
    catch (const std::exception& e)
    {
        out.error = e.what();
        out.result.reset();
    }

    return out;
}

void Job::start (JobInput input, Progress onProgress, Done onDone)
{
    if (busy.exchange (true))
        return;

    join();
    stopFlag.store (false);
    const auto before = threadsNow();
    worker = std::thread ([this, before, in = std::move (input), p = std::move (onProgress), d = std::move (onDone)]() mutable
    {
        SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);     // the amp's sound comes first
        std::atomic<bool> finished { false };
        std::thread lowerer ([&] { while (! finished.load()) { lowerNewThreads (before); std::this_thread::sleep_for (std::chrono::milliseconds (150)); } });
        auto outcome = runJob (in, p, &stopFlag);
        finished.store (true);
        lowerer.join();
        busy.store (false);
        if (d) d (std::move (outcome));
    });
}
}
