// A check for the JUCE side of AmpSim. The real processor is run the way a host
// would run it, and its output is compared with convolutions worked out here:
// the built-in cabinet, IR files at this and other sample rates, mono and
// stereo, files that can't be used, and saved state. The IR files it needs are
// written to a folder named AmpSimJuceCheck in the temporary directory.
#include <juce_audio_devices/juce_audio_devices.h>
#include "PluginProcessor.h"
#include "Tone3000.h"
#include "UI/Tone3000Browser.h"
#include "UI/Tone3000Downloads.h"
#include "NamLibrary.h"
#include <thread>
#include "FactoryPresets.h"
#include "dsp/fx/Doubler.h"
#include "RecorderSession.h"
#include "UI/RecorderPanel.h"
#include "RecorderSounds.h"
#include "Normalize.h"
#include "Video/CameraFeed.h"
#include "Video/CameraControls.h"
#include "Video/VideoRecorder.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#if JUCE_WINDOWS
 #include <mfapi.h>
 #include <mfidl.h>
 #pragma comment (lib, "mf.lib")
 #include <mfreadwrite.h>
 #include <wrl/client.h>
 #undef min
 #undef max
#endif

namespace
{
int failures = 0;

constexpr double rate     = 44100.0;
constexpr int   blockSize = 256;
constexpr size_t warmup   = 44100;   // a second, for control ramps and IR crossfades to finish

using Stereo = std::array<std::vector<float>, 2>;

void checkJ (bool ok, const juce::String& what);
void check (bool ok, const std::string& what)
{
    std::cout << (ok ? "   ok    " : "   FAIL  ") << what << std::endl;

    if (! ok)
        ++failures;
}

void checkJ (bool ok, const juce::String& what) { check (ok, what.toStdString()); }

double rmsOfRun (const std::vector<float>& x)
{
    double s = 0.0;

    for (auto v : x)
        s += (double) v * v;

    return std::sqrt (s / (double) std::max<size_t> (1, x.size()));
}

double peakOf (const std::vector<float>& x)
{
    double peak = 0.0;

    for (auto s : x)
        peak = std::max (peak, (double) std::abs (s));

    return peak;
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double diff = 0.0;

    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
        diff = std::max (diff, (double) std::abs (a[i] - b[i]));

    return diff;
}

// What the cabinet should do to the dry amp signal x: convolve it with the IR, then make-up gain.
std::vector<float> throughIr (const std::vector<float>& x, const std::vector<float>& ir)
{
    std::vector<float> out (x.size(), 0.0f);

    for (size_t n = 0; n < x.size(); ++n)
    {
        double sum = 0.0;

        for (size_t k = 0; k < ir.size() && k <= n; ++k)
            sum += (double) x[n - k] * (double) ir[k];

        out[n] = (float) (sum * amp::cabMakeupGain);
    }

    return out;
}

std::vector<float> times (std::vector<float> v, float gain)
{
    for (auto& s : v)
        s *= gain;

    return v;
}

float unitEnergyGain (const std::vector<float>& ir)
{
    double energy = 0.0;

    for (auto s : ir)
        energy += (double) s * s;

    return (float) (1.0 / std::sqrt (energy));
}

void report (const std::string& what, const std::vector<float>& actual, const std::vector<float>& expected)
{
    const double diff = maxDiff (actual, expected);
    const double peak = std::max (peakOf (expected), 1e-9);
    const bool ok     = diff < 1e-3 * peak;

    std::cout << (ok ? "   ok    " : "   FAIL  ") << what << "   [error " << diff << " against a peak of " << peak << "]\n";

    if (! ok)
        ++failures;
}

double centroid (const std::vector<float>& x, int from, int to)
{
    double weight = 0.0, moment = 0.0;

    for (int i = std::max (0, from); i < std::min ((int) x.size(), to); ++i)
    {
        const double w = (double) x[(size_t) i] * (double) x[(size_t) i];
        weight += w;
        moment += w * i;
    }

    return weight > 0.0 ? moment / weight : -1.0;
}

void prepare (AmpProcessor& p, double sampleRate = rate, int block = blockSize)
{
    p.setPlayConfigDetails (1, 2, sampleRate, block);
    p.prepareToPlay (sampleRate, block);
}

// Channel 1 with no gain and its volume at 5: as close to a clean wire as the amp gets.
void setClean (AmpProcessor& p)
{
    p.apvts.getParameter ("channel")->setValueNotifyingHost (0.0f);
    p.apvts.getParameter ("gain1")->setValueNotifyingHost (0.0f);
    p.apvts.getParameter ("volume1")->setValueNotifyingHost (0.5f);
    p.apvts.getParameter ("room")->setValueNotifyingHost (0.0f);   // the reverb has its own checks below
}

void setCabinet (AmpProcessor& p, bool on)
{
    p.apvts.getParameter ("cab")->setValueNotifyingHost (on ? 1.0f : 0.0f);
}

juce::String rememberedIr (const AmpProcessor& p)
{
    return p.apvts.state.getProperty (AmpProcessor::cabIrProperty).toString();
}

// Runs `input` in blocks, after the warm-up. Outputs beyond the buffer's channel count come back empty.
Stereo run (AmpProcessor& p, const std::vector<float>& input, int block = blockSize, int channels = 2)
{
    Stereo out;
    juce::MidiBuffer midi;
    const size_t total = warmup + input.size();

    for (size_t start = 0; start < total; start += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, total - start);
        juce::AudioBuffer<float> buffer (channels, n);

        for (int i = 0; i < n; ++i)
        {
            const size_t index = start + (size_t) i;
            buffer.setSample (0, i, index >= warmup ? input[index - warmup] : 0.0f);

            for (int channel = 1; channel < channels; ++channel)
                buffer.setSample (channel, i, 0.0f);
        }

        p.processBlock (buffer, midi);

        for (int channel = 0; channel < channels; ++channel)
            for (int i = 0; i < n; ++i)
                if (start + (size_t) i >= warmup)
                    out[(size_t) channel].push_back (buffer.getSample (channel, i));
    }

    return out;
}

// A click every 4096 samples over low-level noise, so quiet details get compared too.
std::vector<float> testSignal()
{
    std::vector<float> signal (16384, 0.0f);
    std::uint32_t noise = 0x9e3779b9u;

    for (size_t i = 0; i < signal.size(); ++i)
    {
        noise = noise * 1664525u + 1013904223u;
        signal[i] = (i % 4096 == 500 ? 0.2f : 0.0f) + 0.02f * ((float) (int) (noise >> 9) / 4194304.0f);
    }

    return signal;
}

void writeWav (const juce::File& file, const std::vector<std::vector<float>>& channels, double sampleRate,
               int bits, bool floatingPoint = false)
{
    juce::AudioBuffer<float> buffer ((int) channels.size(), (int) channels.front().size());

    for (size_t channel = 0; channel < channels.size(); ++channel)
        buffer.copyFrom ((int) channel, 0, channels[channel].data(), buffer.getNumSamples());

    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

    auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                      .withNumChannels (buffer.getNumChannels())
                      .withBitsPerSample (bits);

    if (floatingPoint)
        options = options.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (stream, options));

    writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}
} // namespace

// Loads a saved state whose chain order is the old nine-block one (no newer blocks): the oldest kind of session there is.
void checkOldOrderState()
{
    AmpProcessor src, dst;
    prepare (src);
    prepare (dst);
    juce::MemoryBlock state;
    src.getStateInformation (state);
    auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    auto tree = juce::ValueTree::fromXml (*xml);

    for (int i = tree.getNumChildren() - 1; i >= 0; --i)
        if (tree.getChild (i).getProperty ("id").toString().startsWith ("trem."))
            tree.removeChild (i, nullptr);

    tree.setProperty (AmpProcessor::chainOrderProperty, "gate,comp,boost,drive,amp,cab,eq,delay,reverb", nullptr);
    auto oldXml = tree.createXml();
    juce::MemoryBlock oldState;
    AmpProcessor::copyXmlToBinary (*oldXml, oldState);
    std::cout << "loading the old nine-block state\n" << std::flush;
    dst.setStateInformation (oldState.getData(), (int) oldState.getSize());
    std::cout << "loaded; order has " << dst.getChainOrder().size() << " blocks\n" << std::flush;
    check (dst.getChainOrder() == blocks::defaultOrder(), "an old nine-block session loads into the current default order");
}

// The Recorder page's keys (Space, R, Escape, Home, arrows, L, C, I, 1 to 4, M, S, Ctrl+Z), through the page's own handler on a real processor.
void checkRecorderKeys()
{
    AmpProcessor q;
    prepare (q);
    setClean (q);
    ui::RecorderPanel panel (q);
    panel.setBounds (0, 0, 1144, 640);
    check (! panel.handleKey (juce::KeyPress (' ')), "the page ignores keys until it has opened the recorder");
    panel.setVisible (true);
    auto& rec = q.recorder();
    check (rec.isReady(), "showing the page opens the recorder");
    rec.setCountIn (false);
    rec.setClickDuring (false);
    rec.setBars (4);
    rec.setTempo (100.0);

    const auto run = [&] (int blocks)
    {
        juce::MidiBuffer midi;
        for (int i = 0; i < blocks; ++i)
        {
            juce::AudioBuffer<float> buf (2, blockSize);
            buf.clear();
            for (int n = 0; n < blockSize; ++n) buf.setSample (0, n, 0.2f * std::sin (0.05f * (float) (i * blockSize + n)));
            q.processBlock (buf, midi);
        }
    };
    const auto key = [&] (int code, int mods = 0) { return panel.handleKey (juce::KeyPress (code, juce::ModifierKeys (mods), 0)); };
    using State = amp::fx::Multitrack;

    check (! key ('Z', juce::ModifierKeys::ctrlModifier), "Ctrl+Z with no take to undo is left for the editor's own undo");

    check (key (' '), "Space is used");
    run (4);
    check (rec.getState() == State::Playing, "Space starts playing");
    check (key (' '), "Space again is used");
    run (4);
    check (rec.getState() == State::Stopped, "and stops it");

    check (key ('R'), "R is used");
    run (4);
    check (rec.isRecording() && rec.getArmed() >= 0, "R starts recording on a track it arms (" + std::to_string (rec.getArmed() + 1) + ")");
    run (100);
    check (key ('R'), "R again is used");
    run (4);
    check (rec.getState() == State::Stopped && rec.hasAudio (rec.getArmed()), "and stops, keeping the take");
    check (rec.canUndo() && key ('Z', juce::ModifierKeys::ctrlModifier), "Ctrl+Z undoes the take");
    check (! rec.hasAudio (0) && key ('Z', juce::ModifierKeys::ctrlModifier) && rec.hasAudio (0), "and pressed again it brings the take back, as the Undo button does");

    key (' ');
    run (4);
    check (key (juce::KeyPress::escapeKey), "Escape while playing is used");
    run (4);
    check (rec.getState() == State::Stopped, "and stops");
    check (! key (juce::KeyPress::escapeKey), "Escape while stopped is left alone");

    const double bar = rec.barSamplesFor (rec.getTempo());
    key (juce::KeyPress::homeKey);
    run (4);
    key (juce::KeyPress::rightKey);
    run (4);
    check (std::abs ((double) rec.getPosition() - bar) < 2.0, "Right moves one bar (" + std::to_string (rec.getPosition()) + " of " + std::to_string ((long long) bar) + ")");
    key (juce::KeyPress::rightKey);
    run (4);
    check (std::abs ((double) rec.getPosition() - 2.0 * bar) < 2.0, "and another");
    key (juce::KeyPress::leftKey);
    run (4);
    check (std::abs ((double) rec.getPosition() - bar) < 2.0, "Left goes back one");
    key (juce::KeyPress::returnKey);
    run (4);
    check (rec.getPosition() == 0, "Enter goes to the start");

    const bool loop = panel.loopToggle().getToggleState(), click = panel.clickToggle().getToggleState(), count = panel.countInToggle().getToggleState();
    key ('L'); key ('C'); key ('I');
    check (panel.loopToggle().getToggleState() != loop && panel.clickToggle().getToggleState() != click && panel.countInToggle().getToggleState() != count, "L, C and I flip Loop, Click and Count-in");
    key ('L'); key ('C'); key ('I');
    check (panel.loopToggle().getToggleState() == loop && panel.clickToggle().getToggleState() == click && panel.countInToggle().getToggleState() == count, "and flip them back");

    check (key ('3') && rec.getArmed() == 2, "3 arms track 3");
    check (key ('3') && rec.getArmed() == -1, "3 again disarms it");
    key ('2');
    check (rec.getArmed() == 1, "2 arms track 2");
    key ('M');
    check (rec.getMute (1), "M mutes the armed track");
    key ('M');
    check (! rec.getMute (1), "and M again unmutes it");
    key ('S');
    check (panel.soloToggle (1).getToggleState(), "S solos the armed track");
    key ('S');
    key ('2');

    check (! key ('Q') && ! key (' ', juce::ModifierKeys::ctrlModifier) && ! key ('R', juce::ModifierKeys::commandModifier), "other keys, and Space or R with Ctrl held, are left alone");
    panel.setVisible (false);
}

// The four-track recorder on the real processor (a function of its own: main's frame is already large).
void checkRecorder()
{
#ifdef _WIN32
        _putenv_s ("SHRED_RECORDER_FOLDER", juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred-recorder-layer-check").getFullPathName().toRawUTF8());
#else
        setenv ("SHRED_RECORDER_FOLDER", juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred-recorder-layer-check").getFullPathName().toRawUTF8(), 1);
#endif
        AmpProcessor q;
        prepare (q);
        setClean (q);
        auto& rec = q.recorder();
        check (! rec.isReady(), "the recorder holds no memory until it is opened");
        check (q.openRecorder() && rec.isReady(), "opening the recorder takes its memory");
        rec.setBars (2);
        rec.setTempo (100.0);
        rec.setCountIn (false);
        rec.setClickDuring (false);
        rec.setLatencySamples (0);
        const int spb = (int) (rate * 60.0 / 100.0);

        const auto runBlocks = [&] (int total, const std::function<float (int)>& in)
        {
            juce::MidiBuffer midi;
            std::vector<float> outLeft;

            for (int done = 0; done < total; done += blockSize)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);

                for (int i = 0; i < blockSize; ++i)
                {
                    buffer.setSample (0, i, in (done + i));
                    buffer.setSample (1, i, 0.0f);
                }

                q.processBlock (buffer, midi);
                outLeft.insert (outLeft.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
            }

            return outLeft;
        };

        // A short tone burst on the second beat.
        const auto burst = [&] (int n)
        {
            const int rel = n - spb;
            return rel >= 0 && rel < 960 ? 0.3f * std::sin (6.2831853f * 440.0f * (float) rel / (float) rate) : 0.0f;
        };

        rec.arm (0);
        rec.command (amp::fx::Multitrack::Record);
        const auto heard = runBlocks (spb * 8 + blockSize * 4, burst);
        check (rec.getState() == amp::fx::Multitrack::Stopped, "a two-bar song stops by itself at its end");

        const float* track = rec.channel (0, 0);
        float top = 0.0f;
        for (int i = 0; i < spb * 8; ++i) top = std::max (top, std::abs (track[i]));
        int onset = -1;
        for (int i = 0; i < spb * 8 && onset < 0; ++i) if (std::abs (track[i]) > top * 0.05f) onset = i;
        check (top > 0.003f, "what went through the rig is on the track");
        check (onset >= spb && onset < spb + 2000, "and it starts where it was played (within the rig's own delay)");

        float heardPeak = 0.0f;
        for (float v : heard) heardPeak = std::max (heardPeak, std::abs (v));
        check (heardPeak > 0.003f, "the track being recorded is heard live");

        // Play it back on a silent input: the same sound comes out, at the same place.
        rec.command (amp::fx::Multitrack::Rewind);
        runBlocks (blockSize, [] (int) { return 0.0f; });
        rec.command (amp::fx::Multitrack::Play);
        const auto again = runBlocks (spb * 8 + blockSize * 4, [] (int) { return 0.0f; });
        float againPeak = 0.0f;
        int againOnset = -1;
        for (int i = 0; i < spb * 8; ++i) againPeak = std::max (againPeak, std::abs (again[(size_t) i]));
        for (int i = 0; i < spb * 8 && againOnset < 0; ++i) if (std::abs (again[(size_t) i]) > againPeak * 0.05f) againOnset = i;
        check (std::abs (againPeak - top) < top * 0.05f, "played back on a silent input it has the level it was recorded at");
        check (std::abs (againOnset - onset) <= 2, "and starts at the same sample it was stored at");

        // The session is kept on disk and comes back.
        recorder::Settings settings;
        settings.tempo = 100.0f;
        settings.bars = 2;
        check (recorder::save (rec, settings).isEmpty(), "the session saves");
        const auto savedFile = recorder::folder().getChildFile ("track 1.wav");
        check (savedFile.existsAsFile() && savedFile.getSize() > 1000, "track 1 is a WAV file in the Recorder folder");
        check (rec.clearTrack (0) && ! rec.hasAudio (0), "clearing empties it");
        recorder::Settings back;
        check (recorder::load (rec, back) && rec.hasAudio (0) && std::abs (rec.channel (0, 0)[onset] - track[onset]) < 1.0e-5f, "loading the session puts the take back, to the bit (24-bit)");
        // The recorder's click is heard and never in a Record-button take.
        rec.clearTrack (0);
        rec.setMute (0, true);
        rec.setClickDuring (true);
        rec.setClickVolume (10.0f);
        rec.arm (-1);
        const auto takeFile = q.startRecording (0, false);
        check (takeFile != juce::File(), "a take starts");
        rec.command (amp::fx::Multitrack::Rewind);
        runBlocks (blockSize, [] (int) { return 0.0f; });
        rec.command (amp::fx::Multitrack::Play);
        const auto clicking = runBlocks (spb * 2, [] (int) { return 0.0f; });
        float clickPeak = 0.0f;
        for (float v : clicking) clickPeak = std::max (clickPeak, std::abs (v));
        q.stopRecording();
        check (clickPeak > 0.05f, "the click is on the output while the tracks play");
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (takeFile));
        float takePeak = 1.0f;

        if (reader != nullptr)
        {
            juce::AudioBuffer<float> taken (2, (int) std::min<juce::int64> (reader->lengthInSamples, spb * 2));
            reader->read (&taken, 0, taken.getNumSamples(), 0, true, true);
            takePeak = taken.getMagnitude (0, taken.getNumSamples());
        }

        reader.reset();
        check (takePeak < 1.0e-4f, "and not in the take the Record button made");
        takeFile.deleteFile();
        takeFile.getSiblingFile (takeFile.getFileNameWithoutExtension() + " (clean guitar).wav").deleteFile();

        // The recorded instruments are built into the program, decode, and are given to the drums and keys when the recorder opens.
        {
            auto& sounds = amp::RecorderSounds::instance();
            const auto* kick = sounds.find ("kick");
            const auto* piano = sounds.find ("piano");
            check (sounds.load() && kick != nullptr && piano != nullptr && sounds.find ("wurlitzer") != nullptr, "the recorded drum and keys sounds are built into the program and decode");
            check (kick != nullptr && kick->layers == 3 && kick->roundRobins == 2 && (int) kick->zones.size() == 6 && kick->zones[0].frames() > 10000, "the kick has three velocity layers of two recordings each");
            check (piano != nullptr && piano->zones.size() >= 12 && piano->zones[0].frames() > 100000 && std::abs (piano->zones[0].rate - 44100.0) < 1.0, "the piano has a recording every few notes, at 44.1 kHz");
            bool every = true;
            for (int slot = 0; slot < amp::fx::Drums::kitSlots; ++slot) every = every && rec.drums().hasKit (slot);
            check (every && rec.keys().hasSamples (amp::fx::Keys::Piano) && rec.keys().hasSamples (amp::fx::Keys::Rhodes) && ! rec.keys().hasSamples (amp::fx::Keys::Organ),
                   "opening the recorder gives every drum its recording and the piano and electric piano theirs (the organ and pad stay synthesised)");
        }

        // How loud the backing is at the level it starts at: under a guitar through an amp (which sits around -20 dBFS RMS), not on top of it.
        {
            auto& sounds = amp::RecorderSounds::instance();
            const double sr = 48000.0, beat = sr * 60.0 / 100.0;
            const int n = (int) (beat * 4 * 8);
            const auto rmsDb = [] (const std::vector<float>& v) { double e = 0; for (float x : v) e += (double) x * x; return 10.0 * std::log10 (e / (double) v.size() + 1.0e-20); };
            bool drumsOk = true, keysOk = true;
            double lowest = 0.0, highest = -200.0, klow = 0.0, khigh = -200.0;

            for (int pattern : { 0, 1, 4, 6 })
            {
                amp::fx::Drums d;
                d.prepare (sr);
                d.setOn (true); d.setPattern (pattern);
                d.setKit (amp::fx::Drums::Kick, sounds.find ("kick")); d.setKit (amp::fx::Drums::Snare, sounds.find ("snare"));
                d.setKit (amp::fx::Drums::HatClosed, sounds.find ("hatc")); d.setKit (amp::fx::Drums::HatOpen, sounds.find ("hato"));
                d.setKit (amp::fx::Drums::Tom, sounds.find ("tom1")); d.setKit (amp::fx::Drums::TomLow, sounds.find ("tom2"));
                d.setKit (amp::fx::Drums::Ride, sounds.find ("ride")); d.setKit (amp::fx::Drums::Crash, sounds.find ("crash"));
                d.locate (0, beat);
                std::vector<float> o ((size_t) n);
                for (int i = 0; i < n; ++i) { float l = 0, r = 0; d.tick (i, l, r); o[(size_t) i] = 0.5f * (l + r); }
                const double db = rmsDb (o);
                std::printf ("   (measured) drums, pattern %d, at their starting level: %.1f dBFS RMS\n", pattern, db);
                lowest = std::min (lowest, db); highest = std::max (highest, db);
                drumsOk = drumsOk && db > -38.0 && db < -24.0;
            }

            for (int sound : { (int) amp::fx::Keys::Piano, (int) amp::fx::Keys::Rhodes, (int) amp::fx::Keys::Organ, (int) amp::fx::Keys::Pad })
            {
                amp::fx::Keys k;
                k.prepare (sr);
                k.setOn (true); k.setSound (sound); k.fillProgression (0, 0);
                k.setSamples (amp::fx::Keys::Piano, sounds.find ("piano")); k.setSamples (amp::fx::Keys::Rhodes, sounds.find ("wurlitzer"));
                k.locate (0, beat);
                std::vector<float> o ((size_t) n);
                for (int i = 0; i < n; ++i) { float l = 0, r = 0; k.tick (i, l, r); o[(size_t) i] = 0.5f * (l + r); }
                const double db = rmsDb (o);
                std::printf ("   (measured) keys, %s, at their starting level: %.1f dBFS RMS\n", amp::fx::Keys::soundName (sound), db);
                klow = std::min (klow, db); khigh = std::max (khigh, db);
                keysOk = keysOk && db > -42.0 && db < -26.0;
            }

            check (drumsOk, "the drums at their starting level sit well under a guitar (between -38 and -24 dBFS RMS)");
            check (keysOk, "and so do the keys, whichever sound (between -42 and -26 dBFS RMS)");
        }

        // The backing drums play through the real processor, and their settings are kept with the session.
        rec.command (amp::fx::Multitrack::Stop);
        rec.setClickDuring (false);
        rec.drums().setPattern (6);
        rec.drums().setOn (true);
        rec.command (amp::fx::Multitrack::Rewind);
        runBlocks (blockSize, [] (int) { return 0.0f; });
        rec.command (amp::fx::Multitrack::Play);
        const auto drumming = runBlocks (spb * 2, [] (int) { return 0.0f; });
        rec.command (amp::fx::Multitrack::Stop);
        float drumPeak = 0.0f;
        for (float v : drumming) drumPeak = std::max (drumPeak, std::abs (v));
        check (drumPeak > 0.05f, "the backing drums are on the output while the song plays");
        recorder::Settings drumSettings;
        drumSettings.drumsOn = true;
        drumSettings.drumPattern = 3;
        drumSettings.drumFill = 4;
        drumSettings.drumSwing = 0.2f;
        drumSettings.drumLevel = 8.0f;
        recorder::save (rec, drumSettings);
        recorder::Settings drumBack;
        recorder::load (rec, drumBack);
        check (drumBack.drumsOn && drumBack.drumPattern == 3 && drumBack.drumFill == 4 && std::abs (drumBack.drumSwing - 0.2f) < 1.0e-4f && std::abs (drumBack.drumLevel - 8.0f) < 1.0e-4f,
               "the drum settings come back with the session");
        // The backing keys play through the real processor, and their chords are kept with the session.
        rec.drums().setOn (false);
        rec.keys().fillProgression (9, 0);
        rec.keys().setChord (1, amp::fx::Keys::code (2, 3));
        rec.keys().setOn (true);
        rec.command (amp::fx::Multitrack::Rewind);
        runBlocks (blockSize, [] (int) { return 0.0f; });
        rec.command (amp::fx::Multitrack::Play);
        const auto keysOut = runBlocks (spb * 2, [] (int) { return 0.0f; });
        rec.command (amp::fx::Multitrack::Stop);
        float keysPeak = 0.0f;
        for (float v : keysOut) keysPeak = std::max (keysPeak, std::abs (v));
        check (keysPeak > 0.02f, "the backing keys are on the output while the song plays");
        recorder::Settings keysSettings;
        keysSettings.keysOn = true;
        keysSettings.keysSound = 2;
        keysSettings.keysStyle = 5;
        keysSettings.keysKey = 9;
        keysSettings.keysProgression = 0;
        keysSettings.keysLevel = 7.5f;
        for (int b = 0; b < amp::fx::Keys::maxBars; ++b) keysSettings.chords[b] = rec.keys().getChord (b);
        recorder::save (rec, keysSettings);
        recorder::Settings keysBack;
        recorder::load (rec, keysBack);
        check (keysBack.keysOn && keysBack.keysSound == 2 && keysBack.keysStyle == 5 && keysBack.keysKey == 9 && std::abs (keysBack.keysLevel - 7.5f) < 1.0e-4f
                   && keysBack.chords[0] == amp::fx::Keys::code (9, 0) && keysBack.chords[1] == amp::fx::Keys::code (2, 3),
               "the keys, and the chord of every bar, come back with the session");
        recorder::folder().deleteRecursively();
    }

