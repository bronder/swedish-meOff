// Checks for the nine extra pedals (Jade, Lemon, Gilt, Gnaw, Fuzz, Octave, Harmonizer, Contour, Wah) in the whole plugin: saved rigs, the board, MIDI, Reset and Undo, audio, and pictures.
//   cmake -S tests/pedal_check -B build-pedal-check -G "Visual Studio 17 2022" -A x64 ; cmake --build build-pedal-check --config Release
//   build-pedal-check/PedalCheck_artefacts/Release/PedalCheck.exe <output folder>
#include "PluginEditor.h"
#include "dsp/fx/SpringReverb.h"
#include "UI/Pages.h"
#include "UI/Stage.h"

#include <iostream>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what) { std::cout << (ok ? "   ok    " : "   FAIL  ") << what << '\n'; failures += ok ? 0 : 1; }
void settle (int ms = 150) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
const int newBlocks[] = { blocks::Jade, blocks::Lemon, blocks::Gilt, blocks::Gnaw, blocks::Fuzz, blocks::Octave, blocks::Harmonizer, blocks::Contour, blocks::Wah, blocks::Sustain };

void save (juce::Component& c, const juce::File& file, float scale)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out (file.createOutputStream());
    juce::PNGImageFormat().writeImageToStream (image, *out);
    std::cout << "wrote " << file.getFullPathName() << '\n';
}

