// Performance bench for the real processor, run the way Scott's setup runs it (48 kHz, 64-sample blocks).
//
// Every scenario switches a set of parameters on, runs the processor over a guitar-like signal block by block, and times each processBlock call.
// It prints the mean, the 99th percentile and the worst block as microseconds and as a share of the time one block has (64 samples at 48 kHz = 1333 us).
//
//     AmpSimPerfBench.exe [profile.nam] [seconds]
//
// With no profile the NeuralAmpModelerCore example wavenet_a1_standard.nam is used. The numbers depend on the machine: compare runs made on the same
// machine with nothing else busy, and look at the quietest of several repeats.
#include <juce_audio_devices/juce_audio_devices.h>
#include "PluginProcessor.h"
#include "dsp/AmpDSP.h"
#include "dsp/fx/RoomConvolver.h"
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 64;

using Setup = std::function<void (AmpProcessor&)>;

void setBool (AmpProcessor& p, const char* id, bool on)
{
    if (auto* param = p.apvts.getParameter (id))
        param->setValueNotifyingHost (on ? 1.0f : 0.0f);
    else
        std::cout << "  (no parameter " << id << ")\n";
}

void setKnob (AmpProcessor& p, const char* id, float normalised)
{
    if (auto* param = p.apvts.getParameter (id))
        param->setValueNotifyingHost (normalised);
    else
        std::cout << "  (no parameter " << id << ")\n";
}

void waitLoaded (AmpProcessor& p, int slot)
{
    for (int i = 0; i < 1200 && p.nam.status (slot).loading; ++i)
        juce::Thread::sleep (50);
}

struct Result { double meanUs, medianUs, p99Us, p999Us, maxUs; };

Result run (const Setup& setup, const juce::File& profile, double seconds)
{
    AmpProcessor p;
    p.setPlayConfigDetails (1, 2, rate, block);
    p.prepareToPlay (rate, block);

    if (profile.existsAsFile())
    {
        p.loadNamProfile (0, profile);
        waitLoaded (p, 0);
    }

    setup (p);
    p.prepareToPlay (rate, block);   // models and rooms are rebuilt for the settings
    waitLoaded (p, 0);
    juce::Thread::sleep (2500);      // the room builder thread (the long rooms take a moment)

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, block);
    juce::Random rng (7);
    double phase = 0.0;

    const auto fill = [&]
    {
        buffer.clear();

        for (int i = 0; i < block; ++i)
        {
            phase += 2.0 * 3.14159265358979 * 196.0 / rate;
            const float s = 0.25f * (float) std::sin (phase) + 0.08f * (float) std::sin (phase * 9.0) + 0.02f * (rng.nextFloat() - 0.5f);
            buffer.setSample (0, i, s);
        }
    };

    for (int i = 0; i < (int) (rate * 1.5 / block); ++i)   // warm-up: ramps, caches, first-touch pages
    {
        fill();
        p.processBlock (buffer, midi);
    }

    const int blocks = (int) (rate * seconds / block);
    std::vector<double> us ((size_t) blocks);

    for (int i = 0; i < blocks; ++i)
    {
        fill();
        const auto t0 = juce::Time::getHighResolutionTicks();
        p.processBlock (buffer, midi);
        us[(size_t) i] = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6;
    }

    double sum = 0.0;
    for (auto v : us)
        sum += v;

    std::sort (us.begin(), us.end());
    return { sum / blocks, us[(size_t) (blocks / 2)], us[(size_t) ((double) blocks * 0.99)], us[(size_t) ((double) blocks * 0.999)], us.back() };
}

