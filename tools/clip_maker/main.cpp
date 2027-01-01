// ClipMaker -- listening clips that compare this app's Spring reverb and Doubler with ToneGrid's (see CMakeLists.txt).
//   ClipMaker.exe <dry guitar .wav> <output folder>
// Everything is made from the same stretch of the dry guitar, through the same amp, and level-matched, so the only thing that differs inside
// a set of clips is the effect. Nothing here changes the app.
#include "PluginProcessor.h"

#include "Effects/Reverb/SpringReverbProcessor.h"
#include "Effects/StereoSpread/StereoSpreadProcessor.h"

#include <iostream>

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 256;
constexpr double clipSeconds = 10.0, tailSeconds = 3.0;

struct Stereo
{
    std::vector<float> l, r;
    size_t size() const { return l.size(); }
};

void setParam (AmpProcessor& p, const char* id, float v) { if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }

double rms (const Stereo& s, size_t from, size_t to)
{
    double e = 0.0;

    for (size_t i = from; i < to; ++i)
        e += 0.5 * ((double) s.l[i] * s.l[i] + (double) s.r[i] * s.r[i]);

    return std::sqrt (e / (double) std::max<size_t> (1, to - from));
}

float peak (const Stereo& s)
{
    float p = 0.0f;

    for (size_t i = 0; i < s.size(); ++i)
        p = std::max ({ p, std::abs (s.l[i]), std::abs (s.r[i]) });

    return p;
}

void scale (Stereo& s, double g) { for (size_t i = 0; i < s.size(); ++i) { s.l[i] = (float) (s.l[i] * g); s.r[i] = (float) (s.r[i] * g); } }

/** The guitar through the amp only (no other pedal), with whatever the setup adds. */
Stereo renderRig (const std::vector<float>& mono, const std::function<void (AmpProcessor&)>& setup)
{
    AmpProcessor p;
    p.setPlayConfigDetails (1, 2, rate, block);
    p.prepareToPlay (rate, block);

    for (int b = 0; b < blocks::Count; ++b)
        if (blocks::table[b].onId != nullptr && b != blocks::Cab && b != blocks::Amp)
            setParam (p, blocks::table[b].onId, 0.0f);

    setParam (p, "channel", 0.0f);
    setParam (p, "amp.source1", 0.0f);
    setParam (p, "gain1", 3.5f);   // a clean amp, so the reverb and the doubler are heard on the guitar and not on distortion
    setup (p);

    Stereo out;
    const size_t total = mono.size() + (size_t) (tailSeconds * rate);
    juce::MidiBuffer midi;

    for (size_t pos = 0; pos < total; pos += block)
    {
        juce::AudioBuffer<float> buf (2, block);
        buf.clear();

        for (int i = 0; i < block; ++i)
            if (pos + (size_t) i < mono.size())
                buf.setSample (0, i, mono[pos + (size_t) i]);

        p.processBlock (buf, midi);

        for (int i = 0; i < block && pos + (size_t) i < total; ++i)
        {
            out.l.push_back (buf.getSample (0, i));
            out.r.push_back (buf.getSample (1, i));
        }
    }

    return out;
}

void write (const Stereo& s, const juce::File& file)
{
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), rate, 2, 24, {}, 0));
    stream.release();
    juce::AudioBuffer<float> buf (2, (int) s.size());
    std::copy (s.l.begin(), s.l.end(), buf.getWritePointer (0));
    std::copy (s.r.begin(), s.r.end(), buf.getWritePointer (1));
    writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
    std::cout << "wrote " << file.getFullPathName() << "\n";
}

/** Brings a set of clips to the loudness of the first. */
void levelMatch (std::vector<Stereo*> clips, size_t playing)
{
    const double target = rms (*clips[0], 0, playing);

    for (auto* c : clips)
        scale (*c, target / std::max (1.0e-9, rms (*c, 0, playing)));
}

/** Turns a whole set up or down together (so they stay level-matched) until the loudest peak is at -0.9 dBFS: a comfortable volume to listen at. */
void normaliseTogether (std::vector<Stereo*> clips)
{
    float worst = 0.0f;

    for (auto* c : clips)
        worst = std::max (worst, peak (*c));

    for (auto* c : clips)
        scale (*c, 0.9 / std::max (1.0e-9f, worst));
}

