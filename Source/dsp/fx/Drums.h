/* Drums -- a small drum machine for the recorder's backing: a synthesised kit (no samples, so nothing to license or ship), ten patterns,
   swing and a fill every few bars. Plain C++ (no JUCE).

   It is driven by the song position, not by its own clock: tick (position) is called for every sample of the recorder's Playing state
   with the sample position counted from the start of bar 1, so a loop, a seek or a tempo that was fixed at the start can never leave it
   out of step. Everything is on the audio thread except the settings, which are atomics.

   The kit: kick (a sine that drops in pitch), snare (a tone and filtered noise), closed and open hi-hat (high-passed noise; a closed hit
   chokes the open one), tom, ride and crash (noise and inharmonic partials). Each pattern is sixteen steps of a bar in 4/4, for each
   voice a velocity (0 for none). A fill plays instead of the last bar of every N bars: the last four steps become snare and tom hits,
   and the next bar starts on a crash. */
#pragma once
#include "SampleSet.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace amp::fx
{
class Drums
{
public:
    enum Voice { Kick = 0, Snare, HatClosed, HatOpen, Tom, Ride, Crash, voiceCount };
    static constexpr int kitSlots = voiceCount + 1;      // the voices, and a second (lower) tom
    static constexpr int TomLow = voiceCount;
    static constexpr int steps = 16;
    static constexpr int patternCount = 10;

    struct Pattern
    {
        const char* name;
        const char* lane[voiceCount];     // 16 characters each: '.' none, 'o' ghost, 'x' normal, 'X' accent
        float swing;                      // the feel it suggests, 0..0.35
        bool swingEighths;                // swing the off-beat eighths (a shuffle) instead of the off-beat sixteenths
    };

    static const Pattern& pattern (int index)
    {
        static const Pattern list[patternCount] = {
            { "Rock 8ths",        { "X.......x.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "................", "................", "................", "................" }, 0.0f, false },
            { "Rock 16ths hats",  { "X.......x.x.....", "....X.......X...", "xoxoxoxoxoxoxoxo", "................", "................", "................", "................" }, 0.0f, false },
            { "Half-time",        { "X.........x.....", "........X.......", "x.x.x.x.x.x.x.x.", "................", "................", "................", "................" }, 0.0f, false },
            { "Shuffle",          { "X.....x.X.....x.", "....X.......X...", "................", "................", "................", "x.x.x.x.x.x.x.x.", "................" }, 0.33f, true },
            { "Funk 16ths",       { "X..x..x...x..x..", "....X..o.o..X..o", "xoxoxoxoxoxoxoxo", "................", "................", "................", "................" }, 0.12f, false },
            { "Ballad",           { "X.......x.......", "....x.......x...", "x...x...x...x...", "................", "................", "................", "................" }, 0.0f, false },
            { "Four on the floor",{ "X...X...X...X...", "....X.......X...", "................", "..x...x...x...x.", "................", "................", "................" }, 0.0f, false },
            { "Punk",             { "X...x...X...x...", "....X.......X...", "xxxxxxxxxxxxxxxx", "................", "................", "................", "................" }, 0.0f, false },
            { "Metal double kick",{ "XxxxxxxxXxxxxxxx", "........X.......", "................", "................", "................", "x.x.x.x.x.x.x.x.", "................" }, 0.0f, false },
            { "Reggae one drop",  { "........X.......", "........X.......", "x.x.x.x.x.x.x.x.", "................", "o.......o.......", "................", "................" }, 0.0f, false },
        };
        return list[std::clamp (index, 0, patternCount - 1)];
    }

    /** The velocity (0..1) a pattern plays for a voice at a step (0 for none). */
    static float cell (int patternIndex, int voice, int step)
    {
        const char c = pattern (patternIndex).lane[voice][step & 15];
        return c == 'X' ? 1.0f : c == 'x' ? 0.78f : c == 'o' ? 0.38f : 0.0f;
    }

    // ---- settings (any thread) -----------------------------------------------------------------------------------------------
    void setOn (bool on) { enabled.store (on); }
    bool getOn() const { return enabled.load(); }

    /** Recorded hits for a voice (or TomLow); the set must stay alive for as long as the drums do. nullptr plays the synthesised one. Any thread. */
    void setKit (int slot, const SampleSet* set)
    {
        if (slot >= 0 && slot < kitSlots) kit[slot].store (set);
    }

    /** Whether a voice (or TomLow) plays a recording. */
    bool hasKit (int slot) const { return slot >= 0 && slot < kitSlots && kit[slot].load() != nullptr; }

    void setPattern (int p) { patternIndex.store (std::clamp (p, 0, patternCount - 1)); }
    int getPattern() const { return patternIndex.load(); }
    void setLevel (float level0to10) { level.store (std::clamp (level0to10, 0.0f, 10.0f)); }
    float getLevel() const { return level.load(); }
    /** 0 = no fills, otherwise a fill in the last bar of every N bars (2, 4 or 8). */
    void setFillEvery (int bars) { fillEvery.store (std::clamp (bars, 0, 16)); }
    int getFillEvery() const { return fillEvery.load(); }
    /** The swing amount, 0..0.35 (0.33 is a triplet feel). */
    void setSwing (float s) { swing.store (std::clamp (s, 0.0f, 0.35f)); }
    float getSwing() const { return swing.load(); }
    /** The step (0..15) that last sounded, for the display. */
    int getShownStep() const { return shownStep.load(); }
    bool getShownFill() const { return shownFill.load(); }

    // ---- audio thread --------------------------------------------------------------------------------------------------------
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v = {};
        for (auto& pool : hits) for (auto& h : pool) h.stop();
        for (auto& c : hitCount) c = 0;
        noiseState = 12345u;
        chokeOpen = false;
        lastL = lastR = 0.0f;
    }

    /** Starts the grid at `position` (samples from the start of bar 1) at `samplesPerBeat`; the first hit is the first one at or after it. */
    void locate (int64_t position, double samplesPerBeat)
    {
        stepLen = samplesPerBeat * 0.25;
        swingNow = swing.load();
        swingEighthsNow = pattern (patternIndex.load()).swingEighths;
        int64_t s = (int64_t) std::floor (((double) position - 0.5) / stepLen) - 2;
        while (triggerAt (s) < (double) position - 0.5) ++s;
        nextStep = s;
        nextTrigger = triggerAt (s);
    }

    /** Where (in samples) the hit of a step falls with the current swing; for the checks. */
    double triggerPosition (int64_t step) const { return triggerAt (step); }

    /** One sample of the drums at `position`, added to l and r. Call for every sample, in order. */
    void tick (int64_t position, float& l, float& r)
    {
        if (! enabled.load (std::memory_order_relaxed))
        {
            if (anyActive() || anySampleActive()) decayOnly (l, r);
            return;
        }

        while ((double) position >= nextTrigger)
        {
            hit (nextStep);
            ++nextStep;
            nextTrigger = triggerAt (nextStep);
        }

        decayOnly (l, r);
    }

private:
    static constexpr float sampleBoost = 1.2f;   // recorded hits are normalised to a common level; this brings it to where the synthesised kit sits

    struct VoiceState
    {
        bool active = false;
        float amp = 0.0f, vel = 0.0f;
        double phase = 0.0, age = 0.0;    // seconds
        float lp = 0.0f, hp = 0.0f;       // filters on the noise
        float pan = 0.0f;
    };

    double triggerAt (int64_t step) const
    {
        double t = (double) step * stepLen;

        if (swingNow > 0.0f)
        {
            const int inBeat = (int) (((step % 4) + 4) % 4);
            if (swingEighthsNow ? inBeat == 2 : (inBeat & 1) == 1)
                t += (double) swingNow * stepLen * (swingEighthsNow ? 2.0 : 1.0);
        }

        return t;
    }

    bool anySampleActive() const
    {
        for (const auto& pool : hits) for (const auto& h : pool) if (h.active()) return true;
        return false;
    }

    bool anyActive() const
    {
        for (const auto& v : voices) if (v.active) return true;
        return false;
    }

    float noise()
    {
        noiseState = noiseState * 1664525u + 1013904223u;
        return (float) (int32_t) noiseState * (1.0f / 2147483648.0f);
    }

    /** A recorded hit: into the voice's free slot (or its oldest), the layer velocity falls in. Recorded hits carry their own stereo image. */
    bool triggerSample (int slot, float velocity)
    {
        const auto* set = kit[slot].load (std::memory_order_acquire);
        if (set == nullptr) return false;
        const auto* zone = set->hit (velocity, hitCount[slot]++);
        if (zone == nullptr) return false;

        SamplePlayer* target = &hits[slot][0];
        for (auto& h : hits[slot]) { if (! h.active()) { target = &h; break; } if (h.age > target->age) target = &h; }
        target->start (zone, 1.0, rate, 0.55f + 0.45f * velocity, 0.0f);
        return true;
    }

    void trigger (int voice, float velocity, float pan = 0.0f)
    {
        const int slot = voice == Tom && pan > 0.0f ? TomLow : voice;

        if (triggerSample (slot, velocity))
        {
            if (voice == HatClosed)                                        // a closed hat chokes the open one
                for (auto& h : hits[HatOpen]) h.release (0.02, rate);
            voices[voice].active = false;
            return;
        }

        auto& v = voices[voice];
        v.active = true;
        v.vel = velocity;
        v.phase = 0.0;
        v.age = 0.0;
        v.amp = 1.0f;
        v.pan = pan;
        if (voice == HatClosed) voices[HatOpen].active = false;    // a closed hat chokes the open one
    }

    void hit (int64_t step)
    {
        const int inBar = (int) (((step % steps) + steps) % steps);
        const int64_t bar = step >= 0 ? step / steps : -1;
        const int every = fillEvery.load();
        const bool fillBar = every > 0 && bar >= 0 && (bar % every) == every - 1;
        const bool crashNow = every > 0 && bar >= 1 && (bar % every) == 0 && inBar == 0;
        const int p = patternIndex.load();

        shownStep.store (inBar);
        shownFill.store (fillBar);

        if (inBar == 0)
        {
            swingNow = swing.load();                              // a new swing or pattern takes hold at the next bar
            swingEighthsNow = pattern (patternIndex.load()).swingEighths;
        }

        // A little human variation in loudness, the same every time through.
        const float wobble = 1.0f + 0.06f * noise();

        for (int voice = 0; voice < voiceCount; ++voice)
        {
            float vel = cell (p, voice, inBar);

            if (fillBar && inBar >= 12)
            {
                if (voice == Snare) vel = (inBar == 12 || inBar == 15) ? 0.95f : 0.7f;
                else if (voice == Tom) vel = (inBar == 13 || inBar == 14) ? 0.9f : 0.0f;
                else if (voice != Kick) vel = 0.0f;
                if (voice == Kick && inBar > 12) vel = 0.0f;
            }

            if (voice == Crash) vel = crashNow ? 1.0f : 0.0f;
            if (voice == Kick && crashNow) vel = std::max (vel, 1.0f);

            if (vel > 0.0f)
                trigger (voice, std::min (1.0f, vel * wobble), voice == Tom ? (inBar == 13 ? -0.3f : 0.3f) : voice == HatClosed || voice == HatOpen ? 0.2f : 0.0f);
        }
    }

    void decayOnly (float& l, float& r)
    {
        const float gain = std::pow (10.0f, (level.load() - 6.0f) * 2.5f / 20.0f) * (level.load() < 0.5f ? level.load() * 2.0f : 1.0f) * 0.55f;
        const double dt = 1.0 / rate;
        float outL = 0.0f, outR = 0.0f;

        for (int i = 0; i < voiceCount; ++i)
        {
            auto& v = voices[i];
            if (! v.active) continue;

            const float t = (float) v.age;
            float s = 0.0f;

            switch (i)
            {
                case Kick:
                {
                    const double f = 48.0 + 120.0 * std::exp (-t * 38.0);
                    v.phase += 6.283185307179586 * f * dt;
                    const float body = (float) std::sin (v.phase) * std::exp (-t * 11.0f);
                    const float click = noise() * std::exp (-t * 900.0f) * 0.35f;
                    s = (body + click) * 0.95f;
                    if (t > 0.5f) v.active = false;
                    break;
                }
                case Snare:
                {
                    v.phase += 6.283185307179586 * (185.0 + 60.0 * std::exp (-t * 40.0)) * dt;
                    const float tone = (float) std::sin (v.phase) * std::exp (-t * 24.0f) * 0.55f;
                    const float n = noise();
                    v.hp += 0.55f * (n - v.hp);                 // noise with the lows taken off
                    const float hiss = (n - v.hp) * std::exp (-t * 14.0f) * 0.8f;
                    s = tone + hiss;
                    if (t > 0.45f) v.active = false;
                    break;
                }
                case HatClosed:
                case HatOpen:
                {
                    const float n = noise();
                    v.hp += 0.72f * (n - v.hp);
                    const float decay = i == HatClosed ? 70.0f : 9.0f;
                    s = (n - v.hp) * std::exp (-t * decay) * 0.42f;
                    if (t > (i == HatClosed ? 0.18f : 0.9f)) v.active = false;
                    break;
                }
                case Tom:
                {
                    v.phase += 6.283185307179586 * (105.0 + 70.0 * std::exp (-t * 14.0)) * dt;
                    s = (float) std::sin (v.phase) * std::exp (-t * 8.0f) * 0.9f;
                    if (t > 0.6f) v.active = false;
                    break;
                }
                case Ride:
                case Crash:
                {
                    const float n = noise();
                    v.hp += 0.6f * (n - v.hp);
                    const float partials = (float) (std::sin (6.283185307179586 * 3370.0 * (double) t) + std::sin (6.283185307179586 * 5210.0 * (double) t) * 0.8
                                                    + std::sin (6.283185307179586 * 7390.0 * (double) t) * 0.6) * 0.12f;
                    const float decay = i == Ride ? 5.5f : 2.4f;
                    s = ((n - v.hp) * 0.32f + partials) * std::exp (-t * decay) * (i == Ride ? 0.5f : 0.7f);
                    if (t > (i == Ride ? 1.2f : 2.6f)) v.active = false;
                    break;
                }
                default: break;
            }

            v.age += dt;
            s *= v.vel * gain;
            outL += s * (1.0f - std::max (0.0f, v.pan));
            outR += s * (1.0f + std::min (0.0f, v.pan));
        }

        float sampleL = 0.0f, sampleR = 0.0f;

        for (auto& pool : hits)
            for (auto& h : pool)
                if (h.active()) h.add (sampleL, sampleR);

        outL += sampleL * gain * sampleBoost;
        outR += sampleR * gain * sampleBoost;

        l += outL;
        r += outR;
    }

    double rate = 48000.0;
    std::atomic<bool> enabled { false };
    std::atomic<int> patternIndex { 0 }, fillEvery { 0 }, shownStep { 0 };
    std::atomic<bool> shownFill { false };
    std::atomic<float> level { 2.5f }, swing { 0.0f };

    // audio thread
    double stepLen = 7200.0, nextTrigger = 0.0;
    int64_t nextStep = 0;
    float swingNow = 0.0f;
    bool swingEighthsNow = false, chokeOpen = false;
    uint32_t noiseState = 12345u;
    float lastL = 0.0f, lastR = 0.0f;
    VoiceState voices[voiceCount];
    std::atomic<const SampleSet*> kit[kitSlots] {};
    SamplePlayer hits[kitSlots][8];
    int hitCount[kitSlots] {};
};
}
