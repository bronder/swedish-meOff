/*
    NamModel.h -- a Neural Amp Modeler profile (.nam file) as the amp page uses it. Plain C++17 with no NAM or JUCE types in the header, so the
    app can include it as it is; the work is done in NamModel.cpp, which is built together with NeuralAmpModelerCore (MIT) as the library
    `ShredNam` (see cmake/Nam.cmake).

    A Model is made on a worker thread (loading and warming up take a moment) and then only ever used from the audio thread. If the profile was
    trained at another sample rate than the host runs at, the audio is resampled to the profile's rate and back (a windowed-sinc, streaming,
    allocation-free in process()); at equal rates there is no resampling and no latency.
*/
#pragma once

#include <memory>
#include <string>

namespace shrednam
{
struct Info
{
    std::string name;            // the file name without the extension
    std::string gearType;        // from the file's metadata, empty if it has none ("amp", "amp_cab", "amp_pedal_cab", "pedal", ...)
    std::string error;           // empty when the model loaded
    double modelRate = 48000.0;  // what it was trained at (48000 if the file does not say)
    double hostRate = 48000.0;
    bool resampled = false;      // modelRate differs from hostRate
    bool hasLoudness = false;
    float loudnessDb = 0.0f;     // as measured when it was made
    bool includesCab = false;    // gear_type says the capture includes a speaker cabinet
    bool hasInputLevel = false;  // metadata.input_level_dbu: the level (dBu of a full-scale sine) the profile was captured at
    float inputLevelDbu = 0.0f;
};

class Model
{
public:
    /** Loads a profile for a host running at hostRate with blocks of at most maxBlock samples. Returns null if it can't (info.error says why). Slow: not for the audio thread. */
    static std::unique_ptr<Model> load (const std::string& path, double hostRate, int maxBlock, Info& info);
    ~Model();

    /** Runs n mono samples (n <= maxBlock). Audio thread; in and out may be the same buffer. */
    void process (const float* in, float* out, int n);
    void reset();     // clears the resamplers only; safe on the audio thread
    void restart();   // also returns the network itself to its starting state (it runs a short warm-up: not for the audio thread)

    /** Delay through the resamplers in host samples (0 when the rates match). */
    int latencySamples() const;

    /** The linear gain that brings the profile to the level NAM's own plug-in uses (-18 dB loudness); 1 if the file has no loudness. */
    float levelMatchGain() const;

    const Info& info() const { return modelInfo; }

private:
    struct Impl;
    Model();
    std::unique_ptr<Impl> impl;
    Info modelInfo;
    int cachedLatency = 0;      // only used by the program's side of the DLL split (NamModelProxy.cpp)
    float cachedGain = 1.0f;
};
}