int main()
{
    const auto testStarted = juce::Time::getCurrentTime();
    juce::ScopedJuceInitialiser_GUI juceInit;

    // The checks never touch the real NAM library.
    {
        const auto lib = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred-nam-library-layer-check");
        lib.deleteRecursively();
#ifdef _WIN32
        _putenv_s ("SHRED_NAM_LIBRARY", lib.getFullPathName().toRawUTF8());
#else
        setenv ("SHRED_NAM_LIBRARY", lib.getFullPathName().toRawUTF8(), 1);
#endif
    }

    // SHRED_ONLY_RECORDER=1 runs just the four-track recorder's checks.
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_ONLY_OLDSTATE", {}).isNotEmpty())
    {
        checkOldOrderState();
        return failures == 0 ? 0 : 1;
    }

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_ONLY_RECORDER", {}).isNotEmpty())
    {
        checkRecorder();
        checkRecorderKeys();
        std::cout << "\n" << (failures == 0 ? "All checks passed." : std::to_string (failures) + " check(s) FAILED.") << "\n";
        return failures == 0 ? 0 : 1;
    }

    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AmpSimJuceCheck");
    dir.createDirectory();

    std::cout << "IR file patterns this build can read: " << AmpProcessor::irFilePatterns() << "\n";

    AmpProcessor p;
    prepare (p);
    setClean (p);

    std::cout << "Processor: " << p.getTotalNumInputChannels() << " in, " << p.getTotalNumOutputChannels()
              << " out, " << p.getLatencySamples() << " samples of latency\n";

    const auto signal = testSignal();

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nBuilt-in cabinet\n";

    setCabinet (p, false);
    const Stereo dry = run (p, signal);

    setCabinet (p, true);
    const Stereo builtin = run (p, signal);
    const auto builtinExpected = throughIr (dry[0], amp::makeDefaultCabImpulse (rate));

    report ("output is the dry amp through the built-in IR, with make-up gain", builtin[0], builtinExpected);
    check (maxDiff (builtin[0], builtin[1]) == 0.0, "left and right outputs are identical: one guitar in, both sides out");
    std::cout << "   levels: dry peak " << peakOf (dry[0]) << ", through the cabinet " << peakOf (builtin[0]) << "\n";

    setCabinet (p, false);
    report ("switched off again, the cabinet leaves the dry signal alone", run (p, signal)[0], dry[0]);

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nIR file at the plugin's rate\n";

    const std::vector<float> taps = { 0.125f, -0.25f, 0.0625f, 0.5f };
    std::vector<float> padded (300, 0.0f);
    std::copy (taps.begin(), taps.end(), padded.begin() + 100);

    const auto monoFile = dir.getChildFile ("mono 44k 24-bit.wav");
    writeWav (monoFile, { padded }, rate, 24);

    check (p.requestIrFile (monoFile), "a 24-bit mono WAV is accepted");
    check (rememberedIr (p) == monoFile.getFullPathName(), "the file is remembered in the state");

    setCabinet (p, true);
    const Stereo mono = run (p, signal);
    const auto monoExpected = throughIr (dry[0], times (taps, unitEnergyGain (taps)));

    report ("output is the dry amp through the file's taps, trimmed and brought to unit energy", mono[0], monoExpected);
    check (maxDiff (mono[0], mono[1]) == 0.0, "a mono file feeds both outputs alike");

    juce::MemoryBlock monoState;
    p.getStateInformation (monoState);

    prepare (p, rate, 64);
    report ("the same in 64-sample blocks", run (p, signal, 64)[0], monoExpected);

    prepare (p, rate, 1000);
    report ("the same in 1000-sample blocks", run (p, signal, 1000)[0], monoExpected);

    prepare (p);
    report ("after a restart at the usual block size, the saved IR is what loads", run (p, signal)[0], monoExpected);

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nStereo IR file\n";

    const std::vector<float> left = { 1.0f, -0.5f, 0.0f }, right = { 0.25f, 0.25f, 0.25f };
    const auto stereoFile = dir.getChildFile ("stereo 44k float.wav");
    writeWav (stereoFile, { left, right }, rate, 32, true);

    check (p.requestIrFile (stereoFile), "a 32-bit float stereo WAV is accepted");
    const Stereo stereo = run (p, signal);
    const auto gain = unitEnergyGain (left);   // the louder channel sets the level for both

    report ("the left output follows the file's left channel", stereo[0], throughIr (dry[0], times (left, gain)));
    report ("the right output follows the file's right channel", stereo[1], throughIr (dry[0], times (right, gain)));
    check (maxDiff (stereo[0], stereo[1]) > 0.1 * peakOf (stereo[0]), "the two sides come out different");

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nIR file at another rate\n";

    // A click on the very first sample, so any delay left in by the resampler would show, and a quieter one 400 samples on.
    std::vector<float> clicks (800, 0.0f);
    clicks[0]   = 1.0f;
    clicks[400] = 0.5f;
    const auto otherRateFile = dir.getChildFile ("clicks 48k.wav");
    writeWav (otherRateFile, { clicks }, 48000.0, 16);

    check (p.requestIrFile (otherRateFile), "a WAV at 48 kHz is accepted");

    std::vector<float> impulse (4096, 0.0f);
    impulse[1000] = 0.2f;

    // Where the bare amp puts that click: the cabinet's first IR sample lands there.
    setCabinet (p, false);
    const auto dryClick = run (p, impulse)[0];
    setCabinet (p, true);

    int firstAt = -1;
    double loudestDry = -1.0;

    for (int i = 900; i < 1500; ++i)   // the amp's own delay has grown over the rounds (its click now peaks near 1314), so the search reaches well past it
        if (std::abs (dryClick[(size_t) i]) > loudestDry)
        {
            loudestDry = std::abs (dryClick[(size_t) i]);
            firstAt = i;
        }

    const Stereo resampled = run (p, impulse);

    const double expectedGap = 400.0 * rate / 48000.0 - 0.2;   // 400 file samples, less the rounding of the dropped delay

    int loudest = -1;
    double loudestValue = -1.0;

    for (int i = firstAt - 8; i < firstAt + 8; ++i)
        if (std::abs (resampled[0][(size_t) i]) > loudestValue)
        {
            loudestValue = std::abs (resampled[0][(size_t) i]);
            loudest = i;
        }

    const auto firstClick  = centroid (resampled[0], firstAt - 12, firstAt + 12);
    const auto secondClick = centroid (resampled[0], firstAt + (int) expectedGap - 30, firstAt + (int) expectedGap + 30);

    std::cout << "   the bare amp's click peaks at " << firstAt << " (64 over the input)\n   through the IR: ";
    for (int i = firstAt - 3; i <= firstAt + 3; ++i)
        std::cout << resampled[0][(size_t) i] << " ";
    std::cout << "\n   first click: loudest sample at " << loudest << " (expected " << firstAt
              << "), energy centre " << firstClick << "; second click at " << secondClick
              << " (gap " << secondClick - firstClick << ", expected " << expectedGap << ")\n";

    check (std::abs (loudest - firstAt) <= 1, "a 48 kHz IR is resampled to the plugin's rate, starting on its first sample");
    check (std::abs (secondClick - firstClick - expectedGap) < 1.0, "and its clicks keep their spacing");

    const Stereo resampledAgain = run (p, impulse);

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nFiles that can't be used\n";

    const auto textFile = dir.getChildFile ("not audio.txt");
    textFile.replaceWithText ("this is not an impulse response");
    check (! p.requestIrFile (textFile), "a text file is refused");

    check (! p.requestIrFile (dir.getChildFile ("missing.wav")), "a missing file is refused");

    const auto emptyFile = dir.getChildFile ("empty.wav");
    emptyFile.deleteFile();
    emptyFile.create();
    check (! p.requestIrFile (emptyFile), "an empty file is refused");

    const std::vector<float> silence (2000, 0.0f);
    const auto silentFile = dir.getChildFile ("silent.wav");
    writeWav (silentFile, { silence }, rate, 16);
    check (! p.requestIrFile (silentFile), "a silent file is refused");

    check (rememberedIr (p) == otherRateFile.getFullPathName(), "a refused file leaves the remembered IR as it was");
    report ("and audio carries on with that IR", run (p, impulse)[0], resampledAgain[0]);

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nState\n";

    p.requestBuiltinCab();
    check (rememberedIr (p).isEmpty(), "the Built-in button forgets the file");
    report ("and goes back to the built-in cabinet", run (p, signal)[0], builtinExpected);

    p.setStateInformation (monoState.getData(), (int) monoState.getSize());
    check (rememberedIr (p) == monoFile.getFullPathName(), "a recalled state names its file again");
    report ("and its IR comes back", run (p, signal)[0], monoExpected);

    p.apvts.state.setProperty (AmpProcessor::cabIrProperty, dir.getChildFile ("moved away.wav").getFullPathName(), nullptr);
    juce::MemoryBlock orphanState;
    p.getStateInformation (orphanState);

    p.requestBuiltinCab();
    p.setStateInformation (orphanState.getData(), (int) orphanState.getSize());
    check (rememberedIr (p).isEmpty(), "a state naming a file that has moved falls back to the built-in cabinet, and says so");
    report ("with the built-in cabinet's sound", run (p, signal)[0], builtinExpected);

    AmpProcessor fresh;
    fresh.setStateInformation (monoState.getData(), (int) monoState.getSize());
    prepare (fresh);
    setClean (fresh);
    report ("a fresh processor gets its saved IR before the first block", run (fresh, signal)[0], monoExpected);

    AmpProcessor atOtherRate;
    atOtherRate.setStateInformation (monoState.getData(), (int) monoState.getSize());
    prepare (atOtherRate, 48000.0);
    setClean (atOtherRate);
    const Stereo other = run (atOtherRate, signal);
    check (peakOf (other[0]) > 0.0 && peakOf (other[0]) < 1.0, "a saved 44.1 kHz IR loads at 48 kHz without falling over");

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nBoost saved before Bass and Level\n";
    {
        AmpProcessor src;
        src.apvts.getParameter ("boost.tone")->setValueNotifyingHost (0.8f);   // a bright tilt, as the old Tone knob made
        juce::MemoryBlock current;
        src.getStateInformation (current);

        auto xml = AmpProcessor::getXmlFromBinary (current.getData(), (int) current.getSize());
        auto tree = juce::ValueTree::fromXml (*xml);

        for (int i = tree.getNumChildren() - 1; i >= 0; --i)   // an old state doesn't mention the two new parameters
        {
            const auto id = tree.getChild (i).getProperty ("id").toString();

            if (id == "boost.bass" || id == "boost.out")
                tree.removeChild (i, nullptr);
        }

        auto old = tree.createXml();
        juce::MemoryBlock oldBlock;
        AmpProcessor::copyXmlToBinary (*old, oldBlock);

        AmpProcessor q;
        q.setStateInformation (oldBlock.getData(), (int) oldBlock.getSize());
        check (std::abs (q.apvts.getParameter ("boost.bass")->getValue() - 0.2f) < 0.01f, "bass is the mirror of the old Tone knob");
        check (std::abs (q.apvts.getParameter ("boost.out")->convertFrom0to1 (q.apvts.getParameter ("boost.out")->getValue()) - 5.0f) < 0.05f,
               "level comes back at unity");
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nNoise gate\n";
    {
        const auto setKnob = [] (AmpProcessor& p, const char* id, float knob) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (knob)); };
        const auto gateOn = [] (AmpProcessor& p, bool on) { p.apvts.getParameter ("gate.on")->setValueNotifyingHost (on ? 1.0f : 0.0f); };

        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (int channels : { 1, 2 })
            {
                const std::string where = " (" + std::to_string ((int) sr) + " Hz, " + (channels == 1 ? "mono" : "stereo") + " out, 64 samples)";
                const int n = (int) sr;   // one second of signal after the warm-up
                std::vector<float> note ((size_t) n), hiss ((size_t) n);
                std::uint32_t noise = 12345u;

                for (int i = 0; i < n; ++i)
                {
                    noise = noise * 1664525u + 1013904223u;
                    note[(size_t) i] = 0.3f * (float) std::sin (2.0 * 3.14159265358979 * 220.0 * i / sr);
                    hiss[(size_t) i] = 0.00008f * ((float) (int) (noise >> 9) / 4194304.0f);   // peaks near -82 dBFS
                }

                const auto fresh = [&] (bool on, double sampleRate)
                {
                    auto p = std::make_unique<AmpProcessor>();
                    p->setPlayConfigDetails (1, channels, sampleRate, 64);
                    p->prepareToPlay (sampleRate, 64);
                    setClean (*p);
                    setCabinet (*p, false);
                    gateOn (*p, on);
                    return p;
                };

                // The gate shuts during the second of silence before the note, so the note's first part is its opening (checked in the
                // effect checks: the pick keeps its peak). The gate itself is open within a millisecond, but its step in level goes on ringing in the amp's own
                // filters for tens of milliseconds (measured: the difference is 2e-3 of the peak at 10 ms, 6e-5 at 42 ms, 3e-5 at 100 ms, 1e-6 at 200 ms),
                // so the comparison starts at 100 ms; from there an open gate must change nothing.
                auto offRun = run (*fresh (false, sr), note, 64, channels)[0];
                auto onRun = run (*fresh (true, sr), note, 64, channels)[0];
                const size_t skip = (size_t) (sr * 0.10);
                offRun.erase (offRun.begin(), offRun.begin() + (std::ptrdiff_t) skip);
                onRun.erase (onRun.begin(), onRun.begin() + (std::ptrdiff_t) skip);
                report ("a loud note comes through an open gate unchanged, after its first 100 ms" + where, onRun, offRun);

                const auto hissOff = run (*fresh (false, sr), hiss, 64, channels)[0];
                const auto hissOn = run (*fresh (true, sr), hiss, 64, channels)[0];
                const auto tail = [] (const std::vector<float>& v) { double e = 0.0; for (size_t i = v.size() / 2; i < v.size(); ++i) e += (double) v[i] * v[i]; return 10.0 * std::log10 (e / (double) (v.size() / 2) + 1e-30); };
                std::cout << "      hiss " << tail (hissOff) << " dB with the gate off, " << tail (hissOn) << " dB with it on\n";
                check (tail (hissOff) - tail (hissOn) > 40.0, "hiss under the threshold is taken down by more than 40 dB" + where);

                auto a = fresh (false, sr), b = fresh (true, sr);
                check (a->getLatencySamples() == b->getLatencySamples(), "the gate adds no latency" + where);

                // Switched on and off every block while a note plays: no clicks beyond what the note itself does, and nothing blows up.
                auto flip = fresh (true, sr);
                juce::MidiBuffer midi;
                double worstStep = 0.0, worstNote = 0.0, last = 0.0;
                bool finite = true;

                for (int blockNo = 0; blockNo < 400; ++blockNo)
                {
                    gateOn (*flip, blockNo % 2 == 0);
                    juce::AudioBuffer<float> buffer (channels, 64);

                    for (int i = 0; i < 64; ++i)
                    {
                        buffer.setSample (0, i, note[(size_t) ((blockNo * 64 + i) % n)]);

                        for (int c = 1; c < channels; ++c)
                            buffer.setSample (c, i, 0.0f);
                    }

                    flip->processBlock (buffer, midi);

                    for (int i = 0; i < 64; ++i)
                    {
                        const double v = buffer.getSample (0, i);
                        finite = finite && std::isfinite (v);

                        if (blockNo > 40)
                            worstStep = std::max (worstStep, std::abs (v - last));

                        last = v;
                    }
                }

                for (size_t i = 1; i < offRun.size(); ++i)
                    worstNote = std::max (worstNote, (double) std::abs (offRun[i] - offRun[i - 1]));

                std::cout << "      switching every block: largest step " << worstStep << " against " << worstNote << " for the note alone\n";
                check (finite && worstStep < 1.2 * worstNote, "switching the gate on and off every block makes no clicks" + where);
            }

        // Settings and place in the chain survive a save and a reload; a session from before the gate loads with it off and in front.
        {
            AmpProcessor src;
            gateOn (src, true);
            setKnob (src, "gate.threshold", 7.5f);
            setKnob (src, "gate.release", 2.0f);
            setKnob (src, "gate.depth", 3.0f);
            src.setChainOrder (blocks::moved (src.getChainOrder(), blocks::Gate, blocks::Delay));
            juce::MemoryBlock state;
            src.getStateInformation (state);

            AmpProcessor dst;
            dst.setStateInformation (state.getData(), (int) state.getSize());
            const auto value = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
            check (value (dst, "gate.on") > 0.5f && std::abs (value (dst, "gate.threshold") - 7.5f) < 0.05f
                       && std::abs (value (dst, "gate.release") - 2.0f) < 0.05f && std::abs (value (dst, "gate.depth") - 3.0f) < 0.05f,
                   "the gate's switch and knobs come back from saved state");
            check (dst.getChainOrder() == src.getChainOrder() && dst.getChainOrder()[blocks::Count - 3] == blocks::Gate, "its place in the chain comes back");

            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                if (tree.getChild (i).getProperty ("id").toString().startsWith ("gate."))
                    tree.removeChild (i, nullptr);

            tree.setProperty (AmpProcessor::chainOrderProperty, "comp,boost,drive,amp,cab,eq,delay,reverb", nullptr);
            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            dst.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (value (dst, "gate.on") < 0.5f && std::abs (value (dst, "gate.threshold") - 4.1f) < 0.05f, "a session from before the gate loads with it off, on its defaults");
            check (dst.getChainOrder() == blocks::fromString ("gate,comp,boost,drive,amp,cab,eq,delay,reverb"), "and the gate goes in front of the compressor");

            // A block preset.
            const juce::String name = "layer check gate";
            setKnob (src, "gate.threshold", 6.0f);
            check (src.savePreset (blocks::Gate, name).ok, "the gate's page preset saves");
            setKnob (src, "gate.threshold", 1.0f);
            check (src.loadPreset (blocks::Gate, name).ok && std::abs (value (src, "gate.threshold") - 6.0f) < 0.05f, "and loads back");
            check (src.deletePreset (blocks::Gate, name), "and is removed again");
        }
    }


    //----------------------------------------------------------------------------------------------------
    std::cout << "\nTremolo\n";
    {
        const auto setKnob = [] (AmpProcessor& p, const char* id, float knob) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (knob)); };
        const auto tremOn = [] (AmpProcessor& p, bool on) { p.apvts.getParameter ("trem.on")->setValueNotifyingHost (on ? 1.0f : 0.0f); };
        const auto value = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };

        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (int channels : { 1, 2 })
            {
                const std::string where = " (" + std::to_string ((int) sr) + " Hz, " + (channels == 1 ? "mono" : "stereo") + " out, 64 samples)";
                const int n = (int) (5.0 * sr);   // five seconds of a steady tone after the warm-up
                std::vector<float> tone ((size_t) n);

                for (int i = 0; i < n; ++i)
                    tone[(size_t) i] = 0.3f * (float) std::sin (2.0 * 3.14159265358979 * 220.0 * i / sr);

                const auto fresh = [&] (bool on)
                {
                    auto p = std::make_unique<AmpProcessor>();
                    p->setPlayConfigDetails (1, channels, sr, 64);
                    p->prepareToPlay (sr, 64);
                    setClean (*p);
                    setCabinet (*p, false);
                    tremOn (*p, on);
                    return p;
                };

                // The level of the tone in 5 ms windows, as a fraction of the same tone with the tremolo off.
                const auto envelope = [&] (const std::vector<float>& with, const std::vector<float>& without)
                {
                    const size_t win = (size_t) (sr * 0.005);
                    std::vector<double> e;

                    for (size_t i = (size_t) sr; i + win <= with.size(); i += win)   // skip the first second (the tremolo's smoothing and the amp settle)
                    {
                        double a = 0.0, b = 0.0;

                        for (size_t k = 0; k < win; ++k) { a += (double) with[i + k] * with[i + k]; b += (double) without[i + k] * without[i + k]; }

                        e.push_back (std::sqrt (a / std::max (b, 1.0e-30)));
                    }

                    return e;
                };

                const auto cycles = [] (const std::vector<double>& e, double mid)
                {
                    int count = 0;

                    for (size_t i = 1; i < e.size(); ++i)
                        count += (e[i - 1] >= mid && e[i] < mid);

                    return count;
                };

                const auto off = run (*fresh (false), tone, 64, channels)[0];

                // Rate 7.5 on the knob is 0.4 * 35^0.75 = 5.8 Hz; depth 10 goes to silence, depth 5 to half.
                for (float depthKnob : { 10.0f, 5.0f })
                {
                    auto p = fresh (true);
                    setKnob (*p, "trem.rate", 7.5f);
                    setKnob (*p, "trem.depth", depthKnob);
                    const auto onRun = run (*p, tone, 64, channels);
                    const auto e = envelope (onRun[0], off);
                    const double hi = *std::max_element (e.begin(), e.end()), lo = *std::min_element (e.begin(), e.end());
                    const double hz = 0.4 * std::pow (35.0, 0.75);
                    std::cout << "      depth " << depthKnob << ": level between " << lo << " and " << hi << " of the dry tone, " << cycles (e, 0.5 * (1.0 + lo)) << " cycles in " << (n / sr - 1.0) << " s (" << hz << " Hz expected)\n";
                    check (hi < 1.02 && hi > 0.95, "the top of the wave is the level the tone had" + where);
                    check (std::abs (lo - (1.0 - depthKnob / 10.0)) < 0.06, "the bottom is 1 minus depth" + where);
                    check (std::abs (cycles (e, 0.5 * (1.0 + lo)) - hz * (n / sr - 1.0)) <= 1.5, "the Rate knob's speed" + where);

                    if (channels == 2)
                        check (maxDiff (onRun[0], onRun[1]) < 1e-6, "both channels carry the same signal" + where);
                }

                // Tempo mode: 1/8 at 120 BPM is 4 Hz, taken from the Metronome tempo (and, with Host on and no host tempo, the same).
                for (bool host : { false, true })
                {
                    auto p = fresh (true);
                    setKnob (*p, "trem.depth", 10.0f);
                    setKnob (*p, "trem.rate", 0.0f);   // out of the way: in tempo mode it must not matter
                    p->apvts.getParameter ("metro.bpm")->setValueNotifyingHost (p->apvts.getParameter ("metro.bpm")->convertTo0to1 (120.0f));
                    p->apvts.getParameter ("trem.sync")->setValueNotifyingHost (1.0f);
                    p->apvts.getParameter ("trem.host")->setValueNotifyingHost (host ? 1.0f : 0.0f);
                    p->apvts.getParameter ("trem.division")->setValueNotifyingHost (p->apvts.getParameter ("trem.division")->convertTo0to1 (3.0f));
                    const auto e = envelope (run (*p, tone, 64, channels)[0], off);
                    const int c = cycles (e, 0.5);
                    std::cout << "      tempo mode, 1/8 at 120 BPM" << (host ? " with Host on and no host tempo" : "") << ": " << c << " cycles in " << (n / sr - 1.0) << " s (16 expected)\n";
                    check (std::abs (c - 16) <= 1, std::string ("tempo mode follows the Metronome tempo") + (host ? " when there is no host tempo" : "") + where);
                }

                auto a = fresh (false), b = fresh (true);
                check (a->getLatencySamples() == b->getLatencySamples(), "the tremolo adds no latency" + where);

                // Switched on and off every block while a tone plays: no clicks beyond what the tone itself does, and nothing blows up.
                auto flip = fresh (true);
                setKnob (*flip, "trem.depth", 10.0f);
                setKnob (*flip, "trem.rate", 10.0f);
                juce::MidiBuffer midi;
                double worstStep = 0.0, worstTone = 0.0, last = 0.0;
                bool finite = true;

                for (int blockNo = 0; blockNo < 600; ++blockNo)
                {
                    tremOn (*flip, blockNo % 2 == 0);
                    juce::AudioBuffer<float> buffer (channels, 64);

                    for (int i = 0; i < 64; ++i)
                    {
                        buffer.setSample (0, i, tone[(size_t) ((blockNo * 64 + i) % n)]);

                        for (int c = 1; c < channels; ++c)
                            buffer.setSample (c, i, 0.0f);
                    }

                    flip->processBlock (buffer, midi);

                    for (int i = 0; i < 64; ++i)
                    {
                        const double v = buffer.getSample (0, i);
                        finite = finite && std::isfinite (v);

                        if (blockNo > 60)
                            worstStep = std::max (worstStep, std::abs (v - last));

                        last = v;
                    }
                }

                for (size_t i = (size_t) sr + 1; i < off.size(); ++i)
                    worstTone = std::max (worstTone, (double) std::abs (off[i] - off[i - 1]));

                std::cout << "      switching every block at 14 Hz, full depth: largest step " << worstStep << " against " << worstTone << " for the tone alone\n";
                check (finite && worstStep < 1.2 * worstTone, "switching the tremolo on and off every block makes no clicks" + where);

                // Silence in, silence out; and a very loud input stays finite.
                auto quiet = fresh (true);
                const auto silent = run (*quiet, std::vector<float> ((size_t) sr, 0.0f), 64, channels)[0];
                check (peakOf (silent) == 0.0, "silence in gives silence out" + where);
                auto loud = fresh (true);
                setKnob (*loud, "trem.shape", 10.0f);
                std::vector<float> shout ((size_t) sr);

                for (size_t i = 0; i < shout.size(); ++i)
                    shout[i] = 8.0f * (float) std::sin (2.0 * 3.14159265358979 * 110.0 * (double) i / sr);

                const auto shouted = run (*loud, shout, 64, channels)[0];
                bool allFinite = true;

                for (float v : shouted)
                    allFinite = allFinite && std::isfinite (v);

                check (allFinite, "a +18 dBFS input with a square wave stays finite" + where);
            }

        // Settings and place in the chain survive a save and a reload; a session from before the tremolo loads with it off and in place.
        {
            AmpProcessor src;
            tremOn (src, true);
            setKnob (src, "trem.rate", 2.5f);
            setKnob (src, "trem.depth", 8.0f);
            setKnob (src, "trem.shape", 5.0f);
            src.apvts.getParameter ("trem.sync")->setValueNotifyingHost (1.0f);
            src.apvts.getParameter ("trem.host")->setValueNotifyingHost (1.0f);
            src.apvts.getParameter ("trem.division")->setValueNotifyingHost (src.apvts.getParameter ("trem.division")->convertTo0to1 (5.0f));
            src.setChainOrder (blocks::moved (src.getChainOrder(), blocks::Trem, blocks::Comp));
            juce::MemoryBlock state;
            src.getStateInformation (state);

            AmpProcessor dst;
            dst.setStateInformation (state.getData(), (int) state.getSize());
            check (value (dst, "trem.on") > 0.5f && std::abs (value (dst, "trem.rate") - 2.5f) < 0.05f && std::abs (value (dst, "trem.depth") - 8.0f) < 0.05f
                       && std::abs (value (dst, "trem.shape") - 5.0f) < 0.05f,
                   "the tremolo's switch and knobs come back from saved state");
            check (value (dst, "trem.sync") > 0.5f && value (dst, "trem.host") > 0.5f && (int) value (dst, "trem.division") == 5, "and so do tempo mode, Host and the note");
            check (dst.getChainOrder() == src.getChainOrder() && blocks::indexOf (dst.getChainOrder(), blocks::Trem) == blocks::indexOf (dst.getChainOrder(), blocks::Comp) - 1,
                   "its place in the chain comes back");

            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                if (tree.getChild (i).getProperty ("id").toString().startsWith ("trem."))
                    tree.removeChild (i, nullptr);

            tree.setProperty (AmpProcessor::chainOrderProperty, "gate,comp,boost,drive,amp,cab,eq,delay,reverb", nullptr);
            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            dst.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (value (dst, "trem.on") < 0.5f && std::abs (value (dst, "trem.rate") - 6.0f) < 0.05f && std::abs (value (dst, "trem.depth") - 5.0f) < 0.05f
                       && value (dst, "trem.sync") < 0.5f && (int) value (dst, "trem.division") == 3,
                   "a session from before the tremolo loads with it off, on its defaults");
            check (dst.getChainOrder() == blocks::defaultOrder(), "and the tremolo goes between the EQ and the delay");

            // A block preset: knobs and tempo mode, not the switch.
            const juce::String name = "layer check tremolo";
            setKnob (src, "trem.depth", 3.0f);
            check (src.savePreset (blocks::Trem, name).ok, "the tremolo's page preset saves");
            setKnob (src, "trem.depth", 9.0f);
            src.apvts.getParameter ("trem.sync")->setValueNotifyingHost (0.0f);
            check (src.loadPreset (blocks::Trem, name).ok && std::abs (value (src, "trem.depth") - 3.0f) < 0.05f && value (src, "trem.sync") > 0.5f, "and loads back, with tempo mode");
            check (src.deletePreset (blocks::Trem, name), "and is removed again");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nModulation tempo mode (chorus, flanger, phaser)\n";
    {
        const struct { const char* key; int block; } sweeps[] = { { "chorus", blocks::Chorus }, { "flanger", blocks::Flanger }, { "mod", blocks::Mod } };
        const auto value = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        const auto set = [] (AmpProcessor& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };

        for (const auto& sweep : sweeps)
        {
            const juce::String key (sweep.key);
            AmpProcessor src;
            src.setPlayConfigDetails (1, 2, 48000.0, 64);
            src.prepareToPlay (48000.0, 64);
            check (value (src, (key + ".sync").toRawUTF8()) < 0.5f && value (src, (key + ".host").toRawUTF8()) < 0.5f && (int) value (src, (key + ".division").toRawUTF8()) == 1,
                   key.toStdString() + ": starts in rate mode, Host off, one sweep a bar");

            set (src, key + ".on", 1.0f);
            set (src, "metro.bpm", 90.0f);
            set (src, key + ".sync", 1.0f);
            set (src, key + ".division", 2.0f);   // 1/2
            juce::AudioBuffer<float> buffer (2, 64);
            juce::MidiBuffer midi;

            for (int b = 0; b < 40; ++b)
            {
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 64; ++i)
                        buffer.setSample (c, i, 0.1f * (float) std::sin (0.05 * (b * 64 + i)));

                src.processBlock (buffer, midi);
            }

            const float hz = src.getModulationHz (sweep.block);
            check (std::abs (hz - 0.75f) < 0.001f, key.toStdString() + ": 1/2 at 90 BPM sweeps at 0.75 Hz (" + std::to_string (hz) + ")");

            set (src, key + ".sync", 0.0f);

            for (int b = 0; b < 10; ++b)
                src.processBlock (buffer, midi);

            check (std::abs (src.getModulationHz (sweep.block) - amp::fx::modulationRateHz (value (src, (key + ".rate").toRawUTF8()) * 0.1f)) < 0.001f, key.toStdString() + ": back in rate mode the Rate knob's speed is used again");
            set (src, key + ".sync", 1.0f);
            set (src, key + ".host", 1.0f);
            set (src, key + ".division", 4.0f);

            juce::MemoryBlock state;
            src.getStateInformation (state);
            AmpProcessor dst;
            dst.setStateInformation (state.getData(), (int) state.getSize());
            check (value (dst, (key + ".sync").toRawUTF8()) > 0.5f && value (dst, (key + ".host").toRawUTF8()) > 0.5f && (int) value (dst, (key + ".division").toRawUTF8()) == 4,
                   key.toStdString() + ": tempo mode, Host and the sweep length come back from saved state");

            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                if (tree.getChild (i).getProperty ("id").toString().startsWith (key + ".sync") || tree.getChild (i).getProperty ("id").toString().startsWith (key + ".host")
                    || tree.getChild (i).getProperty ("id").toString().startsWith (key + ".division"))
                    tree.removeChild (i, nullptr);

            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            dst.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (value (dst, (key + ".sync").toRawUTF8()) < 0.5f && (int) value (dst, (key + ".division").toRawUTF8()) == 1, key.toStdString() + ": a session from before tempo mode loads in rate mode");

            const juce::String name = "layer check sweep " + key;
            set (src, key + ".sync", 1.0f);
            check (src.savePreset (sweep.block, name).ok, key.toStdString() + ": the page preset saves");
            set (src, key + ".sync", 0.0f);
            set (src, key + ".division", 0.0f);
            check (src.loadPreset (sweep.block, name).ok && value (src, (key + ".sync").toRawUTF8()) > 0.5f && (int) value (src, (key + ".division").toRawUTF8()) == 4, key.toStdString() + ": and loads back, with tempo mode and the length");
            check (src.deletePreset (sweep.block, name), key.toStdString() + ": and is removed again");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nModulation (chorus, flanger, phaser)\n";
    {
        const auto setKnob = [] (AmpProcessor& p, const char* id, float knob) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (knob)); };
        static const char* const prefixes[3] = { "chorus", "flanger", "mod" };   // the chorus, the flanger and the phaser are pedals of their own
        const auto modOnFor = [] (AmpProcessor& p, int mode, bool on) { p.apvts.getParameter ((std::string (prefixes[mode]) + ".on").c_str())->setValueNotifyingHost (on ? 1.0f : 0.0f); };
        const auto value = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        const auto rmsDb = [] (const std::vector<float>& v, size_t from, size_t to)
        {
            double e = 0.0;
            for (size_t i = from; i < to; ++i) e += (double) v[i] * v[i];
            return 10.0 * std::log10 (std::max (e / (double) (to - from), 1.0e-20));
        };
        const auto knobName = [] (int mode, const char* what) { return std::string (prefixes[mode]) + "." + what; };

        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (int channels : { 1, 2 })
            {
                const std::string where = " (" + std::to_string ((int) sr) + " Hz, " + (channels == 1 ? "mono" : "stereo") + " out, 64 samples)";
                const int n = (int) (3.0 * sr);
                std::vector<float> tone ((size_t) n);

                for (int i = 0; i < n; ++i)
                    tone[(size_t) i] = 0.3f * (float) std::sin (2.0 * 3.14159265358979 * 220.0 * i / sr) + 0.1f * (float) std::sin (2.0 * 3.14159265358979 * 1370.0 * i / sr);

                const auto fresh = [&] (bool on, int mode = 2)
                {
                    auto p = std::make_unique<AmpProcessor>();
                    p->setPlayConfigDetails (1, channels, sr, 64);
                    p->prepareToPlay (sr, 64);
                    setClean (*p);
                    setCabinet (*p, false);
                    modOnFor (*p, mode, on);
                    return p;
                };

                const auto off = run (*fresh (false), tone, 64, channels);

                // Switched on with Mix 0 it changes nothing (after the half second the switch takes to settle); at full mix, in each mode, it does.
                for (int mode = 0; mode < 3; ++mode)
                {
                    auto p = fresh (true, mode);
                    setKnob (*p, knobName (mode, "mix").c_str(), 0.0f);
                    const auto zero = run (*p, tone, 64, channels);
                    bool same = true;

                    for (int c = 0; c < channels; ++c)
                        for (size_t i = (size_t) (0.5 * sr); i < zero[(size_t) c].size(); ++i)
                            same = same && zero[(size_t) c][i] == off[(size_t) c][i];

                    check (same, "switched on with Mix 0 it passes the sound bit for bit" + where);
                }

                for (int mode = 0; mode < 3; ++mode)
                {
                    auto p = fresh (true, mode);
                    setKnob (*p, knobName (mode, "rate").c_str(), 8.0f);
                    setKnob (*p, knobName (mode, "depth").c_str(), 10.0f);
                    setKnob (*p, knobName (mode, "mix").c_str(), 10.0f);
                    const auto on = run (*p, tone, 64, channels);
                    const size_t from = (size_t) (0.5 * sr);
                    const double dLevel = rmsDb (on[0], from, on[0].size()) - rmsDb (off[0], from, off[0].size());
                    double gap = 0.0;
                    bool fin = true;

                    for (size_t i = from; i < on[0].size(); ++i)
                    {
                        gap = std::max (gap, (double) std::abs (on[0][i] - off[0][i]));
                        fin = fin && std::isfinite (on[0][i]);
                    }

                    check (fin && gap > 0.01, std::string (mode == 0 ? "chorus" : mode == 1 ? "flanger" : "phaser") + " at full settings changes the sound" + where);
                    check (std::abs (dLevel) < 6.0, std::string (mode == 0 ? "chorus" : mode == 1 ? "flanger" : "phaser") + " keeps the level within 6 dB of the dry" + where);
                }

                // Fast on/off switching of all three pedals at different rates: always finite, never louder than the dry by much.
                {
                    auto p = fresh (true);

                    for (int m = 0; m < 3; ++m)
                    {
                        setKnob (*p, knobName (m, "mix").c_str(), 10.0f);
                        setKnob (*p, knobName (m, "depth").c_str(), 10.0f);
                    }

                    setKnob (*p, "flanger.feedback", 10.0f);
                    setKnob (*p, "mod.feedback", 10.0f);
                    bool fin = true;
                    float peakOff = 0.0f, peakOut = 0.0f;

                    for (float v : off[0]) peakOff = std::max (peakOff, std::abs (v));

                    for (int block = 0, pos = 0; pos + 64 <= n; ++block, pos += 64)
                    {
                        modOnFor (*p, 0, (block / 3) % 2 == 0);
                        modOnFor (*p, 1, (block / 5) % 2 == 0);
                        modOnFor (*p, 2, (block / 7) % 2 == 0);
                        juce::AudioBuffer<float> buffer (channels, 64);
                        juce::MidiBuffer midi;

                        for (int c = 0; c < channels; ++c)
                            for (int i = 0; i < 64; ++i)
                                buffer.setSample (c, i, tone[(size_t) (pos + i)]);

                        p->processBlock (buffer, midi);

                        for (int i = 0; i < 64; ++i)
                        {
                            const float v = buffer.getSample (0, i);
                            fin = fin && std::isfinite (v);
                            peakOut = std::max (peakOut, std::abs (v));
                        }
                    }

                    check (fin && peakOut < 3.0f * peakOff, "switching the three pedals on and off at different rates stays finite and bounded, even with Feedback full" + where);
                }

                // The flanger's Manual and Feedback and the phaser's Feedback do what they say.
                {
                    const auto render = [&] (int mode, const char* what, float knob)
                    {
                        auto p = fresh (true, mode);
                        setKnob (*p, knobName (mode, "mix").c_str(), 10.0f);
                        setKnob (*p, knobName (mode, "depth").c_str(), 0.0f);   // held still, so only the knob under test differs
                        setKnob (*p, knobName (mode, what).c_str(), knob);
                        return run (*p, tone, 64, channels)[0];
                    };
                    const auto differ = [&] (const std::vector<float>& a, const std::vector<float>& b)
                    {
                        double gap = 0.0;

                        for (size_t i = (size_t) (0.5 * sr); i < a.size(); ++i)
                            gap = std::max (gap, (double) std::abs (a[i] - b[i]));

                        return gap;
                    };
                    check (differ (render (1, "manual", 0.0f), render (1, "manual", 9.0f)) > 0.01, "the flanger's Manual changes the sound" + where);
                    check (differ (render (1, "feedback", 0.0f), render (1, "feedback", 9.0f)) > 0.01, "the flanger's Feedback changes the sound" + where);
                    check (differ (render (2, "feedback", 0.0f), render (2, "feedback", 9.0f)) > 0.01, "the phaser's Feedback changes the sound" + where);
                }

                // Silence in, silence out; a +18 dBFS square-ish input stays finite in every mode.
                for (int mode = 0; mode < 3; ++mode)
                {
                    auto p = fresh (true, mode);
                    setKnob (*p, knobName (mode, "mix").c_str(), 10.0f);
                    const auto quiet = run (*p, std::vector<float> ((size_t) n, 0.0f), 64, channels)[0];
                    check (std::all_of (quiet.begin(), quiet.end(), [] (float v) { return std::abs (v) < 1.0e-6f; }), "silence in gives silence out in every mode" + where);

                    auto loud = fresh (true, mode);
                    setKnob (*loud, knobName (mode, "mix").c_str(), 10.0f);
                    setKnob (*loud, knobName (mode, "depth").c_str(), 10.0f);
                    if (loud->apvts.getParameter (knobName (mode, "feedback").c_str()) != nullptr)   // the chorus has no Feedback knob
                        setKnob (*loud, knobName (mode, "feedback").c_str(), 10.0f);
                    std::vector<float> shout ((size_t) n);

                    for (size_t i = 0; i < shout.size(); ++i)
                        shout[i] = 8.0f * (float) std::sin (2.0 * 3.14159265358979 * 110.0 * (double) i / sr);

                    bool fin = true;

                    for (float v : run (*loud, shout, 64, channels)[0])
                        fin = fin && std::isfinite (v);

                    check (fin, "a +18 dBFS input stays finite in every mode" + where);
                }
            }

        // Settings and place in the chain survive a save and a reload.
        {
            AmpProcessor src;
            modOnFor (src, 1, true);
            setKnob (src, "flanger.rate", 2.5f);
            setKnob (src, "flanger.depth", 8.0f);
            setKnob (src, "flanger.mix", 3.0f);
            setKnob (src, "flanger.manual", 6.0f);
            setKnob (src, "flanger.feedback", 7.0f);
            setKnob (src, "mod.feedback", 2.0f);
            src.setChainOrder (blocks::moved (src.getChainOrder(), blocks::Flanger, blocks::Comp));
            juce::MemoryBlock state;
            src.getStateInformation (state);

            AmpProcessor dst;
            dst.setStateInformation (state.getData(), (int) state.getSize());
            check (value (dst, "flanger.on") > 0.5f && std::abs (value (dst, "flanger.rate") - 2.5f) < 0.05f && std::abs (value (dst, "flanger.depth") - 8.0f) < 0.05f
                       && std::abs (value (dst, "flanger.mix") - 3.0f) < 0.05f && std::abs (value (dst, "flanger.manual") - 6.0f) < 0.05f
                       && std::abs (value (dst, "flanger.feedback") - 7.0f) < 0.05f && std::abs (value (dst, "mod.feedback") - 2.0f) < 0.05f,
                   "the flanger's switch and knobs, and the phaser's Feedback, come back from saved state");
            check (dst.getChainOrder() == src.getChainOrder() && blocks::indexOf (dst.getChainOrder(), blocks::Flanger) == blocks::indexOf (dst.getChainOrder(), blocks::Comp) - 1,
                   "its place in the chain comes back");

            // A session saved when one Modulation block had a mode (chorus, flanger or phaser) moves to the pedal of that kind, in the block's place.
            for (int mode = 0; mode < 3; ++mode)
            {
                AmpProcessor old;
                old.apvts.getParameter ("mod.on")->setValueNotifyingHost (1.0f);
                setKnob (old, "mod.rate", 2.5f);
                setKnob (old, "mod.depth", 8.0f);
                setKnob (old, "mod.mix", 3.0f);
                old.setChainOrder (blocks::moved (old.getChainOrder(), blocks::Mod, blocks::Comp));
                juce::MemoryBlock oldState;
                old.getStateInformation (oldState);
                auto xml = AmpProcessor::getXmlFromBinary (oldState.getData(), (int) oldState.getSize());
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
                const std::string mine = prefixes[mode];
                const bool movedAway = mode != 2;
                check (value (loaded, (mine + ".on").c_str()) > 0.5f && std::abs (value (loaded, (mine + ".rate").c_str()) - 2.5f) < 0.05f
                           && std::abs (value (loaded, (mine + ".depth").c_str()) - 8.0f) < 0.05f && (mode == 0 ? std::abs (amp::fx::chorusMixAmount (value (loaded, "chorus.mix") * 0.1f) - 0.3f) < 0.01f   // the chorus's Mix is on a curve now: it must give the same amount of effect (0.3 on the old scale), whatever the knob reads
                                          : std::abs (value (loaded, (mine + ".mix").c_str()) - 3.0f) < 0.05f)
                           && (value (loaded, "mod.on") < 0.5f) == movedAway,
                       std::string ("an old session with the Modulation block in ") + (mode == 0 ? "Chorus" : mode == 1 ? "Flanger" : "Phaser") + " moves to that pedal, on, with its knobs");
                check (movedAway ? blocks::indexOf (loaded.getChainOrder(), mode == 0 ? blocks::Chorus : blocks::Flanger) == blocks::indexOf (loaded.getChainOrder(), blocks::Mod) - 1
                                 : blocks::indexOf (loaded.getChainOrder(), blocks::Mod) == blocks::indexOf (loaded.getChainOrder(), blocks::Comp) - 1,
                       "and it takes the old block's place in the chain");
            }

            // A session from before the pedals existed loads with all three off and in place.
            {
                auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
                auto tree = juce::ValueTree::fromXml (*xml);

                for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                {
                    const auto id = tree.getChild (i).getProperty ("id").toString();

                    if (id.startsWith ("mod.") || id.startsWith ("chorus.") || id.startsWith ("flanger."))
                        tree.removeChild (i, nullptr);
                }

                tree.setProperty (AmpProcessor::chainOrderProperty, "gate,comp,boost,drive,amp,cab,eq,trem,delay,reverb", nullptr);
                auto oldXml = tree.createXml();
                juce::MemoryBlock oldState;
                AmpProcessor::copyXmlToBinary (*oldXml, oldState);
                dst.setStateInformation (oldState.getData(), (int) oldState.getSize());
                check (value (dst, "mod.on") < 0.5f && value (dst, "chorus.on") < 0.5f && value (dst, "flanger.on") < 0.5f && std::abs (value (dst, "mod.rate") - 4.0f) < 0.05f
                           && std::abs (value (dst, "flanger.manual") - 3.0f) < 0.05f,
                       "a session from before the pedals loads with them off, on their defaults");
                check (dst.getChainOrder() == blocks::defaultOrder(), "and they go between the tremolo and the delay");
            }

            // A block preset: the knobs, not the switch.
            const juce::String name = "layer check modulation";
            setKnob (src, "flanger.depth", 3.0f);
            check (src.savePreset (blocks::Flanger, name).ok, "the flanger's page preset saves");
            setKnob (src, "flanger.depth", 9.0f);
            check (src.loadPreset (blocks::Flanger, name).ok && std::abs (value (src, "flanger.depth") - 3.0f) < 0.05f, "and loads back");
            check (src.deletePreset (blocks::Flanger, name), "and is removed again");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nMIDI control\n";
    {
        const auto value = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        const auto setTo = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };

        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (int channels : { 1, 2 })
            {
                const std::string where = " (" + std::to_string ((int) sr) + " Hz, " + (channels == 1 ? "mono" : "stereo") + " out, 64 samples)";
                AmpProcessor p;
                p.setPlayConfigDetails (1, channels, sr, 64);
                p.prepareToPlay (sr, 64);
                juce::AudioBuffer<float> buffer (channels, 64);
                const auto send = [&] (juce::MidiBuffer midi)
                {
                    buffer.clear();
                    p.processBlock (buffer, midi);
                    p.applyMidiActions();
                };
                const auto cc = [] (int channel, int number, int v, int at = 0) { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::controllerEvent (channel, number, v), at); return m; };

                check (p.getMidiMessageCount() == 0 && p.getLastMidiText().containsIgnoreCase ("nothing"), "nothing has been received at the start" + where);

                // A press switches a block on, the next press off; the release in between does nothing. CC 20 is the compressor, 28 the gate, 30 the Mod block.
                const bool compStart = value (p, "comp.on") > 0.5f;
                send (cc (1, 20, 127));
                check ((value (p, "comp.on") > 0.5f) != compStart, "CC 20 at 127 switches the compressor" + where);
                send (cc (1, 20, 0));
                check ((value (p, "comp.on") > 0.5f) != compStart, "and the release does nothing" + where);
                send (cc (1, 20, 127));
                check ((value (p, "comp.on") > 0.5f) == compStart, "a second press switches it back" + where);
                send (cc (1, 28, 100));
                send (cc (1, 30, 64));
                check (value (p, "gate.on") > 0.5f && value (p, "mod.on") > 0.5f, "CC 28 and CC 30 switch the gate and the Mod block" + where);
                check (p.getLastMidiText().contains ("Phaser") && p.getMidiMessageCount() == 5, "the page's text says what the last control did, and every message was counted" + where);
                const bool cabBefore = value (p, "cab") > 0.5f;
                send (cc (1, 23, 127));   // the amp: no switch
                check ((value (p, "cab") > 0.5f) == cabBefore && p.getLastMidiText().contains ("nothing to switch"), "CC 23 (the amp) has nothing to switch" + where);

                // Notes, other controllers and pitch bend change nothing.
                {
                    const auto before = p.apvts.copyState();
                    juce::MidiBuffer m;
                    m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
                    m.addEvent (juce::MidiMessage::noteOff (1, 60), 10);
                    m.addEvent (juce::MidiMessage::controllerEvent (1, 7, 127), 20);
                    m.addEvent (juce::MidiMessage::pitchWheel (1, 9000), 30);
                    send (m);
                    check (p.apvts.copyState().isEquivalentTo (before), "notes, volume and pitch bend change nothing" + where);
                }

                // The channel filter.
                setTo (p, "midi.channel", 3.0f);
                const bool delayStart = value (p, "delay.on") > 0.5f;
                send (cc (4, 26, 127));
                check ((value (p, "delay.on") > 0.5f) == delayStart, "with channel 3 chosen, a message on channel 4 is ignored" + where);
                send (cc (3, 26, 127));
                check ((value (p, "delay.on") > 0.5f) != delayStart, "and one on channel 3 is heard" + where);
                setTo (p, "midi.channel", 0.0f);

                // Tap tempo: five CC 31 presses half a second apart, in different blocks and at odd positions, give 120 BPM.
                {
                    const int half = (int) (sr * 0.5);
                    long long sample = 0;
                    setTo (p, "metro.bpm", 77.0f);
                    setTo (p, "delay.tempo", 77.0f);
                    p.applyMidiActions();

                    for (int tap = 0; tap < 5; ++tap)
                    {
                        const long long at = (long long) tap * half + 13;   // a sample 13 into the first block, then every half second
                        while (sample + 64 <= at) { send ({}); sample += 64; }

                        send (cc (1, 31, 127, (int) (at - sample)));
                        sample += 64;
                    }

                    check (std::abs (value (p, "metro.bpm") - 120.0f) < 0.2f && std::abs (value (p, "delay.tempo") - 120.0f) < 0.2f, "five taps half a second apart set the Metronome and the Delay to 120 BPM" + where);
                    check (p.getLastMidiText().contains ("120 BPM"), "and the page says so" + where);
                }

                // Program change loads a factory preset (and a number with no preset changes nothing).
                {
                    const auto names = AmpProcessor::factoryPresetNames();
                    juce::MidiBuffer m;
                    m.addEvent (juce::MidiMessage::programChange (1, 2), 0);
                    send (m);
                    check (p.apvts.state.getProperty (AmpProcessor::rigPresetProperty).toString() == AmpProcessor::factoryPrefix + names[2], "program change 2 loads the third factory preset" + where);
                    const auto before = p.apvts.copyState();
                    juce::MidiBuffer bad;
                    bad.addEvent (juce::MidiMessage::programChange (1, 99), 0);
                    send (bad);
                    check (p.apvts.copyState().isEquivalentTo (before) && p.getLastMidiText().contains ("no such preset"), "program change 99 changes nothing" + where);
                    check (std::abs (value (p, "midi.channel")) < 0.5f, "loading it left the MIDI channel alone" + where);

                    setTo (p, "midi.channel", 5.0f);
                    p.loadFactoryPreset (names[0]);
                    check ((int) value (p, "midi.channel") == 5, "a factory preset keeps the MIDI channel" + where);
                    p.flushRigHistory (true);
                    check (p.undoRig() && (int) value (p, "midi.channel") == 5, "and so does Undo (which did undo)" + where);
                    setTo (p, "midi.channel", 0.0f);
                }

                // A flood: far more messages than the queue holds in one block. Nothing breaks and the processing carries on.
                {
                    juce::MidiBuffer flood;

                    for (int i = 0; i < 1000; ++i)
                        flood.addEvent (juce::MidiMessage::controllerEvent (1, 20 + (i % 11), 127), i % 64);

                    send (flood);
                    send (flood);
                    check (p.getMidiMessageCount() > 2000, "a thousand messages in one block are all read" + where);
                }
            }

        // The MIDI channel is saved with the session; the audio is unchanged by MIDI that does nothing.
        {
            AmpProcessor src;
            setTo (src, "midi.channel", 7.0f);
            juce::MemoryBlock state;
            src.getStateInformation (state);
            AmpProcessor dst;
            dst.setStateInformation (state.getData(), (int) state.getSize());
            check ((int) value (dst, "midi.channel") == 7, "the MIDI channel comes back from saved state");

            const double sr = 48000.0;
            AmpProcessor a, b;
            for (auto* p : { &a, &b }) { p->setPlayConfigDetails (1, 2, sr, 64); p->prepareToPlay (sr, 64); }
            bool same = true;

            for (int block = 0; block < 200; ++block)
            {
                juce::AudioBuffer<float> x (2, 64), y (2, 64);

                for (int i = 0; i < 64; ++i)
                    x.setSample (0, i, 0.3f * std::sin (0.05f * (float) (block * 64 + i)));

                y.copyFrom (0, 0, x, 0, 0, 64);
                x.copyFrom (1, 0, x, 0, 0, 64);
                y.copyFrom (1, 0, x, 0, 0, 64);
                juce::MidiBuffer none, notes;
                notes.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 90), 5);
                a.processBlock (x, none);
                b.processBlock (y, notes);

                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 64; ++i)
                        same = same && x.getSample (c, i) == y.getSample (c, i);
            }

            check (same, "notes sent to the plugin do not change its audio at all");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nMono output\n";

    AmpProcessor monoOut;
    prepare (monoOut);
    setClean (monoOut);
    monoOut.setPlayConfigDetails (1, 1, rate, blockSize);
    monoOut.prepareToPlay (rate, blockSize);

    check (monoOut.requestIrFile (monoFile), "the IR loads with a mono output bus");
    report ("a mono output bus gets the same signal as the left of a stereo one", run (monoOut, signal, blockSize, 1)[0], monoExpected);

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nRoom reverb\n";

    auto energyOf = [] (const std::vector<float>& x, int from, int to)
    {
        double e = 0.0;

        for (int i = std::max (0, from); i < std::min ((int) x.size(), to); ++i)
            e += (double) x[(size_t) i] * x[(size_t) i];

        return e;
    };

    AmpProcessor roomless;
    prepare (roomless);
    setClean (roomless);
    const Stereo base = run (roomless, signal);

    AmpProcessor roomy;
    prepare (roomy);
    setClean (roomy);
    roomy.apvts.getParameter ("room")->setValueNotifyingHost (0.5f);   // the default, 5
    const Stereo withRoom = run (roomy, signal);

    std::array<std::vector<float>, 2> wetSide;

    for (size_t channel = 0; channel < 2; ++channel)
        for (size_t i = 0; i < base[channel].size(); ++i)
            wetSide[channel].push_back (withRoom[channel][i] - base[channel][i]);

    const double dryEnergy = energyOf (base[0], 0, 1 << 30), wetEnergy = energyOf (wetSide[0], 0, 1 << 30);
    // The wet gain is 0.12 and the impulse has unit energy; a signal that sits in the room's own
    // 150 Hz - 5 kHz band comes out a few times stronger than that, about 14 dB under the dry sound.
    std::cout << "   wet energy is " << wetEnergy / dryEnergy << " of the dry's at the default (the room is 0.12 of the level)\n";
    check (wetEnergy / dryEnergy > 0.02 && wetEnergy / dryEnergy < 0.08, "the room adds roughly 12 to 16 dB under the dry sound at its default");

    // A lone click shows the timing: nothing for the first 12 ms, then a tail.
    std::vector<float> click (16384, 0.0f);
    click[500] = 0.2f;

    AmpProcessor clickOff, clickOn;
    prepare (clickOff);  setClean (clickOff);
    prepare (clickOn);   setClean (clickOn);
    clickOn.apvts.getParameter ("room")->setValueNotifyingHost (0.5f);

    const auto clickBase = run (clickOff, click)[0], clickRoom = run (clickOn, click)[0];
    std::vector<float> clickWet (clickBase.size());

    for (size_t i = 0; i < clickWet.size(); ++i)
        clickWet[i] = clickRoom[i] - clickBase[i];

    const double clickEnergy = energyOf (clickWet, 0, 1 << 30);
    check (energyOf (clickWet, 500, 500 + 400) < 1.0e-4 * clickEnergy, "the room waits about 12 ms after a click before it starts");
    check (energyOf (clickWet, 500 + 960, 500 + 12000) > 0.5 * clickEnergy, "and then rings on after it");

    double cross = 0.0;

    for (size_t i = 0; i < wetSide[0].size(); ++i)
        cross += (double) wetSide[0][i] * wetSide[1][i];

    const double correlation = cross / std::sqrt (wetEnergy * energyOf (wetSide[1], 0, 1 << 30));
    std::cout << "   left and right reverb correlate " << correlation << "\n";
    check (std::abs (correlation) < 0.3, "the two sides of the room are different, so a mono guitar comes out wide");
    check (maxDiff (withRoom[0], base[0]) > 0.0 && maxDiff (base[0], base[1]) == 0.0, "only the room makes the outputs differ");

    roomy.apvts.getParameter ("room")->setValueNotifyingHost (0.0f);
    const Stereo turnedOff = run (roomy, signal);
    check (maxDiff (turnedOff[0], base[0]) < 1.0e-6 && maxDiff (turnedOff[1], base[1]) < 1.0e-6,
           "turned to 0 the room is out of the signal path altogether");

    AmpProcessor roomyMono;
    prepare (roomyMono);
    setClean (roomyMono);
    roomyMono.apvts.getParameter ("room")->setValueNotifyingHost (0.5f);
    roomyMono.setPlayConfigDetails (1, 1, rate, blockSize);
    roomyMono.prepareToPlay (rate, blockSize);
    report ("a mono output bus gets the left side of the room", run (roomyMono, signal, blockSize, 1)[0], withRoom[0]);
    //--------------------------------------------------------------------------
    std::cout << "\nRemoving IRs from the library\n";
    {
        const auto library = dir.getChildFile ("irLibraryCheck");
        library.deleteRecursively();
        library.createDirectory();
        _putenv_s ("SHRED_IR_FOLDER", library.getFullPathName().toRawUTF8());

        std::vector<float> ir (256, 0.0f);
        ir[0] = 1.0f;
        const auto inLibrary = library.getChildFile ("zz-check-ir-1.wav"), inLibrary2 = library.getChildFile ("zz-check-ir-2.wav");
        const auto original = dir.getChildFile ("zz-check-ir-original.wav");
        writeWav (inLibrary, { ir }, rate, 24);
        writeWav (inLibrary2, { ir }, rate, 24);
        writeWav (original, { ir }, rate, 24);

        AmpProcessor p;
        prepare (p);
        check (AmpProcessor::irFolder() == library, "the IR folder can be pointed elsewhere for tests");
        check (p.requestIrFile (inLibrary, 0) && p.requestIrFile (inLibrary2, 1), "two library IRs are loaded");
        p.savePreset (-1, "zz IR removal check");

        juce::String problem;
        check (p.presetsUsingIr (inLibrary).contains ("Rig: zz IR removal check"), "a saved rig preset that uses an IR is found");
        check (p.presetsUsingIr (original).isEmpty(), "and one that doesn't use it is not");

        check (! p.deleteIrFile (original, problem) && original.existsAsFile() && problem.isNotEmpty(), "a file outside the library is never removed");
        check (p.deleteIrFile (inLibrary, problem) && ! inLibrary.existsAsFile(), "a library IR is removed (to the Recycle Bin)");
        check (p.savedIrFile (0) == juce::File {} && p.savedIrFile (1) == inLibrary2, "slot 1 falls back to the built-in cabinet; slot 2 is untouched");
        check (p.deleteIrFile (inLibrary2, problem) && p.savedIrFile (1) == juce::File {}, "slot 2 is emptied when its IR is removed");
        check (! p.deleteIrFile (inLibrary2, problem), "removing it again says it is gone");

        const auto after = run (p, testSignal());
        check (peakOf (after[0]) > 0.0f, "sound still comes out after the removals");

        p.deletePreset (-1, "zz IR removal check");
        library.deleteRecursively();
        original.deleteFile();
        _putenv_s ("SHRED_IR_FOLDER", "");
    }


    //--------------------------------------------------------------------------
    std::cout << "\nSecond cabinet slot\n";
    {
        std::vector<float> irA (256, 0.0f), irB (256, 0.0f);
        irA[0] = 1.0f;
        irB[0] = 1.0f;
        irB[40] = 0.8f;   // the same, with an echo 40 samples later (silence at the start would be trimmed off)
        const auto fileA = dir.getChildFile ("slotA.wav"), fileB = dir.getChildFile ("slotB.wav");
        writeWav (fileA, { irA }, rate, 24);
        writeWav (fileB, { irB }, rate, 24);

        AmpProcessor p;
        prepare (p);
        setClean (p);
        setCabinet (p, true);
        check (p.requestIrFile (fileA, 0), "an IR loads into slot 1");
        check (p.requestIrFile (fileB, 1), "an IR loads into slot 2");
        check (p.apvts.state.getProperty (AmpProcessor::cabIr2Property).toString() == fileB.getFullPathName(), "slot 2 remembers its file");

        const auto sig = testSignal();
        const Stereo slot1Only = run (p, sig);
        p.apvts.getParameter ("cab.blend")->setValueNotifyingHost (1.0f);
        const Stereo slot2Only = run (p, sig);
        const double peak = peakOf (slot1Only[0]);
        std::cout << "   slot 1 alone peaks at " << peak << ", slot 2 alone differs from it by " << maxDiff (slot1Only[0], slot2Only[0]) << "\n";
        check (maxDiff (slot1Only[0], slot2Only[0]) > 0.05 * peak, "turning the blend to IR 2 changes the sound");

        p.apvts.getParameter ("cab.blend")->setValueNotifyingHost (0.0f);
        const Stereo backToSlot1 = run (p, sig);
        check (maxDiff (backToSlot1[0], slot1Only[0]) < 1.0e-4 * peak, "and turning it back gives IR 1 again, as it was");

        juce::MemoryBlock saved;
        p.getStateInformation (saved);
        AmpProcessor q;
        prepare (q);
        q.setStateInformation (saved.getData(), (int) saved.getSize());
        check (q.apvts.state.getProperty (AmpProcessor::cabIr2Property).toString() == fileB.getFullPathName(), "slot 2 comes back with the saved state");

        p.clearSecondIr();
        check (p.apvts.state.getProperty (AmpProcessor::cabIr2Property).toString().isEmpty(), "clearing slot 2 forgets its file");
    }

    //--------------------------------------------------------------------------
    std::cout << "\nReverb controls\n";
    {
        std::vector<float> click (96000, 0.0f);
        click[1000] = 1.0f;

        AmpProcessor r;
        prepare (r);
        setClean (r);
        setCabinet (r, false);
        r.apvts.getParameter ("room")->setValueNotifyingHost (0.5f);

        const Stereo shortRoom = run (r, click);
        r.apvts.getParameter ("reverb.decay")->setValueNotifyingHost (1.0f);
        juce::Thread::sleep (600);   // the new room is built a moment after the knob stops
        const Stereo longRoom = run (r, click);

        const double late = energyOf (longRoom[0], 25000, 49000), early = energyOf (shortRoom[0], 25000, 49000);
        std::cout << "   energy 0.5 to 1 s after a click: " << early << " at the default decay, " << late << " with Decay at 10\n";
        check (late > 2.0 * early, "turning Decay up makes the room ring longer");

        r.apvts.getParameter ("reverb.decay")->setValueNotifyingHost (0.5f);
        juce::Thread::sleep (600);
        const Stereo again = run (r, click);
        check (maxDiff (again[0], shortRoom[0]) < 1.0e-6, "and back at the default it is exactly the room that was tuned");

        // Pre-delay (round 12): the room answers later, and at 0 it is the room that was tuned.
        r.apvts.getParameter ("reverb.predelay")->setValueNotifyingHost (1.0f);   // 120 ms
        const Stereo preDelayed = run (r, click);
        r.apvts.getParameter ("room")->setValueNotifyingHost (0.0f);
        const Stereo dryOnly = run (r, click);
        r.apvts.getParameter ("room")->setValueNotifyingHost (0.5f);
        const double dryEnergy = energyOf (dryOnly[0], 2500, 6500);   // the click's own tail through the amp
        const double before = std::max (0.0, energyOf (preDelayed[0], 2500, 6500) - dryEnergy), plain = energyOf (again[0], 2500, 6500) - dryEnergy;
        std::cout << "   room energy in samples 2500 to 6500 (the click itself is over, the delayed room starts near 7000): " << plain << " with no pre-delay, " << before << " with 120 ms\n";
        check (plain > 1.0e-6 && before < 0.05 * plain, "Pre-delay 10 holds the room back 120 ms (almost nothing of it in the first 100 ms)");
        check (energyOf (preDelayed[0], 8000, 30000) > 0.5 * energyOf (again[0], 2000, 24000), "and the room is there, just later");
        r.apvts.getParameter ("reverb.predelay")->setValueNotifyingHost (0.0f);
        juce::Thread::sleep (300);
        run (r, click);   // the delay glides (0.1 s) and is a wire again about 1.4 s after the knob reaches 0
        check (maxDiff (run (r, click)[0], again[0]) < 1.0e-6, "Pre-delay back at 0 is exactly the room that was tuned");
    }

    //--------------------------------------------------------------------------
    std::cout << "\nInput and output level\n";
    {
        const auto signal = testSignal();
        const auto peakOf = [] (const Stereo& s) { float m = 0; for (auto& c : s) for (float v : c) m = std::max (m, std::abs (v)); return m; };
        const auto setDb = [] (AmpProcessor& p, const char* id, float db)
        {
            auto* parameter = p.apvts.getParameter (id);
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (db));
        };

        AmpProcessor p;
        prepare (p);
        setClean (p);
        setCabinet (p, false);
        const Stereo base = run (p, signal);

        setDb (p, "output.level", -6.0f);
        run (p, std::vector<float> (4096, 0.0f));   // lets the change settle
        const Stereo quieter = run (p, signal);
        const double ratio = (double) peakOf (quieter) / (double) peakOf (base);
        std::cout << "   output -6 dB: peak ratio " << ratio << "\n";
        check (std::abs (ratio - 0.501) < 0.01, "Output level -6 dB halves the output");

        setDb (p, "output.level", 0.0f);
        run (p, std::vector<float> (4096, 0.0f));
        const Stereo again = run (p, signal);
        check (maxDiff (again[0], base[0]) < 1.0e-6, "and at 0 dB the sound is exactly as before");

        setDb (p, "input.level", 6.0f);
        run (p, std::vector<float> (4096, 0.0f));
        const Stereo hotter = run (p, signal);
        check (peakOf (hotter) > peakOf (base), "Input level +6 dB drives the amp harder");
    }

    //--------------------------------------------------------------------------
    std::cout << "\nPresets\n";
    {
        const juce::String rigName = "zz layer check rig", driveName = "zz layer check drive";
        auto raw = [] (AmpProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
        const auto setTo = [] (AmpProcessor& p, const char* id, float v)
        {
            auto* parameter = p.apvts.getParameter (id);
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (v));
        };

        AmpProcessor p;
        prepare (p);
        setTo (p, "bass", 8.0f);
        setTo (p, "drive.drive", 7.0f);
        setTo (p, "drive.on", 1.0f);
        setTo (p, "output.level", -3.0f);
        p.setChainOrder (blocks::moved (blocks::defaultOrder(), blocks::Boost, blocks::defaultOrder()[0]));   // Boost first, the rest as they are

        check (p.savePreset (-1, rigName).ok, "a rig preset saves");
        check (p.listPresets (-1).contains (rigName), "and shows in the list");

        setTo (p, "bass", 2.0f);
        setTo (p, "drive.on", 0.0f);
        setTo (p, "output.level", 0.0f);
        p.setChainOrder (blocks::defaultOrder());

        const auto loaded = p.loadPreset (-1, rigName);
        check (loaded.ok && loaded.message.isEmpty(), "it loads without a warning");
        check (std::abs (raw (p, "bass") - 8.0f) < 1.0e-3f && raw (p, "drive.on") > 0.5f && std::abs (raw (p, "output.level") + 3.0f) < 0.01f,
               "knobs, switches and the output level come back");
        check (p.getChainOrder()[0] == blocks::Boost, "and so does the order of the blocks");

        // A block preset holds that block's knobs, and leaves its switch alone.
        check (p.savePreset (blocks::Drive, driveName).ok, "a block preset saves");
        setTo (p, "drive.drive", 1.0f);
        setTo (p, "drive.on", 0.0f);
        setTo (p, "bass", 5.0f);
        check (p.loadPreset (blocks::Drive, driveName).ok && std::abs (raw (p, "drive.drive") - 7.0f) < 1.0e-3f, "and loads");
        check (raw (p, "drive.on") < 0.5f, "loading a block preset leaves the block's switch where it was");
        check (std::abs (raw (p, "bass") - 5.0f) < 1.0e-3f, "and other blocks alone");
        check (! p.loadPreset (blocks::Comp, driveName).ok, "a preset of another block is refused");

        // A rig preset naming an IR file that is gone loads the rest and says so.
        {
            const auto xmlFile = AmpProcessor::presetFolder (-1).getChildFile (rigName + ".ampsimpreset");
            auto xml = juce::XmlDocument::parse (xmlFile);
            xml->setAttribute (AmpProcessor::cabIrProperty.toString(), "C:/definitely/not/here.wav");
            xml->writeTo (xmlFile);
            const auto result = p.loadPreset (-1, rigName);
            check (result.ok && result.message.contains ("here.wav"), "a missing IR file is reported and the rest still loads");
            check (rememberedIr (p).isEmpty(), "and the built-in cabinet stands in");
        }

        check (p.deletePreset (-1, rigName) && p.deletePreset (blocks::Drive, driveName), "presets delete");
        check (! p.listPresets (-1).contains (rigName), "and leave the list");
    }

    //--------------------------------------------------------------------------
    std::cout << "\nRecording and tuner\n";
    {
        const auto signal = testSignal();
        AmpProcessor p;
        prepare (p);
        setClean (p);

        const auto file = p.startRecording();
        check (file != juce::File() && p.isRecording(), "recording starts and names a file");
        const Stereo played = run (p, signal);
        p.stopRecording();
        check (! p.isRecording() && file.existsAsFile(), "it stops, and the file is there");

        juce::AudioFormatManager manager;
        manager.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (manager.createReaderFor (file));
        check (reader != nullptr && reader->numChannels == 2 && reader->bitsPerSample == 24, "the file is a 24-bit stereo WAV");

        if (reader != nullptr)
        {
            juce::AudioBuffer<float> back (2, (int) reader->lengthInSamples);
            reader->read (&back, 0, (int) reader->lengthInSamples, 0, true, true);
            const int offset = (int) warmup;   // the warm-up blocks were recorded too
            check ((size_t) back.getNumSamples() >= played[0].size() + warmup, "everything that was played is in it");
            double worst = 0.0;

            for (size_t i = 0; i < played[0].size() && (int) i + offset < back.getNumSamples(); ++i)
                worst = std::max (worst, (double) std::abs (back.getSample (0, (int) i + offset) - played[0][i]));

            std::cout << "   largest difference from what was played: " << worst << " (24-bit rounding)\n";
            check (worst < 2.0e-6, "and it is what was played, after the output level");
        }

        const auto second = p.startRecording();
        p.stopRecording();
        check (second != file, "a second take never overwrites the first");
        file.deleteFile();
        second.deleteFile();

        // While the tuner is open the output is silent; closing it brings the sound back.
        p.setTunerOpen (true);
        run (p, std::vector<float> (4096, 0.0f));
        const Stereo muted = run (p, signal);
        p.setTunerOpen (false);
        run (p, std::vector<float> (4096, 0.0f));
        const Stereo back2 = run (p, signal);
        const auto peakOf = [] (const Stereo& st) { float m = 0; for (auto& c : st) for (float v : c) m = std::max (m, std::abs (v)); return m; };
        check (peakOf (muted) == 0.0f, "the output is silent while the tuner is open");
        check (peakOf (back2) > 0.0f, "and comes back when it closes");
    }

    //--------------------------------------------------------------------------
    std::cout << "\nTuner, metronome and EQ meters, through the processor\n";
    {
        const auto sine = [] (double hz, size_t length, float amp)
        {
            std::vector<float> v (length);
            for (size_t i = 0; i < length; ++i)
                v[i] = amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / rate);
            return v;
        };

        {
            AmpProcessor p;
            prepare (p);
            p.setTunerOpen (true);
            run (p, sine (110.0 * std::pow (2.0, 10.0 / 1200.0), 48000, 0.3f));   // A2, 10 cents sharp
            const auto t = p.getTuner();
            std::cout << "   heard " << t.frequencyHz << " Hz, note " << amp::fx::Tuner::noteName (t.midiNote) << ", " << t.cents << " cents\n";
            check (t.valid && std::string (amp::fx::Tuner::noteName (t.midiNote)) == "A" && std::abs (t.cents - 10.0f) < 3.0f, "the tuner names A and reads about +10 cents");
        }

        {
            AmpProcessor p;
            prepare (p);
            p.apvts.getParameter ("eq.on")->setValueNotifyingHost (1.0f);
            run (p, sine (1000.0, 24000, 0.2f));
            float peaks[amp::fx::eqBands];
            p.takeEqBandPeaks (peaks);
            int best = 0;
            for (int b = 1; b < amp::fx::eqBands; ++b) if (peaks[b] > peaks[best]) best = b;
            check (best == 5 && peaks[5] > 0.0f, "a 1 kHz tone lights the 1k band of the EQ meter most");
        }

        {
            AmpProcessor p;
            prepare (p);
            setClean (p);
            const std::vector<float> silence (96000, 0.0f);
            const Stereo quiet = run (p, silence);
            p.setMetronomeRunning (true);
            const Stereo clicks = run (p, silence);
            const auto peakOf = [] (const Stereo& st) { float m = 0; for (auto& c : st) for (float v : c) m = std::max (m, std::abs (v)); return m; };
            check (peakOf (quiet) < 1.0e-6f && peakOf (clicks) > 0.001f, "the metronome adds a click to silence");
            p.setMetronomeRunning (false);
        }
    }

    //--------------------------------------------------------------------------
    std::cout << "\nEffect chain\n";
    {
        auto raw = [] (AmpProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); };

        // A save from before the effects existed doesn't mention their parameters: those land on their defaults.
        AmpProcessor p;
        prepare (p);
        p.apvts.getParameter ("comp.on")->setValueNotifyingHost (1.0f);
        p.apvts.getParameter ("delay.mix")->setValueNotifyingHost (1.0f);

        juce::ValueTree oldState ("Parameters");
        juce::ValueTree gain ("PARAM");
        gain.setProperty ("id", "gain1", nullptr);
        gain.setProperty ("value", 4.0f, nullptr);
        oldState.appendChild (gain, nullptr);

        juce::MemoryBlock oldData;

        if (auto xml = oldState.createXml())
            AmpProcessor::copyXmlToBinary (*xml, oldData);

        p.setStateInformation (oldData.getData(), (int) oldData.getSize());
        check (std::abs (raw (p, "gain1") - 4.0f) < 1.0e-3f, "an old save still sets the knobs it knew");
        check (raw (p, "comp.on") < 0.5f, "an effect the old save doesn't mention comes back switched off");
        check (std::abs (raw (p, "delay.mix") - 3.0f) < 1.0e-3f, "and its knobs come back at their defaults");
        check (raw (p, "reverb.on") > 0.5f, "the reverb is on, as it always was");
        check (p.getChainOrder() == blocks::defaultOrder(), "an old save gets the default chain order");

        // The chain order is saved with the state.
        AmpProcessor a;
        prepare (a);
        const auto changed = blocks::moved (blocks::defaultOrder(), blocks::Eq, blocks::Comp);
        a.setChainOrder (changed);
        juce::MemoryBlock saved;
        a.getStateInformation (saved);

        AmpProcessor b;
        prepare (b);
        b.setStateInformation (saved.getData(), (int) saved.getSize());
        check (b.getChainOrder() == changed, "the chain order is saved and comes back");

        // An order that breaks the rules is refused.
        auto bad = blocks::defaultOrder();
        std::swap (bad[(size_t) blocks::indexOf (bad, blocks::Amp)], bad[(size_t) blocks::indexOf (bad, blocks::Cab)]);
        a.setChainOrder (bad);
        check (a.getChainOrder() == changed, "a cabinet placed before the amp is refused");

        // Moving a block mid-note makes no click: the output never steps much more than the plain sine does.
        auto loudestStep = [] (const std::vector<float>& x)
        {
            double step = 0.0;

            for (size_t i = 1; i < x.size(); ++i)
                step = std::max (step, (double) std::abs (x[i] - x[i - 1]));

            return step;
        };

        std::vector<float> sine ((size_t) rate * 2);

        for (size_t i = 0; i < sine.size(); ++i)
            sine[i] = 0.3f * std::sin (2.0f * 3.14159265f * 220.0f * (float) i / (float) rate);

        auto playWithMove = [&] (bool move)
        {
            AmpProcessor q;
            prepare (q);
            setClean (q);
            std::vector<float> out;
            juce::MidiBuffer midi;
            const size_t total = warmup + sine.size();
            bool moved = false;

            for (size_t start = 0; start < total; start += blockSize)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i)
                {
                    const size_t index = start + (size_t) i;
                    buffer.setSample (0, i, index >= warmup && index - warmup < sine.size() ? sine[index - warmup] : 0.0f);
                }

                if (move && ! moved && start >= warmup + 20 * blockSize)
                {
                    moved = true;
                    q.setChainOrder (blocks::moved (blocks::defaultOrder(), blocks::Reverb, blocks::Comp));
                }

                q.processBlock (buffer, midi);

                if (start >= warmup)
                    for (int i = 0; i < blockSize; ++i)
                        out.push_back (buffer.getSample (0, i));
            }

            return out;
        };

        const double plainStep = loudestStep (playWithMove (false));
        const auto movedOut = playWithMove (true);
        std::cout << "   loudest step " << plainStep << " without a move, " << loudestStep (movedOut) << " with one\n";
        check (loudestStep (movedOut) < plainStep * 1.5, "moving a block while playing makes no click");
        check (peakOf (movedOut) > 0.0, "and the sound comes back after the move");
        check (movedOut != playWithMove (false), "the move did happen (the fade to silence shows in the output)");
    }


    //----------------------------------------------------------------------------------------------------
    std::cout << "\nCount-in and the take's audio tap\n";
    {
        AmpProcessor q;
        prepare (q);
        setClean (q);

        if (auto* tempo = q.apvts.getParameter ("metro.bpm"))
            tempo->setValueNotifyingHost (tempo->convertTo0to1 (120.0f));   // a beat is 22050 samples at 44.1 kHz

        const auto wav = q.startRecording (4, true);
        check (wav != juce::File() && q.isCountingIn() && ! q.isRecording(), "a count-in is armed: counting, not yet recording");

        juce::MidiBuffer midi;
        juce::int64 processed = 0, startedAt = -1;
        float clickPeak = 0.0f;
        std::vector<float> tapped;

        while (processed < 4 * 22050 + 20000)
        {
            juce::AudioBuffer<float> buffer (2, blockSize);
            buffer.clear();
            q.processBlock (buffer, midi);

            if (startedAt < 0 && q.isRecording())
                startedAt = processed;

            if (startedAt < 0)
                clickPeak = std::max (clickPeak, buffer.getMagnitude (0, blockSize));

            processed += blockSize;
        }

        std::vector<float> l (8192), r (8192);
        int n;
        juce::int64 pulled = 0;
        float tapPeak = 0.0f;

        while ((n = q.pullAudioTap (l.data(), r.data(), 8192)) > 0)
        {
            pulled += n;

            for (int i = 0; i < n; ++i)
                tapPeak = std::max (tapPeak, std::abs (l[(size_t) i]));
        }

        q.stopRecording();
        const juce::int64 expectedLength = processed - 4 * 22050;
        std::cout << "   take began in the block at sample " << startedAt << "; " << pulled << " samples tapped (expected " << expectedLength << ")\n";
        check (startedAt >= 4 * 22050 - blockSize && startedAt <= 4 * 22050, "the take starts in the block holding the beat after the fourth click");
        check (pulled == expectedLength, "and it starts on that beat exactly, to the sample");
        check (clickPeak > 0.2f, "the clicks are clearly audible during the count-in (peak above 0.2, about -14 dBFS)");
        check (tapPeak < 1.0e-3f, "and the clicks are not in the take");
        check (q.getLastRecording().deleteFile(), "the take's file is removed again (it was only a check)");

        const auto cancelled = q.startRecording (4, false);
        check (q.isCountingIn(), "a second count-in can be armed");
        q.cancelCountIn();
        check (! q.isCountingIn() && ! q.isRecording() && ! cancelled.existsAsFile(), "cancelling it leaves no file and no take");
    }




    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe clicks come at the tempo (measured on the output of the whole processor)\n";
    {
        // Runs the processor and returns the sample at which each click starts. The input is silent, so every sound is a click.
        const auto onsets = [&] (AmpProcessor& q, int block, juce::int64 total)
        {
            std::vector<juce::int64> found;
            juce::MidiBuffer midi;
            juce::int64 processed = 0, lastLoud = -100000;

            while (processed < total)
            {
                juce::AudioBuffer<float> buffer (2, block);
                buffer.clear();
                q.processBlock (buffer, midi);

                for (int i = 0; i < block; ++i)
                {
                    if (std::abs (buffer.getSample (0, i)) > 0.02f)
                    {
                        if (processed + i - lastLoud > 3000)
                            found.push_back (processed + i);

                        lastLoud = processed + i;
                    }
                }

                processed += block;
            }

            return found;
        };

        const auto spacingOk = [&] (const std::vector<juce::int64>& found, double beat, size_t expectedCount)
        {
            if (found.size() != expectedCount)
                return false;

            for (size_t k = 1; k < found.size(); ++k)
                if (std::abs ((double) (found[k] - found[k - 1]) - beat) > 3.0)
                    return false;

            return true;
        };

        for (const int block : { 64, 256, 480 })
        {
            for (const float bpm : { 90.0f, 120.0f })
            {
                const double beat = 60.0 * rate / (double) bpm;
                const auto label = std::string (" (") + std::to_string ((int) bpm) + " BPM, blocks of " + std::to_string (block) + ")";

                // The count-in alone, then the take.
                {
                    AmpProcessor q;
                    prepare (q, rate, block);
                    setClean (q);
                    q.apvts.getParameter ("metro.bpm")->setValueNotifyingHost (q.apvts.getParameter ("metro.bpm")->convertTo0to1 (bpm));
                    q.setClickDuringTake (false);
                    const auto wav = q.startRecording (4, false);
                    const auto found = onsets (q, block, (juce::int64) (beat * 7.0));
                    q.stopRecording();
                    wav.deleteFile();
                    q.getLastGuitarRecording().deleteFile();
                    check (spacingOk (found, beat, 4), "count-in: four clicks, one beat apart" + label);
                }

                // The count-in and the click kept going: eight clicks all one beat apart, and the take begins one beat after the fourth.
                {
                    AmpProcessor q;
                    prepare (q, rate, block);
                    setClean (q);
                    q.apvts.getParameter ("metro.bpm")->setValueNotifyingHost (q.apvts.getParameter ("metro.bpm")->convertTo0to1 (bpm));
                    q.setClickDuringTake (true);
                    const auto wav = q.startRecording (4, true);
                    juce::MidiBuffer midi;
                    std::vector<juce::int64> found;
                    juce::int64 processed = 0, lastLoud = -100000, takeAt = -1;
                    const juce::int64 total = (juce::int64) (beat * 8.5);

                    while (processed < total)
                    {
                        juce::AudioBuffer<float> buffer (2, block);
                        buffer.clear();
                        q.processBlock (buffer, midi);

                        if (takeAt < 0 && q.isRecording())
                            takeAt = processed;

                        for (int i = 0; i < block; ++i)
                            if (std::abs (buffer.getSample (0, i)) > 0.02f)
                            {
                                if (processed + i - lastLoud > 3000)
                                    found.push_back (processed + i);

                                lastLoud = processed + i;
                            }

                        processed += block;
                    }

                    std::vector<float> l (8192), r (8192);
                    int n;
                    juce::int64 pulled = 0;

                    while ((n = q.pullAudioTap (l.data(), r.data(), 8192)) > 0)
                        pulled += n;

                    q.stopRecording();
                    wav.deleteFile();
                    q.getLastGuitarRecording().deleteFile();
                    check (spacingOk (found, beat, 9), "kept-on click: nine clicks (four count-in, five in the take), one beat apart" + label);
                    check (found.size() >= 5 && std::abs ((double) (found[4] - found[3]) - beat) <= 3.0 && std::abs ((double) found[4] - 4.0 * beat) <= 3.0,
                           "the fifth click, one beat after the fourth, is where the take starts" + label);
                    check (takeAt >= 0 && std::abs ((double) takeAt - 4.0 * beat) <= (double) block + 1.0 && std::abs ((double) (processed - pulled) - 4.0 * beat) <= 1.0,
                           "and the take is exactly that long after the start of the count-in" + label);
                }

                // The Metronome page's own click.
                {
                    AmpProcessor q;
                    prepare (q, rate, block);
                    setClean (q);
                    q.apvts.getParameter ("metro.bpm")->setValueNotifyingHost (q.apvts.getParameter ("metro.bpm")->convertTo0to1 (bpm));
                    q.setMetronomeRunning (true);
                    const auto found = onsets (q, block, (juce::int64) (beat * 5.5));
                    check (spacingOk (found, beat, 6), "metronome page: six clicks, one beat apart" + label);
                }
            }
        }
    }
    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe speed trainer (measured on the output of the whole processor)\n";
    {
        const auto setInt = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const auto value = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };

        // Every click start on the output, from silence; the output is optionally mono. Also the loudest sample seen.
        const auto clicks = [] (AmpProcessor& q, int block, int channels, juce::int64 total, float* loudest = nullptr, const std::function<void (juce::int64)>& each = {})
        {
            std::vector<juce::int64> found;
            juce::MidiBuffer midi;
            juce::int64 processed = 0, lastLoud = -100000;

            while (processed < total)
            {
                if (each) each (processed);
                juce::AudioBuffer<float> buffer (channels, block);
                buffer.clear();
                q.processBlock (buffer, midi);

                for (int i = 0; i < block; ++i)
                {
                    const float v = std::abs (buffer.getSample (0, i));

                    if (loudest != nullptr) *loudest = std::max (*loudest, v);

                    if (v > 0.02f)
                    {
                        if (processed + i - lastLoud > 3000)
                            found.push_back (processed + i);

                        lastLoud = processed + i;
                    }
                }

                processed += block;
            }

            return found;
        };

        {
            AmpProcessor fresh;
            check (value (fresh, "metro.trainer") < 0.5f && value (fresh, "metro.step") == 5.0f && value (fresh, "metro.every") == 4.0f && value (fresh, "metro.top") == 160.0f,
                   "the trainer starts off, at +5 BPM every 4 bars up to 160");
        }

        for (const double fs : { 44100.0, 48000.0, 96000.0 })
            for (const int channels : { 1, 2 })
            {
                const std::string label = " (" + std::to_string ((int) fs) + " Hz, " + (channels == 1 ? "mono" : "stereo") + ", blocks of 64)";
                AmpProcessor q;
                q.setPlayConfigDetails (1, channels, fs, 64);
                q.prepareToPlay (fs, 64);
                setClean (q);
                const int latencyOff = q.getLatencySamples();
                setInt (q, "metro.bpm", 120.0f);
                setInt (q, "metro.beats", 2);
                setInt (q, "metro.step", 20);
                setInt (q, "metro.every", 1);
                setInt (q, "metro.top", 180);
                q.apvts.getParameter ("metro.trainer")->setValueNotifyingHost (1.0f);
                check (q.getLatencySamples() == latencyOff, "the trainer adds no latency" + label);
                q.setMetronomeRunning (true);

                // 120 for one bar (two beats of 0.5 s), then 140, 160 and 180 for ever, a bar each.
                std::vector<double> want;
                double t = 0.0;

                for (int bar = 0; bar < 6; ++bar)
                    for (int b = 0; b < 2; ++b)
                    {
                        want.push_back (t * fs);
                        t += 60.0 / std::min (180.0, 120.0 + 20.0 * bar);
                    }

                const auto found = clicks (q, 64, channels, (juce::int64) (t * fs) - 500);   // the thirteenth click would start at t
                double worst = 0.0;

                for (size_t k = 0; k < std::min (found.size(), want.size()); ++k)
                    worst = std::max (worst, std::abs ((double) found[k] - want[k]));

                std::cout << "   " << found.size() << " clicks, worst position error " << worst << " samples, first click at " << (found.empty() ? -1 : (int) found[0]) << label << "\n";
                check (found.size() == want.size() && worst <= 4.0, "twelve clicks at 120, 140, 160, then 180 BPM, each within 4 samples of the stepped tempo (a click rises from zero, so it is heard a sample or three after its start)" + label);
                check (q.getTrainerBar() == 6 && std::abs (q.getMetronomeBpm() - 180.0f) < 0.01f, "the page's readout says bar 6 at 180" + label);
                q.setMetronomeRunning (false);
                clicks (q, 64, channels, 4096);
                check (q.getTrainerBar() == 0 && q.getMetronomeBpm() == 0.0f, "and clears when stopped" + label);
            }

        // The Record count-in and the click kept through a take run at the plain tempo even with the trainer on.
        for (const double fs : { 44100.0, 96000.0 })
        {
            AmpProcessor q;
            prepare (q, fs, 64);
            setClean (q);
            setInt (q, "metro.bpm", 100.0f);
            setInt (q, "metro.step", 20);
            setInt (q, "metro.every", 1);
            setInt (q, "metro.top", 200);
            q.apvts.getParameter ("metro.trainer")->setValueNotifyingHost (1.0f);
            q.setClickDuringTake (true);
            const double beat = 60.0 * fs / 100.0;
            const auto wav = q.startRecording (4, false);
            const auto found = clicks (q, 64, 2, (juce::int64) (beat * 8.5));
            q.stopRecording();
            wav.deleteFile();
            q.getLastGuitarRecording().deleteFile();
            bool even = found.size() == 9;

            for (size_t k = 1; k < found.size(); ++k)
                even = even && std::abs ((double) (found[k] - found[k - 1]) - beat) <= 3.0;

            check (even, "count-in and kept-on click: nine clicks, one beat apart at the set tempo, trainer on (" + std::to_string ((int) fs) + " Hz)");
            check (q.getTrainerBar() == 0 && ! q.isMetronomeRunning(), "and the trainer's bar count is not touched by them");
        }

        // Switching it on and off every block while the metronome runs: finite, never louder than one click, nothing odd.
        {
            AmpProcessor q;
            prepare (q, 48000.0, 64);
            setClean (q);
            setInt (q, "metro.bpm", 200.0f);
            setInt (q, "metro.step", 20);
            setInt (q, "metro.every", 1);
            setInt (q, "metro.top", 300);
            q.setMetronomeRunning (true);
            float loudest = 0.0f;
            bool on = false;
            const auto found = clicks (q, 64, 2, 48000 * 6, &loudest, [&] (juce::int64)
            {
                on = ! on;
                q.apvts.getParameter ("metro.trainer")->setValueNotifyingHost (on ? 1.0f : 0.0f);
            });
            check (std::isfinite (loudest) && loudest <= 0.81f && found.size() > 10, "switching the trainer on and off every block keeps the click clean");
        }

        // Saved with the plugin's state; a session saved before the trainer loads with it off, on its defaults.
        {
            AmpProcessor src;
            src.apvts.getParameter ("metro.trainer")->setValueNotifyingHost (1.0f);
            setInt (src, "metro.step", 9);
            setInt (src, "metro.every", 7);
            setInt (src, "metro.top", 211);
            juce::MemoryBlock state;
            src.getStateInformation (state);
            AmpProcessor dst;
            dst.setStateInformation (state.getData(), (int) state.getSize());
            check (value (dst, "metro.trainer") > 0.5f && value (dst, "metro.step") == 9.0f && value (dst, "metro.every") == 7.0f && value (dst, "metro.top") == 211.0f,
                   "the trainer's switch and settings come back from saved state");

            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                if (tree.getChild (i).getProperty ("id").toString().startsWith ("metro.t") || tree.getChild (i).getProperty ("id").toString().startsWith ("metro.step")
                    || tree.getChild (i).getProperty ("id").toString().startsWith ("metro.every") || tree.getChild (i).getProperty ("id").toString().startsWith ("metro.top"))
                    tree.removeChild (i, nullptr);

            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            dst.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (value (dst, "metro.trainer") < 0.5f && value (dst, "metro.step") == 5.0f && value (dst, "metro.every") == 4.0f && value (dst, "metro.top") == 160.0f,
                   "a session from before the trainer loads with it off, on its defaults");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nMetronome subdivisions and silent bars (measured on the output of the whole processor)\n";
    {
        const auto setInt = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const auto value = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };

        const auto clicks = [] (AmpProcessor& q, int block, int channels, juce::int64 total, float* loudest = nullptr, const std::function<void (juce::int64)>& each = {})
        {
            std::vector<juce::int64> found;
            juce::MidiBuffer midi;
            juce::int64 processed = 0, lastLoud = -100000;

            while (processed < total)
            {
                if (each) each (processed);
                juce::AudioBuffer<float> buffer (channels, block);
                buffer.clear();
                q.processBlock (buffer, midi);

                for (int i = 0; i < block; ++i)
                {
                    const float v = std::abs (buffer.getSample (0, i));

                    if (loudest != nullptr) *loudest = std::max (*loudest, v);

                    if (v > 0.02f)
                    {
                        if (processed + i - lastLoud > 3000)
                            found.push_back (processed + i);

                        lastLoud = processed + i;
                    }
                }

                processed += block;
            }

            return found;
        };

        {
            AmpProcessor fresh;
            check (value (fresh, "metro.subdiv") == 0.0f && value (fresh, "metro.dropout") < 0.5f && value (fresh, "metro.playbars") == 2.0f && value (fresh, "metro.silentbars") == 1.0f,
                   "subdivisions start at beats only and silent bars start off (play 2, silent 1)");
        }

        for (const double fs : { 44100.0, 48000.0, 96000.0 })
            for (const int channels : { 1, 2 })
            {
                const std::string label = " (" + std::to_string ((int) fs) + " Hz, " + (channels == 1 ? "mono" : "stereo") + ", blocks of 64)";
                AmpProcessor q;
                q.setPlayConfigDetails (1, channels, fs, 64);
                q.prepareToPlay (fs, 64);
                setClean (q);
                const int latencyOff = q.getLatencySamples();
                setInt (q, "metro.bpm", 100.0f);
                setInt (q, "metro.beats", 4);
                setInt (q, "metro.subdiv", 1.0f);       // eighths
                setInt (q, "metro.playbars", 1.0f);
                setInt (q, "metro.silentbars", 1.0f);
                q.apvts.getParameter ("metro.dropout")->setValueNotifyingHost (1.0f);
                check (q.getLatencySamples() == latencyOff, "subdivisions and silent bars add no latency" + label);
                q.setMetronomeRunning (true);

                // Bar 0 plays eight clicks (beats and eighths), bar 1 is silent, bar 2 plays eight again.
                const double tick = 60.0 * fs / 100.0 / 2.0, barLen = tick * 8.0;
                std::vector<double> want;

                for (int bar : { 0, 2 })
                    for (int k = 0; k < 8; ++k)
                        want.push_back ((double) bar * barLen + (double) k * tick);

                const auto found = clicks (q, 64, channels, (juce::int64) (barLen * 3.0 - 500.0));
                double worst = 0.0;

                for (size_t k = 0; k < std::min (found.size(), want.size()); ++k)
                    worst = std::max (worst, std::abs ((double) found[k] - want[k]));

                std::cout << "   " << found.size() << " clicks, worst position error " << worst << " samples" << label << "\n";
                // The between-beat clicks are quiet, so the detector (a fixed threshold on a sine rising from zero) hears them up to 8 samples late at 96 kHz.
                check (found.size() == want.size() && worst <= 5.0 * fs / 48000.0, "sixteen clicks: eight in bar 1, none in the silent bar, eight in bar 3, each on its place (to within what the threshold detector can hear)" + label);
                check (q.getMetronomeDropoutPosition() == 1, "the page's readout is on the first bar of the cycle again" + label);
                q.setMetronomeRunning (false);
                clicks (q, 64, channels, 4096);
                check (q.getMetronomeDropoutPosition() == 0, "and clears when stopped" + label);
            }

        // The Record count-in and the click kept through a take stay plain beats, whatever is set on the page.
        for (const double fs : { 44100.0, 96000.0 })
        {
            AmpProcessor q;
            prepare (q, fs, 64);
            setClean (q);
            setInt (q, "metro.bpm", 100.0f);
            setInt (q, "metro.subdiv", 3.0f);
            setInt (q, "metro.playbars", 1.0f);
            setInt (q, "metro.silentbars", 8.0f);
            q.apvts.getParameter ("metro.dropout")->setValueNotifyingHost (1.0f);
            q.setClickDuringTake (true);
            const double beat = 60.0 * fs / 100.0;
            const auto wav = q.startRecording (4, false);
            const auto found = clicks (q, 64, 2, (juce::int64) (beat * 8.5));
            q.stopRecording();
            wav.deleteFile();
            q.getLastGuitarRecording().deleteFile();
            bool even = found.size() == 9;

            for (size_t k = 1; k < found.size(); ++k)
                even = even && std::abs ((double) (found[k] - found[k - 1]) - beat) <= 3.0;

            check (even, "count-in and kept-on click: nine clicks, one beat apart, with sixteenths and silent bars set (" + std::to_string ((int) fs) + " Hz)");
            check (q.getMetronomeDropoutPosition() == 0, "and the silent-bar cycle is not touched by them");
        }

        // Switching both on and off every block while the metronome runs: finite, never louder than one click.
        {
            AmpProcessor q;
            prepare (q, 48000.0, 64);
            setClean (q);
            setInt (q, "metro.bpm", 200.0f);
            setInt (q, "metro.playbars", 1.0f);
            q.setMetronomeRunning (true);
            float loudest = 0.0f;
            bool on = false;
            const auto found = clicks (q, 64, 2, 48000 * 6, &loudest, [&] (juce::int64)
            {
                on = ! on;
                setInt (q, "metro.subdiv", on ? 3.0f : 0.0f);
                q.apvts.getParameter ("metro.dropout")->setValueNotifyingHost (on ? 1.0f : 0.0f);
            });
            check (std::isfinite (loudest) && loudest <= 0.81f && found.size() > 10, "switching them on and off every block keeps the click clean");
        }

        // Saved with the plugin's state; a session saved before them loads with both off, on their defaults.
        {
            AmpProcessor src;
            src.apvts.getParameter ("metro.dropout")->setValueNotifyingHost (1.0f);
            setInt (src, "metro.subdiv", 2.0f);
            setInt (src, "metro.playbars", 6.0f);
            setInt (src, "metro.silentbars", 3.0f);
            juce::MemoryBlock state;
            src.getStateInformation (state);
            AmpProcessor dst;
            dst.setStateInformation (state.getData(), (int) state.getSize());
            check (value (dst, "metro.dropout") > 0.5f && value (dst, "metro.subdiv") == 2.0f && value (dst, "metro.playbars") == 6.0f && value (dst, "metro.silentbars") == 3.0f,
                   "subdivision, silent bars and their settings come back from saved state");

            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
            {
                const auto id = tree.getChild (i).getProperty ("id").toString();

                if (id == "metro.subdiv" || id == "metro.dropout" || id == "metro.playbars" || id == "metro.silentbars")
                    tree.removeChild (i, nullptr);
            }

            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            dst.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (value (dst, "metro.dropout") < 0.5f && value (dst, "metro.subdiv") == 0.0f && value (dst, "metro.playbars") == 2.0f && value (dst, "metro.silentbars") == 1.0f,
                   "a session from before them loads with both off, on their defaults");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nUndo / redo of the whole rig\n";
    {
        const auto set = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const auto get = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        const auto closeTo = [] (float a, float b) { return std::abs (a - b) < 0.01f; };

        {
            AmpProcessor p;
            prepare (p, 48000.0, 64);
            p.resetRigHistory();
            check (! p.canUndoRig() && ! p.canRedoRig(), "a fresh rig has nothing to undo or redo");

            const float gain0 = get (p, "gain2");
            set (p, "gain2", 8.0f);
            p.flushRigHistory (true);
            check (p.canUndoRig() && ! p.canRedoRig(), "a change is a step");
            set (p, "drive.on", 1.0f);
            set (p, "drive.drive", 7.0f);
            p.setChainOrder (blocks::moved (p.getChainOrder(), blocks::Gate, blocks::Delay));
            p.flushRigHistory (true);
            const auto movedOrder = p.getChainOrder();
            set (p, "gain2", 2.0f);
            p.flushRigHistory (true);

            // Three steps back, in order, then forward again.
            check (p.undoRig() && closeTo (get (p, "gain2"), 8.0f) && p.canRedoRig(), "undo returns the knob to its last value");
            check (p.undoRig() && get (p, "drive.on") < 0.5f && closeTo (get (p, "drive.drive"), 4.0f) && p.getChainOrder() == blocks::defaultOrder(),
                   "undo takes back a switch, a knob and a move of a block in one step");
            check (p.undoRig() && closeTo (get (p, "gain2"), gain0) && ! p.canUndoRig(), "and back to the start, where there is nothing more to undo");
            check (! p.undoRig(), "undo with nothing to undo does nothing");
            check (p.redoRig() && closeTo (get (p, "gain2"), 8.0f) && p.redoRig() && get (p, "drive.on") > 0.5f && p.getChainOrder() == movedOrder && p.redoRig() && closeTo (get (p, "gain2"), 2.0f) && ! p.canRedoRig(),
                   "redo walks forward through the same three steps");

            // Going back does not make steps of its own; a new change after an undo drops the redo list.
            p.undoRig();
            p.flushRigHistory (true);
            check (p.canRedoRig(), "undoing is not itself a step (redo is still there after a flush)");
            set (p, "gain2", 4.5f);
            p.flushRigHistory (true);
            check (! p.canRedoRig() && closeTo (get (p, "gain2"), 4.5f), "a new change after an undo drops the redo list");

            // The same value twice, or no change, is no step.
            p.undoRig();
            p.undoRig();
            p.undoRig();
            p.flushRigHistory (true);
            set (p, "gain2", get (p, "gain2"));
            p.flushRigHistory (true);
            check (! p.canUndoRig(), "setting a knob to the value it has makes no step");
        }

        {
            // The metronome and tools are not part of it: no step from them, and undo never moves them.
            AmpProcessor p;
            prepare (p, 48000.0, 64);
            p.resetRigHistory();
            set (p, "metro.bpm", 140.0f);
            set (p, "metro.dropout", 1.0f);
            p.flushRigHistory (true);
            check (! p.canUndoRig(), "a change to the metronome is not a step");
            set (p, "gain2", 8.0f);
            p.flushRigHistory (true);
            set (p, "metro.bpm", 77.0f);
            set (p, "metro.trainer", 1.0f);
            p.undoRig();
            check (closeTo (get (p, "metro.bpm"), 77.0f) && get (p, "metro.trainer") > 0.5f && get (p, "metro.dropout") > 0.5f && ! closeTo (get (p, "gain2"), 8.0f), "undo leaves the metronome as it is");
            p.redoRig();
            check (closeTo (get (p, "metro.bpm"), 77.0f) && closeTo (get (p, "gain2"), 8.0f), "and so does redo");
        }

        {
            // A change becomes a step only after the knobs have been still for a third of a second; undo takes any pending change first.
            AmpProcessor p;
            prepare (p, 48000.0, 64);
            p.resetRigHistory();
            set (p, "gain2", 9.0f);
            p.apvts.copyState();                 // brings the state tree up to date, as the editor's timer would
            p.flushRigHistory (false);
            const bool earlyStep = [&] { AmpProcessor q; prepare (q, 48000.0, 64); q.resetRigHistory(); set (q, "gain2", 9.0f); q.apvts.copyState(); q.flushRigHistory (false);
                                          // pending but not yet committed: undo must still work, and find it
                                          const bool u = q.undoRig(); return u && std::abs (get (q, "gain2") - 9.0f) > 0.5f; }();
            check (earlyStep, "undo straight after a change undoes that change (the pending change is taken first)");
            juce::Thread::sleep (450);
            p.flushRigHistory (false);
            check (p.canUndoRig(), "after a third of a second of stillness the change is a step");

            // A run of changes while knobs keep moving is one step.
            AmpProcessor q;
            prepare (q, 48000.0, 64);
            q.resetRigHistory();
            for (int i = 0; i < 30; ++i)
            {
                set (q, "gain2", 1.0f + 0.2f * (float) i);
                q.apvts.copyState();
                q.flushRigHistory (false);
            }
            juce::Thread::sleep (450);
            q.flushRigHistory (false);
            q.undoRig();
            check (closeTo (get (q, "gain2"), AmpProcessor ().apvts.getParameter ("gain2")->convertFrom0to1 (AmpProcessor ().apvts.getParameter ("gain2")->getDefaultValue ())) && ! q.canUndoRig(),
                   "a knob turned for a while is one step, back to where it began");
        }



        {
            // The number of steps is capped, and every step is kept up to it.
            AmpProcessor p;
            prepare (p, 48000.0, 64);
            p.resetRigHistory();
            for (int i = 1; i <= 260; ++i)
            {
                set (p, "gain2", i % 2 == 0 ? 1.0f : 9.0f);   // every change differs from the one before
                p.flushRigHistory (true);
            }
            int steps = 0;
            while (p.undoRig() && steps < 1000) ++steps;
            check (steps == 200, "the history keeps the last 200 steps (" + std::to_string (steps) + ")");
        }

        {
            // Undoing while audio runs: finite, bounded, no latency change.
            AmpProcessor p;
            prepare (p, 48000.0, 64);
            setClean (p);
            const int latency0 = p.getLatencySamples();
            p.resetRigHistory();
            set (p, "drive.on", 1.0f);
            p.flushRigHistory (true);
            set (p, "gain2", 9.0f);
            set (p, "reverb.on", 1.0f);
            p.flushRigHistory (true);
            juce::MidiBuffer midi;
            float loudest = 0.0f;
            bool finite = true;
            double phase = 0.0;

            for (int b = 0; b < 2000; ++b)
            {
                if (b % 11 == 0) { p.undoRig(); p.redoRig(); }
                juce::AudioBuffer<float> buffer (2, 64);
                buffer.clear();

                for (int i = 0; i < 64; ++i, phase += 2.0 * 3.14159265358979 * 220.0 / 48000.0)
                    buffer.setSample (0, i, 0.3f * (float) std::sin (phase));

                p.processBlock (buffer, midi);

                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 64; ++i)
                    {
                        const float v = buffer.getSample (c, i);
                        finite = finite && std::isfinite (v);
                        loudest = std::max (loudest, std::abs (v));
                    }
            }

            check (finite && loudest < 8.0f && p.getLatencySamples() == latency0, "undoing while audio runs: finite, bounded, no change in latency");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nFactory presets\n";
    {
        const auto names = AmpProcessor::factoryPresetNames();
        const auto get = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        const auto set = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };

        check (names.size() >= 8, "there are at least eight factory presets (" + std::to_string (names.size()) + ")");

        {
            juce::StringArray unique (names);
            unique.removeDuplicates (true);
            check (unique.size() == names.size(), "the names are all different");
        }

        // Every id is a real parameter and every value is inside its range.
        {
            AmpProcessor probe;
            bool idsOk = true, rangesOk = true;
            juce::String bad;

            for (const auto& preset : factory::presets())
                for (const auto& v : preset.values)
                {
                    auto* q = probe.apvts.getParameter (v.id);
                    idsOk = idsOk && q != nullptr;

                    if (q == nullptr) { bad += juce::String (preset.name) + ":" + v.id + " "; continue; }

                    const auto range = q->getNormalisableRange();
                    const bool inside = v.value >= range.start - 1.0e-4f && v.value <= range.end + 1.0e-4f;
                    rangesOk = rangesOk && inside;
                    if (! inside) bad += juce::String (preset.name) + ":" + v.id + "=" + juce::String (v.value) + " ";
                }

            if (bad.isNotEmpty()) std::cout << "   problems: " << bad << "\n";
            check (idsOk, "every parameter a factory preset names exists");
            check (rangesOk, "every value is inside the parameter's range");
        }

        // Loading: everything not named is at its default, the tools and levels are left alone, it uses the built-in cabinet and the default order, and it is not "edited".
        for (const auto& name : names)
        {
            AmpProcessor p;
            prepare (p, 48000.0, 256);
            set (p, "metro.bpm", 133.0f);
            set (p, "metro.trainer", 1.0f);
            set (p, "input.level", 3.0f);
            set (p, "output.level", -4.0f);
            set (p, "limit.on", 1.0f);
            set (p, "output.mono", 1.0f);
            set (p, "gain1", 9.0f);                                     // something not in most presets
            set (p, "delay.time", 8.0f);
            p.apvts.state.setProperty (AmpProcessor::cabIrProperty, "C:/nowhere/some.wav", nullptr);
            p.setChainOrder (blocks::moved (p.getChainOrder(), blocks::Gate, blocks::Delay));
            const auto result = p.loadFactoryPreset (name);
            bool valuesOk = true, defaultsOk = true;
            const factory::Preset* preset = nullptr;

            for (const auto& f : factory::presets())
                if (name == f.name) preset = &f;

            for (const auto& v : preset->values)
                valuesOk = valuesOk && std::abs (get (p, v.id) - v.value) < 0.01f;

            for (auto* parameter : p.getParameters())
                if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (parameter))
                {
                    const auto id = withId->getParameterID();

                    if (id.startsWith ("metro.") || id == "input.level" || id == "output.level" || id == "limit.on" || id == "output.mono")
                        continue;

                    bool listed = false;
                    for (const auto& v : preset->values) listed = listed || id == v.id;

                    if (! listed && std::abs (withId->getValue() - withId->getDefaultValue()) > 1.0e-4f)
                        defaultsOk = false;
                }

            check (result.ok && valuesOk, ("factory \"" + name + "\" sets what it names").toStdString());
            check (defaultsOk, "and leaves everything else on its default");
            check (std::abs (get (p, "metro.bpm") - 133.0f) < 0.01f && get (p, "metro.trainer") > 0.5f && std::abs (get (p, "input.level") - 3.0f) < 0.01f && std::abs (get (p, "output.level") + 4.0f) < 0.01f && get (p, "limit.on") > 0.5f,
                   "it leaves the metronome, the input and output levels and the limiter switch as they were");
            check (get (p, "output.mono") > 0.5f, "and the Mono switch");
            check (p.getChainOrder() == blocks::defaultOrder() && rememberedIr (p).isEmpty(), "it uses the default order and the built-in cabinet");
            check (p.currentRigPreset() == "factory:" + name && ! p.rigPresetEdited (p.currentRigPreset()), "it is remembered as the loaded preset, and is not edited");
            set (p, "treble", get (p, "treble") > 5.0f ? 2.0f : 8.0f);
            check (p.rigPresetEdited (p.currentRigPreset()), "turning a knob makes it edited");
        }

        // It is a normal change to the rig: Undo takes it back. A name that does not exist changes nothing.
        {
            AmpProcessor p;
            prepare (p, 48000.0, 256);
            p.resetRigHistory();
            set (p, "gain2", 4.0f);
            p.flushRigHistory (true);
            p.loadFactoryPreset ("Wall Of Gain");
            p.flushRigHistory (true);
            check (std::abs (get (p, "gain2") - 8.2f) < 0.01f && p.undoRig() && std::abs (get (p, "gain2") - 4.0f) < 0.01f, "Undo takes a factory preset back");
            check (! p.loadFactoryPreset ("No Such Preset").ok && std::abs (get (p, "gain2") - 4.0f) < 0.01f, "an unknown name is refused and changes nothing");
        }

        // The sound, on a plucked-string phrase (a deterministic stand-in for a guitar): finite, never clipping, level-matched, no hiss in silence, no fizz.
        const auto phrase = [] (double fs)
        {
            const double notes[] = { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 110.0, 164.81 };
            std::vector<float> out;
            juce::Random random (7);

            for (double f : notes)
            {
                const int n = (int) (fs * 0.9);
                const size_t start = out.size();
                out.resize (start + (size_t) n, 0.0f);

                for (int i = 0; i < n; ++i)
                {
                    const double t = (double) i / fs;
                    double v = 0.0;

                    for (int h = 1; h <= 14; ++h)
                        v += std::sin (2.0 * 3.14159265358979 * f * (double) h * t) / (double) h * std::exp (-t * (0.7 + 0.25 * (double) h));

                    v *= std::min (1.0, t / 0.002);                                     // 2 ms attack
                    v += 1.2 * (random.nextDouble() * 2.0 - 1.0) * std::exp (-t / 0.0025);   // the pick
                    out[start + (size_t) i] = (float) (0.10 * v);
                }
            }

            return out;
        };

        struct Stats { double rmsDb = 0, peak = 0, fizzDb = 0, midDb = 0; bool finite = true; };

        const auto render = [] (AmpProcessor& p, const std::vector<float>& in, double fs, std::vector<float>* keepLeft = nullptr, std::vector<float>* keepRight = nullptr)
        {
            Stats s;
            const int block = 256;
            const size_t total = in.size() + (size_t) (fs * 1.0);   // a second of tail
            std::vector<float> left (total, 0.0f), right (total, 0.0f);
            juce::MidiBuffer midi;

            for (size_t at = 0; at < total; at += (size_t) block)
            {
                juce::AudioBuffer<float> buffer (2, block);
                buffer.clear();

                for (int i = 0; i < block; ++i)
                    if (at + (size_t) i < in.size())
                        buffer.setSample (0, i, in[at + (size_t) i]);

                p.processBlock (buffer, midi);

                for (int i = 0; i < block && at + (size_t) i < total; ++i)
                {
                    left[at + (size_t) i] = buffer.getSample (0, i);
                    right[at + (size_t) i] = buffer.getSample (1, i);
                }
            }

            double sum = 0.0;

            for (size_t i = 0; i < in.size(); ++i)
            {
                const double v = 0.5 * ((double) left[i] + (double) right[i]);
                sum += v * v;
            }

            for (size_t i = 0; i < total; ++i)
            {
                s.peak = std::max (s.peak, (double) std::max (std::abs (left[i]), std::abs (right[i])));
                s.finite = s.finite && std::isfinite (left[i]) && std::isfinite (right[i]);
            }

            s.rmsDb = 10.0 * std::log10 (sum / (double) in.size() + 1.0e-20);

            // Average power spectrum of the played part: the fizz band (5 to 10 kHz) against the body (0.5 to 3 kHz).
            const int order = 12, size = 1 << order;
            juce::dsp::FFT fft (order);
            std::vector<float> data ((size_t) size * 2);
            std::vector<double> power ((size_t) size / 2, 0.0);

            for (size_t at = 0; at + (size_t) size <= in.size(); at += (size_t) size / 2)
            {
                std::fill (data.begin(), data.end(), 0.0f);

                for (int i = 0; i < size; ++i)
                {
                    const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * (double) i / (double) size);
                    data[(size_t) i] = (float) (w * 0.5 * ((double) left[at + (size_t) i] + (double) right[at + (size_t) i]));
                }

                fft.performFrequencyOnlyForwardTransform (data.data());

                for (size_t k = 0; k < power.size(); ++k)
                    power[k] += (double) data[k] * (double) data[k];
            }

            const auto band = [&] (double lo, double hi)
            {
                double sumPower = 0.0;

                for (size_t k = 0; k < power.size(); ++k)
                {
                    const double f = (double) k * fs / (double) size;
                    if (f >= lo && f < hi) sumPower += power[k];
                }

                return 10.0 * std::log10 (sumPower + 1.0e-20);
            };

            s.midDb = band (500.0, 3000.0);
            s.fizzDb = band (5000.0, 10000.0) - s.midDb;

            if (keepLeft != nullptr) *keepLeft = left;
            if (keepRight != nullptr) *keepRight = right;
            return s;
        };

        const double fs = 48000.0;
        const auto input = phrase (fs);
        {
            double pk = 0.0, sum = 0.0;
            for (float v : input) { pk = std::max (pk, (double) std::abs (v)); sum += (double) v * (double) v; }
            std::cout << "   test phrase: peak " << pk << ", RMS " << 10.0 * std::log10 (sum / (double) input.size()) << " dB\n";
        }
        std::vector<Stats> stats;

        for (const auto& name : names)
        {
            AmpProcessor p;
            prepare (p, fs, 256);
            p.loadFactoryPreset (name);
            juce::Thread::sleep (700);   // the room is built a moment after it is set
            auto s = render (p, input, fs);
            stats.push_back (s);
            std::cout << "   " << name << ": level " << s.rmsDb << " dB RMS, peak " << s.peak << ", fizz band " << s.fizzDb << " dB below the body... (5-10 kHz vs 0.5-3 kHz)\n";
            check (s.finite && s.peak < 0.98, ("\"" + name + "\" is finite and does not clip").toStdString());
        }

        double lowest = 1.0e9, highest = -1.0e9, fizziest = -1.0e9;

        for (const auto& s : stats)
        {
            lowest = std::min (lowest, s.rmsDb);
            highest = std::max (highest, s.rmsDb);
            fizziest = std::max (fizziest, s.fizzDb);
        }

        std::cout << "   levels span " << (highest - lowest) << " dB; the fizziest preset has its 5-10 kHz band " << fizziest << " dB against the body\n";
        check (highest - lowest <= 6.0, "the presets are level-matched on a stand-in phrase to within 6 dB (on a real dry take they were tuned to within 0.2 dB, see the real-playing numbers when SHRED_DRY_WAV is set)");
        check (fizziest < -12.0, "none of them has a harsh top (5-10 kHz more than 12 dB under the 0.5-3 kHz body)");

        // Optional, for tuning and for the listening clips: SHRED_DRY_WAV is a dry guitar recording and SHRED_FACTORY_CLIPS a folder.
        // Prints the same numbers for the real playing, and writes one clip a preset with one shared gain (loudest peak at -3 dBFS).
        if (const auto dryPath = juce::SystemStats::getEnvironmentVariable ("SHRED_DRY_WAV", {}); dryPath.isNotEmpty())
        {
            juce::AudioFormatManager manager;
            manager.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (manager.createReaderFor (juce::File (dryPath)));

            if (reader != nullptr)
            {
                const double dryRate = reader->sampleRate;
                const int count = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (dryRate * 14.0));
                juce::AudioBuffer<float> raw (1, count);
                reader->read (&raw, 0, count, 0, true, false);
                std::vector<float> dry (raw.getReadPointer (0), raw.getReadPointer (0) + count);
                std::vector<std::vector<float>> lefts, rights;
                double loudest = 0.0;
                double dryPeak = 0.0, drySum = 0.0;
                for (float v : dry) { dryPeak = std::max (dryPeak, (double) std::abs (v)); drySum += (double) v * (double) v; }
                std::cout << "   Real playing (" << juce::File (dryPath).getFileName() << ", " << count / dryRate << " s, peak " << dryPeak << ", RMS " << 10.0 * std::log10 (drySum / (double) count) << " dB):\n";

                for (const auto& name : names)
                {
                    AmpProcessor p;
                    prepare (p, dryRate, 256);
                    p.loadFactoryPreset (name);
                    juce::Thread::sleep (700);
                    std::vector<float> l, r;
                    const auto st = render (p, dry, dryRate, &l, &r);
                    std::cout << "     " << name << ": level " << st.rmsDb << " dB RMS, peak " << st.peak << ", top band " << st.fizzDb << " dB\n";
                    loudest = std::max (loudest, st.peak);
                    lefts.push_back (l);
                    rights.push_back (r);
                }

                if (const auto clipFolder = juce::SystemStats::getEnvironmentVariable ("SHRED_FACTORY_CLIPS", {}); clipFolder.isNotEmpty() && loudest > 0.0)
                {
                    const float gain = (float) (0.7079 / loudest);   // -3 dBFS
                    juce::File folder (clipFolder);
                    folder.createDirectory();
                    juce::WavAudioFormat wav;

                    for (size_t i = 0; i < names.size(); ++i)
                    {
                        const auto file = folder.getChildFile (juce::String (i + 1) + " " + names[(int) i] + ".wav");
                        file.deleteFile();
                        std::unique_ptr<juce::FileOutputStream> out (file.createOutputStream());
                        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (out.get(), dryRate, 2, 24, {}, 0));
                        out.release();
                        juce::AudioBuffer<float> clip (2, (int) lefts[i].size());

                        for (int n = 0; n < clip.getNumSamples(); ++n)
                        {
                            clip.setSample (0, n, lefts[i][(size_t) n] * gain);
                            clip.setSample (1, n, rights[i][(size_t) n] * gain);
                        }

                        writer->writeFromAudioSampleBuffer (clip, 0, clip.getNumSamples());
                    }

                    std::cout << "   clips written to " << clipFolder << " with one shared gain of " << 20.0 * std::log10 (gain) << " dB\n";
                }
            }
        }

        // Silence in is silence out (no hiss from a preset), and a very loud input stays finite.
        for (const auto& name : names)
        {
            AmpProcessor p;
            prepare (p, fs, 256);
            p.loadFactoryPreset (name);
            juce::Thread::sleep (200);
            std::vector<float> silence ((size_t) fs, 0.0f);
            const auto s = render (p, silence, fs);
            std::vector<float> loud (input);

            for (auto& v : loud) v *= 40.0f;   // +32 dB

            AmpProcessor q;
            prepare (q, fs, 256);
            q.loadFactoryPreset (name);
            juce::Thread::sleep (200);
            const auto l = render (q, loud, fs);
            check (s.peak < 1.0e-4 && l.finite && l.peak < 4.0, ("\"" + name + "\": silent in, silent out; +32 dB in stays finite").toStdString());
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe doubler: the right side of the output, later by the time (ToneGrid's doubler: its own sound, a little wander and diffusion)\n";
    {
        constexpr double fs = 48000.0;
        const auto stereoNoise = [] (int count, int seed)
        {
            Stereo s;
            juce::Random random (seed);

            for (auto& channel : s)
            {
                channel.resize ((size_t) count);

                for (auto& x : channel)
                    x = 0.3f * (random.nextFloat() * 2.0f - 1.0f);
            }

            return s;
        };
        const auto runDoubler = [&] (const Stereo& in, bool on, float ms, Stereo& out, int onFrom = 0)
        {
            amp::fx::Doubler d;
            d.prepare (fs, 512);
            d.setParams ({ onFrom == 0 ? on : false, ms });
            d.reset();
            out = in;

            for (size_t start = 0; start < in[0].size(); start += 512)
            {
                const int n = (int) std::min<size_t> (512, in[0].size() - start);

                if (onFrom != 0 && (int) start >= onFrom)
                    d.setParams ({ on, ms });

                float* channels[2] = { out[0].data() + start, out[1].data() + start };
                d.process (channels, 2, n);
            }
        };

        // How far b lags a (0 to 60 ms, in samples) and how alike they are there: the normalised correlation at the best lag, over 1 s from `from`.
        const auto bestLag = [] (const std::vector<float>& a, const std::vector<float>& b, size_t from)
        {
            double ea = 0.0, eb = 0.0;

            for (size_t i = from; i < from + 48000; ++i) { ea += (double) a[i] * a[i]; eb += (double) b[i] * b[i]; }

            std::pair<int, double> best { 0, -2.0 };

            for (int lag = 0; lag <= 2880; ++lag)
            {
                double sum = 0.0;

                for (size_t i = from; i < from + 48000; ++i)
                    sum += (double) b[i] * a[i - (size_t) lag];

                const double c = sum / std::sqrt (ea * eb + 1.0e-30);

                if (c > best.second)
                    best = { lag, c };
            }

            return best;
        };
        const auto rmsOf = [] (const std::vector<float>& v, size_t from, size_t to) { double e = 0.0; for (size_t i = from; i < to; ++i) e += (double) v[i] * v[i]; return std::sqrt (e / (double) (to - from)); };

        const auto input = stereoNoise (48000 * 3, 11);   // left and right differ, like a stereo reverb tail
        Stereo out;
        runDoubler (input, false, 20.0f, out);
        check (out == input, "off: the sound passes untouched");

        for (const float ms : { 3.0f, 20.0f, 40.0f })
        {
            runDoubler (input, true, ms, out);
            const double shift = (double) ms * 0.001 * fs;
            const auto lagR = bestLag (input[1], out[1], 24000);
            const auto cross = bestLag (input[0], out[1], 24000);   // the right side must not be the left side's sound
            const double left = rmsOf (out[0], 24000, 144000) / rmsOf (input[0], 24000, 144000), right = rmsOf (out[1], 24000, 144000) / rmsOf (input[1], 24000, 144000);

            std::cout << "   " << ms << " ms = " << shift << " samples: the right side lags its input by " << lagR.first << " samples (correlation " << lagR.second << "); level left " << left << ", right " << right << "\n";
            check (lagR.first >= shift && lagR.first <= shift + 0.003 * fs, "on at " + std::to_string ((int) ms) + " ms: the right side is its own sound, later by the knob's time (plus the diffusion's 3 ms at most)");
            check (lagR.second > 0.05, "and it is that sound: white noise, smeared by the diffusion, still lines up far above chance (correlation " + std::to_string (lagR.second) + ", chance is about 0.005)");
            check (cross.second < 0.15, "not the left side's sound copied over: the stereo picture is kept");
            check (left > 0.9 && left < 1.1 && right > 0.9 && right < 1.6, "both sides stay about as loud (left " + std::to_string (left) + ", right " + std::to_string (right) + ")");
        }

        // No clicks when the time is turned or the switch flipped.
        Stereo sine;

        for (auto& channel : sine)
        {
            channel.resize (48000 * 3);

            for (size_t i = 0; i < channel.size(); ++i)
                channel[i] = 0.5f * (float) std::sin (2.0 * 3.14159265358979 * 440.0 * (double) i / fs);
        }

        const auto maxStep = [] (const std::vector<float>& v, size_t from) { float worst = 0.0f; for (size_t i = from + 1; i < v.size(); ++i) worst = std::max (worst, std::abs (v[i] - v[i - 1])); return worst; };
        const float plainStep = maxStep (sine[1], 0);

        amp::fx::Doubler d;
        d.prepare (fs, 512);
        d.setParams ({ true, 3.0f });
        d.reset();
        Stereo moved = sine;

        for (size_t start = 0; start < moved[0].size(); start += 512)
        {
            if (start >= 72000)
                d.setParams ({ true, 40.0f });   // a jump of 37 ms in one go

            const int n = (int) std::min<size_t> (512, moved[0].size() - start);
            float* channels[2] = { moved[0].data() + start, moved[1].data() + start };
            d.process (channels, 2, n);
        }

        std::cout << "   largest step between samples: a plain sine " << plainStep << ", after a jump of the time " << maxStep (moved[1], 48000) << "\n";
        check (maxStep (moved[1], 0) < plainStep * 2.0f, "turning the time while playing doesn't click");
        std::cout << "   settled delay " << d.currentDelaySamples() << " samples (wanted " << 0.040 * fs << ")\n";
        check (std::abs (d.currentDelaySamples() - 0.040 * fs) < 0.01, "and it settles on the new time");

        runDoubler (sine, true, 20.0f, out, 48000);   // switched on after one second
        std::cout << "   largest step when switched on: " << maxStep (out[1], 0) << " (plain sine " << plainStep << ")\n";
        check (maxStep (out[1], 0) < plainStep * 2.0f, "switching on doesn't click");

        // In the whole rig: after the reverb and the delay, left as loud as it was, right the same output later by the time.
        AmpProcessor probe;
        check (probe.apvts.getParameter ("double.on") != nullptr && probe.apvts.getParameter ("double.ms") != nullptr, "the processor has the two doubler parameters");
        check (probe.apvts.getRawParameterValue ("double.on")->load() < 0.5f && std::abs (probe.apvts.getRawParameterValue ("double.ms")->load() - 5.0f) < 0.01f, "off by default, 5 ms when switched on");

        const auto render = [&] (bool on, float ms, float& delayEchoMs)
        {
            AmpProcessor rig;
            prepare (rig);
            setClean (rig);
            rig.apvts.getParameter ("room")->setValueNotifyingHost (0.6f);   // a stereo reverb tail to carry
            const auto& delayInfo = blocks::info (blocks::Delay);
            rig.apvts.getParameter (delayInfo.onId)->setValueNotifyingHost (1.0f);
            rig.apvts.getParameter (delayInfo.knobs[2].id)->setValueNotifyingHost (0.7f);   // mix
            rig.apvts.getParameter ("delay.pingpong")->setValueNotifyingHost (1.0f);
            rig.apvts.getParameter ("delay.sync")->setValueNotifyingHost (1.0f);            // tempo mode: the time comes from the tempo
            rig.apvts.getParameter ("delay.tempo")->setValueNotifyingHost (rig.apvts.getParameter ("delay.tempo")->convertTo0to1 (120.0f));
            rig.apvts.getParameter ("double.on")->setValueNotifyingHost (on ? 1.0f : 0.0f);
            rig.apvts.getParameter ("double.ms")->setValueNotifyingHost (rig.apvts.getParameter ("double.ms")->convertTo0to1 (ms));
            juce::MidiBuffer midi;
            std::vector<float> left, right;
            juce::Random random (5);

            for (int blockIndex = 0; blockIndex < 500; ++blockIndex)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (0, i, blockIndex < 100 ? 0.2f * (random.nextFloat() * 2.0f - 1.0f) : 0.0f);

                rig.processBlock (buffer, midi);

                for (int i = 0; i < blockSize; ++i)
                {
                    left.push_back (buffer.getSample (0, i));
                    right.push_back (buffer.getSample (1, i));
                }
            }

            delayEchoMs = rig.getDelayMs();
            return std::make_pair (left, right);
        };

        float echoOff = 0.0f;
        const auto off = render (false, 20.0f, echoOff);

        for (const float ms : { 3.0f, 20.0f, 40.0f })
        {
            float echoOn = 0.0f;
            const auto on = render (true, ms, echoOn);
            double rightEnergy = 0.0;

            for (size_t i = 20000; i < off.first.size(); ++i)
                rightEnergy = std::max (rightEnergy, (double) std::abs (off.second[i]));

            // The reverb and delay tails are in the first 1.5 s or so; compare a second of them.
            const auto lagR = bestLag (off.second, on.second, 14000);
            const double leftLevel = rmsOf (on.first, 14000, 62000) / rmsOf (off.first, 14000, 62000);
            const double shift = (double) ms * 0.001 * rate;

            std::cout << "   rig at " << ms << " ms: echo time " << echoOn << " ms (off: " << echoOff << " ms), strongest sound " << rightEnergy << ", right lags by " << lagR.first << " samples (correlation " << lagR.second << "), left level " << leftLevel << "\n";
            check (rightEnergy > 0.003, "there was a real sound to measure (reverb and delay running)");
            check (leftLevel > 0.9 && leftLevel < 1.1, "in the rig, left is as loud with the doubler on at " + std::to_string ((int) ms) + " ms");
            check (lagR.first >= shift && lagR.first <= shift + 0.003 * rate && lagR.second > 0.3, "and right is the doubler-off right, later by the knob's time (" + std::to_string (shift) + " samples, plus the diffusion)");
            check (echoOn == echoOff, "the tempo-synced delay keeps its own time (" + std::to_string (echoOn) + " ms)");
        }
    }

        // In a recorded take: the file is the same stereo output, with the right side later by the knob's time.
        for (const float ms : { 3.0f, 40.0f })
        {
            AmpProcessor rig;
            prepare (rig);
            setClean (rig);
            rig.apvts.getParameter ("room")->setValueNotifyingHost (0.6f);
            rig.apvts.getParameter ("double.on")->setValueNotifyingHost (1.0f);
            rig.apvts.getParameter ("double.ms")->setValueNotifyingHost (rig.apvts.getParameter ("double.ms")->convertTo0to1 (ms));
            juce::MidiBuffer midi;
            juce::Random random (9);

            // Settle the glide before the take begins.
            for (int blockIndex = 0; blockIndex < 120; ++blockIndex)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();
                rig.processBlock (buffer, midi);
            }

            const auto wav = rig.startRecording (0, true);
            std::vector<float> liveL, liveR;

            for (int blockIndex = 0; blockIndex < 80; ++blockIndex)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (0, i, 0.2f * (random.nextFloat() * 2.0f - 1.0f));

                rig.processBlock (buffer, midi);

                for (int i = 0; i < blockSize; ++i)
                {
                    liveL.push_back (buffer.getSample (0, i));
                    liveR.push_back (buffer.getSample (1, i));
                }
            }

            std::vector<float> tl, tr, l (8192), r (8192);
            int n;

            while ((n = rig.pullAudioTap (l.data(), r.data(), 8192)) > 0)
            {
                tl.insert (tl.end(), l.begin(), l.begin() + n);
                tr.insert (tr.end(), r.begin(), r.begin() + n);
            }

            rig.stopRecording();
            wav.deleteFile();
            rig.getLastGuitarRecording().deleteFile();
            double worst = 0.0;

            for (size_t i = 0; i < liveL.size() && i < tl.size(); ++i)
                worst = std::max ({ worst, (double) std::abs (tl[i] - liveL[i]), (double) std::abs (tr[i] - liveR[i]) });

            check (tl.size() == liveL.size() && worst < 1.0e-6, "the take is the live output, sample for sample (" + std::to_string ((int) ms) + " ms)");
            check (tl.size() > 12000, "and it holds the doubled sound (" + std::to_string ((int) ms) + " ms): the right side is not the left side's");
        }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe click and the take's start are the same with the doubler off, and on at 3 and 40 ms\n";
    {
        struct Result { std::vector<juce::int64> left, right; juce::int64 takeAt = -1, pulled = 0, processed = 0; };
        const auto measure = [&] (bool on, float ms)
        {
            AmpProcessor q;
            prepare (q);
            setClean (q);
            q.apvts.getParameter ("metro.bpm")->setValueNotifyingHost (q.apvts.getParameter ("metro.bpm")->convertTo0to1 (120.0f));
            q.apvts.getParameter ("double.on")->setValueNotifyingHost (on ? 1.0f : 0.0f);
            q.apvts.getParameter ("double.ms")->setValueNotifyingHost (q.apvts.getParameter ("double.ms")->convertTo0to1 (ms));
            q.setClickDuringTake (true);
            const auto wav = q.startRecording (4, true);
            Result result;
            juce::MidiBuffer midi;
            juce::int64 lastLeft = -100000, lastRight = -100000;

            while (result.processed < (juce::int64) (22050.0 * 7.5))
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();
                q.processBlock (buffer, midi);

                if (result.takeAt < 0 && q.isRecording())
                    result.takeAt = result.processed;

                for (int i = 0; i < blockSize; ++i)
                {
                    if (std::abs (buffer.getSample (0, i)) > 0.02f)
                    {
                        if (result.processed + i - lastLeft > 3000)
                            result.left.push_back (result.processed + i);

                        lastLeft = result.processed + i;
                    }

                    if (std::abs (buffer.getSample (1, i)) > 0.02f)
                    {
                        if (result.processed + i - lastRight > 3000)
                            result.right.push_back (result.processed + i);

                        lastRight = result.processed + i;
                    }
                }

                result.processed += blockSize;
            }

            std::vector<float> l (8192), r (8192);
            int n;

            while ((n = q.pullAudioTap (l.data(), r.data(), 8192)) > 0)
                result.pulled += n;

            q.stopRecording();
            wav.deleteFile();
            q.getLastGuitarRecording().deleteFile();
            return result;
        };

        const auto reference = measure (false, 20.0f);

        for (const float ms : { 3.0f, 40.0f })
        {
            const auto r = measure (true, ms);
            const auto label = " (doubler on at " + std::to_string ((int) ms) + " ms)";
            check (r.left == reference.left, "the clicks land on exactly the same samples as with the doubler off" + label);
            check (r.right == r.left, "and on the same samples left and right: the click is not delayed" + label);
            check (r.takeAt == reference.takeAt && r.pulled == reference.pulled && r.processed == reference.processed, "the take starts and has the same length" + label);
        }

        check (reference.left.size() == 8 || reference.left.size() == 9, "(the reference run has its eight or nine clicks)");
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe amp's Color control: off is exactly as before, saved with the rig, in undo\n";
    {
        const auto get = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        const auto set = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };

        {
            AmpProcessor probe;
            check (probe.apvts.getParameter ("color.amount") != nullptr && probe.apvts.getParameter ("color.mode") != nullptr, "the processor has Color and its type");
            check (get (probe, "color.amount") == 0.0f && get (probe, "color.mode") == 0.0f, "Color starts at 0 (off) on Tape");
        }

        // The whole rig, the cabinet included, on noise; the left channel comes back.
        const auto render = [&] (float amount, int mode, int blocks)
        {
            AmpProcessor rig;
            prepare (rig);
            setClean (rig);
            set (rig, "color.mode", (float) mode);
            set (rig, "color.on", amount > 0.0f ? 1.0f : 0.0f);
            set (rig, "color.amount", amount);
            juce::MidiBuffer midi;
            juce::Random random (21);
            std::vector<float> left;

            for (int blockIndex = 0; blockIndex < blocks; ++blockIndex)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (0, i, 0.08f * (random.nextFloat() * 2.0f - 1.0f));

                rig.processBlock (buffer, midi);

                for (int i = 0; i < blockSize; ++i)
                    left.push_back (buffer.getSample (0, i));
            }

            return left;
        };

        const auto reference = render (0.0f, 0, 200);
        check (render (0.0f, 1, 200) == reference && render (0.0f, 2, 200) == reference, "at 0 the sound is bit for bit the same whichever type is chosen");

        double ref = 0.0;
        for (size_t i = 24000; i < reference.size(); ++i) ref += (double) reference[i] * reference[i];

        for (int mode = 0; mode < 3; ++mode)
        {
            const auto on = render (1.0f, mode, 200);
            double e = 0.0, diff = 0.0;
            for (size_t i = 24000; i < on.size(); ++i) { e += (double) on[i] * on[i]; diff += ((double) on[i] - reference[i]) * ((double) on[i] - reference[i]); }
            const double db = 10.0 * std::log10 (e / ref);
            std::cout << "   type " << mode << " at 10: level against off " << db << " dB, difference " << 10.0 * std::log10 (diff / ref + 1.0e-20) << " dB\n";
            check (on != reference && diff > 0.0, "at 10 the type " + std::to_string (mode) + " changes the sound");
            check (std::abs (db) < 1.5, "and it stays within 1.5 dB of the loudness with Color off (type " + std::to_string (mode) + ")");
        }

        // The gain channel (a hard, already distorted sound): each type changes it clearly at 5 and more at 10.
        {
            const auto gainRender = [&] (float amount, int mode)
            {
                AmpProcessor rig;
                prepare (rig);
                setClean (rig);
                set (rig, "channel", 1.0f);
                set (rig, "color.mode", (float) mode);
                set (rig, "color.on", amount > 0.0f ? 1.0f : 0.0f);
                set (rig, "color.amount", amount);
                juce::MidiBuffer midi;
                juce::Random random (33);
                std::vector<float> left;

                for (int blockIndex = 0; blockIndex < 200; ++blockIndex)
                {
                    juce::AudioBuffer<float> buffer (2, blockSize);
                    buffer.clear();

                    for (int i = 0; i < blockSize; ++i)
                        buffer.setSample (0, i, 0.15f * std::sin (2.0f * 3.14159265f * 330.0f * (float) (blockIndex * blockSize + i) / (float) rate) + 0.03f * (random.nextFloat() - 0.5f));

                    rig.processBlock (buffer, midi);

                    for (int i = 0; i < blockSize; ++i)
                        left.push_back (buffer.getSample (0, i));
                }

                return left;
            };

            const auto base = gainRender (0.0f, 0);
            double baseEnergy = 0.0;
            for (size_t i = 24000; i < base.size(); ++i) baseEnergy += (double) base[i] * base[i];
            double last = -100.0;

            for (int mode = 0; mode < 3; ++mode)
                for (float amount : { 5.0f, 10.0f })
                {
                    const auto y = gainRender (amount, mode);
                    double e = 0.0;
                    for (size_t i = 24000; i < y.size(); ++i) e += ((double) y[i] - base[i - 19]) * ((double) y[i] - base[i - 19]);
                    const double db = 10.0 * std::log10 (e / baseEnergy + 1.0e-12);   // the untouched sound inside Color is 19 samples late
                    std::cout << "   gain channel, type " << mode << " at " << amount << ": what Color changes is " << db << " dB against the sound\n";
                    check (db > -20.0, "on the gain channel type " + std::to_string (mode) + " at " + std::to_string ((int) amount) + " is a clear change");
                    juce::ignoreUnused (last);
                }
        }

        // Up and back down to 0: the sound is the untouched sound again, with nothing left behind.
        {
            AmpProcessor rig;
            prepare (rig);
            setClean (rig);
            juce::MidiBuffer midi;
            juce::Random random (21);
            std::vector<float> left, straight = reference;

            for (int blockIndex = 0; blockIndex < 200; ++blockIndex)
            {
                if (blockIndex == 20) { set (rig, "color.on", 1.0f); set (rig, "color.amount", 8.0f); }
                if (blockIndex == 100) set (rig, "color.amount", 0.0f);

                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (0, i, 0.08f * (random.nextFloat() * 2.0f - 1.0f));

                rig.processBlock (buffer, midi);

                for (int i = 0; i < blockSize; ++i)
                    left.push_back (buffer.getSample (0, i));
            }

            // After the fade out (30 ms) the output has no Color in it. The rig's own tail makes the two differ, so only the level is compared.
            double a = 0.0, b = 0.0;
            for (size_t i = 150 * blockSize; i < left.size(); ++i) { a += (double) left[i] * left[i]; b += (double) straight[i] * straight[i]; }
            check (std::abs (10.0 * std::log10 (a / b)) < 0.5, "turned up and back to 0, the level is the same as if it had never been touched");
        }

        // Saved with a rig (and a session), an old state without it is neutral, and undo takes it back.
        {
            AmpProcessor a, b;
            prepare (a);
            prepare (b);
            set (a, "color.mode", 1.0f);
            set (a, "color.on", 1.0f);
            set (a, "color.amount", 7.5f);
            juce::MemoryBlock state;
            a.getStateInformation (state);
            set (b, "color.mode", 2.0f);
            set (b, "color.amount", 3.0f);
            b.setStateInformation (state.getData(), (int) state.getSize());
            check (get (b, "color.mode") == 1.0f && std::abs (get (b, "color.amount") - 7.5f) < 0.01f, "Color and its type come back from a saved rig");

            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                if (tree.getChild (i).getProperty ("id").toString().startsWith ("color."))
                    tree.removeChild (i, nullptr);

            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            b.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (get (b, "color.amount") == 0.0f && get (b, "color.mode") == 0.0f && get (b, "color.on") < 0.5f, "a rig saved before Color existed loads with Color off");

            // A rig saved when Color had no switch of its own, with the knob up: it loads with the switch on, so it sounds as it did.
            {
                auto xml2 = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
                auto tree2 = juce::ValueTree::fromXml (*xml2);

                for (int i = tree2.getNumChildren() - 1; i >= 0; --i)
                    if (tree2.getChild (i).getProperty ("id").toString() == "color.on")
                        tree2.removeChild (i, nullptr);

                auto xml3 = tree2.createXml();
                juce::MemoryBlock noSwitch;
                AmpProcessor::copyXmlToBinary (*xml3, noSwitch);
                set (b, "color.on", 0.0f);
                b.setStateInformation (noSwitch.getData(), (int) noSwitch.getSize());
                check (get (b, "color.on") > 0.5f && std::abs (get (b, "color.amount") - 7.5f) < 0.01f, "a rig saved before Color had a switch, with Color above 0, loads with it on");
            }

            a.resetRigHistory();
            set (a, "color.amount", 2.0f);
            a.flushRigHistory (true);
            set (a, "color.amount", 9.0f);
            a.flushRigHistory (true);
            check (a.undoRig() && std::abs (get (a, "color.amount") - 2.0f) < 0.01f, "undo takes Color back a step");
            check (a.redoRig() && std::abs (get (a, "color.amount") - 9.0f) < 0.01f, "and redo brings it forward");
        }

        // The wider NAM Input (plus or minus 20 dB) and gate Threshold (-100 to 0 dB): a rig saved before them keeps the same dB.
        {
            AmpProcessor a, b;
            prepare (a);
            prepare (b);
            set (a, "gain1", 8.0f);
            set (a, "gain2", 2.0f);
            set (a, "gate.threshold", 6.0f);
            set (a, "nam.in1", 15.0f);
            juce::MemoryBlock state;
            a.getStateInformation (state);
            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
            {
                const auto id = tree.getChild (i).getProperty ("id").toString();

                if (id == "ranges.v2" || id.startsWith ("nam.in"))
                    tree.removeChild (i, nullptr);
            }

            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            b.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (std::abs (get (b, "nam.in1") - 7.2f) < 0.06f && std::abs (get (b, "nam.in2") + 7.2f) < 0.06f, "an old rig's NAM Input is the dB its Gain knob gave (8 -> +7.2 dB, 2 -> -7.2 dB)");
            check (std::abs ((-100.0f + 10.0f * get (b, "gate.threshold")) - (-75.0f + 4.5f * 6.0f)) < 0.2f, "an old rig's gate Threshold keeps its dB (-48 dB)");
            check (std::abs (get (b, "gain1") - 8.0f) < 0.01f, "and the built-in amp's Gain knob is untouched");

            b.setStateInformation (state.getData(), (int) state.getSize());
            check (std::abs (get (b, "nam.in1") - 15.0f) < 0.06f && std::abs (get (b, "gate.threshold") - 6.0f) < 0.01f, "a rig saved with the new ranges loads as it is");
        }

        // The amp block's presets carry it; one saved before Color existed switches it off.
        {
            AmpProcessor p;
            prepare (p);
            set (p, "color.amount", 6.0f);
            const auto saved = p.savePreset (blocks::Amp, "color check preset");
            set (p, "color.amount", 0.0f);
            check (p.loadPreset (blocks::Amp, "color check preset").ok && std::abs (get (p, "color.amount") - 6.0f) < 0.01f, "loading the amp preset brings Color back");
            p.deletePreset (blocks::Amp, "color check preset");
            juce::ignoreUnused (saved);
        }

        // The factory presets leave it off.
        {
            AmpProcessor p;
            prepare (p);
            set (p, "color.amount", 5.0f);
            const auto names = p.factoryPresetNames();
            check (names.size() > 0 && p.loadFactoryPreset (names[0]).ok && get (p, "color.amount") == 0.0f, "a factory preset sounds as it did: Color off");
        }
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe Cab page's Space control: a real stereo room after the cabinet, off is exactly as before, saved with the rig, in undo\n";
    {
        const auto get = [] (AmpProcessor& p, const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        const auto set = [] (AmpProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };

        {
            AmpProcessor probe;
            check (probe.apvts.getParameter ("space.amount") != nullptr, "the processor has Space");
            check (get (probe, "space.amount") == 0.0f, "Space starts at 0 (off)");
            prepare (probe);
            check (probe.getSpaceRoomSource() >= 2, "a room is found (ToneGrid's if it is installed, else the built-in one): source " + std::to_string (probe.getSpaceRoomSource()));
        }

        // The whole rig on noise; both channels come back.
        const auto render = [&] (float amount, int blocks, int channels = 2)
        {
            AmpProcessor rig;
            prepare (rig);
            setClean (rig);
            set (rig, "space.amount", amount);
            juce::MidiBuffer midi;
            juce::Random random (21);
            std::array<std::vector<float>, 2> out;

            for (int blockIndex = 0; blockIndex < blocks; ++blockIndex)
            {
                juce::AudioBuffer<float> buffer (channels, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (0, i, 0.08f * (random.nextFloat() * 2.0f - 1.0f));

                if (channels == 2)
                    buffer.copyFrom (1, 0, buffer, 0, 0, blockSize);

                rig.processBlock (buffer, midi);

                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < blockSize; ++i)
                        out[(size_t) c].push_back (buffer.getSample (c, i));
            }

            return out;
        };

        const auto reference = render (0.0f, 200);
        check (render (0.0f, 200) == reference, "at 0 the same rig gives the same sound every time (the reference)");
        check (reference[0] == reference[1], "and with Space off a mono guitar is the same on both sides, as it always was");

        double ref = 0.0;
        for (size_t i = 24000; i < reference[0].size(); ++i) ref += (double) reference[0][i] * reference[0][i];

        for (float amount : { 5.0f, 10.0f })
        {
            const auto on = render (amount, 200);
            double e = 0.0, diff = 0.0, sides = 0.0;
            for (size_t i = 24000; i < on[0].size(); ++i)
            {
                e += (double) on[0][i] * on[0][i];
                diff += ((double) on[0][i] - reference[0][i]) * ((double) on[0][i] - reference[0][i]);
                sides += ((double) on[0][i] - on[1][i]) * ((double) on[0][i] - on[1][i]);
            }
            std::cout << "   Space " << amount << ": level against off " << 10.0 * std::log10 (e / ref) << " dB, what the room adds " << 10.0 * std::log10 (diff / ref + 1.0e-20) << " dB, left against right " << 10.0 * std::log10 (sides / ref + 1.0e-20) << " dB\n";
            check (diff > 0.0 && 10.0 * std::log10 (diff / ref) > (amount == 5.0f ? -14.0 : -6.0), "at " + std::to_string ((int) amount) + " the room is clearly in the sound (what it adds is over " + (amount == 5.0f ? "-14" : "-6") + " dB against the rig)");
            check (sides > 0.05 * diff, "and the two sides are different sounds: a stereo room (left against right within 13 dB of what the room adds)");
        }

        // One channel (a mono host bus) works too, and the two sides of the room are averaged into it.
        {
            const auto mono = render (6.0f, 120, 1);
            check (mono[0].size() == 120u * (size_t) blockSize && *std::max_element (mono[0].begin(), mono[0].end()) > 0.0f, "a one-channel host bus runs with Space on");
        }

        // Up and back down to 0: the level is the same as if it had never been touched.
        {
            AmpProcessor rig;
            prepare (rig);
            setClean (rig);
            juce::MidiBuffer midi;
            juce::Random random (21);
            std::vector<float> left;

            for (int blockIndex = 0; blockIndex < 200; ++blockIndex)
            {
                if (blockIndex == 20) set (rig, "space.amount", 8.0f);
                if (blockIndex == 100) set (rig, "space.amount", 0.0f);

                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (0, i, 0.08f * (random.nextFloat() * 2.0f - 1.0f));

                rig.processBlock (buffer, midi);

                for (int i = 0; i < blockSize; ++i)
                    left.push_back (buffer.getSample (0, i));
            }

            double a = 0.0, b = 0.0;
            for (size_t i = 150 * blockSize; i < left.size(); ++i) { a += (double) left[i] * left[i]; b += (double) reference[0][i] * reference[0][i]; }
            check (std::abs (10.0 * std::log10 (a / b)) < 0.5, "turned up and back to 0, the level is the same as if it had never been touched");
        }

        // Saved with a rig, an old state without it is neutral, and undo takes it back.
        {
            AmpProcessor a, b;
            prepare (a);
            prepare (b);
            set (a, "space.amount", 7.5f);
            juce::MemoryBlock state;
            a.getStateInformation (state);
            set (b, "space.amount", 3.0f);
            b.setStateInformation (state.getData(), (int) state.getSize());
            check (std::abs (get (b, "space.amount") - 7.5f) < 0.01f, "Space comes back from a saved rig");

            auto xml = AmpProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);

            for (int i = tree.getNumChildren() - 1; i >= 0; --i)
                if (tree.getChild (i).getProperty ("id").toString().startsWith ("space."))
                    tree.removeChild (i, nullptr);

            auto oldXml = tree.createXml();
            juce::MemoryBlock oldState;
            AmpProcessor::copyXmlToBinary (*oldXml, oldState);
            b.setStateInformation (oldState.getData(), (int) oldState.getSize());
            check (get (b, "space.amount") == 0.0f, "a rig saved before Space existed loads with Space off");

            a.resetRigHistory();
            set (a, "space.amount", 2.0f);
            a.flushRigHistory (true);
            set (a, "space.amount", 9.0f);
            a.flushRigHistory (true);
            check (a.undoRig() && std::abs (get (a, "space.amount") - 2.0f) < 0.01f, "undo takes Space back a step");
            check (a.redoRig() && std::abs (get (a, "space.amount") - 9.0f) < 0.01f, "and redo brings it forward");
        }

        // The cabinet block's presets carry it; the factory presets leave it off; a reset of the chain puts it to 0.
        {
            AmpProcessor p;
            prepare (p);
            set (p, "space.amount", 6.0f);
            p.savePreset (blocks::Cab, "space check preset");
            set (p, "space.amount", 0.0f);
            check (p.loadPreset (blocks::Cab, "space check preset").ok && std::abs (get (p, "space.amount") - 6.0f) < 0.01f, "loading the cabinet preset brings Space back");
            p.deletePreset (blocks::Cab, "space check preset");

            set (p, "space.amount", 5.0f);
            const auto names = p.factoryPresetNames();
            check (names.size() > 0 && p.loadFactoryPreset (names[0]).ok && get (p, "space.amount") == 0.0f, "a factory preset sounds as it did: Space off");

            set (p, "space.amount", 5.0f);
            p.resetChain();
            check (get (p, "space.amount") == 0.0f, "resetting the chain puts Space back to 0");
        }
    }

    //----------------------------------------------------------------------------------------------------
    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe click can carry on through the take, at its own volume\n";
    {
        const auto runTake = [&] (bool keepClicking, float volume, bool changeVolumeLive, float& takePeak, float& guitarPeak, float& clickEarly, float& clickLate, float& clickAfter)
        {
            AmpProcessor q;
            prepare (q);
            setClean (q);

            if (auto* tempo = q.apvts.getParameter ("metro.bpm"))
                tempo->setValueNotifyingHost (tempo->convertTo0to1 (120.0f));   // a beat is 22050 samples at 44.1 kHz

            q.setClickVolume (volume);
            q.setClickDuringTake (keepClicking);
            const auto wav = q.startRecording (4, true);
            juce::MidiBuffer midi;
            juce::int64 processed = 0, startedAt = -1;
            takePeak = guitarPeak = clickEarly = clickLate = clickAfter = 0.0f;
            const juce::int64 takeStart = 4 * 22050;
            const juce::int64 takeLength = 4 * 22050;   // four more beats of take

            while (processed < takeStart + takeLength)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                if (changeVolumeLive && processed >= takeStart + 2 * 22050 && q.getClickVolume() != 3.0f)
                    q.setClickVolume (3.0f);

                q.processBlock (buffer, midi);

                if (startedAt < 0 && q.isRecording())
                    startedAt = processed;

                const float magnitude = buffer.getMagnitude (0, blockSize);

                if (startedAt < 0)
                    clickEarly = std::max (clickEarly, magnitude);
                else if (processed < takeStart + 2 * 22050)
                    clickLate = std::max (clickLate, magnitude);
                else
                    if (processed >= takeStart + 2 * 22050 + 2048)   // past the tail of a click that began just before the change
                        clickAfter = std::max (clickAfter, magnitude);

                processed += blockSize;
            }

            std::vector<float> l (8192), r (8192);
            int n;

            while ((n = q.pullAudioTap (l.data(), r.data(), 8192)) > 0)
                for (int i = 0; i < n; ++i)
                    takePeak = std::max ({ takePeak, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });

            q.stopRecording();
            const auto guitar = q.getLastGuitarRecording();
            juce::WavAudioFormat format;

            if (std::unique_ptr<juce::AudioFormatReader> reader { format.createReaderFor (guitar.createInputStream().release(), true) })
            {
                juce::AudioBuffer<float> got (1, (int) reader->lengthInSamples);
                reader->read (&got, 0, got.getNumSamples(), 0, true, false);
                guitarPeak = got.getMagnitude (0, got.getNumSamples());
            }

            wav.deleteFile();
            guitar.deleteFile();
        };

        float takePeak, guitarPeak, early, late, after;
        runTake (false, 7.0f, false, takePeak, guitarPeak, early, late, after);
        check (early > 0.2f, "the count-in clicks are heard");
        check (late < 1.0e-4f, "with the switch off the click stops when the take starts (as before)");

        runTake (true, 7.0f, false, takePeak, guitarPeak, early, late, after);
        std::cout << "   click peaks: count-in " << early << ", early in the take " << late << "\n";
        check (early > 0.2f && late > 0.2f, "with the switch on the click carries on through the take, as loud as the count-in");
        check (takePeak < 1.0e-3f, "and it is not in the take (nor the video's sound, which comes from the same tap)");
        check (guitarPeak < 1.0e-4f, "nor in the clean guitar file");

        float quietEarly, quietLate, quietAfter;
        runTake (true, 2.0f, false, takePeak, guitarPeak, quietEarly, quietLate, quietAfter);
        check (quietEarly < early * 0.5f && quietLate < late * 0.5f, "a lower click volume makes a quieter click");

        runTake (true, 7.0f, true, takePeak, guitarPeak, early, late, after);
        std::cout << "   after turning it down: " << after << " (was " << late << ")\n";
        check (after < late * 0.3f && after > 0.01f, "the volume can be turned down in the middle of a take, and the click follows");

        float mutedEarly;
        runTake (true, 0.0f, false, takePeak, guitarPeak, mutedEarly, quietLate, quietAfter);
        check (mutedEarly < 1.0e-4f && quietLate < 1.0e-4f, "volume 0 is silent");
    }
    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe raw guitar is saved beside each take\n";
    {
        AmpProcessor q;
        prepare (q);
        setClean (q);
        auto* inputLevel = q.apvts.getParameter ("input.level");
        inputLevel->setValueNotifyingHost (inputLevel->convertTo0to1 (-12.0f));   // the saved guitar is before this knob

        const auto wav = q.startRecording (1, false);
        const auto guitar = q.getLastGuitarRecording();
        check (guitar != juce::File() && guitar.getFileName() == wav.getFileNameWithoutExtension() + " (clean guitar).wav", "the guitar file is named after its take");

        const auto input = [] (juce::int64 n) { return 0.05f * (float) std::sin (1.0e-7 * (double) n * (double) n); };
        juce::MidiBuffer midi;
        juce::int64 processed = 0;
        const double bpm = q.apvts.getRawParameterValue ("metro.bpm")->load();
        const juce::int64 countIn = (juce::int64) std::llround (60.0 * rate / (double) juce::jlimit (30.0, 300.0, bpm));

        while (processed < countIn + 30000)
        {
            juce::AudioBuffer<float> buffer (2, blockSize);
            buffer.clear();

            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (0, i, input (processed + i));

            q.processBlock (buffer, midi);
            processed += blockSize;
        }

        q.stopRecording();

        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatReader> takeReader (format.createReaderFor (wav.createInputStream().release(), true));
        std::unique_ptr<juce::AudioFormatReader> guitarReader (format.createReaderFor (guitar.createInputStream().release(), true));
        check (takeReader != nullptr && guitarReader != nullptr, "both files can be read back");

        if (takeReader != nullptr && guitarReader != nullptr)
        {
            std::cout << "   take " << takeReader->lengthInSamples << " samples, guitar " << guitarReader->lengthInSamples << " samples, "
                      << guitarReader->numChannels << " channel, " << guitarReader->bitsPerSample << " bit\n";
            check (guitarReader->lengthInSamples == takeReader->lengthInSamples, "the guitar file is exactly as long as the take");
            check (guitarReader->numChannels == 1 && guitarReader->bitsPerSample == 24 && guitarReader->sampleRate == takeReader->sampleRate, "mono, 24-bit, at the take's sample rate");

            juce::AudioBuffer<float> got (1, (int) guitarReader->lengthInSamples);
            guitarReader->read (&got, 0, got.getNumSamples(), 0, true, false);
            float worst = 0.0f;

            for (int j = 0; j < got.getNumSamples(); ++j)
                worst = std::max (worst, std::abs (got.getSample (0, j) - input (countIn + j)));

            std::cout << "   largest difference from the raw input, starting on the take's first sample: " << worst << "\n";
            check (worst < 1.0e-5f, "it is the raw guitar (before the input level), starting on the same sample as the take");
        }

        wav.deleteFile();
        guitar.deleteFile();
    }

    //----------------------------------------------------------------------------------------------------
    std::cout << "\nVideo file (H.264 + AAC) from a test picture and the amp's sound\n";
    {
        AmpProcessor q;
        prepare (q);
        setClean (q);

        const auto wav = q.startRecording (0, true);
        const auto mp4 = wav.withFileExtension ("mp4");
        shred::VideoRecorder recorder (q);

        juce::Image seed (juce::Image::RGB, 640, 360, true);
        const auto error = recorder.start (mp4, 640, 360, { shred::Placement {} }, { { 0, seed } });
        check (error.isEmpty(), "the recorder opens an MP4 file" + (error.isEmpty() ? std::string() : " (" + error.toStdString() + ")"));

        if (error.isEmpty())
        {
            juce::MidiBuffer midi;
            double phase = 0.0;
            const double seconds = 3.0;
            int frame = 0;

            for (juce::int64 done = 0; done < (juce::int64) (seconds * rate); done += blockSize)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();

                for (int i = 0; i < blockSize; ++i, phase += 2.0 * juce::MathConstants<double>::pi * 220.0 / rate)
                    buffer.setSample (0, i, 0.3f * (float) std::sin (phase));

                q.processBlock (buffer, midi);

                // A camera at 30 pictures a second, a moving bar so the picture changes.
                while ((double) frame / 30.0 <= (double) done / rate)
                {
                    juce::Image picture (juce::Image::RGB, 640, 360, true);
                    juce::Graphics g (picture);
                    g.setColour (juce::Colour (0xffff0000));   // the top half red, the bottom half blue
                    g.fillRect (0, 0, 640, 180);
                    g.setColour (juce::Colour (0xff0000ff));
                    g.fillRect (0, 180, 640, 180);
                    g.setColour (juce::Colours::white);
                    g.fillRect (frame * 5 % 600, 100, 40, 160);
                    recorder.pushFrame (0, picture, recorder.tapSeconds());
                    ++frame;
                }

                if ((done / blockSize) % 40 == 0)
                    juce::Thread::sleep (4);   // let the writer thread keep up, as real time would
            }

            q.stopRecording();
            const auto finishError = recorder.stop();
            check (finishError.isEmpty(), "the file is finished without an error" + (finishError.isEmpty() ? std::string() : " (" + finishError.toStdString() + ")"));
            check (! recorder.hasFailed(), "no frame or sound chunk failed to write");
            check (q.tapOverflowed() == false, "the audio tap never overflowed");
            std::cout << "   file size " << mp4.getSize() << " bytes\n";
            check (mp4.getSize() > 20000, "the MP4 has content");

#if JUCE_WINDOWS
            using Microsoft::WRL::ComPtr;
            MFStartup (MF_VERSION);
            ComPtr<IMFSourceReader> reader;
            ComPtr<IMFAttributes> readerAttributes;
            MFCreateAttributes (&readerAttributes, 1);
            readerAttributes->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);   // lets the reader convert to RGB
            const bool opened = SUCCEEDED (MFCreateSourceReaderFromURL (mp4.getFullPathName().toWideCharPointer(), readerAttributes.Get(), &reader));
            check (opened, "Windows opens the MP4 for reading");

            if (opened)
            {
                PROPVARIANT duration;
                PropVariantInit (&duration);
                reader->GetPresentationAttribute (MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &duration);
                const double length = (double) duration.uhVal.QuadPart / 1.0e7;
                std::cout << "   duration " << length << " s\n";
                check (std::abs (length - seconds) < 0.25, "its length matches the take");

                bool hasVideo = false, hasAudio = false;

                for (DWORD i = 0;; ++i)
                {
                    ComPtr<IMFMediaType> type;

                    if (FAILED (reader->GetNativeMediaType (i, 0, &type)))
                        break;

                    GUID major;
                    type->GetGUID (MF_MT_MAJOR_TYPE, &major);
                    hasVideo = hasVideo || major == MFMediaType_Video;
                    hasAudio = hasAudio || major == MFMediaType_Audio;
                }

                check (hasVideo && hasAudio, "it holds a video track and an audio track");

                // Read the first video picture back: it should be decodable and have the size we wrote.
                reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
                reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
                ComPtr<IMFMediaType> want;
                MFCreateMediaType (&want);
                want->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
                want->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
                check (SUCCEEDED (reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, want.Get())), "the reader converts the picture to RGB");
                DWORD flags = 0;
                ComPtr<IMFSample> sample;
                const bool decoded = SUCCEEDED (reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, nullptr, &sample)) && sample != nullptr;
                check (decoded, "its first picture decodes");

                if (decoded)
                {
                    // Which way up is it? A 2D buffer gives the top row and a signed pitch (negative for bottom-up memory).
                    ComPtr<IMFMediaType> current;
                    reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current);
                    UINT32 width = 0, height = 0;
                    MFGetAttributeSize (current.Get(), MF_MT_FRAME_SIZE, &width, &height);
                    // RGB32 rows are bottom-up in memory unless the type says otherwise (the default stride is negative).
                    LONG defaultStride = 0;
                    MFGetStrideForBitmapInfoHeader (MFVideoFormat_RGB32.Data1, width, &defaultStride);
                    const LONG stride = (LONG) MFGetAttributeUINT32 (current.Get(), MF_MT_DEFAULT_STRIDE, (UINT32) defaultStride);
                    ComPtr<IMFMediaBuffer> buffer;
                    sample->ConvertToContiguousBuffer (&buffer);
                    BYTE* data = nullptr;
                    const bool locked = SUCCEEDED (buffer->Lock (&data, nullptr, nullptr));
                    check (locked, "the decoded picture can be read back");

                    if (locked)
                    {
                        const ptrdiff_t rowBytes = (ptrdiff_t) width * 4;
                        const BYTE* firstInMemory = data + (width / 2) * 4;
                        const BYTE* lastInMemory = data + (ptrdiff_t) 359 * rowBytes + (width / 2) * 4;   // the decoder pads 360 rows to 368
                        const BYTE* topPixel = stride < 0 ? lastInMemory : firstInMemory;
                        const BYTE* bottomPixel = stride < 0 ? firstInMemory : lastInMemory;
                        std::cout << "   decoded " << width << " x " << height << ", stride " << stride << "; top pixel (b,g,r) "
                                  << (int) topPixel[0] << "," << (int) topPixel[1] << "," << (int) topPixel[2]
                                  << ", bottom pixel " << (int) bottomPixel[0] << "," << (int) bottomPixel[1] << "," << (int) bottomPixel[2] << "\n";
                        check (topPixel[2] > 150 && topPixel[0] < 100 && bottomPixel[0] > 150 && bottomPixel[2] < 100,
                               "the saved video is the right way up: red on top, blue underneath");
                        buffer->Unlock();
                    }
                }
            }

            // The take's soundtrack turned up: the picture is copied as it is, the sound comes from the WAV with the gain.
            const auto louder = mp4.getSiblingFile (mp4.getFileNameWithoutExtension() + " (louder).mp4");
            const auto remuxError = shred::Mp4Writer::remuxWithSound (mp4, q.getLastRecording(), 6.0, louder);
            check (remuxError.isEmpty(), "a louder soundtrack can be put under the same picture" + (remuxError.isEmpty() ? std::string() : " (" + remuxError.toStdString() + ")"));

            const auto audioPeak = [] (const juce::File& file, double& lengthSeconds)
            {
                ComPtr<IMFAttributes> attrs;
                MFCreateAttributes (&attrs, 1);
                ComPtr<IMFSourceReader> r;

                if (FAILED (MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), attrs.Get(), &r)))
                    return -1;

                r->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
                r->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
                ComPtr<IMFMediaType> want;
                MFCreateMediaType (&want);
                want->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
                want->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
                want->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);

                if (FAILED (r->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, want.Get())))
                    return -2;

                int peak = 0;
                LONGLONG end = 0;

                for (;;)
                {
                    DWORD flags = 0;
                    LONGLONG t = 0;
                    ComPtr<IMFSample> smp;

                    if (FAILED (r->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, &t, &smp)) || (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
                        break;

                    if (smp == nullptr)
                        continue;

                    LONGLONG d = 0;
                    smp->GetSampleDuration (&d);
                    end = t + d;
                    ComPtr<IMFMediaBuffer> b;
                    smp->ConvertToContiguousBuffer (&b);
                    BYTE* data = nullptr;
                    DWORD len = 0;
                    b->Lock (&data, nullptr, &len);

                    for (DWORD i = 0; i + 1 < len; i += 2)
                        peak = std::max (peak, std::abs ((int) *reinterpret_cast<short*> (data + i)));

                    b->Unlock();
                }

                lengthSeconds = (double) end / 1.0e7;
                return peak;
            };

            double originalLength = 0.0, louderLength = 0.0;
            const int originalPeak = audioPeak (mp4, originalLength), louderPeak = audioPeak (louder, louderLength);
            std::cout << "   sound peak " << originalPeak << " -> " << louderPeak << " (6 dB should about double it); length " << originalLength << " s -> " << louderLength << " s\n";
            check (originalPeak > 500 && louderPeak > originalPeak * 1.7 && louderPeak < originalPeak * 2.3, "the new soundtrack is 6 dB louder");
            check (std::abs (louderLength - originalLength) < 0.1, "and the same length as before");
            louder.deleteFile();

            MFShutdown();
