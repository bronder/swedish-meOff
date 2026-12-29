/* Metronome -- a click on the beat.

   The click is mixed into the final output, AFTER the output level knob and after the whole chain, so it never goes
   through the amp or an effect. It adds into the buffer (it never replaces what is there).

   Rules: process() on the audio thread (no allocation, no locks), setParams() once per block from the same thread.
   Clicks must be sample-accurate: count samples, don't use a timer. Changing the tempo mid-bar must not click or
   double a beat. When stopped, the next start begins on beat 1 at once.

   How: a short sine burst (1 kHz, 1.6 kHz and louder on the accented first beat) with a 7 ms decay that starts at
   zero, so it never pops. Beat k lands on sample ceil(k * 60 * rate / bpm) from a double-precision counter, so
   there is no drift. A tempo change applies from the next beat; the beat already scheduled is kept.

   Speed trainer: with it on, the tempo is fixed per bar. Bar k (0 for the first) plays at
   min (top, bpm + step * floor (k / everyBars)), and the bar's clicks are all spaced at that tempo, so the speed only ever changes
   on a downbeat, to the sample, with no drift. The count restarts when the metronome starts and when the trainer is switched on.
   A starting tempo at or above the top just stays where it is. */
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>

namespace amp::fx
{
struct MetronomeParams
{
    bool  running = false;
    float bpm = 100.0f;        // 30..300
    int   beatsPerBar = 4;     // 1..12 (1 = every click the same)
    float level = 0.5f;        // 0..1, click loudness; 0.5 is a comfortable level at 0 dB output
    bool  accent = true;       // a higher, louder click on beat 1

    // Speed trainer: bpm is the starting tempo; every `everyBars` bars the tempo goes up by `stepBpm`, until it reaches `topBpm`.
    bool  trainer = false;
    float stepBpm = 5.0f;      // 1..20
    int   everyBars = 4;       // 1..32
    float topBpm = 160.0f;     // 30..300
};

class Metronome
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) maxBlock; (void) numChannels;
        rate = sampleRate;
        reset();
    }

    void reset()
    {
        wasRunning = false;
        voiceOn = false;
        samplesToNext = 0.0;
        beatInBar = 0;
        barIndex = 0;
        wasTrainer = false;
        liveBpm = 0.0;
        beat.store (0);
        bar.store (0);
        shownBpm.store (0.0f);
    }

    void setParams (const MetronomeParams& p) { params = p; }

    /** Audio thread: adds the click to every channel. */
    void process (float* const* channels, int numChannels, int numSamples)
    {
        const bool run = params.running;

        if (run && ! wasRunning)
        {
            samplesToNext = 0.0;
            beatInBar = 0;
            barIndex = 0;
            wasTrainer = false;
        }
        else if (! run && wasRunning)
        {
            beat.store (0);
            bar.store (0);
            shownBpm.store (0.0f);
        }

        if (params.trainer && ! wasTrainer)
            barIndex = 0;
        wasTrainer = params.trainer;

        wasRunning = run;

        if (! run && ! voiceOn)
            return;

        const double level = (double) std::min (1.0f, std::max (0.0f, params.level));
        const double peak = 0.8 * level * level;
        const int inBar = std::min (12, std::max (1, params.beatsPerBar));
        const double startBpm = (double) std::min (300.0f, std::max (30.0f, params.bpm));
        const double topBpm = std::max (startBpm, (double) std::min (300.0f, std::max (30.0f, params.topBpm)));
        const double stepBpm = (double) std::min (20.0f, std::max (1.0f, params.stepBpm));
        const int every = std::min (32, std::max (1, params.everyBars));
        const bool useAccent = params.accent && inBar > 1;
        const double decay = std::exp (-1.0 / (rate * 0.007));

        for (int i = 0; i < numSamples; ++i)
        {
            if (run)
            {
                if (samplesToNext <= 0.0)
                {
                    const bool first = beatInBar % inBar == 0;

                    if (first && params.trainer)
                    {
                        // A new bar: the tempo for all of it, set here and nowhere else.
                        liveBpm = std::min (topBpm, startBpm + stepBpm * (double) (barIndex / every));
                        bar.store (barIndex + 1);
                        shownBpm.store ((float) liveBpm);
                        ++barIndex;
                    }
                    else if (! params.trainer)
                    {
                        liveBpm = startBpm;   // a tempo change applies from the next beat, as before
                        shownBpm.store ((float) liveBpm);
                        bar.store (0);
                    }

                    if (liveBpm <= 0.0)
                        liveBpm = startBpm;

                    voiceOn = true;
                    phase = 0.0;
                    env = 1.0;
                    voiceGain = peak * (first && useAccent ? 1.0 : 0.6);
                    phaseStep = 2.0 * 3.14159265358979323846 * (first && useAccent ? 1600.0 : 1000.0) / rate;
                    beat.store (beatInBar % inBar + 1);
                    beatInBar = (beatInBar % inBar + 1) % inBar;
                    samplesToNext += 60.0 * rate / liveBpm;
                }
                samplesToNext -= 1.0;
            }

            if (voiceOn)
            {
                const float s = (float) (std::sin (phase) * env * voiceGain);
                for (int c = 0; c < numChannels; ++c)
                    channels[c][i] += s;

                phase += phaseStep;
                env *= decay;
                if (env < 1.0e-4) voiceOn = false;
            }
        }
    }

    /** Message thread: the beat that last sounded, 1-based, or 0 when stopped. For a blinking light. */
    int getBeat() const { return beat.load(); }

    /** Message thread: the speed trainer's bar (1-based, 0 when not counting) and the tempo now being clicked (0 when stopped). */
    int getTrainerBar() const { return bar.load(); }
    float getCurrentBpm() const { return shownBpm.load(); }

private:
    MetronomeParams params;
    std::atomic<int> beat { 0 }, bar { 0 };
    std::atomic<float> shownBpm { 0.0f };

    double rate = 48000.0;
    bool wasRunning = false, voiceOn = false, wasTrainer = false;
    int beatInBar = 0, barIndex = 0;
    double liveBpm = 0.0;
    double samplesToNext = 0.0, phase = 0.0, phaseStep = 0.0, env = 0.0, voiceGain = 0.0;
};
}