void row (const std::string& name, const Result& r)
{
    const double budget = 1.0e6 * block / rate;
    std::printf ("%-46s mean %6.1f us (%5.1f%%)  median %6.1f   p99 %6.1f   p99.9 %6.1f   worst %7.1f us (%5.1f%% of a block)\n",
                name.c_str(), r.meanUs, 100.0 * r.meanUs / budget, r.medianUs, r.p99Us, r.p999Us, r.maxUs, 100.0 * r.maxUs / budget);
    std::fflush (stdout);
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::Process::setPriority (juce::Process::HighPriority);   // as close to an audio thread as a console program gets
    
    juce::File profile = juce::File (NAM_EXAMPLES).getChildFile ("wavenet_a1_standard.nam");
    double seconds = 8.0;
    std::string only;

    if (argc > 1)
        profile = juce::File (argv[1]);
    if (argc > 2)
        seconds = std::atof (argv[2]);
    if (argc > 3)
        only = argv[3];

    std::cout << "profile: " << profile.getFullPathName() << "\n48 kHz, " << block << "-sample blocks, one block is " << 1.0e6 * block / rate << " us\n\n";

    if (only.empty() || only == "AmpOnly")   // the built-in amp on its own: 8x oversampling, both preamps, tone stack (one channel, as the chain feeds it)
        for (int ch = 1; ch <= 2; ++ch)
        {
            amp::Amp a;
            a.prepare (rate, block);
            amp::Params prm;
            std::vector<float> buf (block);
            std::vector<double> us;
            float* chans[2] = { buf.data(), buf.data() };
            double ph = 0;
            for (int i = 0; i < 400000 / block * 8 ; ++i)
            {
                for (int n = 0; n < block; ++n) { ph += 0.0257; buf[(size_t) n] = 0.25f * (float) std::sin (ph) + 0.08f * (float) std::sin (ph * 9.0); }
                const auto t0 = juce::Time::getHighResolutionTicks();
                a.process (chans, 1, block, prm);
                if (i > 200) us.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6);
            }
            std::sort (us.begin(), us.end());
            std::printf ("amp::Amp alone (1 channel)                      median %6.1f us  p99 %6.1f\n", us[us.size() / 2], us[(size_t) (us.size() * 0.99)]);
            break;
        }

    if (only == "Parts")   // where the built-in amp spends its time, part by part (this mirrors Amp::process)
    {
        using namespace amp::detail;
        constexpr int F = 8;
        Oversampler os; os.prepare (F);
        CleanChannel cl; cl.prepare (rate * F); cl.setGain (0.3f);
        DriveChannel dr; dr.prepare (rate * F); dr.setGain (0.6f);
        OutputStage tn; tn.prepare (rate * F);
        const auto timeIt = [&] (const char* name, const std::function<void (float)>& body)
        {
            std::vector<double> us; double ph = 0; volatile float sink = 0;
            for (int i = 0; i < 3000; ++i)
            {
                const auto t0 = juce::Time::getHighResolutionTicks();
                for (int n = 0; n < block; ++n) { ph += 0.0257; body (0.25f * (float) std::sin (ph) + 0.08f * (float) std::sin (ph * 9.0)); }
                if (i > 200) us.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6);
            }
            std::sort (us.begin(), us.end()); sink = 0; (void) sink;
            std::printf ("%-40s median %6.1f us per %d host samples\n", name, us[us.size() / 2], block);
        };
        float up[8], acc = 0, out = 0;
        timeIt ("sin generation only", [&] (float x) { acc += x; });
        timeIt ("oversampler up + down", [&] (float x) { os.upsample (0, x, up); for (int k = 0; k < F; ++k) os.push (0, k, up[k], out); acc += out; });
        timeIt ("clean channel x8", [&] (float x) { for (int k = 0; k < F; ++k) acc += cl.process (x); });
        timeIt ("drive channel x8", [&] (float x) { for (int k = 0; k < F; ++k) acc += dr.process (x); });
        timeIt ("tone stack x8", [&] (float x) { for (int k = 0; k < F; ++k) acc += tn.process (x); });
        std::printf ("(%g)\n", (double) acc);
        return 0;
    }

    if (only == "Same")   // the saving against the old always-running amp: steady state must match bit for bit, a channel switch is measured
    {
        struct Ext : amp::ExternalStage { void process (const float* in, float* out, int n) override { for (int i = 0; i < n; ++i) out[i] = 0.7f * std::tanh (3.0f * in[i]); } int latencySamples() const override { return 0; } };
        Ext ext;
        for (int mode = 0; mode < 3; ++mode)
        {
            amp::Amp a, ref; a.prepare (rate, block); ref.prepare (rate, block); ref.keepAllRunning = true; a.keepAllRunning = false;
            std::vector<float> ba (block), br (block);
            double worstT = 0; double ph = 0, sumSig = 0, sumErr = 0, sumErrSteady = 0, sumSigSteady = 0; double worst = 0; int64_t samples = 0;
            const int total = (int) (rate * 6.0 / block);
            for (int i = 0; i < total; ++i)
            {
                amp::Params prm; prm.gain2 = 0.7f;
                const double t = i * block / rate;
                // mode 0: channel 1 -> 2 at 2 s and back at 4 s.  mode 1: profile on channel 1 from 2 s, off at 4 s.  mode 2: profile on channel 1 and 2 from 2 s
                if (mode == 0) prm.channel = (t >= 2.0 && t < 4.0) ? 1.0f : 0.0f;
                if (mode == 1) prm.nam1 = (t >= 2.0 && t < 4.0);
                if (mode == 2) { prm.nam1 = prm.nam2 = (t >= 2.0 && t < 4.0); }
                for (int n = 0; n < block; ++n)
                {
                    ph += 0.0257 * (1.0 + 0.3 * std::sin (t));
                    const float env = 0.5f + 0.5f * (float) std::sin (t * 7.0);
                    ba[(size_t) n] = br[(size_t) n] = env * (0.3f * (float) std::sin (ph) + 0.1f * (float) std::sin (ph * 5.0));
                }
                float* ca[1] = { ba.data() }; float* cr[1] = { br.data() };
                a.process (ca, 1, block, prm, &ext, &ext); ref.process (cr, 1, block, prm, &ext, &ext);
                for (int n = 0; n < block; ++n)
                {
                    const double e = (double) ba[(size_t) n] - (double) br[(size_t) n];
                    const bool steady = (t < 1.99) || (t > 2.5 && t < 3.99) || t > 4.5;
                    sumSig += (double) br[(size_t) n] * br[(size_t) n]; sumErr += e * e;
                    if (steady) { sumErrSteady += e * e; sumSigSteady += (double) br[(size_t) n] * br[(size_t) n]; }
                    if (std::abs (e) > worst) { worst = std::abs (e); worstT = t; } ++samples;
                }
            }
            std::printf ("mode %d: error over the whole run %.1f dB below the signal, steady parts %.1f dB, worst single sample %.2g at %.3f s\n", mode,
                         10.0 * std::log10 (std::max (1e-30, sumErr) / sumSig), 10.0 * std::log10 (std::max (1e-30, sumErrSteady) / sumSigSteady), worst, worstT);
        }
        return 0;
    }

    if (only == "Reverb")   // every reverb type, Shimmer off and up; the guitar goes through the built-in amp, so the rows show the reverb on its own
    {
        const char* typeNames[5] = { "Room", "Plate", "Hall", "Cathedral", "Spring" };
        const auto go = [&] (const std::string& name, const Setup& setup) { row (name, run (setup, juce::File(), seconds)); };
        go ("reverb switched off", [] (AmpProcessor& p) { setBool (p, "reverb.on", false); });
        for (int t = 0; t < 5; ++t)
            for (int sh : { 0, 3, 5, 10 })
                go (std::string (typeNames[t]) + ", Shimmer " + std::to_string (sh), [=] (AmpProcessor& p)
                {
                    setBool (p, "reverb.on", true);
                    setKnob (p, "reverb.type", (float) t / 4.0f);
                    setKnob (p, "room", 0.5f);
                    setKnob (p, "reverb.shimmer", (float) sh / 10.0f);
                });
        return 0;
    }

    if (only == "RoomConv")   // the new convolver against JUCE's, on every room type, for one and two channels: same sound, same latency
    {
        for (int type = 0; type < 5; ++type)
            for (int chans = 1; chans <= 2; ++chans)
            {
                if (type == 4) continue;   // Spring is not a convolution
                auto left = amp::makeRoomImpulse (rate, 1, 0.5f, 0.5f, 0.5f, type), right = amp::makeRoomImpulse (rate, 2, 0.5f, 0.5f, 0.5f, type);
                const int trim = std::min (amp::roomConvolutionLatency, amp::roomLeadingSilence (left, right));
                const int length = (int) left.size() - trim;
                juce::AudioBuffer<float> ir (2, length);
                ir.copyFrom (0, 0, left.data() + trim, length);
                ir.copyFrom (1, 0, right.data() + trim, length);

                juce::dsp::Convolution ref { juce::dsp::Convolution::Latency { amp::roomConvolutionLatency } };
                juce::dsp::ProcessSpec spec { rate, (juce::uint32) block, 2 };
                ref.prepare (spec);
                juce::AudioBuffer<float> irCopy (ir);
                ref.loadImpulseResponse (std::move (irCopy), rate, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
                ref.prepare (spec);
                juce::Thread::sleep (1500);

                amp::fx::RoomConvolver mine;
                mine.prepare (block);
                mine.setNow (amp::fx::roomconv::makeEngine (ir.getReadPointer (0), ir.getReadPointer (1), (size_t) length));

                juce::Random rng (3);
                double err = 0, sig = 0, peakErr = 0;
                const int total = (int) (rate * 6 / block);
                std::vector<double> usMine, usRef;
                for (int i = 0; i < total; ++i)
                {
                    juce::AudioBuffer<float> a (2, block), b (2, block);
                    for (int n = 0; n < block; ++n)
                    {
                        const float v = (i < 200 ? 0.3f : 0.0f) * (rng.nextFloat() * 2.0f - 1.0f), w = (i < 200 ? 0.3f : 0.0f) * (rng.nextFloat() * 2.0f - 1.0f);
                        a.setSample (0, n, v); a.setSample (1, n, w); b.setSample (0, n, v); b.setSample (1, n, w);
                    }
                    juce::dsp::AudioBlock<float> ab (a.getArrayOfWritePointers(), (size_t) chans, (size_t) block);
                    auto t0 = juce::Time::getHighResolutionTicks();
                    ref.process (juce::dsp::ProcessContextReplacing<float> (ab));
                    usRef.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e6);
                    t0 = juce::Time::getHighResolutionTicks();
                    mine.process (b.getArrayOfWritePointers(), chans, block);
                    usMine.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e6);
                    for (int c = 0; c < chans; ++c)
                        for (int n = 0; n < block; ++n)
                        {
                            const double d = (double) a.getSample (c, n) - (double) b.getSample (c, n);
                            err += d * d; sig += (double) a.getSample (c, n) * a.getSample (c, n); peakErr = std::max (peakErr, std::abs (d));
                        }
                }
                std::sort (usMine.begin(), usMine.end()); std::sort (usRef.begin(), usRef.end());
                const auto avg = [] (const std::vector<double>& v) { double s = 0; for (auto x : v) s += x; return s / (double) v.size(); };
                std::printf ("type %d, %d ch, IR %d samples: difference %.1f dB below the sound (worst sample %.2g) | JUCE mean %5.1f worst %6.1f us | new mean %5.1f worst %6.1f us\n",
                             type, chans, length, 10.0 * std::log10 (std::max (1e-30, err) / std::max (1e-30, sig)), peakErr, avg (usRef), usRef.back(), avg (usMine), usMine.back());
            }
        return 0;
    }

    struct Scenario { std::string name; Setup setup; bool nam; };
    const Setup clean = [] (AmpProcessor& p) { setKnob (p, "room", 0.0f); setBool (p, "reverb.on", false); };   // room/reverb off: a reference
    const auto nam = [] (AmpProcessor& p) { setKnob (p, "amp.source1", 1.0f); };
    const auto boards = [] (AmpProcessor& p, std::initializer_list<const char*> ons) { for (auto* id : ons) setBool (p, id, true); };

    std::vector<Scenario> scenarios;
    scenarios.push_back ({ "built-in amp + cab (default board)", [] (AmpProcessor&) {}, false });
    scenarios.push_back ({ "built-in amp, no cab, reverb off", [] (AmpProcessor& p) { setBool (p, "cab", false); setBool (p, "reverb.on", false); }, false });
    scenarios.push_back ({ "NAM amp, cab off, reverb off", [=] (AmpProcessor& p) { nam (p); setBool (p, "cab", false); setBool (p, "reverb.on", false); }, true });
    scenarios.push_back ({ "NAM amp + cab, reverb off", [=] (AmpProcessor& p) { nam (p); setBool (p, "reverb.on", false); }, true });
    scenarios.push_back ({ "NAM + cab + default reverb", [=] (AmpProcessor& p) { nam (p); }, true });
    scenarios.push_back ({ "NAM + cab + reverb + Space 1.0", [=] (AmpProcessor& p) { nam (p); setKnob (p, "space.amount", 1.0f); }, true });
    scenarios.push_back ({ "NAM + cab + reverb + Color 1.0", [=] (AmpProcessor& p) { nam (p); setKnob (p, "color.amount", 1.0f); }, true });
    scenarios.push_back ({ "NAM + cab + reverb + Doubler", [=] (AmpProcessor& p) { nam (p); setBool (p, "double.on", true); }, true });
    scenarios.push_back ({ "NAM + cab + reverb + Limiter", [=] (AmpProcessor& p) { nam (p); setBool (p, "limit.on", true); }, true });
    scenarios.push_back ({ "NAM + cab + reverb + Metronome click", [=] (AmpProcessor& p) { nam (p); setKnob (p, "metro.level", 1.0f); }, true });

    for (int b = 0; b < blocks::Count; ++b)
    {
        const auto& info = blocks::table[b];

        if (info.onId == nullptr || std::string (info.onId) == "cab" || std::string (info.onId) == "reverb.on")
            continue;

        const std::string id = info.onId;
        scenarios.push_back ({ "NAM + cab + reverb + " + std::string (info.name), [=] (AmpProcessor& p) { nam (p); setBool (p, id.c_str(), true); }, true });
    }

    scenarios.push_back ({ "EVERYTHING on (full board, Space, Color, Dbl)", [=] (AmpProcessor& p)
    {
        nam (p);
        for (int b = 0; b < blocks::Count; ++b)
            if (blocks::table[b].onId != nullptr)
                setBool (p, blocks::table[b].onId, true);
        setKnob (p, "space.amount", 1.0f); setKnob (p, "color.amount", 1.0f); setBool (p, "double.on", true); setBool (p, "limit.on", true);
    }, true });

    for (const auto& s : scenarios)
    {
        if (only.size() && s.name.find (only) == std::string::npos)
            continue;

        Result best = run (s.setup, s.nam ? profile : juce::File(), seconds);

        for (int rep = 1; rep < 2; ++rep)   // two repeats, keep the quieter one
        {
            const auto again = run (s.setup, s.nam ? profile : juce::File(), seconds);
            if (again.medianUs < best.medianUs)
                best = again;
        }

        row (s.name, best);
    }

    return 0;
}