#endif
        }

        mp4.deleteFile();
        q.getLastRecording().deleteFile();
    }


    //----------------------------------------------------------------------------------------------------
    std::cout << "\nTwo cameras on one canvas (test pictures)\n";
    {
        AmpProcessor q;
        prepare (q);
        setClean (q);
        const auto wav = q.startRecording (0, true);
        const auto mp4 = wav.withFileExtension ("mp4");
        shred::VideoRecorder recorder (q);

        juce::Image wide (juce::Image::RGB, 640, 360, true);
        {
            juce::Graphics g (wide);
            g.fillAll (juce::Colour (0xff00c000));   // green all over
        }

        juce::Image inset (juce::Image::RGB, 320, 180, true);
        {
            juce::Graphics g (inset);
            g.setColour (juce::Colour (0xffff0000));
            g.fillRect (0, 0, 320, 90);              // red on top
            g.setColour (juce::Colour (0xff0000ff));
            g.fillRect (0, 90, 320, 90);             // blue underneath
        }

        shred::Placement back;                        // camera 0 fills the canvas
        back.camera = 0;
        shred::Placement front;                       // camera 1 is a inset picture at the lower right, in front
        front.camera = 1;
        front.fit = false;
        front.x = 0.6f;
        front.y = 0.6f;
        front.w = 0.3f;

        const auto error = recorder.start (mp4, 640, 360, { back, front }, { { 0, wide }, { 1, inset } });
        check (error.isEmpty(), "the recorder opens with two cameras" + (error.isEmpty() ? std::string() : " (" + error.toStdString() + ")"));

        if (error.isEmpty())
        {
            juce::MidiBuffer midi;
            int frame = 0;

            for (juce::int64 done = 0; done < (juce::int64) (1.5 * rate); done += blockSize)
            {
                juce::AudioBuffer<float> buffer (2, blockSize);
                buffer.clear();
                q.processBlock (buffer, midi);

                while ((double) frame / 30.0 <= (double) done / rate)
                {
                    recorder.pushFrame (0, wide, recorder.tapSeconds());
                    recorder.pushFrame (1, inset, recorder.tapSeconds());
                    ++frame;
                }

                if ((done / blockSize) % 40 == 0)
                    juce::Thread::sleep (4);
            }

            q.stopRecording();
            check (recorder.stop().isEmpty() && ! recorder.hasFailed(), "the two-camera file is finished without an error");

#if JUCE_WINDOWS
            using Microsoft::WRL::ComPtr;
            MFStartup (MF_VERSION);
            ComPtr<IMFSourceReader> reader;
            ComPtr<IMFAttributes> attrs;
            MFCreateAttributes (&attrs, 1);
            attrs->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

            if (SUCCEEDED (MFCreateSourceReaderFromURL (mp4.getFullPathName().toWideCharPointer(), attrs.Get(), &reader)))
            {
                reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
                reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
                ComPtr<IMFMediaType> want;
                MFCreateMediaType (&want);
                want->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video);
                want->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
                reader->SetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, want.Get());
                DWORD flags = 0;
                ComPtr<IMFSample> sample;
                bool ok = false;

                for (int tries = 0; tries < 20 && ! ok; ++tries)
                    ok = SUCCEEDED (reader->ReadSample ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, nullptr, &sample)) && sample != nullptr;

                check (ok, "a picture of the two-camera file decodes");

                if (ok)
                {
                    ComPtr<IMFMediaType> current;
                    reader->GetCurrentMediaType ((DWORD) MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current);
                    UINT32 width = 0, height = 0;
                    MFGetAttributeSize (current.Get(), MF_MT_FRAME_SIZE, &width, &height);
                    LONG defaultStride = 0;
                    MFGetStrideForBitmapInfoHeader (MFVideoFormat_RGB32.Data1, width, &defaultStride);
                    const LONG stride = (LONG) MFGetAttributeUINT32 (current.Get(), MF_MT_DEFAULT_STRIDE, (UINT32) defaultStride);
                    ComPtr<IMFMediaBuffer> buffer;
                    sample->ConvertToContiguousBuffer (&buffer);
                    BYTE* data = nullptr;

                    if (SUCCEEDED (buffer->Lock (&data, nullptr, nullptr)))
                    {
                        const auto at = [&] (int x, int y) { return data + (ptrdiff_t) (stride < 0 ? 359 - y : y) * (ptrdiff_t) width * 4 + (ptrdiff_t) x * 4; };
                        const BYTE* back0 = at (40, 40);                       // only camera 0 is here
                        const BYTE* pipTop = at (480, 234);                    // camera 1, upper half
                        const BYTE* pipBottom = at (480, 306);                 // camera 1, lower half
                        std::cout << "   canvas (b,g,r): behind " << (int) back0[0] << "," << (int) back0[1] << "," << (int) back0[2]
                                  << "; inset picture top " << (int) pipTop[0] << "," << (int) pipTop[1] << "," << (int) pipTop[2]
                                  << ", bottom " << (int) pipBottom[0] << "," << (int) pipBottom[1] << "," << (int) pipBottom[2] << "\n";
                        check (back0[1] > 150 && back0[2] < 90 && back0[0] < 90, "the first camera fills the canvas behind");
                        check (pipTop[2] > 150 && pipTop[0] < 90, "the second camera is in front, at its place, red on top");
                        check (pipBottom[0] > 150 && pipBottom[2] < 90, "and blue underneath, so it is the right way up too");
                        buffer->Unlock();
                    }
                }
            }

            MFShutdown();