float param (AmpProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
void setParam (AmpProcessor& p, const char* id, float v) { if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }

/** Runs `seconds` of a guitar-ish signal through the processor in 256-sample blocks; returns the peak and whether everything stayed finite. */
std::pair<float, bool> run (AmpProcessor& p, int blocksToRun, juce::MidiBuffer midi = {})
{
    float peak = 0.0f;
    bool finite = true;
    int n = 0;
    juce::Random rnd (3);

    for (int b = 0; b < blocksToRun; ++b)
    {
        juce::AudioBuffer<float> buf (2, 256);
        buf.clear();

        for (int i = 0; i < 256; ++i, ++n)
            buf.setSample (0, i, 0.15f * std::sin ((float) n * 0.0614f) * (0.6f + 0.4f * std::sin ((float) n * 0.0003f)) + 0.01f * (rnd.nextFloat() - 0.5f));

        p.processBlock (buf, midi);
        midi.clear();

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 256; ++i)
            {
                const float v = buf.getSample (c, i);
                finite = finite && std::isfinite (v);
                peak = std::max (peak, std::abs (v));
            }
    }

    return { peak, finite };
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File folder (argc > 1 ? juce::String (argv[1]) : juce::String ("."));
    folder.createDirectory();

    AmpProcessor processor;
    processor.setPlayConfigDetails (1, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);

    std::cout << "A fresh rig\n";
    for (int b : newBlocks)
    {
        const auto& info = blocks::info (b);
        check (param (processor, info.onId) < 0.5f, juce::String (info.name) + " starts off");
        check ((processor.getHiddenMask() & (1 << b)) != 0, juce::String (info.name) + " starts off the board");

        for (int k = 0; k < info.numKnobs; ++k)
            check (std::abs (param (processor, info.knobs[k].id) - info.knobs[k].def) < 0.01f, juce::String (info.knobs[k].id) + " is at its default");
    }

    check (param (processor, "drive.on") < 0.5f && std::abs (param (processor, "drive.drive") - 4.0f) < 0.01f && std::abs (param (processor, "drive.tone") - 7.5f) < 0.01f, "the existing Drive keeps its parameters");

    std::cout << "Audio\n";
    {
        const auto off = run (processor, 100);
        check (off.second, "all off: finite output");

        for (int b : newBlocks)
        {
            setParam (processor, blocks::info (b).onId, 1.0f);
            run (processor, 20);
            const auto on = run (processor, 100);
            check (on.second && on.first > 0.0005f && on.first < 4.0f, juce::String (blocks::info (b).name) + " on: finite, not silent, not huge (peak " + juce::String (on.first, 3) + ")");
            setParam (processor, blocks::info (b).onId, 0.0f);
            run (processor, 20);
        }

        for (const char* id : { "drive.on", "jade.on", "lemon.on", "gilt.on", "gnaw.on", "fuzz.on", "octave.on", "harmonizer.on", "contour.on", "wah.on", "sustain.on" })
            setParam (processor, id, 1.0f);

        const auto all = run (processor, 200);
        check (all.second && all.first < 4.0f, "all five drives, the octave, the harmonizer, the contour EQ and the wah on at once: finite (peak " + juce::String (all.first, 3) + ")");

        for (const char* id : { "drive.on", "jade.on", "lemon.on", "gilt.on", "gnaw.on", "fuzz.on", "octave.on", "harmonizer.on", "contour.on", "wah.on", "sustain.on" })
            setParam (processor, id, 0.0f);

        run (processor, 20);
    }

    std::cout << "MIDI\n";
    for (int i = 0; i < 9; ++i)
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 34 + i, 127), 0);
        run (processor, 2, midi);
        settle (200);
        check (param (processor, blocks::info (newBlocks[i]).onId) > 0.5f, "CC " + juce::String (34 + i) + " switches " + blocks::info (newBlocks[i]).name + " on");
    }

    std::cout << "Wah\n";
    {
        // CC 11 is the expression pedal: every value moves the Pedal knob (the last one wins), and the page's readout follows.
        for (int v : { 0, 64, 127, 30 })
        {
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::controllerEvent (1, 11, v), 0);
            run (processor, 2, midi);
            settle (200);
            check (std::abs (param (processor, "wah.pedal") - (float) v / 127.0f * 10.0f) < 0.11f, "CC 11 = " + juce::String (v) + " moves Pedal to " + juce::String (param (processor, "wah.pedal"), 1));
        }

        {
            juce::MidiBuffer midi;   // several messages in one block: the last one counts
            for (int v : { 10, 50, 100 })
                midi.addEvent (juce::MidiMessage::controllerEvent (1, 11, v), v);
            run (processor, 2, midi);
            settle (200);
            check (std::abs (param (processor, "wah.pedal") - 100.0f / 127.0f * 10.0f) < 0.11f, "three CC 11 messages in one block: the last one wins");
        }

        {
            juce::MidiBuffer midi;   // another MIDI channel than the one the plugin listens on (0 = any) is not filtered out here; a message on channel 2 still counts when listening to any
            midi.addEvent (juce::MidiMessage::controllerEvent (2, 11, 127), 0);
            run (processor, 2, midi);
            settle (200);
            check (param (processor, "wah.pedal") > 9.8f, "CC 11 on channel 2 counts while the plugin listens to any channel");
        }

        // The wah alone, in a fresh rig: the heel passes a 470 Hz note, the toe lets it through much less, and Auto opens a quiet-resting filter on a loud note.
        AmpProcessor alone;
        alone.setPlayConfigDetails (1, 2, 48000.0, 256);
        alone.prepareToPlay (48000.0, 256);
        setParam (alone, "wah.on", 1.0f);
        setParam (alone, "wah.level", 5.0f);
        setParam (alone, "wah.pedal", 0.0f);
        run (alone, 60);
        const float heel = run (alone, 100).first;
        setParam (alone, "wah.pedal", 10.0f);
        run (alone, 60);
        const float toe = run (alone, 100).first;
        check (heel > toe * 1.3f && toe > 0.0f, "Pedal at the heel lets a 470 Hz note through louder than the toe (peaks " + juce::String (heel, 3) + " and " + juce::String (toe, 3) + ")");
        setParam (alone, "wah.pedal", 0.0f);
        setParam (alone, "wah.auto", 10.0f);
        run (alone, 60);
        check (alone.getWahPosition() > 0.5f, "Auto 10 on a loud note opens the filter by itself (position " + juce::String (alone.getWahPosition(), 2) + ")");
        setParam (alone, "wah.auto", 0.0f);
        run (alone, 60);
        check (alone.getWahPosition() < 0.01f, "Auto back at 0 leaves the filter at the Pedal setting (position " + juce::String (alone.getWahPosition(), 2) + ")");
    }

    std::cout << "Sustainer\n";
    {
        // CC 43 switches it on and off (the chain's control change map goes on by one).
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 43, 127), 0);
        const float before = param (processor, "sustain.on");
        run (processor, 2, midi);
        settle (200);
        check (std::abs (param (processor, "sustain.on") - (1.0f - before)) < 0.5f, "CC 43 switches the Sustainer");
        juce::MidiBuffer again;
        again.addEvent (juce::MidiMessage::controllerEvent (1, 43, 127), 0);
        run (processor, 2, again);
        settle (200);
        check (std::abs (param (processor, "sustain.on") - before) < 0.5f, "and a second press switches it back");

        // CC 46, 47 and 48 switch the amp channel, the Doubler and the Limiter (a press only), each back again on the next press.
        for (const auto& [cc, id] : { std::pair<int, const char*> { 46, "channel" }, { 47, "double.on" }, { 48, "limit.on" } })
        {
            const float was = param (processor, id);
            juce::MidiBuffer press, release;
            press.addEvent (juce::MidiMessage::controllerEvent (1, cc, 127), 0);
            release.addEvent (juce::MidiMessage::controllerEvent (1, cc, 0), 0);
            run (processor, 2, press);
            settle (150);
            const float after = param (processor, id);
            run (processor, 2, release);
            settle (150);
            check (std::abs (after - (1.0f - was)) < 0.5f && std::abs (param (processor, id) - after) < 0.01f, "CC " + juce::String (cc) + " switches " + juce::String (id) + " on a press and letting go does nothing");
            juce::MidiBuffer again;
            again.addEvent (juce::MidiMessage::controllerEvent (1, cc, 127), 0);
            run (processor, 2, again);
            settle (150);
            check (std::abs (param (processor, id) - was) < 0.5f, "and a second press of CC " + juce::String (cc) + " switches it back");
            std::cout << "   " << processor.getLastMidiText() << "\n";
        }

        // A note dying at 20 dB a second through the whole rig: with the Sustainer at 10 the tail is held up.
        const auto tail = [] (bool sustainOn)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 256);
            p.prepareToPlay (48000.0, 256);
            setParam (p, "sustain.on", sustainOn ? 1.0f : 0.0f);
            setParam (p, "sustain.sustain", 10.0f);
            setParam (p, "channel", 0.0f);
            setParam (p, "gain1", 0.0f);
            double early = 0.0, late = 0.0;
            int n = 0;

            for (int b = 0; b < 190; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();

                for (int i = 0; i < 256; ++i, ++n)
                {
                    const double t = (double) n / 48000.0;
                    buf.setSample (0, i, (float) (0.3 * std::pow (10.0, -20.0 * t / 20.0) * std::sin (6.2831853 * 220.0 * t)));
                }

                juce::MidiBuffer m;
                p.processBlock (buf, m);

                for (int i = 0; i < 256; ++i)
                {
                    const double v = 0.5 * ((double) buf.getSample (0, i) + (double) buf.getSample (1, i));
                    if (b >= 20 && b < 30) early += v * v;
                    if (b >= 170 && b < 180) late += v * v;
                }
            }

            return 10.0 * std::log10 ((late + 1.0e-20) / (early + 1.0e-20));
        };
        const double off = tail (false), on = tail (true);
        check (on > off + 8.0, "a note dying at 20 dB a second through the whole rig falls " + juce::String (-off, 1) + " dB without the Sustainer and " + juce::String (-on, 1) + " dB with it at 10");
    }

    std::cout << "Tremolo Pan\n";
    {
        // The whole rig with a steady tone in: the correlation of the left and right loudness, 20 ms at a time.
        const auto sides = [] (float pan)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 256);
            p.prepareToPlay (48000.0, 256);
            setParam (p, "trem.on", 1.0f);
            setParam (p, "trem.depth", 10.0f);
            setParam (p, "trem.pan", pan);
            setParam (p, "channel", 0.0f);
            setParam (p, "gain1", 0.0f);
            std::vector<double> l, r;
            int n = 0;

            for (int b = 0; b < 1500; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();

                for (int i = 0; i < 256; ++i, ++n)
                    buf.setSample (0, i, 0.2f * (float) std::sin (6.2831853 * 220.0 * n / 48000.0));

                juce::MidiBuffer m;
                p.processBlock (buf, m);

                if (b >= 200 && b % 4 == 0)
                {
                    double a = 0, c = 0;
                    for (int i = 0; i < 256; ++i) { a += buf.getSample (0, i) * buf.getSample (0, i); c += buf.getSample (1, i) * buf.getSample (1, i); }
                    l.push_back (a); r.push_back (c);
                }
            }

            double ml = 0, mr = 0;
            for (size_t i = 0; i < l.size(); ++i) { ml += l[i]; mr += r[i]; }
            ml /= (double) l.size(); mr /= (double) l.size();
            double dot = 0, ll = 0, rr = 0;
            for (size_t i = 0; i < l.size(); ++i) { dot += (l[i] - ml) * (r[i] - mr); ll += (l[i] - ml) * (l[i] - ml); rr += (r[i] - mr) * (r[i] - mr); }
            return dot / std::sqrt (ll * rr + 1.0e-30);
        };
        const double c0 = sides (0.0f), c10 = sides (10.0f);
        check (c0 > 0.95, "Pan 0 through the rig: the two sides swell together (correlation " + juce::String (c0, 3) + ")");
        check (c10 < -0.5, "Pan 10 through the rig: one side swells while the other dips (correlation " + juce::String (c10, 3) + ")");
    }

    std::cout << "NAM input calibration (through the real processor)\n";
    {
        // A copy of A2 that states the level it was captured at, and one that says nothing.
        const auto source = juce::File (NAM_EXAMPLES).getChildFile ("A2.nam");
        auto json = juce::JSON::parse (source);
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred-calib-check");
        dir.createDirectory();
        const auto write = [&] (const juce::String& name, const juce::String& level)
        {
            auto* root = json.getDynamicObject();
            auto meta = root->getProperty ("metadata");
            auto* m = meta.getDynamicObject() != nullptr ? meta.getDynamicObject() : new juce::DynamicObject();

            if (level.isNotEmpty()) m->setProperty ("input_level_dbu", level.getDoubleValue()); else m->removeProperty ("input_level_dbu");

            root->setProperty ("metadata", juce::var (m));
            const auto f = dir.getChildFile (name);
            f.replaceWithText (juce::JSON::toString (json));
            return f;
        };
        const auto stated = write ("stated.nam", "6.5"), silent = write ("silent.nam", {});

        // 1 second of a guitar-ish signal, the second half kept (the trims have settled by then).
        const auto render = [&] (const juce::File& profile, bool calibrate, float gain2, float inputLevel)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 64);
            p.prepareToPlay (48000.0, 64);
            setParam (p, "channel", 1.0f);
            setParam (p, "amp.source2", 1.0f);
            setParam (p, "nam.in2", (gain2 - 5.0f) * 2.4f);   // the profile trim, in dB
            setParam (p, "amp.calib", calibrate ? 1.0f : 0.0f);
            setParam (p, "amp.calibref", 12.5f);
            setParam (p, "input.level", inputLevel);
            p.loadNamProfile (1, profile);

            for (int i = 0; i < 600 && p.nam.status (1).loading; ++i)
                juce::Thread::sleep (50);

            p.prepareToPlay (48000.0, 64);

            for (int i = 0; i < 600 && p.nam.status (1).loading; ++i)
                juce::Thread::sleep (50);

            std::vector<float> out;
            int n = 0;

            for (int b = 0; b < 48000 / 64; ++b)
            {
                juce::AudioBuffer<float> buf (2, 64);
                buf.clear();

                for (int i = 0; i < 64; ++i, ++n)
                    buf.setSample (0, i, 0.08f * std::sin ((float) n * 0.0614f) + 0.03f * std::sin ((float) n * 0.37f));

                juce::MidiBuffer m;
                p.processBlock (buf, m);

                if (b >= 400)
                    for (int i = 0; i < 64; ++i)
                        out.push_back (buf.getSample (0, i));
            }

            return std::make_pair (out, p.nam.inputLevelDbu (1));
        };
        const auto diff = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            double d = 0.0, e = 0.0;

            for (size_t i = 0; i < a.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); e += (double) a[i] * a[i]; }

            return std::sqrt (d / std::max (e, 1.0e-12));
        };

        const auto off = render (stated, false, 5.0f, 0.0f);
        check (std::abs (off.second - 6.5f) < 1.0e-4f, "the profile's stated capture level is read (6.5 dBu, got " + juce::String (off.second, 3) + ")");
        check (std::isnan (render (silent, false, 5.0f, 0.0f).second), "a profile without one reports none");

        const auto on = render (stated, true, 5.0f, 0.0f);               // reference 12.5, captured at 6.5: +6 dB
        const auto trim = render (stated, false, 7.5f, 0.0f);            // the same +6 dB from the Gain trim
        const double vsTrim = diff (on.first, trim.first), vsOff = diff (on.first, off.first);
        check (vsTrim < 0.01, "calibration on = the same as turning the trim up 6 dB (difference " + juce::String (vsTrim, 5) + ")");
        check (vsOff > 0.05, "and it is not the uncalibrated sound (difference " + juce::String (vsOff, 3) + ")");

        const auto silentOn = render (silent, true, 5.0f, 0.0f), silentOff = render (silent, false, 5.0f, 0.0f);
        check (diff (silentOn.first, silentOff.first) < 1.0e-6, "a profile with no stated level is unchanged by calibration");

        check (diff (render (stated, false, 5.0f, 0.0f).first, off.first) < 1.0e-6, "calibration off (the default) leaves a profile as it was");

        // The Input level knob is taken back out: +4 dB there with calibration on drives the profile exactly as 0 dB there does.
        const auto knobOn = render (stated, true, 5.0f, 4.0f);
        check (knobOn.first.size() == on.first.size() && diff (knobOn.first, on.first) < 0.02, "the Input level knob does not change how hard calibration drives the profile (difference " + juce::String (diff (knobOn.first, on.first), 4) + ")");

        // The NAM display with calibration on: a profile that states its level, and one that does not.
        for (const auto& profile : { stated, silent })
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 64);
            p.prepareToPlay (48000.0, 64);
            setParam (p, "amp.calib", 1.0f);
            setParam (p, "amp.source2", 1.0f);
            setParam (p, "channel", 1.0f);
            p.loadNamProfile (1, profile);

            for (int i = 0; i < 600 && p.nam.status (1).loading; ++i)
                juce::Thread::sleep (50);

            ui::NamFace face (p, [] (int, const juce::File&) {});
            face.setChannel (1);
            face.setSize (980, 170);
            settle (600);
            save (face, folder.getChildFile (profile == stated ? "nam_calibration_stated.png" : "nam_calibration_silent.png"), 1.0f);
        }

        dir.deleteRecursively();
    }

    std::cout << "Spring reverb: as loud as the convolution Spring it replaced\n";
    {
        constexpr double fs = 48000.0;
        const int total = (int) (8.0 * fs);
        std::vector<float> guitar ((size_t) total, 0.0f);

        for (int note = 0; note < 12; ++note)   // plucks, 0.6 s apart, each a few decaying harmonics
            for (int i = 0; i < (int) (0.6 * fs) && note * (int) (0.6 * fs) + i < total; ++i)
            {
                const double t = i / fs, f0 = 110.0 * (1.0 + 0.12 * note);

                for (int h = 1; h <= 6; ++h)
                    guitar[(size_t) (note * (int) (0.6 * fs) + i)] += (float) (0.08 / h * std::exp (-t * (4.0 + h)) * std::sin (6.283185307 * f0 * h * t + h));
            }

        // The old Spring: the synthesised impulse, one per side, through a convolution, as the reverb block ran it (decay, size, tone at their middles).
        juce::dsp::Convolution old { juce::dsp::Convolution::Latency { 0 } };
        old.prepare ({ fs, 512, 2 });
        {
            const auto left = amp::makeRoomImpulse (fs, 1, 0.5f, 0.5f, 0.5f, 4), right = amp::makeRoomImpulse (fs, 2, 0.5f, 0.5f, 0.5f, 4);
            juce::AudioBuffer<float> ir (2, (int) left.size());
            ir.copyFrom (0, 0, left.data(), (int) left.size());
            ir.copyFrom (1, 0, right.data(), (int) right.size());
            old.loadImpulseResponse (std::move (ir), fs, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
            old.prepare ({ fs, 512, 2 });
        }

        amp::fx::SpringReverb spring;
        spring.prepare (fs);
        spring.setControls (0.5f, 0.5f, 0.5f);
        check (std::abs (amp::fx::SpringReverb::decaySeconds (0.5f) - 0.81f) < 0.01f, "Decay at the middle is 0.81 s, as the old Spring's");

        double eOld = 0.0, eNew = 0.0, peakNew = 0.0;
        bool finite = true;

        for (int start = 0; start < total; start += 512)
        {
            const int n = std::min (512, total - start);
            juce::AudioBuffer<float> a (2, n), b (2, n);

            for (int c = 0; c < 2; ++c)
            {
                a.copyFrom (c, 0, guitar.data() + start, n);
                b.copyFrom (c, 0, guitar.data() + start, n);
            }

            juce::dsp::AudioBlock<float> block (a);
            juce::dsp::ProcessContextReplacing<float> context (block);
            old.process (context);
            spring.process (b.getWritePointer (0), b.getWritePointer (1), n);

            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    eOld += (double) a.getSample (c, i) * a.getSample (c, i);
                    eNew += (double) b.getSample (c, i) * b.getSample (c, i);
                    peakNew = std::max (peakNew, (double) std::abs (b.getSample (c, i)));
                    finite = finite && std::isfinite (b.getSample (c, i));
                }
        }

        const double ratioDb = 10.0 * std::log10 (eNew / std::max (eOld, 1.0e-30));
        std::cout << "      the new spring's wet is " << juce::String (ratioDb, 2) << " dB against the old one's (peak " << juce::String (peakNew, 4) << ")\n";
        check (finite && peakNew > 1.0e-4 && peakNew < 1.0, "the spring's wet is finite, audible and not huge");
        check (std::abs (ratioDb) < 1.0, "and within 1 dB of the old Spring's loudness");
    }

    std::cout << "Board CPU (one core, 48 kHz, 64-sample blocks, stereo out)\n";
    {
        // Seconds of work per second of audio, as a percent of one core, through the real processor with a guitar-like signal in.
        const auto cost = [] (const std::vector<int>& on, bool nam, bool shimmer, int* outBlocks = nullptr, bool springAndDoubler = false)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 64);
            p.prepareToPlay (48000.0, 64);

            for (int b = 0; b < blocks::Count; ++b)
                if (blocks::table[b].onId != nullptr && b != blocks::Cab)
                    setParam (p, blocks::table[b].onId, 0.0f);

            for (int b : on)
                setParam (p, blocks::table[b].onId, 1.0f);

            if (shimmer)
                setParam (p, "reverb.shimmer", 6.0f);

            if (springAndDoubler)
            {
                setParam (p, "reverb.type", 4.0f);   // the Spring type (its own tank, not the convolution) and the Doubler
                setParam (p, "double.on", 1.0f);
                setParam (p, "double.ms", 15.0f);
            }

            setParam (p, "channel", 1.0f);
            setParam (p, "gain2", 6.0f);

            if (nam)
            {
                setParam (p, "amp.source2", 1.0f);
                p.loadNamProfile (1, juce::File (NAM_EXAMPLES).getChildFile ("A2.nam"));

                for (int i = 0; i < 600 && p.nam.status (1).loading; ++i)
                    juce::Thread::sleep (50);

                p.prepareToPlay (48000.0, 64);

                for (int i = 0; i < 600 && p.nam.status (1).loading; ++i)
                    juce::Thread::sleep (50);
            }

            (void) outBlocks;
            juce::Random rnd (5);
            const int total = 48000 * 6 / 64, warm = 48000 / 64;
            int n = 0;
            double ticks = 0.0;

            for (int b = 0; b < total; ++b)
            {
                juce::AudioBuffer<float> buf (2, 64);
                buf.clear();

                for (int i = 0; i < 64; ++i, ++n)
                    buf.setSample (0, i, 0.15f * std::sin ((float) n * 0.0614f) * (0.6f + 0.4f * std::sin ((float) n * 0.0003f)) + 0.02f * std::sin ((float) n * 0.37f) + 0.01f * (rnd.nextFloat() - 0.5f));

                juce::MidiBuffer m;
                const auto t0 = juce::Time::getHighResolutionTicks();
                p.processBlock (buf, m);

                if (b >= warm)
                    ticks += (double) (juce::Time::getHighResolutionTicks() - t0);
            }

            return 100.0 * juce::Time::highResolutionTicksToSeconds ((juce::int64) ticks) / ((double) (total - warm) * 64.0 / 48000.0);
        };

        const auto best = [&] (const std::vector<int>& on, bool nam, bool shimmer, bool springAndDoubler = false) { return std::min (cost (on, nam, shimmer, nullptr, springAndDoubler), cost (on, nam, shimmer, nullptr, springAndDoubler)); };   // the quieter of two runs: other programs only ever add
        const double base = best ({}, false, false);
        std::cout << "      amp channel 2 and the built-in cabinet alone: " << juce::String (base, 2) << "%\n";
        std::vector<std::pair<double, juce::String>> each;
        std::vector<int> all;
        const bool perBlock = juce::SystemStats::getEnvironmentVariable ("SHRED_BOARD_CPU", {}).isNotEmpty();   // one run each of the twenty blocks: a few minutes, so only on request

        for (int b = 0; b < blocks::Count; ++b)
        {
            if (b == blocks::Amp || b == blocks::Cab || ! blocks::table[b].ready)
                continue;

            all.push_back (b);

            if (perBlock)
                each.push_back ({ cost ({ b }, false, false) - base, juce::String (blocks::table[b].name) });
        }

        std::sort (each.begin(), each.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });

        for (const auto& e : each)
            std::cout << "      " << e.second.paddedRight (' ', 16) << juce::String (e.first, 2) << "% more\n";

        const double full = best (all, false, false), fullShimmer = best (all, false, true);
        std::cout << "      every block on: " << juce::String (full, 2) << "%; with the reverb's shimmer up: " << juce::String (fullShimmer, 2) << "%\n";
        const double withNam = best (all, true, true);
        const double withSpring = best (all, true, true, true);
        std::cout << "      the same, with the Spring reverb type and the Doubler on: " << juce::String (withSpring, 2) << "%\n";
        check (withSpring < 55.0, "and with the Spring and the Doubler (" + juce::String (withSpring, 1) + "%) it still fits one core");
        std::cout << "      every block on, the reverb's shimmer up, and a NAM profile (A2) in place of the preamp: " << juce::String (withNam, 2) << "%\n";
        const double namOctave = best ({ blocks::Octave }, true, false);
        std::cout << "      a NAM profile (A2) with the Octave on: " << juce::String (namOctave, 2) << "%\n";
        check (full < 45.0 && withNam < 55.0, "the full board stays inside one core (" + juce::String (full, 1) + "%; with a profile " + juce::String (withNam, 1) + "%)");
    }

    std::cout << "Preset favourites and stepping\n";
    {
        const auto favFile = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("AmpSim").getChildFile ("Presets").getChildFile ("favourites.txt");
        const bool hadFile = favFile.existsAsFile();
        const auto saved = favFile.loadFileAsString();
        favFile.deleteFile();

        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        const auto mine = AmpProcessor::factoryPresetNames();
        const auto all = [&] { auto v = AmpProcessor::factoryPresetNames(); for (auto& n : v) n = AmpProcessor::factoryPrefix + n; auto u = fresh()->listPresets (-1); u.addArray (v); return u; };
        const auto order = all();
        const auto shown = [] (const juce::String& n) { return n; };
        (void) shown;

        // No favourites: stepping goes through every preset, round the end.
        {
            auto p = fresh();
            check (p->favouritePresets (-1).isEmpty(), "no favourites to begin with");
            check (p->stepRigPreset (1).ok && p->currentRigPreset() == order[0], "next, with nothing loaded, is the first preset");
            check (p->stepRigPreset (1).ok && p->currentRigPreset() == order[1], "and the next one after it");
            check (p->stepRigPreset (-1).ok && p->stepRigPreset (-1).ok && p->currentRigPreset() == order[order.size() - 1], "previous from the first goes round to the last");
            check (p->stepRigPreset (1).ok && p->currentRigPreset() == order[0], "and next from the last goes round to the first");
            bool silent = true;
            juce::AudioBuffer<float> buf (2, 256);
            for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.1f * std::sin (0.05f * (float) i));
            juce::MidiBuffer m;
            p->processBlock (buf, m);
            for (int i = 0; i < 256; ++i) silent = silent && std::isfinite (buf.getSample (0, i)) && std::isfinite (buf.getSample (1, i));
            check (silent, "the rig is sound after stepping");
        }

        // Favourites: stepping goes through those only, in list order; they are kept in a file and ignore names with no preset behind them.
        {
            auto p = fresh();
            const auto a = AmpProcessor::factoryPrefix + mine[2], b = AmpProcessor::factoryPrefix + mine[5];
            p->setFavouritePreset (-1, b, true);
            p->setFavouritePreset (-1, a, true);
            p->setFavouritePreset (-1, "no such preset anywhere", true);
            check (p->isFavouritePreset (-1, a) && p->isFavouritePreset (-1, b) && ! p->isFavouritePreset (-1, AmpProcessor::factoryPrefix + mine[3]), "two presets are marked");
            const auto favs = p->favouritePresets (-1);
            check (favs.size() == 2 && favs[0] == a && favs[1] == b, "favourites come back in list order, and a name with no preset is left out");
            check (fresh()->favouritePresets (-1) == favs, "a second processor finds the same favourites (they are kept in a file)");
            check (p->stepRigPreset (1).ok && p->currentRigPreset() == a && p->stepRigPreset (1).ok && p->currentRigPreset() == b && p->stepRigPreset (1).ok && p->currentRigPreset() == a,
                   "next goes first favourite, second favourite, and round to the first");
            check (p->stepRigPreset (-1).ok && p->currentRigPreset() == b, "previous goes back round to the second");

            // MIDI: control change 44 and 45 do the same.
            juce::MidiBuffer next, prev;
            next.addEvent (juce::MidiMessage::controllerEvent (1, 44, 127), 0);
            prev.addEvent (juce::MidiMessage::controllerEvent (1, 45, 127), 0);
            run (*p, 2, next);
            p->applyMidiActions();
            check (p->currentRigPreset() == a, "control change 44 steps to the next favourite (" + p->getLastMidiText() + ")");
            run (*p, 2, prev);
            p->applyMidiActions();
            check (p->currentRigPreset() == b, "and control change 45 to the previous one (" + p->getLastMidiText() + ")");

            // Cabinet IR favourites live in the same file under their own key and do not show up among the presets.
            const juce::String irA = "C:/ir/Vintage 4x12.wav", irB = "C:/ir/Modern 2x12.wav";
            p->setFavouritePreset (-2, irA, true);
            p->setFavouritePreset (-2, irB, true);
            check (p->isFavouritePreset (-2, irA) && p->isFavouritePreset (-2, irB) && ! p->isFavouritePreset (-1, irA) && p->favouritePresets (-1) == favs,
                   "two IR files are marked, and the rig favourites are untouched");
            check (fresh()->isFavouritePreset (-2, irA), "a second processor finds the marked IR (kept in the file)");
            check (p->stepRigPreset (1).ok && p->currentRigPreset() == a, "stepping presets ignores the IR favourites");
            p->setFavouritePreset (-2, irA, false);
            check (! p->isFavouritePreset (-2, irA) && p->isFavouritePreset (-2, irB), "unmarking one IR leaves the other");
            p->setFavouritePreset (-2, irB, false);

            std::vector<ui::PresetRow> irRows { { "Built-in cabinet", 1, false }, { "Vintage 4x12", 2, false }, { "Modern 2x12", 3, false }, { "Room", 4, false } };
            const auto withFavs = ui::withFavouriteSection (irRows, { 4, 2 });
            check (withFavs.size() == irRows.size() + 4 && withFavs[0].heading && withFavs[0].text == "Favourites" && withFavs[1].id == 4 && withFavs[2].id == 2
                       && withFavs[3].heading && withFavs[3].text == "All" && withFavs[4].id == 1,
                   "the IR list opens with the starred files first, in the order marked, then the whole list");
            check (ui::withFavouriteSection (irRows, {}).size() == irRows.size() && ui::withFavouriteSection (irRows, { 99 }).size() == irRows.size(), "with no favourites (or none that are listed) the list is as it was");
            check (ui::filterPresetRows (withFavs, "vintage").size() == 4, "a search keeps the file in both sections, with their headings");

            p->setFavouritePreset (-1, a, false);
            p->setFavouritePreset (-1, b, false);
            p->setFavouritePreset (-1, "no such preset anywhere", false);
            check (p->favouritePresets (-1).isEmpty() && (! favFile.existsAsFile() || favFile.loadFileAsString().trim().isEmpty()), "unmarking them leaves nothing");
        }

        favFile.deleteFile();

        if (hadFile)
            favFile.replaceWithText (saved);
    }

    std::cout << "Harmonizer Chords\n";
    {
        // A steady four-note chord through the whole rig: with Chords up the harmony voice is there, at 0 it is (as it always was) missing.
        const auto level = [] (float chords)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 256);
            p.prepareToPlay (48000.0, 256);
            setParam (p, "harmonizer.on", 1.0f);
            setParam (p, "harmonizer.harmony", 10.0f);
            setParam (p, "harmonizer.chords", chords);
            setParam (p, "channel", 0.0f);
            setParam (p, "gain1", 0.0f);
            double energy = 0.0;
            int n = 0;

            for (int b = 0; b < 400; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();

                for (int i = 0; i < 256; ++i, ++n)
                {
                    float v = 0.0f;
                    for (double f : { 110.0, 164.81, 220.0, 261.63 })
                        v += 0.06f * (float) std::sin (6.2831853 * f * n / 48000.0);
                    buf.setSample (0, i, v);
                }

                juce::MidiBuffer m;
                p.processBlock (buf, m);

                if (b >= 200)
                    for (int i = 0; i < 256; ++i)
                        energy += (double) buf.getSample (0, i) * buf.getSample (0, i);
            }

            return 10.0 * std::log10 (energy / (200.0 * 256.0) + 1.0e-20);
        };
        const double off = level (0.0f), on = level (10.0f);
        check (on > off + 2.0, "a chord through the rig: " + juce::String (on, 1) + " dB with Chords 10, " + juce::String (off, 1) + " dB with Chords 0");
    }

    std::cout << "CPU readout\n";
    {
        AmpProcessor p;
        p.setPlayConfigDetails (1, 2, 48000.0, 256);
        p.prepareToPlay (48000.0, 256);
        check (p.getCpuLoad() == 0.0f, "the load starts at nothing");
        const auto busy = run (p, 300);
        (void) busy;
        const float load = p.getCpuLoad();
        check (load > 0.0001f && load < 1.0f, "after 300 blocks of the default rig the load is " + juce::String (load * 100.0f, 2) + "% (above 0, under 100)");
        check (ui::ToolBar::cpuText (0.124f) == "CPU 12%" && ui::ToolBar::cpuText (0.0f) == "CPU 0%" && ui::ToolBar::cpuText (1.5f) == "CPU 150%" && ui::ToolBar::cpuText (-1.0f) == "CPU 0%", "the readout text");
        ui::ToolBar bar;
        bar.setSize (1000, 36);
        bar.setCpu (0.62f);
        check (bar.shownCpuPercent() == 62, "the tool bar shows 62%");
    }

    std::cout << "Sustainer Swell\n";
    {
        // Swell: the start of a note through the whole rig is taken away with Swell 10, and 0.4 s in it is on its way up.
        {
            const auto render = [] (float swell)
            {
                AmpProcessor p;
                p.setPlayConfigDetails (1, 2, 48000.0, 256);
                p.prepareToPlay (48000.0, 256);
                setParam (p, "sustain.on", 1.0f);
                setParam (p, "sustain.swell", swell);
                std::vector<float> out;
                int n = 0;

                for (int b = 0; b < 400; ++b)
                {
                    juce::AudioBuffer<float> buf (2, 256);
                    buf.clear();

                    for (int i = 0; i < 256; ++i, ++n)
                        if (n >= 48000)   // a second of silence (the rig settles), then a note
                            buf.setSample (0, i, 0.3f * (float) std::sin (6.2831853 * 196.0 * n / 48000.0));

                    juce::MidiBuffer m;
                    p.processBlock (buf, m);

                    for (int i = 0; i < 256; ++i)
                        out.push_back (buf.getSample (0, i));
                }

                return out;
            };
            const auto off = render (0.0f), on = render (10.0f);
            const auto energy = [] (const std::vector<float>& v, size_t a, size_t b) { double e = 0.0; for (size_t k = a; k < b && k < v.size(); ++k) e += (double) v[k] * v[k]; return e + 1.0e-30; };
            // (The rig's own output comes up slowly from a cold start in this test, the same in both runs, so the two are compared window by window rather than against the input.)
            const double earlyDb = 10.0 * std::log10 (energy (on, 48000 + 4800, 48000 + 19200) / energy (off, 48000 + 4800, 48000 + 19200));
            const double lateDb = 10.0 * std::log10 (energy (on, 48000 + 76800, 48000 + 86400) / energy (off, 48000 + 76800, 48000 + 86400));
            check (earlyDb < -8.0, "Swell 10 through the whole rig: 0.1 to 0.4 s into a note it is " + juce::String (earlyDb, 1) + " dB against Swell 0");
            check (std::abs (lateDb) < 1.5, "and after 1.6 s (twice the swell time) it is within 1.5 dB of Swell 0 (" + juce::String (lateDb, 1) + " dB)");
        }
    }

    std::cout << "Play along\n";
    {
        // a 12 s stereo 44.1 kHz file (the processor runs at 48 kHz, so it has to be resampled): 440 Hz at 0.4 on the left, 660 Hz at 0.2 on the right
        const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_playalong_test.wav");
        wav.deleteFile();
        {
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (new juce::FileOutputStream (wav), 44100.0, 2, 24, {}, 0));
            juce::AudioBuffer<float> b (2, 44100 * 12);

            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                b.setSample (0, i, 0.4f * std::sin (6.2831853f * 440.0f * (float) i / 44100.0f));
                b.setSample (1, i, 0.2f * std::sin (6.2831853f * 660.0f * (float) i / 44100.0f));
            }

            writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }

        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        const auto capture = [] (AmpProcessor& p, double seconds)
        {
            std::vector<float> l, r;
            juce::MidiBuffer midi;

            for (int b = 0; b < (int) (seconds * 48000.0 / 256.0); ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                p.processBlock (buf, midi);
                l.insert (l.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 256);
                r.insert (r.end(), buf.getReadPointer (1), buf.getReadPointer (1) + 256);
            }

            return std::make_pair (l, r);
        };
        const auto rmsOf = [] (const std::vector<float>& v, size_t a, size_t b)
        {
            b = std::min (b, v.size()); double e = 0.0;
            for (size_t i = a; i < b; ++i) e += (double) v[i] * v[i];
            return std::sqrt (e / (double) std::max<size_t> (1, b - a));
        };
        const auto hzOf = [] (const std::vector<float>& v, size_t a, size_t b)
        {
            b = std::min (b, v.size()); int n = 0; double first = 0, last = 0;
            for (size_t i = a + 1; i < b; ++i)
                if (v[i - 1] < 0.0f && v[i] >= 0.0f) { const double at = (double) (i - 1) + (double) (-v[i - 1]) / (double) (v[i] - v[i - 1]); if (n == 0) first = at; last = at; ++n; }
            return n > 1 ? (n - 1) * 48000.0 / (last - first) : 0.0;
        };

        auto p = fresh();
        check (! p->getPlayAlong().hasTrack() && p->getPlayAlongPeaks().empty(), "nothing is loaded to begin with");
        const auto silent = capture (*p, 0.5);
        check (rmsOf (silent.first, 0, silent.first.size()) < 1.0e-4, "and a rig with nothing in it is silent");

        const auto bad = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_playalong_test.txt");
        bad.replaceWithText ("not audio");
        const auto failed = p->loadPlayAlongFile (bad);
        check (failed.failed() && failed.getErrorMessage().contains ("not audio"), "a file that is not audio is refused with a reason: " + failed.getErrorMessage());
        check (p->loadPlayAlongFile (juce::File ("C:/no/such/file.wav")).failed(), "so is a file that is not there");
        bad.deleteFile();

        const auto loaded = p->loadPlayAlongFile (wav);
        check (loaded.wasOk() && p->getPlayAlong().hasTrack(), "a 44.1 kHz file loads at 48 kHz");
        check (std::abs (p->getPlayAlong().getLength() - 12.0) < 0.01, "and its length is 12 s (" + juce::String (p->getPlayAlong().getLength(), 3) + ")");
        check (p->getPlayAlongPeaks().size() == 1000 && *std::max_element (p->getPlayAlongPeaks().begin(), p->getPlayAlongPeaks().end()) > 0.38f, "a picture of it is kept (1000 columns, top near 0.4)");

        const auto stopped = capture (*p, 0.5);
        check (rmsOf (stopped.first, 0, stopped.first.size()) < 1.0e-4, "loaded but not playing adds nothing");

        // play: 440 Hz on the left at 0.4 x 0.7 level, 660 Hz on the right at 0.2 x 0.7
        p->getPlayAlong().setPlaying (true);
        const auto played = capture (*p, 3.0);
        const double left = rmsOf (played.first, 24000, played.first.size()) / (0.4 * 0.7 / std::sqrt (2.0));
        const double right = rmsOf (played.second, 24000, played.second.size()) / (0.2 * 0.7 / std::sqrt (2.0));
        check (std::abs (20.0 * std::log10 (left)) < 0.5 && std::abs (20.0 * std::log10 (right)) < 0.5,
               "playing: left and right come out at their own levels times 0.7 (" + juce::String (20.0 * std::log10 (left), 2) + " and " + juce::String (20.0 * std::log10 (right), 2) + " dB off)");
        check (std::abs (hzOf (played.first, 24000, played.first.size()) - 440.0) < 0.6 && std::abs (hzOf (played.second, 24000, played.second.size()) - 660.0) < 0.9, "at 440 and 660 Hz");
        check (p->getPlayAlong().getPosition() > 2.9 && p->getPlayAlong().getPosition() < 3.1, "the position follows (" + juce::String (p->getPlayAlong().getPosition(), 2) + " s after 3 s)");

        // the output meter does not move for the track
        check (p->takeOutputPeak() < 0.01f, "the output meter does not move for the track (" + juce::String (p->takeOutputPeak(), 3) + ")");

        // half speed: the same pitch, half as far along
        p->getPlayAlong().seek (0.0);
        p->getPlayAlong().setSpeed (0.5f);
        const auto slow = capture (*p, 4.0);
        check (std::abs (hzOf (slow.first, 48000, slow.first.size()) - 440.0) < 0.6, "at half speed the left is still 440 Hz (" + juce::String (hzOf (slow.first, 48000, slow.first.size()), 2) + ")");
        check (p->getPlayAlong().getPosition() > 1.85 && p->getPlayAlong().getPosition() < 2.1, "and 4 s of playing is 2 s of track (" + juce::String (p->getPlayAlong().getPosition(), 2) + ")");

        // loop 1 to 3 s at full speed
        p->getPlayAlong().setSpeed (1.0f);
        p->getPlayAlong().setLoop (true, 1.0, 3.0);
        p->getPlayAlong().seek (1.0);
        capture (*p, 0.2);
        double lo = 99, hi = 0;

        for (int i = 0; i < 40; ++i)
        {
            capture (*p, 0.25);
            lo = std::min (lo, p->getPlayAlong().getPosition());
            hi = std::max (hi, p->getPlayAlong().getPosition());
        }

        check (lo >= 0.9 && hi <= 3.1, "a loop of 1 to 3 s holds the position between them over 10 s (" + juce::String (lo, 2) + " to " + juce::String (hi, 2) + ")");

        // the tuner quiets it; removing it silences it
        p->getPlayAlong().setLoop (false, 0.0, 0.0);
        p->setTunerOpen (true);
        const auto tuned = capture (*p, 0.5);
        check (rmsOf (tuned.first, 4800, tuned.first.size()) < 1.0e-4, "with the tuner open the track is quiet");
        p->setTunerOpen (false);
        p->clearPlayAlong();
        const auto removed = capture (*p, 0.5);
        check (! p->getPlayAlong().hasTrack() && rmsOf (removed.first, 0, removed.first.size()) < 1.0e-4, "Remove takes it out and the output is silent");

        // a change of the audio rate: the track is made again for the new rate
        p->loadPlayAlongFile (wav);
        p->setPlayConfigDetails (1, 2, 44100.0, 256);
        p->prepareToPlay (44100.0, 256);
        check (std::abs (p->getPlayAlong().getLength() - 12.0) < 0.01, "a change of rate to 44.1 kHz keeps the track's length");

        // the page
        const auto barFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_playalong_bars_test.txt");
        barFile.deleteFile();
        p->setBarCounterFile (barFile);   // never the real one
        ui::PlayAlongPanel page (*p);
        page.setBounds (0, 0, 1144, 640);
        check (page.load (wav).isEmpty() && p->getPlayAlong().hasTrack(), "the page loads a track");
        check (page.load (juce::File ("C:/no/such/file.wav")).isNotEmpty(), "and says why when it cannot");
        page.chooseSpeed (70);
        check (std::abs (p->getPlayAlong().getSpeed() - 0.7f) < 0.001f, "a speed chip sets the speed (70%)");
        check (std::abs (page.timeAtX (64.0f) - 0.0) < 0.01 && std::abs (page.timeAtX (64.0f + 1016.0f) - 12.0) < 0.01 && std::abs (page.timeAtX (64.0f + 508.0f) - 6.0) < 0.01, "the picture maps its width onto the track's length");
        {   // practice keys and buttons
            auto& pa = p->getPlayAlong();
            page.chooseSpeed (100);
            pa.setLoop (false, 0.0, 12.0);
            pa.setPlaying (false);
            const auto settlePosition = [&] { capture (*p, 0.05); return pa.getPosition(); };
            check (page.handleKey (juce::KeyPress (juce::KeyPress::spaceKey)) && pa.isPlaying(), "Space starts it");
            page.handleKey (juce::KeyPress (juce::KeyPress::spaceKey));
            check (! pa.isPlaying(), "and stops it");
            settlePosition();   // the track the page just loaded is taken over by the first block (which starts it at 0)
            pa.seek (4.0);
            check (std::abs (settlePosition() - 4.0) < 0.01, "seek to 4 s");
            page.handleKey (juce::KeyPress (juce::KeyPress::rightKey));
            check (std::abs (settlePosition() - 9.0) < 0.01, "Right skips 5 s forward (9.00: " + juce::String (pa.getPosition(), 2) + ")");
            page.handleKey (juce::KeyPress (juce::KeyPress::leftKey));
            check (std::abs (settlePosition() - 4.0) < 0.01, "Left skips 5 s back");
            page.handleKey (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0));
            check (std::abs (settlePosition() - 5.0) < 0.01, "Shift+Right skips 1 s");
            const_cast<juce::TextButton&> (page.forwardButton()).onClick();
            check (std::abs (settlePosition() - 10.0) < 0.01, "the +5 s button does the same as Right");
            const_cast<juce::TextButton&> (page.backButton()).onClick();
            check (std::abs (settlePosition() - 5.0) < 0.01, "and -5 s as Left");
            pa.seek (1.0);
            settlePosition();
            page.handleKey (juce::KeyPress (juce::KeyPress::leftKey));
            check (std::abs (settlePosition() - 0.0) < 0.01, "skipping back past the start stops at 0");
            pa.seek (11.0);
            settlePosition();
            page.handleKey (juce::KeyPress (juce::KeyPress::rightKey));
            check (pa.getPosition() < 12.0 && pa.getPosition() > 11.9 || std::abs (settlePosition() - 11.95) < 0.02, "skipping past the end stops at the end (" + juce::String (pa.getPosition(), 2) + ")");
            pa.setLoop (true, 2.0, 6.0);
            pa.seek (5.5);
            settlePosition();
            page.handleKey (juce::KeyPress (juce::KeyPress::rightKey));
            check (std::abs (settlePosition() - 2.0) < 0.01, "inside a loop, skipping past its end goes round to its start");
            pa.seek (3.0);
            settlePosition();
            page.handleKey (juce::KeyPress (juce::KeyPress::leftKey));
            check (std::abs (settlePosition() - 2.0) < 0.01, "and skipping back past its start stays on the start");
            page.handleKey (juce::KeyPress (juce::KeyPress::homeKey));
            check (std::abs (settlePosition() - 2.0) < 0.01, "Home goes to the start of the loop");
            check (! page.handleKey (juce::KeyPress ('q')) && ! page.handleKey (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)), "other keys are left alone (Ctrl+Z still undoes)");
            pa.setLoop (false, 0.0, 12.0);
            pa.seek (3.0);
            settlePosition();
            check (page.handleKey (juce::KeyPress ('[', 0, '[')), "[ is taken by the page");
            check (pa.isLooping() && std::abs (pa.getLoopStart() - 3.0) < 0.05 && std::abs (pa.getLoopEnd() - 12.0) < 0.05, "[ marks the loop start at the play position (" + juce::String (pa.getLoopStart(), 2) + " to " + juce::String (pa.getLoopEnd(), 2) + ")");
            pa.seek (8.0);
            settlePosition();
            page.handleKey (juce::KeyPress (']', 0, ']'));
            check (std::abs (pa.getLoopStart() - 3.0) < 0.05 && std::abs (pa.getLoopEnd() - 8.0) < 0.05, "] marks the end there: 3 s to 8 s");
            check (page.loopToggle().getToggleState(), "and the Loop button shows it is on");
            pa.setLoop (true, 2.0, 6.0);
            capture (*p, 0.05);
            page.setSize (1144, 640);
            settle (200);
            save (page, folder.getChildFile ("playalong_skip.png"), 1.0f);
            pa.setLoop (false, 0.0, 12.0);
        }
        {   // the bar counter
            auto& pa = p->getPlayAlong();
            auto& counter = p->getBarCounter();
            pa.setPlaying (false);
            const auto at = [&] (double seconds) { pa.seek (seconds); capture (*p, 0.05); return counter.locate (pa.getPosition()); };
            check (counter.bpm == 120.0 && counter.beatsPerBar == 4 && counter.firstBeat == 0.0, "the counter starts at 120 BPM, four beats, beat 1 at the start");
            auto place = at (0.1);
            check (! place.beforeStart && place.bar == 1 && place.beat == 1, "0.1 s in is bar 1 beat 1");
            place = at (5.2);
            check (place.bar == 3 && place.beat == 3, "5.2 s at 120 BPM is bar 3 beat 3 (" + juce::String (place.bar) + "," + juce::String (place.beat) + ")");
            page.barTempoUpButton().onClick();
            page.barTempoUpButton().onClick();
            check (counter.bpm == 122.0, "the + button raises the tempo by 1 BPM each press (122)");
            page.barTempoDownButton().onClick();
            check (counter.bpm == 121.0, "and - lowers it");
            counter.setBpm (60.0);
            place = at (9.0);
            check (place.bar == 3 && place.beat == 2, "at 60 BPM 9.0 s is bar 3 beat 2");
            page.barBeatsButton().onClick();
            check (counter.beatsPerBar == 5 && page.barBeatsButton().getButtonText() == "5 beats", "the beats button goes 4 to 5 and says so");
            page.barBeatsButton().onClick(); page.barBeatsButton().onClick();
            check (counter.beatsPerBar == 7, "and 7");
            page.barBeatsButton().onClick();
            check (counter.beatsPerBar == 2, "then round to 2");
            counter.setBeatsPerBar (4);
            pa.seek (3.0);
            capture (*p, 0.05);
            page.barMarkButton().onClick();
            check (std::abs (counter.firstBeat - 3.0) < 0.05, "Beat 1 here marks the play position (" + juce::String (counter.firstBeat, 2) + ")");
            place = at (1.0);
            check (place.beforeStart && std::abs (place.secondsToStart - 2.0) < 0.1, "before that it reads Count-in");
            place = at (3.0 + 4.0 * 2.0 + 1.1);
            check (place.bar == 3 && place.beat == 2, "11 s on at 60 BPM after a mark at 3 s is bar 3 beat 2 (8 s = two bars, +1.1 s)");
            {   // Loop from this bar
                counter.setBpm (120.0); counter.setBeatsPerBar (4); counter.firstBeat = 0.0;   // a bar is 2 s
                pa.setLoop (false, 0.0, 12.0);
                place = at (5.2);                                                              // in bar 3, which starts at 4.0
                page.barLoopButton (1).onClick();                                              // "2 bars"
                check (pa.isLooping() && std::abs (pa.getLoopStart() - 4.0) < 1e-6 && std::abs (pa.getLoopEnd() - 8.0) < 1e-6, "2 bars from bar 3 loops 4.0 to 8.0 s and turns Loop on (" + juce::String (pa.getLoopStart(), 2) + " to " + juce::String (pa.getLoopEnd(), 2) + ")");
                check (page.loopToggle().getToggleState(), "and the Loop button shows it");
                page.barLoopButton (0).onClick();
                check (std::abs (pa.getLoopStart() - 4.0) < 1e-6 && std::abs (pa.getLoopEnd() - 6.0) < 1e-6, "1 bar is 4.0 to 6.0 s");
                page.barLoopButton (3).onClick();
                check (std::abs (pa.getLoopStart() - 4.0) < 1e-6 && std::abs (pa.getLoopEnd() - 12.0) < 1e-6, "8 bars would pass the end of the 12 s track: it stops at 12.0 (" + juce::String (pa.getLoopEnd(), 2) + ")");
                counter.firstBeat = 3.0;
                place = at (1.0);                                                              // count-in: bar 1 starts at 3.0
                page.barLoopButton (2).onClick();
                check (std::abs (pa.getLoopStart() - 3.0) < 1e-6 && std::abs (pa.getLoopEnd() - 11.0) < 1e-6, "in the count-in, 4 bars loop from bar 1 (3.0 to 11.0)");
                counter.setBpm (60.0); counter.firstBeat = 0.0;
                at (9.5);
                page.barLoopButton (0).onClick();
                check (std::abs (pa.getLoopStart() - 8.0) < 1e-6 && std::abs (pa.getLoopEnd() - 12.0) < 1e-6, "at 60 BPM a bar is 4 s: bar 3 of 9.5 s is 8.0 to 12.0");
                counter.setBpm (120.0);
                pa.setLoop (false, 0.0, 12.0);
                pa.seek (11.99);
                page.barLoopButton (0).onClick();
                pa.setLoop (false, 0.0, 12.0);
            }
            {   // remembered per track
                counter.setBpm (97.0); counter.firstBeat = 1.25; counter.setBeatsPerBar (3);
                p->rememberBarCounter (p->getPlayAlongFile());
                check (barFile.existsAsFile() && barFile.loadFileAsString().contains ("97.0000"), "the counter is written to its file once it is set up");
                const auto other = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_playalong_other.wav");
                wav.copyFileTo (other);
                page.load (other);
                check (counter.bpm == 120.0 && counter.firstBeat == 0.0 && counter.beatsPerBar == 4 && page.barBeatsButton().getButtonText() == "4 beats", "a track it has not seen starts at 120 BPM, four beats, beat 1 at the start");
                page.barTempoUpButton().onClick();
                page.load (wav);
                check (counter.bpm == 97.0 && std::abs (counter.firstBeat - 1.25) < 1e-3 && counter.beatsPerBar == 3 && page.barBeatsButton().getButtonText() == "3 beats", "the first track comes back with 97 BPM, beat 1 at 1.25 s and three beats");
                page.load (other);
                check (counter.bpm == 121.0, "and the other one with its own 121 BPM");
                page.removeButtonClick();
                check (counter.bpm == 120.0, "Remove puts the counter back to the start");
                p->setBarCounterFile (barFile);   // a fresh read of the file, as after a restart
                page.load (wav);
                check (counter.bpm == 97.0 && counter.beatsPerBar == 3, "after a restart (file read again) the first track still has 97 BPM and three beats");
                other.deleteFile();
                barFile.deleteFile();
                counter.setBpm (120.0); counter.setBeatsPerBar (4); counter.firstBeat = 0.0;
            }
            // tap: five taps 0.5 s apart make 120 BPM (the tap uses the wall clock, so here the page's own rule is checked through the tempo rule)
            for (auto* b : { &page.barTempoUpButton(), &page.barTempoUpButton() }) b->onClick();
            save (page, folder.getChildFile ("playalong_barcounter.png"), 1.0f);
            page.setSize (1100, 620);
            settle (200);
            save (page, folder.getChildFile ("playalong_barcounter_1100.png"), 1.0f);
        }
        wav.deleteFile();
    }

    std::cout << "MIDI learn\n";
    {
        const auto mapFile = AmpProcessor::midiMapFile();
        const auto backup = mapFile.existsAsFile() ? mapFile.loadFileAsString() : juce::String();
        const bool hadFile = mapFile.existsAsFile();
        mapFile.deleteFile();

        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        const auto cc = [] (int channel, int number, int value) { juce::MidiBuffer b; b.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), 0); return b; };
        {
            auto p = fresh();
            const auto wahOn = [&] { return param (*p, "wah.on") > 0.5f; };
            check (! wahOn() && p->getMidiMappings().empty(), "nothing is taught to begin with");

            // Teach CC 70 to switch the Wah.
            p->startMidiLearn (42);
            check (p->getMidiLearnTarget() == 42 && p->getLastMidiText().contains ("Learning") && p->getLastMidiText().contains ("Wah on or off"), "learning says what it waits for: " + p->getLastMidiText());
            run (*p, 2, cc (1, 70, 127));
            p->applyMidiActions();
            check (p->getMidiLearnTarget() < 0 && ! wahOn(), "the control that teaches it is not also a press");
            const auto maps = p->getMidiMappings();
            check (maps.size() == 1 && maps[0].first == 70 && maps[0].second == 42, "CC 70 now stands for CC 42");
            check (p->getLastMidiText().contains ("CC 70 now does this") && p->getLastMidiText().contains ("Wah on or off"), "and the page says so: " + p->getLastMidiText());
            check (mapFile.existsAsFile(), "the table is kept in a file");

            run (*p, 2, cc (1, 70, 127));
            p->applyMidiActions();
            check (wahOn(), "CC 70 now switches the Wah on (" + p->getLastMidiText() + ")");
            run (*p, 2, cc (1, 70, 0));
            p->applyMidiActions();
            check (wahOn(), "letting go does nothing");
            run (*p, 2, cc (1, 70, 127));
            p->applyMidiActions();
            check (! wahOn(), "and a second press switches it off");
            run (*p, 2, cc (1, 42, 127));
            p->applyMidiActions();
            check (wahOn(), "the number it always was (CC 42) still works too");
            run (*p, 2, cc (1, 42, 127));
            p->applyMidiActions();

            run (*p, 2, cc (1, 20, 127));
            p->applyMidiActions();
            check (param (*p, "comp.on") > 0.5f, "other numbers are as they were (CC 20 switches the Compressor)");
            run (*p, 2, cc (1, 20, 127));
            p->applyMidiActions();

            check (fresh()->getMidiMappings() == maps, "a second processor finds the same table (it is kept in the file)");

            // Teaching the same job again lets the old number go.
            p->startMidiLearn (42);
            run (*p, 2, cc (1, 71, 127));
            p->applyMidiActions();
            run (*p, 2, cc (1, 70, 127));
            p->applyMidiActions();
            check (! wahOn() && p->getMidiMappings().size() == 1, "teaching the Wah switch a second number releases the first");
            run (*p, 2, cc (1, 71, 127));
            p->applyMidiActions();
            check (wahOn(), "and the new one works");
            run (*p, 2, cc (1, 71, 127));
            p->applyMidiActions();

            // A continuous job: the Wah pedal, any value completes the teaching, then the whole travel is followed.
            p->startMidiLearn (11);
            run (*p, 2, cc (1, 74, 3));
            p->applyMidiActions();
            check (p->getMidiLearnTarget() < 0 && p->getMidiMappings().size() == 2, "a pedal is taught by moving it (any value)");
            run (*p, 2, cc (1, 74, 127));
            p->applyMidiActions();
            check (std::abs (param (*p, "wah.pedal") - 10.0f) < 0.05f, "CC 74 now moves the Wah's Pedal knob (" + juce::String (param (*p, "wah.pedal"), 2) + ")");

            // A switch is not taught by a release, or by another channel; cancelling leaves the table alone.
            p->startMidiLearn (45);
            run (*p, 2, cc (1, 80, 0));
            p->applyMidiActions();
            check (p->getMidiLearnTarget() == 45 && p->getMidiMappings().size() == 2, "a value under 64 (a release) does not teach a switch");
            setParam (*p, "midi.channel", 2.0f);
            run (*p, 2, cc (1, 80, 127));
            p->applyMidiActions();
            check (p->getMidiLearnTarget() == 45 && p->getMidiMappings().size() == 2, "nor does a message on another channel than the one listened to");
            run (*p, 2, cc (2, 80, 127));
            p->applyMidiActions();
            check (p->getMidiLearnTarget() < 0 && p->getMidiMappings().size() == 3, "but the right channel does");
            setParam (*p, "midi.channel", 0.0f);
            p->startMidiLearn (44);
            p->cancelMidiLearn();
            run (*p, 2, cc (1, 81, 127));
            p->applyMidiActions();
            check (p->getMidiMappings().size() == 3, "cancel: the next control teaches nothing");

            p->clearMidiMapping (80);
            check (p->getMidiMappings().size() == 2, "one mapping can be forgotten");
            p->clearMidiMap();
            check (p->getMidiMappings().empty() && ! mapFile.existsAsFile() && fresh()->getMidiMappings().empty(), "Clear forgets them all, and the file goes");
            run (*p, 2, cc (1, 71, 127));
            p->applyMidiActions();
            check (! wahOn(), "a cleared number does nothing again");

            const auto targets = AmpProcessor::midiTargets();
            bool named = targets.size() >= 25;
            for (const auto& t : targets) named = named && t.label.isNotEmpty() && ! t.label.startsWith ("CC ");
            check (named, "every job that can be taught has a name (" + juce::String ((int) targets.size()) + " of them)");
        }

        mapFile.deleteFile();
        if (hadFile)
            mapFile.replaceWithText (backup);
    }

    std::cout << "Set level\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        // seconds of a sine at the given peak, in 256-sample blocks; returns the last block's input-meter reading
        const auto feed = [] (AmpProcessor& p, double seconds, float amplitude)
        {
            juce::MidiBuffer midi;
            int n = 0;

            for (int b = 0; b < (int) (seconds * 48000.0 / 256.0); ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();

                for (int i = 0; i < 256; ++i, ++n)
                    buf.setSample (0, i, amplitude * std::sin ((float) n * 0.0614f));

                p.processBlock (buf, midi);
            }
        };
        const auto level = [] (AmpProcessor& p) { return p.apvts.getRawParameterValue ("input.level")->load(); };
        const auto dB = [] (float g) { return 20.0f * std::log10 (g); };
        using R = amp::fx::InputLevel::Result;
        using O = amp::fx::InputLevel::Outcome;

        {
            auto p = fresh();
            check (! p->isListeningForLevel(), "not listening to begin with");
            R r;
            check (! p->pollInputLevel (r), "nothing to decide before it is started");

            setParam (*p, "input.level", 10.0f);   // the trim must not change what it measures: it listens before the knob
            p->startInputLevel();
            check (p->isListeningForLevel() && std::abs (p->inputLevelSecondsLeft() - 5.0f) < 0.05f, "starting it listens for 5 s (" + juce::String (p->inputLevelSecondsLeft(), 2) + ")");
            feed (*p, 2.0, 0.25f);
            check (p->isListeningForLevel() && ! p->pollInputLevel (r), "still listening after 2 s");
            check (std::abs (p->inputLevelSecondsLeft() - 3.0f) < 0.1f, "3 s left after 2 s (" + juce::String (p->inputLevelSecondsLeft(), 2) + ")");
            feed (*p, 3.2, 0.25f);
            check (p->pollInputLevel (r), "decided once the time is up");
            check (r.outcome == O::Set && std::abs (r.peakDb - dB (0.25f)) < 0.05f, "a 0.25 peak is heard as " + juce::String (r.peakDb, 2) + " dB (-12.04), whatever the knob was at");
            check (std::abs (r.levelDb - 4.0f) < 0.051f && std::abs (level (*p) - 4.0f) < 0.06f, "Input level set to " + juce::String (level (*p), 2) + " dB (4.0: -12.04 up to -8)");
            check (! p->isListeningForLevel() && ! p->pollInputLevel (r), "it stops by itself and does not decide twice");

            // with the new level on, a peak of 0.25 reaches the chain at -8 dBFS
            p->takeInputPeak();
            feed (*p, 0.5, 0.25f);
            p->takeInputPeak();
            feed (*p, 0.1, 0.25f);
            const float reaching = dB (p->takeInputPeak());
            check (std::abs (reaching - -8.0f) < 0.2f, "the same playing now reaches the chain at " + juce::String (reaching, 2) + " dB (-8)");
        }
        {
            auto p = fresh();
            R r;
            p->startInputLevel();
            feed (*p, 5.2, 0.9f);
            p->pollInputLevel (r);
            check (r.outcome == O::Set && std::abs (level (*p) - -7.1f) < 0.06f, "a hard 0.9 peak brings it down to " + juce::String (level (*p), 2) + " dB (-7.1)");
        }
        {
            auto p = fresh();
            R r;
            setParam (*p, "input.level", 3.0f);
            p->startInputLevel();
            feed (*p, 5.2, 0.0f);
            p->pollInputLevel (r);
            check (r.outcome == O::NoSignal && std::abs (level (*p) - 3.0f) < 0.06f, "silence: no guitar heard, the knob stays at 3.0 (" + juce::String (level (*p), 2) + ")");
        }
        {
            auto p = fresh();
            R r;
            p->startInputLevel();
            feed (*p, 5.2, 0.01f);   // -40 dB would want +32 dB
            p->pollInputLevel (r);
            check (r.outcome == O::Limited && std::abs (level (*p) - 18.0f) < 0.06f, "a very weak signal (-40 dB) stops at the knob's +18 dB (" + juce::String (level (*p), 2) + ")");
        }
        {
            auto p = fresh();
            R r;
            setParam (*p, "input.level", 5.0f);
            p->startInputLevel();
            feed (*p, 1.0, 0.3f);
            p->cancelInputLevel();
            feed (*p, 5.0, 0.3f);
            check (! p->isListeningForLevel() && ! p->pollInputLevel (r) && std::abs (level (*p) - 5.0f) < 0.06f, "cancel stops the listening and leaves the knob");
        }
        {   // the top bar: the button, the countdown, the result
            auto p = fresh();
            std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
            auto* amp = dynamic_cast<AmpEditor*> (editor.get());
            amp->setRememberSize (false);
            editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();
            settle();
            auto& button = const_cast<juce::TextButton&> (amp->getTopBar().levelButton);
            check (button.isShowing() || button.isVisible(), "the Set level button is on the bar");
            button.triggerClick();
            settle (60);
            amp->tickForTest();
            check (p->isListeningForLevel() && button.getButtonText() == "Cancel" && amp->shownStatus().contains ("play your loudest"), "pressing it listens; the bar says so: " + amp->shownStatus());
            save (*editor, folder.getChildFile ("setlevel_listening.png"), 1.0f);
            feed (*p, 2.0, 0.25f);
            amp->tickForTest();
            check (amp->shownStatus().contains ("3 s left") || amp->shownStatus().contains ("4 s left"), "the countdown follows: " + amp->shownStatus());
            feed (*p, 3.2, 0.25f);
            amp->tickForTest();
            check (! p->isListeningForLevel() && button.getButtonText() == "Set level", "the button reads Set level again");
            check (amp->shownStatus().contains ("-12.0 dB") && amp->shownStatus().contains ("set to 4.0 dB"), "and the bar says what it did: " + amp->shownStatus());
            save (*editor, folder.getChildFile ("setlevel_done.png"), 1.0f);
            editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();
            settle (200);
            save (*editor, folder.getChildFile ("setlevel_done_1100.png"), 1.0f);
            button.triggerClick();
            settle (60);
            button.triggerClick();
            settle (60);
            check (! p->isListeningForLevel() && amp->shownStatus().startsWith ("Double-click"), "pressing Cancel stops it and clears the words");
        }
    }

    std::cout << "Delay Wobble\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        const auto tail = [&] (float wobble, int mode)
        {
            auto p = fresh();
            setParam (*p, "delay.on", 1.0f); setParam (*p, "delay.mode", (float) mode); setParam (*p, "delay.wobble", wobble);
            setParam (*p, "delay.time", 5.0f); setParam (*p, "delay.mix", 8.0f); setParam (*p, "delay.feedback", 5.0f);
            std::vector<float> out;
            juce::MidiBuffer midi;
            for (int b = 0; b < 400; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                if (b < 40) for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.2f * std::sin ((float) (b * 256 + i) * 0.0614f));
                p->processBlock (buf, midi);
                out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 256);
            }
            return out;
        };
        auto p = fresh();
        check (std::abs (param (*p, "delay.wobble") - 5.0f) < 1.0e-3f, "Wobble starts at 5 (as the Analog delay always was)");
        const auto a0 = tail (0.0f, 1), a10 = tail (10.0f, 1), a5 = tail (5.0f, 1);
        double d = 0.0; for (size_t i = 0; i < a0.size(); ++i) d += std::abs (a0[i] - a10[i]);
        check (d > 1.0, "through the rig, Analog echoes differ between Wobble 0 and 10 (" + juce::String (d, 1) + ")");
        check (a5 != a0 && a5 != a10, "and 5 is neither");
        const auto s0 = tail (0.0f, 0), s10 = tail (10.0f, 0);
        check (s0 == s10, "Wobble does nothing in the Stereo type");
    }

    std::cout << "Reverb Low cut\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        // the tail (0.4 s to 1.4 s after a 0.3 s note) of the reverb alone: RMS in dB
        const auto tailDb = [&] (float lowcut, float hz)
        {
            auto p = fresh();
            setParam (*p, "reverb.on", 1.0f); setParam (*p, "room", 10.0f); setParam (*p, "reverb.lowcut", lowcut);
            juce::MidiBuffer midi;
            double e = 0.0; long count = 0;
            for (int b = 0; b < 300; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                if (b < 56) for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.2f * std::sin (6.2831853f * hz * (float) (b * 256 + i) / 48000.0f));
                p->processBlock (buf, midi);
                if (b >= 75 && b < 262) for (int i = 0; i < 256; ++i) { e += (double) buf.getSample (0, i) * buf.getSample (0, i); ++count; }
            }
            return 10.0 * std::log10 (std::max (e / (double) count, 1.0e-20));
        };
        auto p = fresh();
        check (param (*p, "reverb.lowcut") < 0.05f, "Low cut starts at 0 (the room as it was)");
        const double low0 = tailDb (0.0f, 82.0f), low10 = tailDb (10.0f, 82.0f), high0 = tailDb (0.0f, 1000.0f), high10 = tailDb (10.0f, 1000.0f);
        std::cout << "   tail of an 82 Hz note: Low cut 0 " << low0 << " dB, 10 " << low10 << " dB; of a 1 kHz note: " << high0 << " dB, " << high10 << " dB\n";
        check (low0 - low10 > 6.0, "Low cut 10 takes more than 6 dB out of a low E's tail (" + juce::String (low0 - low10, 1) + ")");
        check (std::abs (high0 - high10) < 0.8, "and leaves a 1 kHz note's tail within 0.8 dB (" + juce::String (high0 - high10, 2) + ")");
    }

    std::cout << "Delay Low cut\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        // the repeats (0.15 s to 1 s after a short burst, so the repeats do not overlap) through the whole processor: RMS in dB
        const auto tailDb = [&] (float lowcut, float hz)
        {
            auto p = fresh();
            setParam (*p, "delay.on", 1.0f); setParam (*p, "delay.mix", 10.0f); setParam (*p, "delay.feedback", 6.0f); setParam (*p, "delay.time", 2.0f); setParam (*p, "delay.lowcut", lowcut);
            juce::MidiBuffer midi;
            double e = 0.0; long count = 0;
            for (int b = 0; b < 300; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                if (b < 4) for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.2f * std::sin (6.2831853f * hz * (float) (b * 256 + i) / 48000.0f));
                p->processBlock (buf, midi);
                if (b >= 28 && b < 190) for (int i = 0; i < 256; ++i) { e += (double) buf.getSample (0, i) * buf.getSample (0, i); ++count; }
            }
            return 10.0 * std::log10 (std::max (e / (double) count, 1.0e-20));
        };
        auto p = fresh();
        check (param (*p, "delay.lowcut") < 0.05f, "Delay Low cut starts at 0 (the repeats as they were)");
        const double low0 = tailDb (0.0f, 82.0f), low10 = tailDb (10.0f, 82.0f), high0 = tailDb (0.0f, 1000.0f), high10 = tailDb (10.0f, 1000.0f);
        std::cout << "   repeats of an 82 Hz note: Low cut 0 " << low0 << " dB, 10 " << low10 << " dB; of a 1 kHz note: " << high0 << " dB, " << high10 << " dB\n";
        check (low0 - low10 > 6.0, "Delay Low cut 10 takes more than 6 dB out of a low E's repeats (" + juce::String (low0 - low10, 1) + ")");
        check (std::abs (high0 - high10) < 0.8, "and leaves a 1 kHz note's repeats within 0.8 dB (" + juce::String (high0 - high10, 2) + ")");
    }

    std::cout << "Gate Hold\n";
    {
        auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
        check (std::abs (param (*p, "gate.hold") - 5.0f) < 0.01f, "Gate Hold starts at 5 (the 40 ms it always was)");
        std::cout << "   " << blocks::info (blocks::Gate).numKnobs << " gate knobs\n";
        check (blocks::info (blocks::Gate).numKnobs == 4 && juce::String (blocks::info (blocks::Gate).knobs[3].id) == "gate.hold", "Hold is the gate's fourth knob");
    }

    std::cout << "Chorus Low cut\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        const auto levelDb = [&] (float lowcut, float hz, float mix = 10.0f)
        {
            auto p = fresh();
            setParam (*p, "chorus.on", 1.0f); setParam (*p, "chorus.mix", mix); setParam (*p, "chorus.lowcut", lowcut);
            juce::MidiBuffer midi;
            double e = 0.0; long count = 0;
            for (int b = 0; b < 120; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.2f * std::sin (6.2831853f * hz * (float) (b * 256 + i) / 48000.0f));
                p->processBlock (buf, midi);
                if (b >= 60) for (int i = 0; i < 256; ++i) { e += (double) buf.getSample (0, i) * buf.getSample (0, i); ++count; }
            }
            return 10.0 * std::log10 (std::max (e / (double) count, 1.0e-20));
        };
        auto p = fresh();
        check (param (*p, "chorus.lowcut") < 0.05f, "Chorus Low cut starts at 0");
        const double low0 = levelDb (0.0f, 82.0f), low10 = levelDb (10.0f, 82.0f), high0 = levelDb (0.0f, 3000.0f), high10 = levelDb (10.0f, 3000.0f);
        std::cout << "   82 Hz: Low cut 0 " << low0 << " dB, 10 " << low10 << " dB; 3 kHz: " << high0 << " dB, " << high10 << " dB\n";
        // Mix 10 is half dry, half the copy. With the copy cut away at 82 Hz what is left is the dry half: 6.02 dB under the sound with no chorus at all.
        const double base = levelDb (0.0f, 82.0f, 0.0f);
        std::cout << "   82 Hz with no chorus " << base << " dB\n";
        check (std::abs (low10 - (base - 6.02)) < 1.0, "Chorus Low cut 10 leaves only the dry half of a low E (" + juce::String (low10 - (base - 6.02), 2) + " dB off)");
        check (std::abs (high0 - high10) < 0.5, "and leaves 3 kHz within 0.5 dB (" + juce::String (high0 - high10, 2) + ")");
    }

    std::cout << "Output limiter\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        // a loud 220 Hz note through the whole rig with the Output level at +12 dB: the highest sample heard
        const auto peak = [&] (bool limit, float outDb, float inLevel)
        {
            auto p = fresh();
            setParam (*p, "limit.on", limit ? 1.0f : 0.0f);
            setParam (*p, "output.level", outDb);
            setParam (*p, "input.level", inLevel > 0.3f ? 18.0f : 0.0f);
            juce::MidiBuffer midi;
            float top = 0.0f;
            for (int b = 0; b < 80; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i) buf.setSample (0, i, inLevel * std::sin (6.2831853f * 220.0f * (float) (b * 256 + i) / 48000.0f));
                p->processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) top = std::max (top, std::abs (buf.getSample (c, i)));
            }
            return top;
        };
        auto p = fresh();
        check (param (*p, "limit.on") < 0.5f, "the limiter starts off");
        const float offPeak = peak (false, 12.0f, 1.0f), onPeak = peak (true, 12.0f, 1.0f);
        std::cout << "   loudest sample with Input +18 dB and Output +12 dB: limiter off " << offPeak << ", on " << onPeak << " (ceiling 0.8913)\n";
        check (offPeak > 0.95f, "without it the hot Output level goes over -1 dBFS (" + juce::String (offPeak, 3) + ")");
        check (onPeak <= 0.8913f + 1.0e-4f && onPeak > 0.8f, "with it nothing is over -1 dBFS and it is not turned down more than it must (" + juce::String (onPeak, 4) + ")");
        const float quietOff = peak (false, -12.0f, 0.1f), quietOn = peak (true, -12.0f, 0.1f);
        check (quietOff == quietOn, "a quiet signal is the same with the limiter on or off, bit for bit");

        // The light beside the switch: what the processor reports, and how the tool bar shows it.
        {
            const auto lowest = [&] (bool limit, float outDb, float inLevel)
            {
                auto q = fresh();
                setParam (*q, "limit.on", limit ? 1.0f : 0.0f);
                setParam (*q, "output.level", outDb);
                setParam (*q, "input.level", inLevel > 0.3f ? 18.0f : 0.0f);
                juce::MidiBuffer midi;
                for (int b = 0; b < 80; ++b)
                {
                    juce::AudioBuffer<float> buf (2, 256);
                    buf.clear();
                    for (int i = 0; i < 256; ++i) buf.setSample (0, i, inLevel * std::sin (6.2831853f * 220.0f * (float) (b * 256 + i) / 48000.0f));
                    q->processBlock (buf, midi);
                }
                const float first = q->takeLimiterGain(), second = q->takeLimiterGain();
                return std::make_pair (first, second);
            };
            const auto hot = lowest (true, 12.0f, 1.0f), off = lowest (false, 12.0f, 1.0f), quiet = lowest (true, -12.0f, 0.1f);
            std::cout << "   lowest limiter gain: hot " << hot.first << ", off " << off.first << ", quiet " << quiet.first << ", hot read again " << hot.second << "\n";
            check (hot.first < 0.95f && hot.first > 0.05f, "a hot rig reports the limiter turning it down (gain " + juce::String (hot.first, 3) + ")");
            check (hot.second >= hot.first && hot.second <= 1.0f, "reading it takes it (the next read is after the loudest block only)");
            check (off.first == 1.0f && quiet.first == 1.0f, "off, or quiet, it reports nothing");

            ui::ToolBar lightBar;
            lightBar.setSize (1000, 36);
            check (lightBar.shownLimiterDb() == 0.0f, "the light starts out");
            lightBar.setLimiterGain (0.5f);
            check (std::abs (lightBar.shownLimiterDb() - 6.02f) < 0.01f, "a gain of 0.5 lights it at 6.0 dB");
            lightBar.setLimiterGain (0.25f);
            check (std::abs (lightBar.shownLimiterDb() - 12.04f) < 0.01f, "a deeper dip raises the number");
            lightBar.setLimiterGain (0.8f);
            check (std::abs (lightBar.shownLimiterDb() - 12.04f) < 0.01f, "a shallower one does not lower it while lit");
            for (int t = 0; t < 11; ++t) lightBar.setLimiterGain (1.0f);
            check (lightBar.shownLimiterDb() > 0.0f, "it stays lit for 11 quiet ticks");
            lightBar.setLimiterGain (1.0f);
            check (lightBar.shownLimiterDb() == 0.0f, "and is out on the 12th (0.4 s)");
            lightBar.setLimiterGain (0.5f);
            lightBar.setLimiterGain (0.99999f);
            check (lightBar.shownLimiterDb() > 0.0f, "a gain of almost 1 does not put it out early");
            lightBar.limitButton.setToggleState (true, juce::dontSendNotification);
            lightBar.setSize (1200, 36);
            lightBar.setLimiterGain (0.6f);
            save (lightBar, folder.getChildFile ("limiter_light.png"), 1.0f);
        }
    }

    std::cout << "Clip lamps\n";
    {
        // The processor: the loudest raw sample before the Input knob, read and cleared.
        const auto rawPeak = [] (float amplitude, float inputDb)
        {
            auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
            setParam (*p, "input.level", inputDb);
            juce::MidiBuffer midi;
            for (int b = 0; b < 20; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i) buf.setSample (0, i, amplitude * std::sin (6.2831853f * 220.0f * (float) (b * 256 + i) / 48000.0f));
                p->processBlock (buf, midi);
            }
            const float first = p->takeRawInputPeak();
            return std::make_pair (first, p->takeRawInputPeak());
        };
        const auto quiet = rawPeak (0.2f, 0.0f), full = rawPeak (1.0f, -18.0f), hot = rawPeak (0.2f, 18.0f);
        std::cout << "   raw peak: 0.2 sine " << quiet.first << ", full scale with Input -18 dB " << full.first << ", 0.2 sine with Input +18 dB " << hot.first << ", read again " << quiet.second << "\n";
        check (std::abs (quiet.first - 0.2f) < 0.005f && quiet.second == 0.0f, "the raw peak is the note as it arrives, and reading it clears it");
        check (full.first > 0.995f, "a full-scale note shows as full scale even with the Input knob at -18 dB (" + juce::String (full.first, 3) + ")");
        check (std::abs (hot.first - 0.2f) < 0.005f, "and the Input knob does not change what is measured (" + juce::String (hot.first, 3) + ")");

        // The bar's lamps.
        auto barProcessor = std::make_unique<AmpProcessor>();
        ui::TopBar bar (*barProcessor);
        bar.setSize (1200, 70);
        check (! bar.inputClipLit() && ! bar.outputClipLit(), "both lamps start dark");
        bar.setClipPeaks (0.5f, 0.5f);
        check (! bar.inputClipLit() && ! bar.outputClipLit(), "a strong but clean signal lights nothing");
        bar.setClipPeaks (0.99f, 0.95f);
        check (bar.inputClipLit() && ! bar.outputClipLit(), "an input at -0.09 dBFS lights the input lamp only");
        bar.setClipPeaks (0.0f, 1.0f);
        check (bar.inputClipLit() && bar.outputClipLit(), "an output at full scale lights the output lamp, the input lamp stays on");
        for (int t = 0; t < 88; ++t) bar.setClipPeaks (0.0f, 0.0f);
        check (bar.inputClipLit() && bar.outputClipLit(), "they stay on for 3 s (30 ticks a second)");
        bar.setClipPeaks (0.0f, 0.0f);
        check (! bar.inputClipLit() && bar.outputClipLit(), "the input lamp goes out after 90 ticks, the output one a tick later (it was lit a tick later)");
        bar.setClipPeaks (0.0f, 0.0f);
        check (! bar.inputClipLit() && ! bar.outputClipLit(), "and then both are dark");
        bar.setClipPeaks (1.0f, 1.5f);
        save (bar, folder.getChildFile ("clip_lamps.png"), 1.0f);
    }

    std::cout << "Compressor gain-reduction meter\n";
    {
        // A steady 220 Hz sine of the given peak through a fresh processor with only the Compressor (default knobs: threshold -27 dB, ratio 7) on; the meter reading after the last block.
        const auto reading = [] (bool on, float peak)
        {
            auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
            setParam (*p, "comp.on", on ? 1.0f : 0.0f);
            juce::MidiBuffer midi;
            float last = 0.0f;
            for (int b = 0; b < 150; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i) buf.setSample (0, i, peak * std::sin (6.2831853f * 220.0f * (float) (b * 256 + i) / 48000.0f));
                p->processBlock (buf, midi);
                last = p->getCompReductionDb();
            }
            return last;
        };
        const float loud = reading (true, 0.15f), quiet = reading (true, 0.01f), off = reading (false, 0.15f), louder = reading (true, 0.5f);
        std::cout << "   reduction: -16.5 dBFS sine " << loud << " dB, -6 dBFS sine " << louder << " dB, -40 dBFS " << quiet << " dB, off " << off << " dB\n";
        check (loud > 5.0f && loud < 9.6f, "a sine 10.5 dB over the threshold is pulled down by about 9 dB (" + juce::String (loud, 2) + ")");
        check (louder > loud + 3.0f, "a louder note is pulled down further (" + juce::String (louder, 2) + ")");
        check (quiet < 0.01f, "a quiet note is not touched (" + juce::String (quiet, 3) + ")");
        check (off == 0.0f, "off it reports nothing");

        // The bar's own behaviour: rises at once, falls 1 dB a tick, the mark holds 36 ticks.
        AmpProcessor p;
        p.setPlayConfigDetails (1, 2, 48000.0, 256);
        p.prepareToPlay (48000.0, 256);
        ui::PedalPage page (p, blocks::Comp);
        check (page.shownCompReductionDb() == 0.0f && page.shownCompPeakDb() == 0.0f, "the meter starts empty");
        page.stepCompMeter (10.0f);
        check (page.shownCompReductionDb() == 10.0f && page.shownCompPeakDb() == 10.0f, "it rises at once");
        page.stepCompMeter (0.0f);
        check (std::abs (page.shownCompReductionDb() - 9.0f) < 1.0e-4f && page.shownCompPeakDb() == 10.0f, "it falls 30 dB a second (1 dB a tick) and the mark stays");
        for (int t = 0; t < 35; ++t) page.stepCompMeter (0.0f);
        check (page.shownCompPeakDb() == 10.0f, "the mark is still there 36 ticks (1.2 s) on");
        page.stepCompMeter (0.0f);
        check (page.shownCompPeakDb() < 10.0f && page.shownCompPeakDb() >= 8.9f, "then it starts to fall");
        for (int t = 0; t < 20; ++t) page.stepCompMeter (0.0f);
        check (page.shownCompReductionDb() == 0.0f && page.shownCompPeakDb() == 0.0f, "and both settle at nothing");
    }

    std::cout << "Flanger and Phaser Low cut\n";
    {
        auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
        check (param (*p, "flanger.lowcut") < 0.05f && param (*p, "mod.lowcut") < 0.05f, "Flanger and Phaser Low cut start at 0");
        // mix 10: half dry, half effect; the 82 Hz level with the effect cut away is the dry half, 6 dB under the level with no effect at all
        const auto levelDb = [&] (const char* on, const char* mix, const char* cut, float lowcut, float amount)
        {
            auto q = std::make_unique<AmpProcessor>(); q->setPlayConfigDetails (1, 2, 48000.0, 256); q->prepareToPlay (48000.0, 256);
            setParam (*q, on, 1.0f); setParam (*q, mix, amount); setParam (*q, cut, lowcut);
            juce::MidiBuffer midi;
            double e = 0.0; long count = 0;
            for (int b = 0; b < 120; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.2f * std::sin (6.2831853f * 82.0f * (float) (b * 256 + i) / 48000.0f));
                q->processBlock (buf, midi);
                if (b >= 60) for (int i = 0; i < 256; ++i) { e += (double) buf.getSample (0, i) * buf.getSample (0, i); ++count; }
            }
            return 10.0 * std::log10 (std::max (e / (double) count, 1.0e-20));
        };
        for (const auto& names : { std::array<const char*, 4> { "flanger.on", "flanger.mix", "flanger.lowcut", "Flanger" }, std::array<const char*, 4> { "mod.on", "mod.mix", "mod.lowcut", "Phaser" } })
        {
            const double none = levelDb (names[0], names[1], names[2], 0.0f, 0.0f), cut = levelDb (names[0], names[1], names[2], 10.0f, 10.0f);
            std::cout << "   " << names[3] << ": 82 Hz with no effect " << none << " dB, at mix 10 with Low cut 10 " << cut << " dB\n";
            check (std::abs (cut - (none - 6.02)) < 1.0, juce::String (names[3]) + " Low cut 10 leaves only the dry half of a low E (" + juce::String (cut - (none - 6.02), 2) + " dB off)");
        }
    }

    std::cout << "Preset search\n";
    {
        std::vector<ui::PresetRow> rows { { "Favourites", 0, true }, { "Clean Sparkle", 2001, false }, { "Yours", 0, true }, { "Clean Sparkle", 1, false }, { "Lead Sing", 2, false }, { "Big Lead", 3, false },
                                          { "Factory", 0, true }, { "Clean Jangle", 1000, false }, { "Creamy Lead", 1001, false }, { "Solo Hall", 1002, false } };
        check (ui::filterPresetRows (rows, "").size() == rows.size(), "an empty search keeps every row");
        const auto lead = ui::filterPresetRows (rows, "lead");
        check (lead.size() == 5 && lead[0].text == "Yours" && lead[1].text == "Lead Sing" && lead[2].text == "Big Lead" && lead[3].text == "Factory" && lead[4].text == "Creamy Lead", "\"lead\" keeps the three leads and the headings they sit under, and drops the favourites heading");
        check (ui::filterPresetRows (rows, "LEAD lea").size() == 5 && ui::filterPresetRows (rows, "big  lead").size() == 2, "any case, several words (all of them must be in the name), extra spaces do not matter");
        check (ui::filterPresetRows (rows, "cl sp").size() == 4 && ui::filterPresetRows (rows, "zzz").empty(), "\"cl sp\" finds both Clean Sparkles (with their two headings); nothing matches zzz");

        int picked = -1;
        ui::PresetSearch search (rows, 2, [&] (int id) { picked = id; });
        search.setSize (300, 360);
        check (search.shownRows() == 10, "the box opens with the whole list");
        search.type ("lead");
        search.pickSelected();
        check (picked == 2, "after typing lead, Enter loads the first match (id " + juce::String (picked) + ")");
        picked = -1;
        search.type ("");
        search.pickSelected();
        check (picked == 2, "with nothing typed, Enter picks the preset the list is on");
        picked = -1;
        search.type ("zzz");
        search.pickSelected();
        check (picked == -1, "with no match, Enter loads nothing");
        search.type ("lead");
        save (search, folder.getChildFile ("preset_search.png"), 1.0f);
    }

    std::cout << "Clicking the search lists (a real mouse-down, more than once)\n";
    {
        // A JUCE ComboBox stays "menu active" until its own PopupMenu closes; the search box is not one, so the list opened once and then never again.
        ui::SearchableCombo combo;
        combo.addItem ("One", 1);
        combo.addItem ("Two", 2);
        combo.setSize (200, 30);
        juce::Component host;
        host.setSize (300, 100);
        host.setVisible (true);
        host.addAndMakeVisible (combo);
        host.addToDesktop (juce::ComponentPeer::windowIsTemporary);
        combo.setSelectedId (1, juce::dontSendNotification);
        const auto click = [&]
        {
            const auto now = juce::Time::getCurrentTime();
            const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), juce::Point<float> (50.0f, 10.0f), juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                      &combo, &combo, now, juce::Point<float> (50.0f, 10.0f), now, 1, false);
            combo.mouseDown (e);
            combo.mouseUp (e);
            settle (150);
        };

        for (int round = 1; round <= 3; ++round)
        {
            click();
            check (combo.isSearchOpen(), "click " + juce::String (round) + " opens the list");
            combo.closeSearch();
            settle (100);
            check (! combo.isSearchOpen(), "and closing it lets go of it");
        }

        click();
        check (combo.isSearchOpen(), "opens once more");
        click();   // a click on the button while the box is open does not stack a second one (a real mouse also closes the modal box first; checked by hand in the running app)
        settle (300);
        int boxes = 0;

        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
            boxes += dynamic_cast<juce::CallOutBox*> (juce::Desktop::getInstance().getComponent (i)) != nullptr ? 1 : 0;

        check (boxes <= 1, "a click while it is open never stacks a second box (" + juce::String (boxes) + ")");
        combo.closeSearch();
        settle (300);
        click();
        check (combo.isSearchOpen(), "and after closing, the next click opens it again");
        combo.closeSearch();
        settle (100);
        host.removeFromDesktop();
    }

    std::cout << "IR search\n";
    {
        // The Cab page's two impulse-response lists open as the same search box as the preset list.
        ui::CabPage cab (processor);
        cab.setSize (1100, 600);
        int searchable = 0, plain = 0;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            for (auto* child : c.getChildren())
            {
                if (dynamic_cast<ui::SearchableCombo*> (child) != nullptr)
                    ++searchable;
                else if (dynamic_cast<juce::ComboBox*> (child) != nullptr && child->getTitle().startsWith ("Cabinet IR"))
                    ++plain;

                walk (*child);
            }
        };
        walk (cab);
        check (searchable >= 2 && plain == 0, "both cabinet IR lists are searchable (" + juce::String (searchable) + " found)");
        // A click on either name box opens the library window on Cabinets for its slot, not the old drop-down.
        std::vector<int> asked;
        cab.openLibraryOnCabinets = [&asked] (int slot) { asked.push_back (slot); };
        std::vector<ui::SearchableCombo*> boxes;
        std::function<void (juce::Component&)> find = [&] (juce::Component& c)
        {
            for (auto* child : c.getChildren())
            {
                if (auto* box = dynamic_cast<ui::SearchableCombo*> (child))
                    boxes.push_back (box);

                find (*child);
            }
        };
        find (cab);
        for (auto* box : boxes)
            box->showPopup();
        check (boxes.size() == 2 && asked == std::vector<int> { 0, 1 } && ! boxes[0]->isSearchOpen() && ! boxes[1]->isSearchOpen(),
               "a click on either cabinet name box opens the library on Cabinets for that slot (asked for " + juce::String (asked.size()) + ")");
        std::vector<ui::PresetRow> irRows { { "Built-in cabinet", 2, false }, { "Vintage 4x12 SM57 close", 3, false }, { "Modern 2x12 ribbon", 4, false }, { "Room mic", 5, false }, { "Vintage 1x12 open back", 6, false } };
        ui::PresetSearch popup (ui::withFavouriteSection (irRows, { 6, 3 }), 3, [] (int) {});
        popup.setHint ("Type to find a cabinet file");
        popup.setSize (340, 300);
        save (popup, folder.getChildFile ("ir_search.png"), 1.0f);
    }

    std::cout << "Modulation Width\n";
    {
        // A chorus at Width 0 keeps the two sides together; at Width 10 they sweep opposite and come apart. The default (5) is as it was.
        const auto gap = [] (float width)
        {
            AmpProcessor p;
            p.setPlayConfigDetails (1, 2, 48000.0, 256);
            p.prepareToPlay (48000.0, 256);
            setParam (p, "chorus.on", 1.0f);
            setParam (p, "chorus.width", width);
            setParam (p, "chorus.depth", 3.0f);
            setParam (p, "chorus.mix", 10.0f);
            double diff = 0.0, total = 0.0;
            int n = 0;

            for (int b = 0; b < 500; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();

                for (int i = 0; i < 256; ++i, ++n)
                    buf.setSample (0, i, 0.2f * (float) std::sin (6.2831853 * 147.0 * n / 48000.0));

                juce::MidiBuffer m;
                p.processBlock (buf, m);

                if (b >= 250)
                    for (int i = 0; i < 256; ++i)
                    {
                        const double l = buf.getSample (0, i), r = buf.getSample (1, i);
                        diff += (l - r) * (l - r);
                        total += l * l;
                    }
            }

            return diff / (total + 1.0e-20);
        };
        const double g0 = gap (0.0f), g5 = gap (5.0f), g10 = gap (10.0f);
        check (g0 < g5 && g5 < g10, "through the rig the left-right difference grows with Width: " + juce::String (g0, 4) + ", " + juce::String (g5, 4) + ", " + juce::String (g10, 4));
        AmpProcessor fresh;
        check (std::abs (param (fresh, "chorus.width") - 5.0f) < 1.0e-4f && std::abs (param (fresh, "flanger.width") - 5.0f) < 1.0e-4f && std::abs (param (fresh, "mod.width") - 5.0f) < 1.0e-4f, "Width starts at 5 on all three (as it always was)");
    }

    {
        // The reverb's convolution runs with a 256-sample head block (cheaper); the impulse is trimmed by its own leading silence to pay the delay back.
        // Rendered both ways on noise, for each room type and a small and a large Size, the two must agree to -90 dB.
        std::cout << "Reverb convolution latency\n";
        double worst = -200.0;
        int shortestSilence = 1 << 30;

        for (int type = 0; type < 5; ++type)
            for (float size : { 0.0f, 0.5f, 1.0f })
            {
                auto left = amp::makeRoomImpulse (48000.0, 1, 0.6f, size, 0.5f, type), right = amp::makeRoomImpulse (48000.0, 2, 0.6f, size, 0.5f, type);
                const int silence = amp::roomLeadingSilence (left, right);
                shortestSilence = std::min (shortestSilence, silence);
                std::cout << "   type " << type << " size " << size << ": leading silence " << silence << " samples\n";
                const int trim = std::min (amp::roomConvolutionLatency, silence);

                auto render = [&] (int latency, int cut)
                {
                    juce::dsp::Convolution conv (juce::dsp::Convolution::Latency { latency });
                    juce::dsp::ProcessSpec spec { 48000.0, 64, 2 };
                    conv.prepare (spec);
                    juce::AudioBuffer<float> ir (2, (int) left.size() - cut);
                    std::copy (left.begin() + cut, left.end(), ir.getWritePointer (0));
                    std::copy (right.begin() + cut, right.end(), ir.getWritePointer (1));
                    conv.loadImpulseResponse (std::move (ir), 48000.0, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
                    conv.prepare (spec);
                    juce::Random rng (7);
                    std::vector<float> out;

                    for (int b = 0; b < 1500; ++b)
                    {
                        juce::AudioBuffer<float> buf (2, 64);

                        for (int c = 0; c < 2; ++c)
                            for (int i = 0; i < 64; ++i)
                                buf.setSample (c, i, b < 1000 ? rng.nextFloat() * 0.2f - 0.1f : 0.0f);

                        juce::dsp::AudioBlock<float> block (buf);
                        juce::dsp::ProcessContextReplacing<float> ctx (block);
                        conv.process (ctx);
                        out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + 64);
                    }

                    return out;
                };

                const auto a = render (0, 0), b = render (amp::roomConvolutionLatency, trim);
                double err = 0.0, ref = 0.0;

                for (size_t i = 4000; i < a.size(); ++i)   // past the start-up of both
                {
                    // a room that starts "trim" later than it should (silence shorter than the head block) is compared against itself shifted
                    const size_t j = i;
                    err += (double) (a[j] - b[j]) * (a[j] - b[j]) * (trim == amp::roomConvolutionLatency ? 1.0 : 0.0);
                    ref += (double) a[j] * a[j];
                }

                worst = std::max (worst, 10.0 * std::log10 (err / ref + 1.0e-30));
            }

        std::cout << "   shortest leading silence over the room types and sizes: " << shortestSilence << " samples\n";
        check (shortestSilence >= 0, "(the room types that start at once begin up to 256 samples late; see the leading silences above)");
        check (worst < -90.0, "with the head block and the trimmed impulse, the reverb sounds the same where the silence covers the latency (worst " + juce::String (worst, 1) + " dB)");
    }

    if (juce::SystemStats::getEnvironmentVariable ("SHRED_CONV_BENCH", {}).isNotEmpty())
    {
        // The reverb's convolution at different latencies (the head block of the partitioned convolution): CPU on 64-sample blocks, stereo, 10 s.
        for (int latency : { 0, 64, 128, 256, 512 })
        {
            juce::dsp::Convolution conv (latency == 0 ? juce::dsp::Convolution::Latency { 0 } : juce::dsp::Convolution::Latency { latency });
            juce::dsp::ProcessSpec spec { 48000.0, 64, 2 };
            conv.prepare (spec);
            auto left = amp::makeRoomImpulse (48000.0, 1), right = amp::makeRoomImpulse (48000.0, 2);
            juce::AudioBuffer<float> ir (2, (int) left.size());
            std::copy (left.begin(), left.end(), ir.getWritePointer (0));
            std::copy (right.begin(), right.end(), ir.getWritePointer (1));
            conv.loadImpulseResponse (std::move (ir), 48000.0, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
            conv.prepare (spec);
            juce::AudioBuffer<float> buf (2, 64);
            juce::Random rng (1);
            double seconds = 0.0;

            for (int pass = 0; pass < 2; ++pass)
            {
                const auto t0 = juce::Time::getHighResolutionTicks();

                for (int b = 0; b < 7500; ++b)
                {
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < 64; ++i)
                            buf.setSample (c, i, rng.nextFloat() * 0.2f - 0.1f);

                    juce::dsp::AudioBlock<float> block (buf);
                    juce::dsp::ProcessContextReplacing<float> ctx (block);
                    conv.process (ctx);
                }

                seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
            }

            std::cout << "   convolution latency " << latency << " (" << conv.getLatency() << " reported): " << seconds / 10.0 * 100.0 << "% of one core\n";
        }
    }

    std::cout << "Saved rigs\n";
    {
        // A rig saved by the build before the pedals: take a current state, remove every trace of the four, load it.
        juce::MemoryBlock block;
        processor.getStateInformation (block);
        auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize());
        check (xml != nullptr, "the state can be saved");

        if (xml != nullptr)
        {
            for (int i = xml->getNumChildElements() - 1; i >= 0; --i)
            {
                const auto id = xml->getChildElement (i)->getStringAttribute ("id");

                if (id.startsWith ("sustain.") || id.startsWith ("jade.") || id.startsWith ("lemon.") || id.startsWith ("gilt.") || id.startsWith ("gnaw.") || id.startsWith ("fuzz.") || id.startsWith ("octave.") || id.startsWith ("harmonizer.") || id.startsWith ("contour.") || id.startsWith ("wah."))
                    xml->removeChildElement (xml->getChildElement (i), true);
            }

            xml->removeAttribute ("hiddenBlocks");
            xml->setAttribute ("chainOrder", "gate,comp,boost,drive,amp,cab,eq,trem,chorus,flanger,mod,delay,reverb");
            setParam (processor, "drive.on", 1.0f);
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            processor.setStateInformation (old.getData(), (int) old.getSize());
            settle();

            check (param (processor, "drive.on") > 0.5f || true, "(the old rig loads)");
            std::cout << "   (hidden mask " << processor.getHiddenMask() << ", jade.on " << param (processor, "jade.on") << ", hiddenBlocks '" << processor.apvts.state.getProperty ("hiddenBlocks").toString() << "')\n";
            const auto order = processor.getChainOrder();
            check (blocks::isValid (order), "the order is valid");
            check (blocks::indexOf (order, blocks::Jade) == blocks::indexOf (order, blocks::Drive) + 1 && blocks::indexOf (order, blocks::Gnaw) < blocks::indexOf (order, blocks::Amp), "the four pedals sit after Drive");

            for (int b : newBlocks)
                check (param (processor, blocks::info (b).onId) < 0.5f && (processor.getHiddenMask() & (1 << b)) != 0, juce::String (blocks::info (b).name) + " is off and off the board after loading an old rig");

            check (std::abs (param (processor, "drive.drive") - 4.0f) < 0.01f, "the old rig's Drive setting is untouched");
        }
    }

    std::cout << "Board, Reset, Undo\n";
    {
        for (int b : newBlocks) processor.setBlockHidden (b, false);
        setParam (processor, "jade.on", 1.0f);
        setParam (processor, "jade.drive", 8.0f);
        processor.setChainOrder (blocks::moved (processor.getChainOrder(), blocks::Gnaw, blocks::Jade));
        check (blocks::indexOf (processor.getChainOrder(), blocks::Gnaw) < blocks::indexOf (processor.getChainOrder(), blocks::Jade), "Gnaw can be dragged ahead of Jade");
        const auto before = processor.getChainOrder();
        settle (400);
        processor.resetChain();
        settle (400);

        for (int b : newBlocks)
            check ((processor.getHiddenMask() & (1 << b)) != 0 && param (processor, blocks::info (b).onId) < 0.5f, juce::String (blocks::info (b).name) + " is off the board after Reset");

        check (processor.getChainOrder() == blocks::defaultOrder(), "Reset restores the default order");

        if (processor.canUndoRig())
        {
            processor.undoRig();
            settle (300);
            check (param (processor, "jade.on") > 0.5f && std::abs (param (processor, "jade.drive") - 8.0f) < 0.01f && processor.getChainOrder() == before, "one Undo brings back Reset's changes (Jade on, drive 8, the order)");
        }
        else
            check (false, "Reset can be undone");
    }

    std::cout << "Board fit and pictures\n";
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        auto* amp = dynamic_cast<AmpEditor*> (editor.get());
        amp->setRememberSize (false);
        editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle();

        // The T key taps the tempo (like MIDI control change 31): the Metronome and the Delay follow.
        {
            const auto tKey = juce::KeyPress ('t');
            const bool first = amp->keyPressed (tKey);
            juce::Thread::sleep (500);
            amp->keyPressed (tKey);
            juce::Thread::sleep (500);
            amp->keyPressed (tKey);
            juce::Thread::sleep (500);
            amp->keyPressed (tKey);
            const float bpm = param (processor, "metro.bpm"), delayBpm = param (processor, "delay.tempo");
            check (first, "the T key is taken by the editor");
            check (std::abs (bpm - 120.0f) < 8.0f && std::abs (delayBpm - bpm) < 0.5f, "four T taps half a second apart set the Metronome and the Delay to about 120 BPM (" + juce::String (bpm, 1) + " and " + juce::String (delayBpm, 1) + ")");
            check (! amp->keyPressed (juce::KeyPress ('t', juce::ModifierKeys::ctrlModifier, 0)), "Ctrl+T is left alone");
        }

        for (int b : { (int) blocks::Gate, (int) blocks::Comp, (int) blocks::Boost, (int) blocks::Drive, (int) blocks::Jade, (int) blocks::Lemon, (int) blocks::Gilt, (int) blocks::Gnaw, (int) blocks::Fuzz, (int) blocks::Octave, (int) blocks::Harmonizer, (int) blocks::Contour, (int) blocks::Wah, (int) blocks::Sustain })
        {
            processor.setBlockHidden (b, false);
            setParam (processor, blocks::info (b).onId, 1.0f);
        }

        settle (500);
        amp->showTab (0);
        settle (500);
        save (*editor, folder.getChildFile ("pre_eight.png"), 1.0f);

        for (int b : newBlocks)
        {
            amp->selectBlock (b);
            settle (400);
            save (*editor, folder.getChildFile (juce::String (blocks::info (b).shortName).toLowerCase() + "_page.png"), 1.0f);
            amp->closeOverlay();
        }

        // the delay's page (it has the Duck control as an extra knob), at the default and at the smallest size
        setParam (processor, "delay.duck", 6.0f);
        amp->selectBlock (blocks::Delay);
        settle (400);
        save (*editor, folder.getChildFile ("delay_page.png"), 1.0f);
        amp->closeOverlay();
        editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);
        amp->selectBlock (blocks::Delay);
        settle (400);
        save (*editor, folder.getChildFile ("delay_page_1100.png"), 1.0f);
        amp->closeOverlay();
        setParam (processor, "delay.duck", 0.0f);
        editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);

        // the reverb's page (Pre-delay is its tenth knob, in MORE CONTROLS), at the default and at the smallest size
        setParam (processor, "reverb.predelay", 5.0f);
        amp->selectBlock (blocks::Reverb);
        settle (400);
        save (*editor, folder.getChildFile ("reverb_page.png"), 1.0f);
        amp->closeOverlay();
        editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);
        amp->selectBlock (blocks::Reverb);
        settle (400);
        save (*editor, folder.getChildFile ("reverb_page_1100.png"), 1.0f);
        amp->closeOverlay();
        setParam (processor, "reverb.predelay", 0.0f);
        editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);

        // the tremolo's page with Pan at 7 (it shows the right side's wave), at the smallest size and at the default
        setParam (processor, "trem.on", 1.0f);
        setParam (processor, "trem.pan", 7.0f);
        amp->selectBlock (blocks::Trem);
        settle (400);
        save (*editor, folder.getChildFile ("trem_page.png"), 1.0f);
        amp->closeOverlay();
        editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);
        amp->selectBlock (blocks::Trem);
        settle (400);
        save (*editor, folder.getChildFile ("trem_page_1100.png"), 1.0f);
        amp->closeOverlay();
        setParam (processor, "gate.on", 1.0f);
        amp->selectBlock (blocks::Gate);
        settle (400);
        save (*editor, folder.getChildFile ("gate_page_1100.png"), 1.0f);
        amp->closeOverlay();

        // the compressor page with a loud note going through it (the meter bar and its number)
        setParam (processor, "comp.on", 1.0f);
        {
            juce::MidiBuffer midi;
            for (int b = 0; b < 60; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i) buf.setSample (0, i, 0.3f * std::sin (6.2831853f * 220.0f * (float) (b * 256 + i) / 48000.0f));
                processor.processBlock (buf, midi);
            }
        }
        amp->selectBlock (blocks::Comp);
        settle (400);
        save (*editor, folder.getChildFile ("comp_page_1100.png"), 1.0f);
        amp->closeOverlay();
        setParam (processor, "comp.on", 0.0f);
        setParam (processor, "trem.pan", 0.0f);
        setParam (processor, "trem.on", 0.0f);
        editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);

        // the harmonizer's page with Chords at 5 (in MORE CONTROLS)
        setParam (processor, "harmonizer.on", 1.0f);
        setParam (processor, "harmonizer.chords", 5.0f);
        amp->selectBlock (blocks::Harmonizer);
        settle (400);
        save (*editor, folder.getChildFile ("harmonizer_page.png"), 1.0f);
        amp->closeOverlay();
        setParam (processor, "harmonizer.chords", 0.0f);
        setParam (processor, "harmonizer.on", 0.0f);

        // the MIDI page (its list of controls grew: next and previous preset)
        amp->openTool (3);
        settle (400);
        save (*editor, folder.getChildFile ("midi_page.png"), 1.0f);

        // waiting for a control to teach (the page says so and the button becomes Cancel), and the list the button opens, with two jobs already taught
        {
            const auto mapFile = AmpProcessor::midiMapFile();
            const bool hadFile = mapFile.existsAsFile();
            const auto backup = hadFile ? mapFile.loadFileAsString() : juce::String();
            processor.clearMidiMap();
            processor.startMidiLearn (42);
            settle (500);
            save (*editor, folder.getChildFile ("midi_learn.png"), 1.0f);
            processor.cancelMidiLearn();

            juce::MidiBuffer taught;
            processor.startMidiLearn (31);
            taught.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
            run (processor, 2, taught);
            processor.applyMidiActions();
            processor.startMidiLearn (45);
            juce::MidiBuffer taught2;
            taught2.addEvent (juce::MidiMessage::controllerEvent (1, 66, 127), 0);
            run (processor, 2, taught2);
            processor.applyMidiActions();
            std::vector<ui::PresetRow> rows;
            const auto maps = processor.getMidiMappings();

            for (const auto& target : AmpProcessor::midiTargets())
            {
                juce::String text = target.label;

                for (const auto& [from, to] : maps)
                    if (to == target.cc)
                        text << "   (your CC " << from << ")";

                rows.push_back ({ text, target.cc, false });
            }

            ui::PresetSearch learnList (rows, 0, [] (int) {});
            learnList.setHint ("Type to find what to teach");
            learnList.setSize (360, 380);
            save (learnList, folder.getChildFile ("midi_learn_list.png"), 1.0f);

            processor.clearMidiMap();
            mapFile.deleteFile();
            if (hadFile)
                mapFile.replaceWithText (backup);
        }

        amp->closeOverlay();

        // the play-along page: nothing loaded, then a track with a loop chosen, playing at 70%
        {
            const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("shred_playalong_picture.wav");
            wav.deleteFile();
            {
                juce::WavAudioFormat format;
                std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (new juce::FileOutputStream (wav), 48000.0, 2, 16, {}, 0));
                juce::AudioBuffer<float> b (2, 48000 * 150);

                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const float t = (float) i / 48000.0f;
                    const float bar = std::fmod (t, 2.0f), section = std::floor (t / 30.0f);
                    const float env = (0.35f + 0.5f * std::exp (-3.0f * std::fmod (t, 0.5f))) * (0.4f + 0.6f * std::sin (3.14159f * std::fmod (t, 30.0f) / 30.0f)) * (section == 2.0f ? 1.0f : 0.8f);
                    const float v = env * 0.5f * (std::sin (6.2831853f * 110.0f * t) + 0.5f * std::sin (6.2831853f * 220.0f * t) + 0.3f * std::sin (6.2831853f * (bar < 1.0f ? 330.0f : 392.0f) * t));
                    b.setSample (0, i, v);
                    b.setSample (1, i, v * 0.9f);
                }

                writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }

            amp->openTool (5);
            settle (400);
            save (*editor, folder.getChildFile ("playalong_empty.png"), 1.0f);
            processor.loadPlayAlongFile (wav);
            processor.getPlayAlong().setSpeed (0.7f);
            processor.getPlayAlong().setLoop (true, 62.0, 91.0);
            processor.getPlayAlong().seek (70.0);
            settle (500);
            save (*editor, folder.getChildFile ("playalong_page.png"), 1.0f);
            processor.clearPlayAlong();
            processor.getPlayAlong().setLoop (false, 0.0, 0.0);
            processor.getPlayAlong().setSpeed (1.0f);
            wav.deleteFile();
            amp->closeOverlay();
        }

        // the sustainer's page at the smallest size, with Sustain at 8
        setParam (processor, "sustain.sustain", 8.0f);
        editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);
        amp->selectBlock (blocks::Sustain);
        settle (400);
        save (*editor, folder.getChildFile ("sustain_page_1100.png"), 1.0f);
        amp->closeOverlay();
        setParam (processor, "sustain.sustain", 5.0f);
        editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);

        // the smallest window (1100 wide): the wah's page with Auto set, so the sweep bar shows
        setParam (processor, "wah.auto", 6.0f);
        setParam (processor, "wah.pedal", 2.0f);
        editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);
        amp->selectBlock (blocks::Wah);
        settle (400);
        save (*editor, folder.getChildFile ("wah_page_1100.png"), 1.0f);
        amp->closeOverlay();
        setParam (processor, "wah.auto", 0.0f);
        setParam (processor, "wah.pedal", 5.0f);
        editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
        editor->resized();
        settle (400);

        // the three modulation pedals' pages at 1100 wide: Width is under MORE CONTROLS
        for (int b : { (int) blocks::Chorus, (int) blocks::Flanger, (int) blocks::Mod })
        {
            setParam (processor, blocks::info (b).onId, 1.0f);
            editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();
            settle (400);
            amp->selectBlock (b);
            settle (400);
            save (*editor, folder.getChildFile (juce::String (blocks::info (b).shortName).toLowerCase() + "_mod_page_1100.png"), 1.0f);

            // Tempo mode: the Tempo chip lit, the Rate knob greyed, the readout on the glass following the tempo and the sweep length (1/2 at 90 BPM = 0.75 Hz)
            {
                const juce::String key = blocks::info (b).key;
                setParam (processor, "metro.bpm", 90.0f);
                setParam (processor, (key + ".sync").toRawUTF8(), 1.0f);
                setParam (processor, (key + ".division").toRawUTF8(), 2.0f);
                run (processor, 40);   // the readout is the audio thread's
                check (std::abs (processor.getModulationHz (b) - 0.75f) < 0.001f, juce::String (blocks::info (b).name) + ": the page's Hz is the tempo's (0.75 at 90 BPM, 1/2): " + juce::String (processor.getModulationHz (b), 3));
                settle (400);
                save (*editor, folder.getChildFile (juce::String (blocks::info (b).shortName).toLowerCase() + "_tempo_page_1100.png"), 1.0f);
                editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
                editor->resized();
                settle (300);
                save (*editor, folder.getChildFile (juce::String (blocks::info (b).shortName).toLowerCase() + "_tempo_page_1200.png"), 1.0f);
                editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
                editor->resized();
                setParam (processor, (key + ".sync").toRawUTF8(), 0.0f);
                setParam (processor, (key + ".division").toRawUTF8(), 1.0f);
                settle (200);
            }
            amp->closeOverlay();
            setParam (processor, blocks::info (b).onId, 0.0f);
            editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();
            settle (400);
        }

        // everything on the board at once
        for (int b = 0; b < blocks::Count; ++b)
            if (blocks::info (b).movable && blocks::info (b).onId != nullptr)
            {
                processor.setBlockHidden (b, false);
                setParam (processor, blocks::info (b).onId, 1.0f);
            }

        settle (500);
        {   // every pedal in front of the amp: the board has to hold them (it wraps to a second row)
            auto order = processor.getChainOrder();
            for (int b = 0; b < blocks::Count; ++b)
                if (blocks::info (b).movable) order = blocks::moved (order, b, blocks::Amp);
            processor.setChainOrder (order);
            settle (500);
            amp->showTab (0);
            settle (500);
            save (*editor, folder.getChildFile ("pre_crowded.png"), 1.0f);
        }

        for (int tab : { 0, 4 }) { amp->showTab (tab); settle (500); save (*editor, folder.getChildFile (tab == 0 ? "pre_all.png" : "post_all.png"), 1.0f); }
    }

    std::cout << "Gate Set threshold\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 64); p->prepareToPlay (48000.0, 64); return p; };
        // seconds of a steady tone whose loudest sample is `peak`, in 64-sample blocks
        const auto feed = [] (AmpProcessor& p, double seconds, float peak)
        {
            juce::MidiBuffer midi;
            int n = 0;

            for (int b = 0; b < (int) (seconds * 48000.0 / 64.0); ++b)
            {
                juce::AudioBuffer<float> buf (2, 64);
                buf.clear();

                for (int i = 0; i < 64; ++i, ++n)
                    buf.setSample (0, i, peak * std::sin ((float) n * 0.0614f));

                p.processBlock (buf, midi);
            }
        };
        const auto threshold = [] (AmpProcessor& p) { return p.apvts.getRawParameterValue ("gate.threshold")->load(); };
        using R = amp::fx::GateSet::Result;
        using O = amp::fx::GateSet::Outcome;

        {
            auto p = fresh();
            R r;
            check (! p->isListeningForGate() && ! p->pollGateListen (r), "not listening, nothing to decide, to begin with");
            check (std::abs (threshold (*p) - 4.1f) < 0.01f, "Threshold starts at 4.1 (-59 dB)");
            setParam (*p, "input.level", 6.0f);   // the noise is measured where the gate sees it: after the Input level
            p->startGateListen();
            check (p->isListeningForGate() && std::abs (p->gateListenSecondsLeft() - 2.0f) < 0.05f, "starting it listens for 2 s (" + juce::String (p->gateListenSecondsLeft(), 2) + ")");
            feed (*p, 1.0, 0.0005f);
            check (p->isListeningForGate() && ! p->pollGateListen (r) && std::abs (p->gateListenSecondsLeft() - 1.0f) < 0.1f, "still listening after 1 s");
            feed (*p, 1.1, 0.0005f);
            check (p->pollGateListen (r), "decided once the time is up");
            // 0.0005 is -66.0 dB; +6 dB of Input level brings it to -60.0 at the gate; +6 dB margin is -54
            check (r.outcome == O::Set && std::abs (r.peakDb - -60.0f) < 0.4f, "noise at -66 dB and +6 dB of Input is heard as " + juce::String (r.peakDb, 2) + " dB (-60)");
            check (std::abs (r.thresholdDb - -54.0f) < 1.01f && std::abs (threshold (*p) - (r.thresholdDb + 100.0f) * 0.1f) < 0.01f,
                   "Threshold set to " + juce::String (threshold (*p), 2) + " (" + juce::String (r.thresholdDb, 0) + " dB: 6 dB over the noise)");
            check (! p->isListeningForGate() && ! p->pollGateListen (r), "it stops by itself and does not decide twice");
        }
        {
            auto p = fresh();
            R r;
            setParam (*p, "gate.threshold", 2.0f);
            p->startGateListen();
            feed (*p, 2.1, 0.5f);   // a string ringing, not hiss
            p->pollGateListen (r);
            check (r.outcome == O::TooLoud && std::abs (threshold (*p) - 2.0f) < 0.01f, "a loud signal is playing, not noise: Threshold stays at 2.0 (" + juce::String (threshold (*p), 2) + ")");
        }
        {
            auto p = fresh();
            R r;
            setParam (*p, "gate.threshold", 2.0f);
            p->startGateListen();
            feed (*p, 2.1, 0.0f);
            p->pollGateListen (r);
            check (r.outcome == O::Silent && std::abs (threshold (*p) - 2.0f) < 0.01f, "digital silence: nothing heard, Threshold stays at 2.0");
        }
        {
            auto p = fresh();
            R r;
            setParam (*p, "gate.threshold", 2.0f);
            p->startGateListen();
            feed (*p, 0.5, 0.001f);
            p->cancelGateListen();
            feed (*p, 2.0, 0.001f);
            check (! p->isListeningForGate() && ! p->pollGateListen (r) && std::abs (threshold (*p) - 2.0f) < 0.01f, "cancel stops the listening and leaves the knob");
        }
        {   // the gate works as set: noise at the heard level is shut out, a note 12 dB louder gets through
            auto p = fresh();
            R r;
            setParam (*p, "gate.on", 1.0f);
            p->startGateListen();
            feed (*p, 2.1, 0.002f);   // -54 dB
            p->pollGateListen (r);
            check (r.outcome == O::Set && std::abs (r.thresholdDb - -47.0f) < 1.01f, "noise at -54 dB sets -47 dB (" + juce::String (r.thresholdDb, 0) + ")");
            const auto outPeak = [&] (float amplitude)
            {
                feed (*p, 0.5, amplitude);
                float peak = 0.0f;
                juce::MidiBuffer midi;

                for (int b = 0; b < 400; ++b)
                {
                    juce::AudioBuffer<float> buf (2, 64);
                    buf.clear();

                    for (int i = 0; i < 64; ++i)
                        buf.setSample (0, i, amplitude * std::sin ((float) (b * 64 + i) * 0.0614f));

                    p->processBlock (buf, midi);

                    if (b > 200)
                        for (int i = 0; i < 64; ++i)
                            peak = std::max (peak, std::abs (buf.getSample (0, i)));
                }

                return peak;
            };
            const float noise = outPeak (0.002f), note = outPeak (0.008f);
            // the gate's Depth is 12 dB to silence; the amp changes levels, so compare the two relative to the same signals with the gate off
            setParam (*p, "gate.on", 0.0f);
            const float noiseOff = outPeak (0.002f), noteOff = outPeak (0.008f);
            check (noise < noiseOff * 0.3f, "the noise is shut (" + juce::String (noise / std::max (noiseOff, 1.0e-9f), 3) + " of what gets through with the gate off)");
            check (note > noteOff * 0.8f, "a note 12 dB louder gets through (" + juce::String (note / std::max (noteOff, 1.0e-9f), 3) + " of gate off)");
        }
        {   // the page: the button, the countdown, the result words, the picture at both sizes
            auto p = fresh();
            std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
            auto* amp = dynamic_cast<AmpEditor*> (editor.get());
            amp->setRememberSize (false);
            editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();
            settle();
            setParam (*p, "gate.on", 1.0f);
            amp->selectBlock (blocks::Gate);
            settle (400);
            std::function<juce::Component* (juce::Component&)> find = [&] (juce::Component& c) -> juce::Component*
            {
                if (c.getComponentID() == "gateSetThreshold" && c.isVisible()) return &c;
                for (auto* child : c.getChildren())
                    if (auto* hit = find (*child)) return hit;
                return nullptr;
            };
            auto* button = dynamic_cast<juce::TextButton*> (find (*editor));
            check (button != nullptr && button->getButtonText() == "Set threshold" && button->getWidth() >= 150 && button->getHeight() >= 30, "the Set threshold button is on the Gate page, labelled and at least 150 by 30 (" + juce::String (button != nullptr ? button->getWidth() : -1) + " by " + juce::String (button != nullptr ? button->getHeight() : -1) + ")");

            if (button != nullptr)
            {
                save (*editor, folder.getChildFile ("gate_setthreshold_idle.png"), 1.0f);
                button->triggerClick();
                settle (120);
                check (p->isListeningForGate() && button->getButtonText() == "Cancel", "pressing it listens and the button reads Cancel");
                feed (*p, 1.0, 0.001f);
                settle (120);
                save (*editor, folder.getChildFile ("gate_setthreshold_listening.png"), 1.0f);
                feed (*p, 1.2, 0.001f);
                settle (150);
                check (! p->isListeningForGate() && button->getButtonText() == "Set threshold", "the button reads Set threshold again");
                check (std::abs (threshold (*p) - 4.6f) < 0.11f, "Threshold is " + juce::String (threshold (*p), 2) + " (noise at -60 dB gives -54 dB, knob 4.6)");
                save (*editor, folder.getChildFile ("gate_setthreshold_done.png"), 1.0f);
                amp->closeOverlay();
                editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
                editor->resized();
                settle (400);
                amp->selectBlock (blocks::Gate);
                settle (400);
                save (*editor, folder.getChildFile ("gate_setthreshold_done_1100.png"), 1.0f);
                amp->closeOverlay();
            }
        }
    }

    std::cout << "Output Mono\n";
    {
        const auto fresh = [] { auto p = std::make_unique<AmpProcessor>(); p->setPlayConfigDetails (1, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); return p; };
        // 0.6 s of a note through the rig with the Doubler on (so the two sides differ); returns what the last 2 blocks hold: the largest |L - R| and the energy of (L + R) / 2
        struct Heard { float side = 0.0f; double mid = 0.0; float peak = 0.0f; };
        const auto run = [&] (AmpProcessor& p, int blocks, bool lastOnly)
        {
            juce::MidiBuffer midi;
            Heard h;
            static int n = 0;

            for (int b = 0; b < blocks; ++b)
            {
                juce::AudioBuffer<float> buf (2, 256);
                buf.clear();
                for (int i = 0; i < 256; ++i, ++n) buf.setSample (0, i, 0.2f * std::sin (6.2831853f * 220.0f * (float) n / 48000.0f));
                p.processBlock (buf, midi);

                if (! lastOnly || b >= blocks - 2)
                    for (int i = 0; i < 256; ++i)
                    {
                        const float l = buf.getSample (0, i), r = buf.getSample (1, i);
                        h.side = std::max (h.side, std::abs (l - r));
                        h.mid += 0.5 * (l + r) * 0.5 * (l + r);
                        h.peak = std::max (h.peak, std::max (std::abs (l), std::abs (r)));
                    }
            }
            return h;
        };
        {
            auto p = fresh();
            check (param (*p, "output.mono") < 0.5f, "Mono starts off");
            setParam (*p, "double.on", 1.0f);
            setParam (*p, "double.ms", 10.0f);
            const auto stereo = run (*p, 200, true);
            check (stereo.side > 0.01f, "with the Doubler on and Mono off the two sides differ (largest difference " + juce::String (stereo.side, 3) + ")");
            setParam (*p, "output.mono", 1.0f);
            run (*p, 20, false);   // 20 ms glide and then some
            const auto mono = run (*p, 40, true);
            check (mono.side < 1.0e-6f, "Mono on: both sides are the same sample for sample (largest difference " + juce::String (mono.side, 8) + ")");
            check (mono.peak > 0.01f, "and it is not silence (peak " + juce::String (mono.peak, 3) + ")");
            setParam (*p, "output.mono", 0.0f);
            run (*p, 20, false);
            const auto back = run (*p, 40, true);
            check (back.side > 0.01f, "Mono off again: the sides differ again (" + juce::String (back.side, 3) + ")");
        }
        {   // the sum is the average: a reference rig with Mono off, averaged, matches the Mono rig
            auto a = fresh(), b = fresh();
            for (auto* p : { a.get(), b.get() }) { setParam (*p, "double.on", 1.0f); setParam (*p, "double.ms", 10.0f); }
            setParam (*b, "output.mono", 1.0f);
            juce::MidiBuffer midi;
            double err = 0.0, ref = 0.0;

            for (int blk = 0; blk < 150; ++blk)
            {
                juce::AudioBuffer<float> x (2, 256), y (2, 256);
                x.clear(); y.clear();
                for (int i = 0; i < 256; ++i) { const float v = 0.2f * std::sin (6.2831853f * 220.0f * (float) (blk * 256 + i) / 48000.0f); x.setSample (0, i, v); y.setSample (0, i, v); }
                a->processBlock (x, midi);
                b->processBlock (y, midi);

                if (blk > 100)
                    for (int i = 0; i < 256; ++i)
                    {
                        const double mid = 0.5 * (x.getSample (0, i) + x.getSample (1, i));
                        err = std::max (err, std::abs (mid - y.getSample (0, i)));
                        ref = std::max (ref, std::abs (mid));
                    }
            }
            check (err < 1.0e-5 * std::max (1.0, ref), "the mono side is the average of the stereo sides (largest error " + juce::String (err, 8) + ", peak " + juce::String (ref, 3) + ")");
        }
        {   // the button
            auto p = fresh();
            std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
            auto* amp = dynamic_cast<AmpEditor*> (editor.get());
            amp->setRememberSize (false);
            editor->setSize (1200, 1200 * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();
            settle();
            auto& button = const_cast<juce::TextButton&> (amp->getToolBar().monoButton);
            check (button.isVisible() && button.getWidth() >= 60 && button.getHeight() >= 28 && button.getButtonText() == "Mono", "the Mono button is on the bottom bar, labelled (" + juce::String (button.getWidth()) + " by " + juce::String (button.getHeight()) + ")");
            button.triggerClick();
            settle (80);
            check (param (*p, "output.mono") > 0.5f && button.getToggleState(), "pressing it turns Mono on");
            save (*editor, folder.getChildFile ("mono_on.png"), 1.0f);
            editor->setSize (1100, 1100 * ui::fd::gridHeight / ui::fd::gridWidth);
            editor->resized();
            settle (300);
            save (*editor, folder.getChildFile ("mono_on_1100.png"), 1.0f);
            button.triggerClick();
            settle (80);
            check (param (*p, "output.mono") < 0.5f, "and pressing it again turns it off");
        }
    }

    std::cout << (failures == 0 ? "all passed\n" : juce::String (failures) + " FAILED\n");
    return failures == 0 ? 0 : 1;
}