/** The ten seconds with the most phrases (a note or chord after a pause), so the tails can be heard in the gaps. */
size_t pickStart (const std::vector<float>& x)
{
    const int hop = (int) (rate * 0.05);
    std::vector<float> env;

    for (size_t i = 0; i + (size_t) hop <= x.size(); i += (size_t) hop)
    {
        double e = 0.0;

        for (int k = 0; k < hop; ++k)
            e += (double) x[i + (size_t) k] * x[i + (size_t) k];

        env.push_back ((float) std::sqrt (e / hop));
    }

    const float top = *std::max_element (env.begin(), env.end());
    const float quiet = top * 0.03f, loud = top * 0.25f;   // about -30 dB and -12 dB under the loudest
    const size_t win = (size_t) (clipSeconds / 0.05);
    size_t best = 0;
    int bestScore = -1;

    for (size_t s = 0; s + win <= env.size(); s += 10)
    {
        int phrases = 0;
        bool wasQuiet = false;

        for (size_t i = s; i < s + win; ++i)
        {
            if (env[i] < quiet) wasQuiet = true;
            else if (env[i] > loud && wasQuiet) { ++phrases; wasQuiet = false; }
        }

        if (phrases > bestScore) { bestScore = phrases; best = s; }
    }

    std::cout << "the clip starts at " << (double) best * 0.05 << " s and has " << bestScore << " phrases\n";
    return best * (size_t) hop;
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    if (argc < 3)
    {
        std::cout << "usage: ClipMaker <dry guitar .wav> <output folder>\n";
        return 2;
    }

    const juce::File input (argv[1]), folder (argv[2]);
    folder.createDirectory();
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (input));

    if (reader == nullptr || reader->sampleRate != rate)
    {
        std::cout << "cannot read that file (or it is not 48 kHz)\n";
        return 1;
    }

    juce::AudioBuffer<float> whole ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&whole, 0, (int) reader->lengthInSamples, 0, true, true);
    std::vector<float> guitar (whole.getReadPointer (0), whole.getReadPointer (0) + whole.getNumSamples());
    const size_t start = pickStart (guitar);
    std::vector<float> clip (guitar.begin() + (long) start, guitar.begin() + (long) std::min (guitar.size(), start + (size_t) (clipSeconds * rate)));
    const size_t playing = clip.size() + (size_t) (tailSeconds * rate);   // loudness is measured over the whole clip, tail included

    // Fade the ends of the excerpt so it does not start or stop with a click.
    for (size_t i = 0; i < 480 && i < clip.size(); ++i)
    {
        const float f = (float) i / 480.0f;
        clip[i] *= f;
        clip[clip.size() - 1 - i] *= f;
    }

    const auto dry = renderRig (clip, [] (AmpProcessor&) {});
    double wetRms = 0.0;

    // ----- Spring reverb -----
    // Ours: the reverb block on, type Spring, the decay, size and tone at their middles. Its wet part is the difference from the amp alone.
    auto current = renderRig (clip, [] (AmpProcessor& p) { setParam (p, "reverb.on", 1.0f); setParam (p, "reverb.type", 4.0f); setParam (p, "room", 4.0f); });
    Stereo wetOurs = current;

    for (size_t i = 0; i < current.size(); ++i) { wetOurs.l[i] -= dry.l[i]; wetOurs.r[i] -= dry.r[i]; }

    wetRms = rms (wetOurs, 0, playing);
    std::cout << "our spring: the wet part is " << 20.0 * std::log10 (wetRms / rms (dry, 0, playing)) << " dB against the dry amp\n";

    const auto toneGridSpring = [&] (float seconds)
    {
        tonegrid::SpringReverbProcessor spring;
        spring.prepare (rate, block);
        spring.setParameters (seconds, 40.0f);
        Stereo wet = dry;

        for (size_t i = 0; i < dry.size(); ++i)
        {
            const auto w = spring.processSample (dry.l[i], dry.r[i]);
            wet.l[i] = w[0];
            wet.r[i] = w[1];
        }

        scale (wet, wetRms / rms (wet, 0, playing));   // as much reverb as ours: the wet parts have the same loudness
        Stereo out = dry;

        for (size_t i = 0; i < dry.size(); ++i) { out.l[i] += wet.l[i]; out.r[i] += wet.r[i]; }

        return out;
    };

    auto tgSame = toneGridSpring (0.8f);      // about what our Decay at 5 gives a spring (0.9 s x 0.9)
    auto tgDefault = toneGridSpring (1.5f);   // ToneGrid's own setting
    auto dryRef = dry;
    levelMatch ({ &current, &tgSame, &tgDefault }, playing);
    const double reference = rms (current, 0, playing) / std::max (1.0e-9, rms (dryRef, 0, playing));
    scale (dryRef, reference);
    normaliseTogether ({ &dryRef, &current, &tgSame, &tgDefault });
    write (dryRef,   folder.getChildFile ("00 dry amp, no effect (for reference).wav"));
    write (current,  folder.getChildFile ("spring 1 - current spring (this app).wav"));
    write (tgSame,   folder.getChildFile ("spring 2 - ToneGrid spring, same decay (0.8 s).wav"));
    write (tgDefault, folder.getChildFile ("spring 3 - ToneGrid spring, its own decay (1.5 s).wav"));

    // ----- Doubler -----
    auto ours = renderRig (clip, [] (AmpProcessor& p) { setParam (p, "double.on", 1.0f); setParam (p, "double.ms", 15.0f); });
    Stereo tg = dry;
    {
        tonegrid::StereoSpreadProcessor spread;
        spread.prepare (rate, block);
        tonegrid::SpreadParams params;   // ToneGrid's own defaults: wobble 25 %, 130 Hz crossover, diffusion on
        params.offsetMs = 15.0f;
        spread.setTarget (params, true);

        for (size_t pos = 0; pos < tg.size(); pos += block)
        {
            const int n = (int) std::min<size_t> (block, tg.size() - pos);
            juce::AudioBuffer<float> buf (2, n);
            std::copy (dry.l.begin() + (long) pos, dry.l.begin() + (long) pos + n, buf.getWritePointer (0));
            std::copy (dry.r.begin() + (long) pos, dry.r.begin() + (long) pos + n, buf.getWritePointer (1));
            spread.process (buf);
            std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, tg.l.begin() + (long) pos);
            std::copy (buf.getReadPointer (1), buf.getReadPointer (1) + n, tg.r.begin() + (long) pos);
        }
    }

    auto dryForDoubler = dry;
    levelMatch ({ &ours, &tg }, playing);
    scale (dryForDoubler, rms (ours, 0, playing) / std::max (1.0e-9, rms (dryForDoubler, 0, playing)));
    normaliseTogether ({ &dryForDoubler, &ours, &tg });
    write (dryForDoubler, folder.getChildFile ("00 dry amp, no doubler (for reference).wav"));
    write (ours, folder.getChildFile ("doubler 1 - current doubler (this app), 15 ms.wav"));
    write (tg,   folder.getChildFile ("doubler 2 - ToneGrid doubler, 15 ms.wav"));
    return 0;
}