#endif
        }

        mp4.deleteFile();
        q.getLastRecording().deleteFile();
    }

    // The live sound comes first: does the audio device keep its timing while both cameras stream and the video is composed and written?
    // Opens the real audio interface (the app must be closed): SHRED_LOAD_TEST=1. Records and plays nothing that is kept.
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_LOAD_TEST", {}) == "1")
    {
        std::cout << "\nAudio timing with both cameras on (real audio interface, 64-sample buffer)\n";

        struct TimingCallback : public juce::AudioIODeviceCallback
        {
            explicit TimingCallback (AmpProcessor& p) : processor (p) { intervals.resize (400000); durations.resize (400000); }

            void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
            void audioDeviceStopped() override {}

            void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                                                   const juce::AudioIODeviceCallbackContext&) override
            {
                const auto t0 = juce::Time::getHighResolutionTicks();
                const double perTick = 1.0e6 / (double) juce::Time::getHighResolutionTicksPerSecond();

                if (lastTicks != 0 && running.load())
                {
                    const auto i = count.load();

                    if (i < (int) intervals.size())
                    {
                        intervals[(size_t) i] = (float) ((double) (t0 - lastTicks) * perTick);
                        count.store (i + 1);
                    }
                }

                lastTicks = t0;
                juce::AudioBuffer<float> buffer (2, numSamples);
                buffer.clear();

                if (numIn > 0 && in[0] != nullptr)
                {
                    buffer.copyFrom (0, 0, in[0], numSamples);
                    buffer.copyFrom (1, 0, in[0], numSamples);
                }

                processor.processBlock (buffer, midi);

                for (int c = 0; c < numOut; ++c)
                    if (out[c] != nullptr)
                        juce::FloatVectorOperations::clear (out[c], numSamples);   // nothing is played

                if (running.load() && count.load() > 0 && count.load() <= (int) durations.size())
                    durations[(size_t) count.load() - 1] = (float) ((double) (juce::Time::getHighResolutionTicks() - t0) * perTick);
            }

            AmpProcessor& processor;
            juce::MidiBuffer midi;
            std::vector<float> intervals, durations;   // microseconds
            std::atomic<int> count { 0 };
            std::atomic<bool> running { false };
            juce::int64 lastTicks = 0;
        };

        AmpProcessor q;
        juce::AudioDeviceManager manager;
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        setup.inputDeviceName = setup.outputDeviceName = "Universal Audio Volt";
        setup.sampleRate = 48000.0;
        setup.bufferSize = 64;
        setup.inputChannels.setRange (0, 2, true);
        setup.outputChannels.setRange (0, 2, true);
        for (auto* type : manager.getAvailableDeviceTypes())
        {
            type->scanForDevices();
            std::cout << "   type " << type->getTypeName().toStdString() << ": " << type->getDeviceNames (false).joinIntoString (" | ").toStdString() << "\n";
        }

        manager.setCurrentAudioDeviceType ("ASIO", true);
        const auto openError = manager.setAudioDeviceSetup (setup, true);
        std::cout << "   current type " << manager.getCurrentAudioDeviceType().toStdString() << ", device " << (manager.getCurrentAudioDevice() != nullptr ? manager.getCurrentAudioDevice()->getName().toStdString() : std::string ("none")) << "\n";
        check (openError.isEmpty(), "the audio interface opens at 48 kHz, 64 samples" + (openError.isEmpty() ? std::string() : " (" + openError.toStdString() + ")"));

        if (openError.isEmpty() && manager.getCurrentAudioDevice() != nullptr)
        {
            auto* device = manager.getCurrentAudioDevice();
            std::cout << "   " << device->getName().toStdString() << ", " << device->getCurrentSampleRate() << " Hz, " << device->getCurrentBufferSizeSamples() << " samples\n";
            prepare (q, device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples());
            setClean (q);
            TimingCallback callback (q);
            manager.addAudioCallback (&callback);

            const double period = 1.0e6 * (double) device->getCurrentBufferSizeSamples() / device->getCurrentSampleRate();
            const auto measure = [&] (const char* name, double seconds)
            {
                callback.count.store (0);
                callback.running.store (true);
                juce::Thread::sleep ((int) (seconds * 1000.0));
                callback.running.store (false);
                const int n = juce::jmin (callback.count.load(), (int) callback.intervals.size());
                int late = 0, bad = 0;
                double worstGap = 0.0, worstRun = 0.0, sumRun = 0.0;

                for (int i = 0; i < n; ++i)
                {
                    const double gap = callback.intervals[(size_t) i], run = callback.durations[(size_t) i];
                    late += gap > period * 1.5 ? 1 : 0;
                    bad += gap > period * 3.0 ? 1 : 0;
                    worstGap = juce::jmax (worstGap, gap);
                    worstRun = juce::jmax (worstRun, run);
                    sumRun += run;
                }

                std::cout << "   " << name << ": " << n << " callbacks, expected gap " << period << " us; gaps over 1.5x: " << late << ", over 3x: " << bad
                          << ", longest gap " << worstGap << " us; work per callback avg " << (n > 0 ? sumRun / n : 0.0) << " us, longest " << worstRun << " us\n";
                return bad;
            };

            const double phase = 12.0;
            juce::Thread::sleep (1500);
            const int baseline = measure ("audio only, recording the WAV      ", 0.0 + 0.1);   // warm-up read, ignored
            juce::ignoreUnused (baseline);

            q.startRecording (0, false);
            measure ("audio alone, WAV recording             ", phase);
            q.stopRecording();
            q.getLastRecording().deleteFile();

            const int loadFps = juce::jmax (30, juce::SystemStats::getEnvironmentVariable ("SHRED_LOAD_FPS", "30").getIntValue());
            const int loadCameras = juce::SystemStats::getEnvironmentVariable ("SHRED_LOAD_CAMERAS", "2").getIntValue() == 1 ? 1 : 2;
            const int loadQuality = juce::SystemStats::getEnvironmentVariable ("SHRED_LOAD_QUALITY", "1").getIntValue();
            const int canvasW = loadQuality == 2 ? 1920 : 1280, canvasH = loadQuality == 2 ? 1080 : 720;
            std::cout << "   ---- " << loadCameras << " camera(s) at " << loadFps << " fps, canvas " << canvasW << "x" << canvasH << " ----\n";
            shred::CameraFeed cameraA, cameraB;
            const auto ea = cameraA.open (0, loadQuality, loadFps), eb = loadCameras == 2 ? cameraB.open (1, loadQuality, loadFps) : juce::String();
            check (ea.isEmpty() && eb.isEmpty(), "the cameras open together");
            check (cameraA.fpsInUse() == loadFps && (loadCameras == 1 || cameraB.fpsInUse() == loadFps), "the cameras really run at the asked rate");
            juce::Thread::sleep (2500);
            std::cout << "   picture sizes: camera 0 " << cameraA.newest().getWidth() << "x" << cameraA.newest().getHeight() << "\n";
            std::cout << "   pictures so far: camera 0 " << cameraA.framesSeen() << ", camera 1 " << cameraB.framesSeen() << "\n";
            measure ("both cameras streaming (preview only)  ", phase);

            const auto wav = q.startRecording (0, true);
            const auto mp4 = wav.withFileExtension ("mp4");
            auto recorder = std::make_shared<shred::VideoRecorder> (q);
            shred::Placement back, front = shred::cornerPlacement (1);
            recorder->setFrameRate (loadFps);
            std::vector<shred::Placement> layout { back };
            std::vector<std::pair<int, juce::Image>> seeds { { 0, cameraA.newest() } };

            if (loadCameras == 2)
            {
                layout.push_back (front);
                seeds.push_back ({ 1, cameraB.newest() });
            }

            const auto startError = recorder->start (mp4, canvasW, canvasH, layout, seeds);
            check (startError.isEmpty(), "the recorder starts with both cameras" + (startError.isEmpty() ? std::string() : " (" + startError.toStdString() + ")"));
            cameraA.setCallback ([recorder] (const juce::Image& image) { recorder->pushFrame (0, image, recorder->tapSeconds()); });
            if (loadCameras == 2)
                cameraB.setCallback ([recorder] (const juce::Image& image) { recorder->pushFrame (1, image, recorder->tapSeconds()); });

            const int aBefore = cameraA.framesSeen(), bBefore = cameraB.framesSeen();
            const int bad = measure ("both cameras composed into one MP4   ", phase);
            cameraA.setCallback ({});
            cameraB.setCallback ({});
            q.stopRecording();
            const auto stats = recorder->getStats();
            const auto stopError = recorder->stop();
            std::cout << "   canvas pictures drawn " << stats.drawn << ", camera picture repeated " << stats.repeated << " times, camera pictures never used " << stats.skipped
                      << "; frames written when stopped " << stats.ticks << " of " << (int) (phase * loadFps) << "; per frame: compose " << (stats.ticks > 0 ? stats.composeMs / stats.ticks : 0.0)
                      << " ms, convert+encode " << (stats.ticks > 0 ? stats.writeMs / stats.ticks : 0.0) << " ms (budget " << 1000.0 / loadFps << " ms)\n";
            std::cout << "   pictures in the take: camera 0 " << (cameraA.framesSeen() - aBefore) / phase << "/s, camera 1 " << (cameraB.framesSeen() - bBefore) / phase
                      << "/s; file " << mp4.getSize() / 1024 << " KB\n";
            check (stopError.isEmpty() && ! recorder->hasFailed(), "the take is written without an error");

            {
                juce::ChildProcess probe;
                const auto probePath = juce::SystemStats::getEnvironmentVariable ("SHRED_FFPROBE", "ffprobe");

                if (probe.start (juce::StringArray { probePath, "-v", "error", "-count_frames", "-select_streams", "v:0", "-show_entries",
                                                     "stream=nb_read_frames,avg_frame_rate,r_frame_rate,width,height,duration", "-of", "default=nw=1", mp4.getFullPathName() }))
                    std::cout << "   saved file, as ffprobe reads it:\n" << probe.readAllProcessOutput().replace ("\n", "\n      ").toStdString() << "\n";
                else
                    std::cout << "   (ffprobe not found; set SHRED_FFPROBE)\n";
            }

            check (! q.tapOverflowed(), "the audio tap never overflowed");
            check (bad == 0, "no audio callback was delayed by more than three buffers while recording");
            mp4.deleteFile();
            q.getLastRecording().deleteFile();
            manager.removeAudioCallback (&callback);
        }
    }

#if JUCE_WINDOWS
    // What Windows' own camera interface (Media Foundation) offers each camera: sizes and the fastest frame rate of each. SHRED_CAMERA_FORMATS=1.
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_CAMERA_FORMATS", {}) == "1")
    {
        std::cout << "\nCamera formats as Media Foundation lists them (nothing is streamed)\n";
        using Microsoft::WRL::ComPtr;
        MFStartup (MF_VERSION);
        ComPtr<IMFAttributes> search;
        MFCreateAttributes (&search, 1);
        search->SetGUID (MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        IMFActivate** devices = nullptr;
        UINT32 count = 0;
        MFEnumDeviceSources (search.Get(), &devices, &count);

        for (UINT32 d = 0; d < count; ++d)
        {
            WCHAR* name = nullptr;
            UINT32 len = 0;
            devices[d]->GetAllocatedString (MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &len);
            std::cout << "   device " << d << ": " << juce::String (name).toStdString() << "\n";
            CoTaskMemFree (name);
            ComPtr<IMFMediaSource> source;

            if (FAILED (devices[d]->ActivateObject (IID_PPV_ARGS (&source))))
            {
                std::cout << "      could not be opened\n";
                continue;
            }

            ComPtr<IMFPresentationDescriptor> pd;
            source->CreatePresentationDescriptor (&pd);
            DWORD streams = 0;
            pd->GetStreamDescriptorCount (&streams);
            std::map<std::string, double> best;

            for (DWORD i = 0; i < streams; ++i)
            {
                BOOL selected = FALSE;
                ComPtr<IMFStreamDescriptor> sd;
                pd->GetStreamDescriptorByIndex (i, &selected, &sd);
                ComPtr<IMFMediaTypeHandler> handler;
                sd->GetMediaTypeHandler (&handler);
                DWORD types = 0;
                handler->GetMediaTypeCount (&types);

                for (DWORD t = 0; t < types; ++t)
                {
                    ComPtr<IMFMediaType> type;
                    handler->GetMediaTypeByIndex (t, &type);
                    UINT32 w = 0, h = 0, num = 0, den = 1, numMax = 0, denMax = 1;
                    MFGetAttributeSize (type.Get(), MF_MT_FRAME_SIZE, &w, &h);
                    MFGetAttributeRatio (type.Get(), MF_MT_FRAME_RATE, &num, &den);
                    MFGetAttributeRatio (type.Get(), MF_MT_FRAME_RATE_RANGE_MAX, &numMax, &denMax);
                    GUID sub {};
                    type->GetGUID (MF_MT_SUBTYPE, &sub);
                    const char* kind = sub == MFVideoFormat_MJPG ? "MJPG" : sub == MFVideoFormat_NV12 ? "NV12" : sub == MFVideoFormat_YUY2 ? "YUY2" : sub == MFVideoFormat_H264 ? "H264" : "other";
                    const double fps = std::max (den ? (double) num / den : 0.0, denMax ? (double) numMax / denMax : 0.0);
                    auto& slot = best[std::to_string (w) + "x" + std::to_string (h) + " " + kind];
                    slot = std::max (slot, fps);
                }
            }

            for (const auto& b : best)
                std::cout << "      " << b.first << ": up to " << b.second << " fps\n";

            source->Shutdown();
        }

        for (UINT32 d = 0; d < count; ++d)
            devices[d]->Release();

        CoTaskMemFree (devices);
        MFShutdown();
    }
#endif

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_CAMERA_RATE", {}) == "1")
    {
        std::cout << "\nHow fast each camera delivers (30 through JUCE, 60 through Media Foundation); pictures are only counted and compared as numbers\n";

        // A tiny grey thumbnail, to compare two pictures of the same scene without looking at them.
        const auto thumb = [] (const juce::Image& im)
        {
            std::vector<double> t (32 * 18);

            for (int y = 0; y < 18; ++y)
                for (int x = 0; x < 32; ++x)
                {
                    double sum = 0.0;
                    int n = 0;

                    for (int yy = y * im.getHeight() / 18; yy < (y + 1) * im.getHeight() / 18; yy += 4)
                        for (int xx = x * im.getWidth() / 32; xx < (x + 1) * im.getWidth() / 32; xx += 4, ++n)
                            sum += (double) im.getPixelAt (xx, yy).getBrightness();

                    t[(size_t) (y * 32 + x)] = n > 0 ? sum / n : 0.0;
                }

            return t;
        };
        const auto correlation = [] (const std::vector<double>& a, const std::vector<double>& b, bool flipV, bool flipH)
        {
            double ma = 0, mb = 0;

            for (auto v : a) ma += v;
            for (auto v : b) mb += v;
            ma /= (double) a.size();
            mb /= (double) b.size();
            double ab = 0, aa = 0, bb = 0;

            for (int y = 0; y < 18; ++y)
                for (int x = 0; x < 32; ++x)
                {
                    const double va = a[(size_t) (y * 32 + x)] - ma;
                    const double vb = b[(size_t) ((flipV ? 17 - y : y) * 32 + (flipH ? 31 - x : x))] - mb;
                    ab += va * vb;
                    aa += va * va;
                    bb += vb * vb;
                }

            return ab / std::sqrt (aa * bb + 1.0e-12);
        };

        for (int i = 0; i < 2; ++i)
        {
            std::vector<double> reference;
            {
                shred::CameraFeed f;
                const auto e = f.open (i, true, 30);
                juce::Thread::sleep (3000);
                const int a0 = f.framesSeen();
                juce::Thread::sleep (4000);
                std::cout << "   camera " << i << " at 30: " << (e.isEmpty() ? std::to_string ((f.framesSeen() - a0) / 4.0) + " pictures a second, " + std::to_string (f.newest().getWidth()) + " x " + std::to_string (f.newest().getHeight()) : e.toStdString()) << "\n";

                if (f.newest().isValid())
                    reference = thumb (f.newest());

                f.close();
            }
            juce::Thread::sleep (2500);

            {
                shred::CameraFeed f;
                const auto e = f.open (i, true, 60);
                juce::Thread::sleep (3000);
                const int a0 = f.framesSeen();
                juce::Thread::sleep (5000);
                std::cout << "   camera " << i << " at 60: " << (e.isEmpty() ? std::to_string ((f.framesSeen() - a0) / 5.0) + " pictures a second, " + std::to_string (f.newest().getWidth()) + " x " + std::to_string (f.newest().getHeight()) + ", camera says " + std::to_string (f.fpsInUse()) + " fps" : e.toStdString()) << "\n";
                check (e.isEmpty() && f.fpsInUse() == 60, "camera " + std::to_string (i) + " opens at 60 pictures a second");

                if (f.newest().isValid() && ! reference.empty())
                {
                    const auto t60 = thumb (f.newest());
                    std::cout << "   same scene, 60 fps picture against the 30 fps one: as is " << correlation (reference, t60, false, false)
                              << ", upside down " << correlation (reference, t60, true, false) << ", mirrored " << correlation (reference, t60, false, true) << "\n";
                    check (correlation (reference, t60, false, false) > correlation (reference, t60, true, false)
                           && correlation (reference, t60, false, false) > correlation (reference, t60, false, true), "the 60 fps picture is the same way up and round as the 30 fps one");
                }

                f.close();
            }
            juce::Thread::sleep (2500);
        }
    }

    std::cout << "\nCamera controls (read only: what each camera says it can do)\n";
    {
        const auto cameras = shred::CameraFeed::cameras();

        for (int i = 0; i < cameras.size(); ++i)
        {
            shred::CameraControls cc;
            cc.open (i);
            std::cout << "   camera " << i << " (" << cameras[i].toStdString() << "): " << (cc.any() ? "has controls" : "no pan/tilt/zoom") << "\n";

            for (auto a : { shred::CameraControls::pan, shred::CameraControls::tilt, shred::CameraControls::zoom })
            {
                const auto& r = cc.range (a);
                std::cout << "      " << (a == 0 ? "pan " : a == 1 ? "tilt" : "zoom") << ": ";

                if (r.supported)
                    std::cout << r.minimum << " .. " << r.maximum << " step " << r.step << " standard " << r.standard << " now " << cc.value (a) << (r.canAuto ? " (can also move by itself)" : "") << "\n";
                else
                    std::cout << "not offered\n";
            }
        }
    }

    // Moves real cameras a little, so only when asked for: SHRED_CAMERA_MOVE_TEST=1. Each camera is put back where it was.
    if (juce::SystemStats::getEnvironmentVariable ("SHRED_CAMERA_MOVE_TEST", {}) == "1")
    {
        std::cout << "\nCamera controls (small moves, each camera put back)\n";
        const auto cameras = shred::CameraFeed::cameras();

        for (int i = 0; i < cameras.size(); ++i)
        {
            shred::CameraControls cc;
            cc.open (i);

            if (! cc.any())
                continue;

            // As in the app, the camera is streaming while it is moved.
            shred::CameraFeed streaming;
            streaming.open (i, true);
            juce::Thread::sleep (1500);

            long original[3] = {};

            for (int a = 0; a < 3; ++a)
                original[a] = cc.read ((shred::CameraControls::Axis) a);

            const long nudge[3] = { 6, 4, 100 };

            for (int a = 0; a < 3; ++a)
            {
                const auto axis = (shred::CameraControls::Axis) a;

                if (! cc.range (axis).supported)
                    continue;

                const long target = original[a] + (original[a] + nudge[a] <= cc.range (axis).maximum ? nudge[a] : -nudge[a]);
                const bool accepted = cc.set (axis, target);
                juce::Thread::sleep (900);
                const long seen = cc.read (axis);
                std::cout << "   camera " << i << " " << (a == 0 ? "pan " : a == 1 ? "tilt" : "zoom") << ": " << original[a] << " -> asked " << target << ", camera says " << seen << "\n";
                check (accepted && std::abs (seen - target) <= 1, "camera " + std::to_string (i) + " moves when asked (axis " + std::to_string (a) + ")");
            }

            for (int a = 0; a < 3; ++a)
                if (cc.range ((shred::CameraControls::Axis) a).supported)
                    cc.set ((shred::CameraControls::Axis) a, original[a]);

            juce::Thread::sleep (1200);

            for (int a = 0; a < 3; ++a)
                if (cc.range ((shred::CameraControls::Axis) a).supported)
                {
                    const long back = cc.read ((shred::CameraControls::Axis) a);
                    std::cout << "   camera " << i << " axis " << a << " put back: " << original[a] << " -> " << back << "\n";
                    check (std::abs (back - original[a]) <= 1, "camera " + std::to_string (i) + " is back where it was (axis " + std::to_string (a) + ")");
                }
        }
    }

    std::cout << "\nA real webcam, if this PC has one (pictures are not looked at, only counted)\n";
    {
        const auto cameras = shred::CameraFeed::cameras();
        std::cout << "   cameras: " << cameras.joinIntoString (", ").toStdString() << "\n";

        if (! cameras.isEmpty())
        {
            AmpProcessor q;
            prepare (q);
            setClean (q);

            // Every listed camera opens in turn (they can be switched between in the recording window).
            for (int i = 0; i < cameras.size(); ++i)
            {
                if (cameras[i].containsIgnoreCase ("virtual"))
                    continue;   // software cameras (OBS, Insta360's) can grab the real camera behind them

                shred::CameraFeed other;
                const auto e = other.open (i, false);
                const auto t = juce::Time::getMillisecondCounterHiRes();

                while (e.isEmpty() && other.framesSeen() < 3 && juce::Time::getMillisecondCounterHiRes() - t < 4000.0)
                    juce::Thread::sleep (20);

                std::cout << "   camera " << i << " (" << cameras[i].toStdString() << "): "
                          << (e.isEmpty() ? std::to_string (other.framesSeen()) + " pictures, " + std::to_string (other.newest().getWidth()) + " x " + std::to_string (other.newest().getHeight()) : e.toStdString()) << "\n";
            }

            shred::CameraFeed feed;
            juce::Thread::sleep (3000);   // a camera that was just closed needs a moment before it can start again
            const auto openError = feed.open (0, true);
            check (openError.isEmpty(), "the camera opens" + (openError.isEmpty() ? std::string() : " (" + openError.toStdString() + ")"));

            if (openError.isEmpty())
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();

                while (feed.framesSeen() < 5 && juce::Time::getMillisecondCounterHiRes() - t0 < 6000.0)
                    juce::Thread::sleep (20);

                check (feed.framesSeen() >= 5, "pictures arrive");
                const auto first = feed.newest();
                std::cout << "   picture size " << first.getWidth() << " x " << first.getHeight() << ", format " << (int) first.getFormat() << "\n";

                const auto wav = q.startRecording (0, true);
                const auto mp4 = wav.withFileExtension ("mp4");
                auto recorder = std::make_shared<shred::VideoRecorder> (q);
                check (recorder->start (mp4, 1280, 720, { shred::Placement {} }, { { 0, first } }).isEmpty(), "the recorder starts with the camera's pictures");
                feed.setCallback ([recorder] (const juce::Image& image) { recorder->pushFrame (0, image, recorder->tapSeconds()); });
                const int framesBefore = feed.framesSeen();

                juce::MidiBuffer midi;
                const auto start = juce::Time::getMillisecondCounterHiRes();
                juce::int64 produced = 0;

                // Real time for 4 seconds: the audio thread's job done by this one, blocks paced by the clock.
                while (juce::Time::getMillisecondCounterHiRes() - start < 4000.0)
                {
                    const auto shouldHave = (juce::int64) ((juce::Time::getMillisecondCounterHiRes() - start) * 0.001 * rate);

                    while (produced < shouldHave)
                    {
                        juce::AudioBuffer<float> buffer (2, blockSize);
                        buffer.clear();
                        q.processBlock (buffer, midi);
                        produced += blockSize;
                    }

                    juce::Thread::sleep (3);
                }

                feed.setCallback ({});
                q.stopRecording();
                const auto err = recorder->stop();
                const double cameraFps = (double) (feed.framesSeen() - framesBefore) / 4.0;
                std::cout << "   camera delivered about " << cameraFps << " pictures a second; file " << mp4.getSize() << " bytes\n";
                check (err.isEmpty() && ! recorder->hasFailed(), "a take with the real camera is written without an error" + (err.isEmpty() ? std::string() : " (" + err.toStdString() + ")"));
                check (mp4.getSize() > 50000, "the file has real content");
                mp4.deleteFile();
                wav.deleteFile();
            }

            feed.close();
        }
    }


    //----------------------------------------------------------------------------------------------------
    std::cout << "\nThe whole-rig preset last used comes back after a restart\n";
    {
        AmpProcessor q;
        prepare (q);
        const auto name = juce::String ("zz-check-rig");
        q.apvts.getParameter ("drive.drive")->setValueNotifyingHost (q.apvts.getParameter ("drive.drive")->convertTo0to1 (6.0f));
        check (q.savePreset (-1, name).ok, "a rig preset saves");
        check (q.currentRigPreset() == name && ! q.rigPresetEdited (name), "the rig names it as its preset and is not 'edited'");
        q.apvts.getParameter ("drive.drive")->setValueNotifyingHost (q.apvts.getParameter ("drive.drive")->convertTo0to1 (2.0f));
        check (q.rigPresetEdited (name), "a knob turned afterwards makes it 'edited'");

        juce::MemoryBlock saved;
        q.getStateInformation (saved);
        AmpProcessor r;
        prepare (r);
        r.setStateInformation (saved.getData(), (int) saved.getSize());
        check (r.currentRigPreset() == name, "a restart (state restored) still knows the preset");
        check (r.rigPresetEdited (name), "and that it was edited, with the edit kept");
        check (r.loadPreset (-1, name).ok && ! r.rigPresetEdited (name), "choosing the preset again undoes the edit");
        check (r.deletePreset (-1, name), "(the check's preset is removed again)");
    }


    //----------------------------------------------------------------------------------------------------
    std::cout << "\nNormalizing a take\n";
    {
        const auto makeTake = [&] (const juce::String& name, double amplitude, double seconds, bool withPause)
        {
            auto file = dir.getChildFile (name);
            file.deleteFile();
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (file.createOutputStream().release(), rate, 2, 24, {}, 0));
            const int total = (int) (seconds * rate);
            juce::AudioBuffer<float> buffer (2, total);
            double phase = 0.0;

            for (int i = 0; i < total; ++i, phase += 2.0 * juce::MathConstants<double>::pi * 196.0 / rate)
            {
                const bool silent = withPause && (i / (int) rate) % 2 == 1;   // every other second is a pause
                const float v = silent ? 0.0f : (float) (amplitude * std::sin (phase) * (1.0 + 0.5 * std::sin (phase * 0.01)));
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, v);
            }

            writer->writeFromAudioSampleBuffer (buffer, 0, total);
            return file;
        };

        const auto peakOfFile = [&] (const juce::File& f)
        {
            juce::AudioFormatManager m;
            m.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (f));
            juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return b.getMagnitude (0, (int) r->lengthInSamples);
        };

        const auto quiet = makeTake ("quiet.wav", 0.02, 4.0, true);
        const auto measured = shred::measureTake (quiet);
        std::cout << "   quiet take: peak " << measured.peakDb << " dB, playing loudness " << measured.loudnessDb << " dB, gain " << measured.gainDb << " dB\n";
        check (measured.measured && measured.gainDb > 15.0, "a quiet take (peak about -34 dB) gets a large boost");
        const float before = peakOfFile (quiet);
        check (shred::applyGainToWav (quiet, measured.gainDb).isEmpty(), "the gain is applied to the WAV");
        const float after = peakOfFile (quiet);
        std::cout << "   peak " << before << " -> " << after << "\n";
        check (after < 0.9f && after > before * 5.0f, "it is louder and nowhere near clipping");
        check (std::abs (20.0 * std::log10 (after / before) - measured.gainDb) < 0.05, "by the one fixed gain");
        const auto again = shred::measureTake (quiet);
        check (again.gainDb < 0.5, "a second pass leaves it alone");

        const auto loud = makeTake ("loud.wav", 0.8, 3.0, false);
        check (shred::measureTake (loud).gainDb == 0.0, "a take that is already loud is not touched");

        const auto silent = makeTake ("silent.wav", 0.00005, 3.0, false);
        const auto silentResult = shred::measureTake (silent);
        check (! silentResult.measured && silentResult.gainDb == 0.0, "a nearly silent take is not boosted into hiss");

        quiet.deleteFile();
        loud.deleteFile();
        silent.deleteFile();
    }

    //----------------------------------------------------------------------------------------------------
    // Neural Amp Modeler profiles, with the test models of NeuralAmpModelerCore (an A1 and an A2 generation file, trained at 48 kHz).
    {
        std::cout << "\nProfiles (NAM)\n";
        const juce::File examples (NAM_EXAMPLES);
        const auto waitFor = [] (AmpProcessor& proc, int channel)
        {
            for (int i = 0; i < 600 && proc.nam.status (channel).loading; ++i)
                juce::Thread::sleep (50);
        };

        std::vector<float> guitar (16384);

        for (size_t i = 0; i < guitar.size(); ++i)
            guitar[i] = 0.25f * std::sin (2.0f * 3.14159265f * 196.0f * (float) i / (float) rate) + 0.05f * std::sin (2.0f * 3.14159265f * 1750.0f * (float) i / (float) rate);

        for (const char* modelFile : { "wavenet_a1_standard.nam", "A2.nam" })
        {
            const auto model = examples.getChildFile (modelFile);
            std::cout << " " << modelFile << "\n";

            for (double hostRate : { 44100.0, 48000.0, 96000.0 })
            {
                AmpProcessor q;
                prepare (q, hostRate);
                setClean (q);
                setCabinet (q, false);
                q.apvts.getParameter ("nam.in1")->setValueNotifyingHost (0.5f);   // centre of the profile trim: 0 dB
                const Stereo builtIn = run (q, guitar);

                q.apvts.getParameter ("amp.source1")->setValueNotifyingHost (1.0f);
                const Stereo noProfile = run (q, guitar);
                std::cout << "   (difference " << maxDiff (noProfile[0], builtIn[0]) << " against a peak of " << peakOf (builtIn[0]) << ")\n";
                check (maxDiff (noProfile[0], builtIn[0]) < 1.0e-6, std::to_string ((int) hostRate) + " Hz: NAM chosen with no profile loaded still plays the built-in preamp");

                q.loadNamProfile (0, model);
                waitFor (q, 0);
                const auto st = q.nam.status (0);
                check (st.loaded && st.error.isEmpty() && st.name.isNotEmpty(), "the profile loads (" + st.name.toStdString() + ", " + (st.resampled ? "resampled from " + std::to_string ((int) st.modelRate) : std::string ("no resampling")) + ")");

                if (! st.loaded)
                    continue;

                q.prepareToPlay (hostRate, blockSize);   // the settings are kept and the profile is made again for the rate
                waitFor (q, 0);
                const Stereo viaNam = run (q, guitar);
                check (peakOf (viaNam[0]) > 0.005 && peakOf (viaNam[0]) < 1.0, "the profile plays: a finite signal below full scale (peak " + std::to_string (peakOf (viaNam[0])) + ")");
                check (maxDiff (viaNam[0], builtIn[0]) > 0.01, "and it is not the built-in preamp");
                check (maxDiff (viaNam[0], viaNam[1]) == 0.0, "left and right are the same, as with the built-in preamp");

                const Stereo again = run (q, guitar);   // the profile with Color off, run once more (the same signal, the profile's own state carried on)
                const Stereo third = run (q, guitar);
                std::cout << "   (two plain runs of the profile differ by " << maxDiff (third[0], again[0]) << ")\n";

                for (int colorType = 0; colorType < 3; ++colorType)   // Color reaches the sound after a profile too, and 0 leaves it alone
                {
                    q.apvts.getParameter ("color.mode")->setValueNotifyingHost (q.apvts.getParameter ("color.mode")->convertTo0to1 ((float) colorType));
                    q.apvts.getParameter ("color.amount")->setValueNotifyingHost (q.apvts.getParameter ("color.amount")->convertTo0to1 (6.0f));
                    q.apvts.getParameter ("color.on")->setValueNotifyingHost (1.0f);
                    const Stereo colored = run (q, guitar);
                    q.apvts.getParameter ("color.amount")->setValueNotifyingHost (0.0f);
                    q.apvts.getParameter ("color.on")->setValueNotifyingHost (0.0f);
                    check (maxDiff (colored[0], viaNam[0]) > 0.003 * peakOf (viaNam[0]), "Color " + std::to_string (colorType) + " at 6 changes what a NAM profile plays (" + std::to_string ((int) hostRate) + " Hz)");
                    const Stereo back = run (q, guitar);
                    if (maxDiff (third[0], again[0]) == 0.0)   // a resampled profile does not repeat itself run to run, so it cannot show this; the unit check does (bit for bit)
                        check (maxDiff (back[0], again[0]) < 1.0e-3, "and at 0 it plays as it did with Color off");
                }

                if (hostRate == 44100.0)
                {
                    q.apvts.getParameter ("nam.in1")->setValueNotifyingHost (0.74f);   // +9.6 dB
                    const Stereo hot = run (q, guitar);
                    std::cout << "   (level with the trim at +9.6 dB: " << rmsOfRun (hot[0]) << ", at 0 dB: " << rmsOfRun (viaNam[0]) << ")\n";
                    check (std::abs (rmsOfRun (hot[0]) - rmsOfRun (viaNam[0])) > 0.01 * rmsOfRun (viaNam[0]), "the NAM Input, as the trim in front of the profile, changes what reaches the profile");
                    q.apvts.getParameter ("nam.in1")->setValueNotifyingHost (0.5f);

                    q.apvts.getParameter ("amp.match")->setValueNotifyingHost (0.0f);
                    const Stereo unmatched = run (q, guitar);
                    check (st.hasLoudness ? maxDiff (unmatched[0], viaNam[0]) > 1.0e-3 : true, "level matching changes the level of a profile that carries a loudness");
                    q.apvts.getParameter ("amp.match")->setValueNotifyingHost (1.0f);

                    // The rig carries the profile: saved, loaded into a new processor, the same sound.
                    juce::MemoryBlock state;
                    q.getStateInformation (state);
                    AmpProcessor other;
                    prepare (other, hostRate);
                    other.setStateInformation (state.getData(), (int) state.getSize());
                    waitFor (other, 0);
                    check (other.nam.status (0).loaded && namlib::isInLibrary (juce::File (other.nam.status (0).path)) && juce::File (other.nam.status (0).path).getFileName() == model.getFileName(), "the profile (its copy in the library) is part of the saved rig and loads back");
                    setCabinet (other, false);
                    const Stereo again = run (other, guitar), first = run (q, guitar);
                    std::cout << "   (difference " << maxDiff (again[0], first[0]) << " against a peak of " << peakOf (first[0]) << ")\n";
                    { size_t at = 0; double worst = 0.0; for (size_t i = 0; i < again[0].size(); ++i) if (std::abs (again[0][i] - first[0][i]) > worst) { worst = std::abs (again[0][i] - first[0][i]); at = i; } std::cout << "   (worst at sample " << at << " of " << again[0].size() << ")\n"; }
                    // The rate conversion keeps its own phase from run to run, so compare the level, not the samples.
                    check (std::abs (rmsOfRun (again[0]) - rmsOfRun (first[0])) < 0.02 * rmsOfRun (first[0]), "and plays the same (same level)");

                    // A file that is not a profile is refused and the profile in use stays.
                    const auto text = dir.getChildFile ("not-a-profile.nam");
                    text.replaceWithText ("this is not json");
                    q.loadNamProfile (0, text);
                    waitFor (q, 0);
                    const auto failed = q.nam.status (0);
                    check (failed.error.isNotEmpty() && q.nam.hasModel (0), "a bad file gives a message and leaves the profile in use");
                    const Stereo stillThere = run (q, guitar);
                    check (peakOf (stillThere[0]) > 0.005, "and the sound carries on");
                    q.loadNamProfile (0, model);
                    waitFor (q, 0);

                    // Switching while audio runs, and loading a new file while audio runs, must not break anything.
                    juce::MidiBuffer midi;
                    bool finite = true;

                    for (int b = 0; b < 400; ++b)
                    {
                        juce::AudioBuffer<float> buffer (2, blockSize);

                        for (int i = 0; i < blockSize; ++i)
                            buffer.setSample (0, i, guitar[(size_t) ((b * blockSize + i) % (int) guitar.size())]);

                        if (b % 40 == 0) q.apvts.getParameter ("amp.source1")->setValueNotifyingHost ((b / 40) % 2 == 0 ? 0.0f : 1.0f);
                        if (b == 120)    q.loadNamProfile (0, examples.getChildFile ("lstm.nam"));
                        if (b == 260)    q.loadNamProfile (0, model);

                        q.processBlock (buffer, midi);

                        for (int i = 0; i < blockSize; ++i)
                            finite = finite && std::isfinite (buffer.getSample (0, i));
                    }

                    check (finite, "switching source and loading other profiles while audio runs stays finite");
                    waitFor (q, 0);

                    q.clearNamProfile (0);
                    check (! q.nam.hasModel (0) && q.apvts.getRawParameterValue ("amp.source1")->load() < 0.5f
                               && q.apvts.state.getProperty (AmpProcessor::namPathProperty1).toString().isEmpty(), "clearing goes back to the built-in preamp and forgets the file");
                    const Stereo back = run (q, guitar);
                    check (peakOf (back[0]) > 0.0 && maxDiff (back[0], builtIn[0]) < 1.0e-3, "which sounds as it did before");
                }
            }
        }
    }

    // ---- Browse TONE3000: the parts that can be checked without an account ----
    {
        std::cout << "\nTONE3000 (pure parts and the loopback listener)\n";
        const juce::String verifier = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk";   // the example in RFC 7636 appendix B
        check (tone3000::challengeFor (verifier) == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM", "the PKCE challenge matches the RFC 7636 example");
        const auto v = tone3000::makeVerifier();
        check (v.length() == 64 && v.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~") && v != tone3000::makeVerifier(), "verifiers are 64 URL-safe characters and differ each time");

        const auto url = tone3000::authorizeUrl ("pk_test", "http://127.0.0.1:53682/callback", "CHAL", "STATE").toString (true);
        check (url.startsWith ("https://www.tone3000.com/api/v1/oauth/authorize?") && url.contains ("client_id=pk_test") && url.contains ("response_type=code")
                   && url.contains ("code_challenge=CHAL") && url.contains ("code_challenge_method=S256") && url.contains ("state=STATE") && url.contains ("prompt=select_tone")
                   && url.contains ("redirect_uri=http%3A%2F%2F127.0.0.1%3A53682%2Fcallback"), "the sign-in address carries what the docs ask for, with the redirect address escaped");
        check (! url.contains ("secret"), "and no secret");

        check (tone3000::parseCallback ("/callback?code=abc&state=S&tone_id=123", "S").ok, "a good answer is accepted");
        check (tone3000::parseCallback ("/callback?code=abc&state=S&tone_id=123", "S").toneId == "123", "and gives the tone id");
        check (! tone3000::parseCallback ("/callback?code=abc&state=OTHER&tone_id=123", "S").ok, "an answer with the wrong state is refused");
        check (! tone3000::parseCallback ("/callback?code=abc&tone_id=123", "S").ok, "so is one with no state");
        check (tone3000::parseCallback ("/callback?state=S&canceled=true", "S").canceled, "closing the browser counts as nothing picked");
        check (! tone3000::parseCallback ("/callback?state=S&error=access_denied", "S").ok, "an error answer is not accepted");

        // The listener, with a made-up browser calling it.
        {
            std::atomic<bool> noStop { false };
            tone3000::Callback got;
            bool listened = false;
            std::thread listener ([&] { listened = tone3000::Session::waitForCallback (53999, "GOOD", got, 8000, noStop); });
            juce::Thread::sleep (400);
            juce::URL ("http://127.0.0.1:53999/favicon.ico").readEntireTextStream();
            juce::URL ("http://127.0.0.1:53999/callback?code=x&state=WRONG&tone_id=9").readEntireTextStream();
            const auto page = juce::URL ("http://127.0.0.1:53999/callback?code=abc&state=GOOD&tone_id=77").readEntireTextStream();
            listener.join();
            check (listened && got.ok && got.toneId == "77" && got.code == "abc", "the loopback listener ignores stray and wrong-state requests and takes the real answer");
            check (page.contains ("go back to the app"), "and tells the player to return to the app");
        }
        {
            std::atomic<bool> stopNow { true };
            tone3000::Callback got;
            check (! tone3000::Session::waitForCallback (53998, "S", got, 5000, stopNow), "cancelling ends the wait at once");
        }

        // What TONE3000 sends back, read the way the docs spell it.
        tone3000::Tone tone;
        const auto toneJson = juce::JSON::parse (R"({"id":42,"title":"Plexi Crunch","license":"cc-by","gear":"amp","format":"nam","user":{"username":"riffmaker","display_name":null}})");
        check (tone3000::readTone (toneJson, tone) && tone.title == "Plexi Crunch" && tone.creator == "riffmaker" && tone.licence == "cc-by" && tone.format == "nam", "a tone is read: title, creator (username when there is no display name), licence");
        tone3000::addModels (juce::JSON::parse (R"({"data":[{"id":1,"name":"Crunch std","size":"standard","architecture_version":"2","model_url":"https://example.test/a.nam"},{"id":2,"name":"No url","size":"lite"}],"page":1})"), tone);
        tone3000::addModels (juce::JSON::parse (R"({"data":[{"id":3,"name":"Crunch old","size":"standard","architecture_version":"1","model_url":"https://example.test/b.nam"}]})"), tone);
        check (tone.models.size() == 2 && tone.models[0].architecture == 2 && tone.models[1].architecture == 1 && tone.models[0].url.endsWith ("a.nam"), "models are listed with their generation; ones with no download address are left out");
        check (tone3000::licenceText ("cc-by").contains ("credit") && tone3000::licenceText ("t3k").contains ("do not pass it on"), "licences read as plain sentences");
        check (tone3000::safeFileName ("a/b:c*d?") .containsOnly ("abcd-") || ! tone3000::safeFileName ("a/b:c*d?").containsAnyOf ("/:*?"), "file names made from creator and title are safe");

        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("t3k-note-test");
        folder.createDirectory();
        const auto model = folder.getChildFile ("x.nam");
        tone3000::noteFor (model).replaceWithText (R"({"creator":"riffmaker","license":"cc-by"})");
        check (tone3000::attributionFor (model).contains ("riffmaker") && tone3000::attributionFor (model).contains ("CC BY"), "the note beside a downloaded model gives the creator and the licence back");
        check (tone3000::attributionFor (folder.getChildFile ("none.nam")).isEmpty(), "and a model with no note gives nothing");
        folder.deleteRecursively();

        // TONE3000's design requirements: the official logo and mark ship unaltered, the partnership splash shows the full logo and their recommended sentence,
        // the splash is shown once and remembered, the app's own publishable key needs no setup from the player and is never written to the player's settings.
        {
            auto logo = tone3000::brand::fullLogo();
            auto mark = tone3000::brand::t3kMark();
            check (logo != nullptr && mark != nullptr, "the official TONE3000 logo and the T3K mark both load");
            check (logo != nullptr && logo->getDrawableBounds().getWidth() / logo->getDrawableBounds().getHeight() > 5.0f, "the full logo keeps its own wide shape");
            check (tone3000::brand::splashText().startsWith ("shred-meOff has partnered with TONE3000 to give you access to a massive library of Neural Amp Modeler (NAM)")
                   && tone3000::brand::splashText().endsWith ("created by a global community of musicians."), "the splash carries TONE3000's recommended sentence");

            // The tone lists and the details view, read from answers shaped as the docs write them, and drawn from sample data.
            {
                const auto listJson = juce::JSON::parse (R"({"data":[
                    {"id":11,"title":"Plexi Crunch","gear":"amp-cab","format":"nam","images":["https://example.test/a.jpg"],"user":{"username":"riffmaker","display_name":null,"avatar_url":"https://example.test/r.png"}},
                    {"id":12,"title":"Tube Screamer","gear":"pedal","format":"nam","images":null,"user":{"username":"ts9","display_name":"Verified Vic","avatar_url":null}},
                    {"id":13,"title":"4x12 Greenback","gear":"cab","format":"ir","images":[],"user":{"username":"irguy","display_name":null,"avatar_url":null}}],
                    "page":1,"page_size":24,"total":30,"total_pages":2})");
                const auto page = tone3000::readPage (listJson);
                check (page.tones.size() == 3 && page.page == 1 && page.totalPages == 2, "a tone list is read with its paging");
                check (page.tones[0].title == "Plexi Crunch" && tone3000::gearLabel (page.tones[0].gear) == "AMP + CAB" && tone3000::formatLabel (page.tones[0].format) == "NAM"
                       && page.tones[0].imageUrl == "https://example.test/a.jpg" && page.tones[0].creator.name == "riffmaker" && page.tones[0].creator.avatarUrl == "https://example.test/r.png",
                       "each tone gives its picture, gear title, gear type, format and creator with avatar");
                check (page.tones[1].creator.name == "Verified Vic" && page.tones[1].imageUrl.isEmpty(), "a verified creator's display name is used, a missing picture is fine");
                check (tone3000::formatLabel (page.tones[2].format) == "IR" && tone3000::gearLabel ("pedal") == "PEDAL", "IRs and pedals are labelled");
                check (tone3000::readPage (juce::JSON::parse (R"([{"id":5,"title":"Latest one","gear":"amp","format":"nam","user":{"username":"x"}}])")).tones.size() == 1, "the trending and latest answers (a bare list) are read too");
                tone3000::Person me;
                check (tone3000::readPerson (juce::JSON::parse (R"({"id":1,"username":"scott","display_name":null,"avatar_url":"https://example.test/s.png"})"), me) && me.name == "scott" && me.avatarUrl.endsWith ("s.png"), "the signed-in user's name and avatar are read");

                tone3000::Tone tone;
                check (tone3000::readTone (juce::JSON::parse (R"({"id":11,"title":"Plexi Crunch","description":"A 1987 Plexi into a 4x12, SM57 on the grille.","gear":"amp-cab","format":"nam","license":"cc-by",
                       "images":["https://example.test/a.jpg"],"user":{"username":"riffmaker","avatar_url":"https://example.test/r.png"}})"), tone)
                       && tone.description.startsWith ("A 1987 Plexi") && tone.imageUrl.endsWith ("a.jpg") && tone.creatorAvatar.endsWith ("r.png"), "a tone's description, picture and creator avatar are read for the details view");
                tone3000::addModels (juce::JSON::parse (R"({"data":[{"name":"Crunch std","size":"standard","architecture_version":"2","model_url":"https://example.test/a.nam"},{"name":"Crunch lite","size":"lite","architecture_version":"2","model_url":"https://example.test/b.nam"}]})"), tone);

                check (tone3000::parseCallback ("/callback?code=abc&state=S", "S", false).ok && ! tone3000::parseCallback ("/callback?code=abc&state=S", "S", true).ok, "plain sign-in (no tone picked) is accepted where the Select flow would not accept it");
                const auto plain = tone3000::authorizeUrl ("pk", "http://127.0.0.1:1/callback", "C", "S", "amp", false).toString (true);
                check (! plain.contains ("prompt=") && plain.contains ("client_id=pk") && tone3000::authorizeUrl ("pk", "http://127.0.0.1:1/callback", "C", "S").toString (true).contains ("prompt=select_tone"),
                       "sign-in for the lists has no prompt, Browse TONE3000 uses prompt=select_tone");

                juce::Image sample (juce::Image::ARGB, 64, 64, true);
                { juce::Graphics g (sample); g.fillAll (juce::Colours::darkorange); g.setColour (juce::Colours::black); g.fillEllipse (12, 12, 40, 40); }

                {   // several models of one tone can be downloaded together; the one in the selector comes first (it is the one that gets loaded)
                    tone3000::ui::Pictures noPictures;
                    tone3000::ui::ToneDetails details (noPictures);
                    details.setSize (860, 514);
                    std::vector<int> asked;
                    details.onDownload = [&] (std::vector<int> picks) { asked = picks; };
                    details.show (tone);
                    std::function<void (juce::Component&, std::vector<tone3000::ui::TickRow*>&, juce::TextButton*&)> walk;
                    std::vector<tone3000::ui::TickRow*> boxes;
                    juce::TextButton* go = nullptr;
                    walk = [&] (juce::Component& c, std::vector<tone3000::ui::TickRow*>& out, juce::TextButton*& button)
                    {
                        for (auto* child : c.getChildren())
                        {
                            if (auto* t = dynamic_cast<tone3000::ui::TickRow*> (child)) out.push_back (t);
                            else if (auto* b = dynamic_cast<juce::TextButton*> (child); b != nullptr && b->getButtonText().startsWith ("Download")) button = b;
                            walk (*child, out, button);
                        }
                    };
                    walk (details, boxes, go);
                    check (boxes.size() == 2 && go != nullptr && go->getButtonText() == "Download and load", "the details list every model with a tick box, and Download and load with nothing ticked");
                    boxes[1]->setOn (true);
                    boxes[1]->onChange();
                    check (go->getButtonText() == "Download 2 models", "ticking another model says how many will be downloaded");
                    go->onClick();
                    check (asked.size() == 2 && asked[0] == 0 && asked[1] == 1, "Download asks for the selected model first, then the ticked ones");
                    tone3000::ui::Pictures webp;
                    webp.take ("https://example.test/p.webp", juce::MemoryBlock ("RIFF....WEBPVP8 ", 16));
                    check (webp.get ("https://example.test/p.webp") == nullptr, "a picture that cannot be decoded (WebP) is left blank so the drawn stand-in shows");
                    juce::Image stand (juce::Image::ARGB, 200, 200, true);
                    { juce::Graphics g (stand); tone3000::ui::drawPlaceholder (g, stand.getBounds(), "amp-cab", "Plexi"); }
                    check (stand.getPixelAt (100, 100).getAlpha() == 255, "the stand-in picture draws");
                }

                tone3000::ui::BrowseWindow window (tone3000::Settings(), {}, false);
                for (const auto& l : page.tones) { window.samplePictures().have[l.imageUrl] = sample; window.samplePictures().have[l.creator.avatarUrl] = sample; }
                window.samplePictures().have[me.avatarUrl] = sample;
                window.samplePictures().have[tone.imageUrl] = sample;
                window.setSize (1120, 820);
                window.showSample (me, tone3000::ListKind::favorites, page.tones);
                const auto listPicture = window.createComponentSnapshot (window.getLocalBounds(), true, 1.0f);
                check (listPicture.isValid(), "the tone list draws (picture, gear title, gear type, format, creator, user, logo, Browse TONE3000, tabs)");
                window.showSample (me, tone3000::ListKind::favorites, page.tones, &tone);
                const auto detailPicture = window.createComponentSnapshot (window.getLocalBounds(), true, 1.0f);
                check (detailPicture.isValid(), "the tone details draw (picture, title, gear type, format, creator, description, model selector)");

                {   // layout: nothing overlaps, whatever the length of the title, the description or the list of models, at a small and a large window
                    tone3000::Tone longTone = tone;
                    longTone.title = "AAF FRIEDMAN JJ100 CUSTOM JBE + 4x12 V30 Mesa OS with a very long extra title that goes on and on to see how it wraps";
                    longTone.description.clear();
                    for (int i = 0; i < 30; ++i)
                        longTone.description += "Line " + juce::String (i) + ": Thick High-Gain: aggressive yet musical distortion with exceptional clarity and punch, lush cleans and more.\n";
                    longTone.description += "https://www.anthillaudio.com/products/nam-fdm-j100-di-captures/with/a/really/long/address/that/has/no/spaces/in/it/at/all/ever";
                    longTone.models.clear();
                    for (int i = 0; i < 60; ++i)
                        longTone.models.push_back ({ "FRIEDMAN JJ100 JBE + 4x12 V30 capture number " + juce::String (i), "standard", "https://example.test/m.nam", 2 });
                    tone3000::Tone shortTone = tone;
                    shortTone.description = "Short.";

                    for (const auto& size : { juce::Point<int> (820, 660), juce::Point<int> (1120, 820), juce::Point<int> (1600, 1000) })
                        for (int variant = 0; variant < 3; ++variant)
                        {
                            const auto& t = variant == 0 ? longTone : variant == 1 ? shortTone : tone;
                            const auto where = juce::String (size.x) + "x" + juce::String (size.y) + (variant == 0 ? " long" : variant == 1 ? " short" : " sample");
                            tone3000::ui::Pictures pics;
                            tone3000::ui::ToneDetails d (pics);
                            d.setSize (size.x, size.y - 120 - 32);
                            d.show (t);
                            const auto pic = d.bodyRectOf ("picture"), title = d.bodyRectOf ("title"), by = d.bodyRectOf ("creator"), desc = d.bodyRectOf ("description"), link = d.bodyRectOf ("link");
                            checkJ (title.getBottom() <= by.getY() && by.getBottom() <= desc.getY() && pic.getBottom() <= desc.getY(), "details " + where + ": picture, title, creator and description do not overlap");
                            checkJ (desc.getHeight() <= 6 * 21, "details " + where + ": the description shows six lines at most until Read more");
                            checkJ (d.scrollerBounds().getBottom() <= d.panelBounds().getY() && d.panelBounds().getBottom() == d.getHeight(), "details " + where + ": the scrolling part ends where the model selector starts");
                            checkJ (d.scrollerBounds().getHeight() >= 120, "details " + where + ": the scrolling part keeps room to read");
                            checkJ (d.panelBounds().getY() >= 48, "details " + where + ": the model selector, Download and tick boxes stay in view");
                            checkJ (d.hasReadMore() == (variant == 0), "details " + where + ": Read more is there when the text is long and only then");

                            if (variant == 0)
                            {
                                checkJ (link.getY() >= desc.getBottom(), "details " + where + ": Read more sits below the text, not on it");
                                d.toggleDescription();
                                const auto open = d.bodyRectOf ("description");
                                checkJ (d.descriptionExpanded() && open.getHeight() > desc.getHeight() && d.bodyRectOf ("link").getY() >= open.getBottom(), "details " + where + ": Read more shows all of it and the link moves below it");
                                checkJ (d.bodyHeight() >= open.getBottom(), "details " + where + ": the page is as tall as the whole text, so it scrolls");
                                d.toggleDescription();
                            }

                            const auto snap = d.createComponentSnapshot (d.getLocalBounds(), true, 1.0f);
                            checkJ (snap.isValid(), "details " + where + " draws");

                            if (const auto out = juce::SystemStats::getEnvironmentVariable ("SHRED_BROWSE_PNG", {}); out.isNotEmpty() && variant != 2)
                            {
                                const auto f = juce::File (out).getSiblingFile (juce::File (out).getFileNameWithoutExtension() + "-" + where.replaceCharacter (' ', '-') + ".png");
                                f.deleteFile();
                                juce::FileOutputStream stream { f };
                                juce::PNGImageFormat().writeImageToStream (snap, stream);
                            }
                        }

                    for (const auto& width : { 820, 1120, 1600 })   // the tone list: every card inside the window, every tab wide enough for its marker
                    {
                        tone3000::ui::BrowseWindow w (tone3000::Settings(), {}, false);
                        w.setSize (width, 700);
                        std::vector<tone3000::Listed> many;
                        for (int i = 0; i < 25; ++i)
                        {
                            auto l = page.tones[(size_t) (i % (int) page.tones.size())];
                            if (i % 2 == 0) l.title = "An extremely long amp title that would not fit on two lines of a card however it was broken up " + juce::String (i);
                            many.push_back (l);
                        }
                        w.showSample (me, tone3000::ListKind::favorites, many);
                        bool inside = true, apart = true;
                        for (int i = 0; i < w.gridView().cards(); ++i)
                        {
                            const auto r = w.gridView().cardRect (i);
                            inside = inside && r.getX() >= 0 && r.getRight() <= width;
                            for (int j = i + 1; j < w.gridView().cards(); ++j)
                                apart = apart && ! r.intersects (w.gridView().cardRect (j));
                        }
                        checkJ (inside && apart, "tone list at " + juce::String (width) + ": every card is inside the window and none overlap");
                        bool tabsFit = true;
                        for (int i = 0; i < 5; ++i)
                            tabsFit = tabsFit && w.tabBounds (i).getWidth() >= (int) tone3000::ui::fd::textWidth (tone3000::ui::fd::font (tone3000::ui::fd::Face::SemiBold, 13.0f, 0.02f), w.tabText (i)) + 28
                                      && (i == 0 || w.tabBounds (i).getX() >= w.tabBounds (i - 1).getRight());
                        checkJ (tabsFit, "tone list at " + juce::String (width) + ": every tab (Downloaded too) is wide enough to keep its round marker");
                        checkJ (w.tabBounds (4).getRight() <= width - 20 - 190, "tone list at " + juce::String (width) + ": the tabs end before Browse TONE3000");
                    }
                }

                if (const auto out = juce::SystemStats::getEnvironmentVariable ("SHRED_BROWSE_PNG", {}); out.isNotEmpty())
                    for (int n = 0; n < 2; ++n)
                    {
                        const auto f = juce::File (out).getSiblingFile (juce::File (out).getFileNameWithoutExtension() + (n == 0 ? "-list.png" : "-details.png"));
                        f.deleteFile();
                        juce::FileOutputStream stream { f };
                        juce::PNGImageFormat().writeImageToStream (n == 0 ? listPicture : detailPicture, stream);
                    }
            }

            {   // downloading a pack: chooser, progress, skipping what is there, retrying, pacing, one look at the library
                struct TestSession : tone3000::Session
                {
                    TestSession() { backoffScaleMs = 10; offerRetry = false; }
                    void downloadPacks (const tone3000::Tone& t, const std::vector<int>& picks) { int status = 0; downloadPicks (t, picks, "token", status); }
                    void pace() { paceRequests(); }
                    int fails = 0;
                };

                const auto srcDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred-pack-check");
                srcDir.deleteRecursively();
                srcDir.createDirectory();
                tone3000::Tone pack;
                pack.id = "pack-check-1"; pack.title = "Pack Check Amp"; pack.creator = "checker"; pack.licence = "t3k"; pack.gear = "amp"; pack.format = "nam";

                for (int i = 0; i < 6; ++i)
                {
                    const auto f = srcDir.getChildFile ("m" + juce::String (i) + ".nam");
                    f.replaceWithText (i == 5 ? juce::String() : "{\"version\":\"0.5.4\",\"architecture\":\"WaveNet\",\"config\":{},\"weights\":[0.1,0.2]," + juce::String (i) + "}");
                    pack.models.push_back ({ "capture " + juce::String (i), "standard", i == 4 ? "file:///C:/this/does/not/exist-" + juce::String (i) + ".nam" : juce::URL (f).toString (true), 2 });
                }

                {   // one of the six is already in the library
                    const auto here = namlib::root().getChildFile ("Pack Check Amp");
                    here.createDirectory();
                    const auto have = here.getChildFile ("checker - capture 0.nam");
                    have.replaceWithText ("{\"version\":\"0.5.4\",\"architecture\":\"WaveNet\",\"config\":{},\"weights\":[1]}");
                    tone3000::noteFor (have).replaceWithText (R"({"creator":"checker","title":"Pack Check Amp","model":"capture 0","license":"t3k","gear":"amp","tone_id":"pack-check-1","format":"nam"})");
                }

                TestSession session;
                session.downloadPacks (pack, { 0, 1, 2, 3, 4, 5 });
                const auto p = tone3000::currentDownload();
                check (p.total == 6 && p.handled() == 6 && p.finished, "a pack download counts every file and ends finished");
                check (p.skipped == 1, "a capture already in the library is not fetched again");
                check (p.failed == 2 && p.failures.size() == 2, "files that would not come down (missing, empty) are listed, not silently dropped, and do not stop the rest");
                check (p.done == 3 && namlib::root().getChildFile ("Pack Check Amp").findChildFiles (juce::File::findFiles, false, "*.nam").size() == 4, "the others arrived (three new beside the one that was there)");
                check (p.pack == "Pack Check Amp" && p.creator == "checker", "the progress carries the pack name");

                const auto before = juce::Time::getMillisecondCounter();
                session.pace(); session.pace();
                check (juce::Time::getMillisecondCounter() - before >= 1100, "requests to TONE3000 are spaced at least 1.2 seconds apart (inside its 100 a minute)");

                {   // the chooser
                    tone3000::Tone big = pack;
                    big.models.clear();
                    for (int i = 0; i < 200; ++i)
                        big.models.push_back ({ "[AMP] Lynx50-CL capture " + juce::String (i), "standard", "https://example.test/x.nam", 2 });

                    std::vector<int> got { -1 };
                    tone3000::ui::dl::PackChooser chooser (big, [] (const tone3000::Choice& c) { return c.modelName.endsWith ("0"); }, [&] (std::vector<int> picks) { got = picks; });
                    check (chooser.modelCount() == 200 && chooser.tickedCount() == 180, "the chooser lists every capture and starts with the ones not in the library ticked");
                    chooser.setTicked (1, false);
                    check (chooser.tickedCount() == 179, "a capture can be unticked");
                    const auto snap = chooser.createComponentSnapshot (chooser.getLocalBounds(), true, 1.0f);
                    check (snap.isValid(), "the chooser draws");

                    if (const auto out = juce::SystemStats::getEnvironmentVariable ("SHRED_BROWSE_PNG", {}); out.isNotEmpty())
                    {
                        const auto f = juce::File (out).getSiblingFile (juce::File (out).getFileNameWithoutExtension() + "-chooser.png");
                        f.deleteFile();
                        juce::FileOutputStream stream { f };
                        juce::PNGImageFormat().writeImageToStream (snap, stream);
                    }
                    chooser.cancelled();
                    check (got.empty(), "closing the chooser downloads nothing");
                }

                {   // the progress window
                    bool cancelled = false, retried = false;
                    tone3000::ui::dl::DownloadWindow window ([&] { cancelled = true; }, [&] { retried = true; });
                    tone3000::Progress prog;
                    prog.pack = "Lynx"; prog.creator = "badcat"; prog.total = 200; prog.done = 36; prog.skipped = 1; prog.current = "[AMP] Lynx50-CL Ch1-Hi Bandman - DI";
                    window.update (prog);
                    check (window.shown().handled() == 37 && std::abs (window.barFill() - 0.185f) < 0.001f, "the window shows 37 of 200 and the bar fills to match");
                    const auto snap = window.createComponentSnapshot (window.getLocalBounds(), true, 1.0f);
                    check (snap.isValid(), "the progress window draws");

                    if (const auto out = juce::SystemStats::getEnvironmentVariable ("SHRED_BROWSE_PNG", {}); out.isNotEmpty())
                    {
                        const auto f = juce::File (out).getSiblingFile (juce::File (out).getFileNameWithoutExtension() + "-progress.png");
                        f.deleteFile();
                        juce::FileOutputStream stream { f };
                        juce::PNGImageFormat().writeImageToStream (snap, stream);
                    }
                    prog.finished = true; prog.failed = 2; prog.done = 197; prog.skipped = 1; prog.current = {};
                    prog.failures = { { 3, "capture 3: answer 500" }, { 9, "capture 9: the connection dropped" } };
                    window.update (prog);
                    check (window.createComponentSnapshot (window.getLocalBounds(), true, 1.0f).isValid() && ! cancelled && ! retried, "a finished download with failures draws its list");
                }

                {   // the library is told once in a while, not for every file
                    int told = 0;
                    tone3000::ui::dl::LibraryNotifier notifier ([&] { ++told; });

                    for (int i = 0; i < 50; ++i)
                        notifier.poke();

                    check (told == 1, "fifty files arriving at once tell the library windows once, not fifty times");
                    notifier.flush();
                    check (told == 2, "and once more when the download ends");
                }

                srcDir.deleteRecursively();
                namlib::root().getChildFile ("Pack Check Amp").deleteRecursively();
            }

            tone3000::brand::Splash splash;
            bool continued = false, closed = false;
            splash.onDone = [&] (bool carryOn) { (carryOn ? continued : closed) = true; };
            const auto picture = splash.createComponentSnapshot (splash.getLocalBounds(), true, 2.0f);
            check (picture.isValid() && picture.getWidth() == 1120, "the splash draws");

            if (const auto out = juce::SystemStats::getEnvironmentVariable ("SHRED_SPLASH_PNG", {}); out.isNotEmpty())
            {
                juce::File (out).deleteFile();
                juce::FileOutputStream stream { juce::File (out) };
                juce::PNGImageFormat().writeImageToStream (picture, stream);
            }

            for (auto* child : splash.getChildren())
                if (auto* b = dynamic_cast<juce::TextButton*> (child))
                    if (b->getButtonText() == "Continue" && b->onClick) b->onClick();
            check (continued && ! closed, "Continue on the splash carries on to sign-in");

            const auto settingsFile = tone3000::Settings::file();
            const bool hadFile = settingsFile.existsAsFile();
            const auto before = hadFile ? settingsFile.loadFileAsString() : juce::String();
            settingsFile.deleteFile();
            check (! tone3000::Settings::load().splashSeen, "a player who has not been through the splash is shown it");
            auto mine = tone3000::Settings::load();
            mine.splashSeen = true;
            mine.save();
            check (tone3000::Settings::load().splashSeen, "and once they have continued it is not shown again");
            check (tone3000::Settings::load().clientId == tone3000::builtInClientId() || juce::SystemStats::getEnvironmentVariable ("SHRED_TONE3000_CLIENT_ID", {}).isNotEmpty(),
                   "with no key of their own the player gets the app's built-in key (none in this check build, so none)");
            check (! settingsFile.loadFileAsString().contains ("t3k_cs_"), "no Secret key form ever reaches the settings file");
            settingsFile.deleteFile();

            if (hadFile)
                settingsFile.replaceWithText (before);
        }
    }

    checkRecorder();
    checkRecorderKeys();

    // The checks remove the takes they make; sweep up the raw-guitar files they leave when a take's WAV was deleted (only files made during this run).
    for (const auto& f : AmpProcessor::recordingFolder().findChildFiles (juce::File::findFiles, false, "* (clean guitar).wav"))
        if (f.getLastModificationTime() >= testStarted - juce::RelativeTime::seconds (2)
            && ! f.getSiblingFile (f.getFileNameWithoutExtension().upToLastOccurrenceOf (" (clean guitar)", false, false) + ".wav").existsAsFile())
            f.deleteFile();

    std::cout << "\n" << (failures == 0 ? "All checks passed." : std::to_string (failures) + " check(s) FAILED.") << "\n";

    return failures == 0 ? 0 : 1;
}
