/*
    Keys.h -- the recorder's backing keyboard: a player that follows a chord for every bar of the song and plays it as a piano, an electric
    piano (Rhodes-like), an organ or a pad, in one of a few styles (held chords, half notes, stabs, off-beat skanks, eighth pulse, arpeggio,
    ballad). Every sound is made in code (no recordings), so there is nothing to license. Plain C++ (no JUCE).

    Like the drums it is driven by the song position: call locate() when the song starts (or loops) and tick() for every sample.
    Settings and the chord of each bar are atomics, so they can be changed from the message thread while it plays.
*/
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace amp::fx
{
class Keys
{
public:
    enum Sound { Piano = 0, Rhodes, Organ, Pad, soundCount };
    static constexpr int maxBars = 64;
    static constexpr int styleCount = 7;
    static constexpr int progressionCount = 10;
    static constexpr int qualityCount = 7;
    static constexpr int steps = 16;

    // ---- names and chord codes ------------------------------------------------------------------------------------------------
    static const char* soundName (int i)
    {
        static const char* n[soundCount] = { "Piano", "Electric piano", "Organ", "Pad" };
        return n[std::clamp (i, 0, soundCount - 1)];
    }

    static const char* styleName (int i)
    {
        static const char* n[styleCount] = { "Held chords", "Half notes", "Quarter stabs", "Off-beat skank", "Eighth pulse", "Arpeggio", "Ballad" };
        return n[std::clamp (i, 0, styleCount - 1)];
    }

    static const char* rootName (int r)
    {
        static const char* n[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        return n[((r % 12) + 12) % 12];
    }

    static const char* qualityName (int q)
    {
        static const char* n[qualityCount] = { "", "m", "7", "m7", "maj7", "sus4", "dim" };
        return n[std::clamp (q, 0, qualityCount - 1)];
    }

    static const char* qualityLongName (int q)
    {
        static const char* n[qualityCount] = { "major", "minor", "dominant 7", "minor 7", "major 7", "sus4", "diminished" };
        return n[std::clamp (q, 0, qualityCount - 1)];
    }

    /** A chord is kept as one number: 0 for none, else 1 + root * 8 + quality. */
    static int code (int root, int quality) { return 1 + (((root % 12) + 12) % 12) * 8 + std::clamp (quality, 0, qualityCount - 1); }
    static int rootOf (int chord) { return chord > 0 ? (chord - 1) / 8 : 0; }
    static int qualityOf (int chord) { return chord > 0 ? (chord - 1) % 8 : 0; }

    struct Step { int offset; int quality; };
    struct Progression { const char* name; int length; Step chords[12]; };

    static const Progression& progression (int index)
    {
        static const Progression list[progressionCount] = {
            { "I  V  vi  IV",          4,  { { 0, 0 }, { 7, 0 }, { 9, 1 }, { 5, 0 } } },
            { "I  IV  V  IV",          4,  { { 0, 0 }, { 5, 0 }, { 7, 0 }, { 5, 0 } } },
            { "vi  IV  I  V",          4,  { { 9, 1 }, { 5, 0 }, { 0, 0 }, { 7, 0 } } },
            { "I  vi  IV  V",          4,  { { 0, 0 }, { 9, 1 }, { 5, 0 }, { 7, 0 } } },
            { "ii  V  I  I (jazz)",    4,  { { 2, 3 }, { 7, 2 }, { 0, 4 }, { 0, 4 } } },
            { "12-bar blues",          12, { { 0, 2 }, { 0, 2 }, { 0, 2 }, { 0, 2 }, { 5, 2 }, { 5, 2 }, { 0, 2 }, { 0, 2 }, { 7, 2 }, { 5, 2 }, { 0, 2 }, { 7, 2 } } },
            { "i  VI  III  VII",       4,  { { 0, 1 }, { 8, 0 }, { 3, 0 }, { 10, 0 } } },
            { "i  iv  v  i",           4,  { { 0, 1 }, { 5, 1 }, { 7, 1 }, { 0, 1 } } },
            { "i  VII  VI  VII",       4,  { { 0, 1 }, { 10, 0 }, { 8, 0 }, { 10, 0 } } },
            { "One chord",             1,  { { 0, 0 } } },
        };
        return list[std::clamp (index, 0, progressionCount - 1)];
    }

    /** What a style plays in a bar: a hit is a step (of 16), its length in steps and what it plays. */
    struct Hit { int step; int length; int what; };     // what: 0 the chord, 1 the bass note, 2 one note of the arpeggio
    struct Style { int count; Hit hits[16]; };

    static const Style& style (int index)
    {
        static const Style list[styleCount] = {
            { 2,  { { 0, 16, 0 }, { 0, 16, 1 } } },
            { 4,  { { 0, 8, 0 }, { 8, 8, 0 }, { 0, 8, 1 }, { 8, 8, 1 } } },
            { 5,  { { 0, 3, 0 }, { 4, 3, 0 }, { 8, 3, 0 }, { 12, 3, 0 }, { 0, 6, 1 } } },
            { 5,  { { 2, 2, 0 }, { 6, 2, 0 }, { 10, 2, 0 }, { 14, 2, 0 }, { 0, 4, 1 } } },
            { 9,  { { 0, 2, 0 }, { 2, 2, 0 }, { 4, 2, 0 }, { 6, 2, 0 }, { 8, 2, 0 }, { 10, 2, 0 }, { 12, 2, 0 }, { 14, 2, 0 }, { 0, 8, 1 } } },
            { 9,  { { 0, 3, 2 }, { 2, 3, 2 }, { 4, 3, 2 }, { 6, 3, 2 }, { 8, 3, 2 }, { 10, 3, 2 }, { 12, 3, 2 }, { 14, 3, 2 }, { 0, 16, 1 } } },
            { 6,  { { 0, 6, 0 }, { 6, 4, 0 }, { 10, 6, 0 }, { 0, 6, 1 }, { 8, 4, 1 }, { 12, 4, 1 } } },
        };
        return list[std::clamp (index, 0, styleCount - 1)];
    }

    /** The notes (MIDI numbers) of a chord, low to high: the root at or just above C3, then third, fifth and seventh (or the octave). */
    static int chordNotes (int chord, int* notes)
    {
        static const int intervals[qualityCount][4] = { { 0, 4, 7, 12 }, { 0, 3, 7, 12 }, { 0, 4, 7, 10 }, { 0, 3, 7, 10 }, { 0, 4, 7, 11 }, { 0, 5, 7, 12 }, { 0, 3, 6, 12 } };
        const int base = 48 + rootOf (chord);
        const int q = qualityOf (chord);
        const int count = (q == 2 || q == 3 || q == 4) ? 4 : 3;

        for (int i = 0; i < count; ++i)
            notes[i] = base + intervals[q][i];

        return count;
    }

    // ---- settings (any thread) -----------------------------------------------------------------------------------------------
    void setOn (bool on) { enabled.store (on); }
    bool getOn() const { return enabled.load(); }
    void setSound (int s) { sound.store (std::clamp (s, 0, soundCount - 1)); }
    int getSound() const { return sound.load(); }
    void setStyle (int s) { styleIndex.store (std::clamp (s, 0, styleCount - 1)); }
    int getStyle() const { return styleIndex.load(); }
    void setLevel (float level0to10) { level.store (std::clamp (level0to10, 0.0f, 10.0f)); }
    float getLevel() const { return level.load(); }
    void setKey (int k) { keyRoot.store (((k % 12) + 12) % 12); }
    int getKey() const { return keyRoot.load(); }
    void setProgression (int p) { progressionIndex.store (std::clamp (p, 0, progressionCount - 1)); }
    int getProgression() const { return progressionIndex.load(); }

    void setChord (int bar, int chord) { if (bar >= 0 && bar < maxBars) chords[bar].store (std::clamp (chord, 0, 96)); }
    int getChord (int bar) const { return bar >= 0 && bar < maxBars ? chords[bar].load() : 0; }

    /** Writes the chord of every bar from a progression in a key (the player's own changes to a bar come after this). */
    void fillProgression (int key, int prog)
    {
        setKey (key);
        setProgression (prog);
        const auto& p = progression (prog);

        for (int b = 0; b < maxBars; ++b)
        {
            const auto& s = p.chords[b % p.length];
            setChord (b, code (key + s.offset, s.quality));
        }
    }

    // ---- audio thread --------------------------------------------------------------------------------------------------------
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        reset();
    }

    void reset()
    {
        for (auto& v : voices) v = {};
        noiseState = 2463534242u;
    }

    /** Starts the grid at `position` (samples from the start of bar 1) at `samplesPerBeat`; the first step is the first one at or after it. */
    void locate (int64_t position, double samplesPerBeat)
    {
        stepLen = samplesPerBeat * 0.25;
        int64_t s = (int64_t) std::floor (((double) position - 0.5) / stepLen) - 2;
        while ((double) s * stepLen < (double) position - 0.5) ++s;
        nextStep = s;
        nextTrigger = (double) s * stepLen;
    }

    /** One sample of the keys at `position`, added to l and r. Call for every sample, in order. */
    void tick (int64_t position, float& l, float& r)
    {
        if (enabled.load (std::memory_order_relaxed))
        {
            while ((double) position >= nextTrigger)
            {
                play (nextStep);
                ++nextStep;
                nextTrigger = (double) nextStep * stepLen;
            }
        }

        if (anyActive())
            render (l, r);
    }

private:
    struct Voice
    {
        bool active = false;
        int sound = 0;
        float freq = 0.0f, vel = 0.0f, pan = 0.0f;
        int64_t age = 0, gate = 0;
        float ph[6] {};
        float e[6] {}, dm[6] {};       // envelopes that fall by a fixed factor every sample (cheaper than an exp per sample)
        float relMul = 1.0f, damp = 1.0f;
        float lp = 0.0f;
    };

    static float fastSin (float cycles)
    {
        float x = cycles - std::floor (cycles);        // 0..1
        x = x > 0.5f ? x - 1.0f : x;                    // -0.5..0.5
        float y = 4.0f * x * (1.0f - 2.0f * std::fabs (x));
        return 0.225f * (y * std::fabs (y) - y) + y;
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

    void start (int midi, int64_t gateSamples, float vel)
    {
        Voice* slot = nullptr;
        for (auto& v : voices) if (! v.active) { slot = &v; break; }

        if (slot == nullptr)
        {
            slot = &voices[0];
            for (auto& v : voices) if (v.age > slot->age) slot = &v;     // the oldest is stolen
        }

        *slot = {};
        slot->active = true;
        slot->sound = sound.load();
        slot->freq = 440.0f * std::pow (2.0f, ((float) midi - 69.0f) / 12.0f);
        slot->gate = std::max<int64_t> (1, gateSamples);
        slot->vel = vel;
        slot->pan = std::clamp (((float) midi - 60.0f) / 36.0f, -0.5f, 0.5f) * 0.6f;
        slot->ph[1] = 0.13f;      // saws do not all start at the same place
        const float dt = 1.0f / (float) rate;

        if (slot->sound == Piano)
        {
            const float decay = 1.1f + std::max (0.0f, slot->freq - 130.0f) * 0.0022f;
            for (int n = 1; n <= 5; ++n) { slot->e[n - 1] = 1.0f; slot->dm[n - 1] = std::exp (-dt * decay * (0.75f + 0.5f * (float) n)); }
            slot->relMul = std::exp (-dt * 14.0f);
        }
        else if (slot->sound == Rhodes)
        {
            const float rates[3] = { 1.3f, 11.0f, 4.0f };
            for (int k = 0; k < 3; ++k) { slot->e[k] = 1.0f; slot->dm[k] = std::exp (-dt * rates[k]); }
            slot->relMul = std::exp (-dt * 9.0f);
        }
    }

    void play (int64_t step)
    {
        const int bar = step >= 0 ? (int) (step / steps) : -1;
        const int inBar = (int) (((step % steps) + steps) % steps);

        if (bar < 0 || bar >= maxBars)
            return;

        const int chord = chords[bar].load();

        if (chord <= 0)
            return;

        int notes[4];
        const int count = chordNotes (chord, notes);
        const auto& st = style (styleIndex.load());
        const int snd = sound.load();

        for (int h = 0; h < st.count; ++h)
        {
            const auto& hit = st.hits[h];

            if (hit.step != inBar)
                continue;

            // A note ends a hair before its time so the next one of the same chord does not pile up on it.
            const int64_t gate = (int64_t) (stepLen * (double) hit.length * 0.96);

            if (hit.what == 1)
            {
                start (notes[0] - 12, gate, snd == Pad ? 0.5f : 0.75f);
            }
            else if (hit.what == 2)
            {
                static const int pattern[8] = { 0, 1, 2, 3, 2, 1, 2, 3 };
                start (notes[pattern[(inBar / 2) & 7] % count] + 12 * (pattern[(inBar / 2) & 7] >= count ? 1 : 0), gate, 0.7f);
            }
            else
            {
                const float accent = inBar == 0 ? 0.85f : 0.7f;
                for (int n = 0; n < count; ++n)
                    start (notes[n], gate, accent * (1.0f - 0.04f * (float) n));
            }
        }
    }

    void render (float& l, float& r)
    {
        const float lv = level.load();
        const float gain = std::pow (10.0f, (lv - 6.0f) * 2.5f / 20.0f) * (lv < 0.5f ? lv * 2.0f : 1.0f) * 0.17f;
        const float dt = 1.0f / (float) rate;
        float outL = 0.0f, outR = 0.0f;

        for (auto& v : voices)
        {
            if (! v.active) continue;

            const float t = (float) v.age * dt;
            const float held = (float) v.gate * dt;
            const float off = t > held ? t - held : 0.0f;          // how long since the key was let go
            float s = 0.0f;

            switch (v.sound)
            {
                case Piano:
                {
                    static const float amps[5] = { 1.0f, 0.45f, 0.30f, 0.22f, 0.17f };
                    if (off > 0.0f) v.damp *= v.relMul;
                    float sum = 0.0f;

                    for (int n = 1; n <= 5; ++n)
                    {
                        v.ph[n - 1] += v.freq * (float) n * (1.0f + 0.0002f * (float) (n * n)) * dt;      // a touch sharp, like a string
                        sum += fastSin (v.ph[n - 1]) * v.e[n - 1] * amps[n - 1];
                        v.e[n - 1] *= v.dm[n - 1];
                    }

                    const float hammer = t < 0.012f ? noise() * (1.0f - t / 0.012f) * 0.25f : 0.0f;
                    s = (sum * std::min (1.0f, t * 900.0f) + hammer) * v.damp * 0.75f;
                    if (v.damp < 1.0e-3f || t > 9.0f) v.active = false;
                    break;
                }
                case Rhodes:
                {
                    if (off > 0.0f) v.damp *= v.relMul;
                    v.ph[0] += v.freq * dt;
                    v.ph[1] += v.freq * dt;
                    v.ph[2] += v.freq * 7.0f * dt;
                    const float index = v.vel * (1.5f * v.e[2] + 0.35f);
                    const float body = fastSin (v.ph[0] + index * fastSin (v.ph[1])) * v.e[0];
                    const float bell = fastSin (v.ph[2]) * v.e[1] * 0.18f * v.vel;
                    const float tremolo = 1.0f + 0.10f * fastSin (t * 4.6f);
                    for (int k = 0; k < 3; ++k) v.e[k] *= v.dm[k];
                    s = (body + bell) * tremolo * v.damp * std::min (1.0f, t * 700.0f) * 0.85f;
                    if (v.damp < 1.0e-3f || t > 9.0f) v.active = false;
                    break;
                }
                case Organ:
                {
                    static const float bars[6] = { 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f };
                    static const float lvls[6] = { 0.5f, 1.0f, 0.8f, 0.5f, 0.35f, 0.22f };
                    const float env = std::min (1.0f, t * 250.0f) * (off > 0.0f ? std::max (0.0f, 1.0f - off * 22.0f) : 1.0f);
                    float sum = 0.0f;
                    const float vib = 1.0f + 0.0025f * fastSin (t * 6.2f);

                    for (int k = 0; k < 6; ++k)
                    {
                        v.ph[k] += v.freq * bars[k] * vib * dt;
                        sum += fastSin (v.ph[k]) * lvls[k];
                    }

                    const float click = t < 0.006f ? noise() * 0.12f * (1.0f - t / 0.006f) : 0.0f;
                    s = (sum * 0.32f + click) * env;
                    if (off > 0.05f) v.active = false;
                    break;
                }
                case Pad:
                default:
                {
                    const float attack = std::min (1.0f, t * 3.0f);
                    const float release = off > 0.0f ? std::exp (-off * 4.5f) : 1.0f;
                    v.ph[0] += v.freq * 0.997f * dt;
                    v.ph[1] += v.freq * 1.003f * dt;
                    v.ph[2] += v.freq * 0.5f * dt;
                    v.ph[0] -= std::floor (v.ph[0]);
                    v.ph[1] -= std::floor (v.ph[1]);
                    v.ph[2] -= std::floor (v.ph[2]);
                    const float saw = (v.ph[0] * 2.0f - 1.0f) + (v.ph[1] * 2.0f - 1.0f);
                    const float cutoff = std::min (0.30f, 2.0f * 3.14159265f * (1100.0f + 900.0f * std::min (1.0f, t * 0.8f)) * dt);
                    v.lp += cutoff * (saw * 0.5f - v.lp);
                    s = (v.lp * 0.8f + fastSin (v.ph[2]) * 0.35f) * attack * release;
                    if (release < 1.0e-3f) v.active = false;
                    break;
                }
            }

            for (int k = 0; k < 6; ++k) v.ph[k] -= std::floor (v.ph[k]);
            ++v.age;
            s *= v.vel * gain;
            outL += s * (1.0f - std::max (0.0f, v.pan));
            outR += s * (1.0f + std::min (0.0f, v.pan));
        }

        l += outL;
        r += outR;
    }

    std::atomic<bool> enabled { false };
    std::atomic<int> sound { Rhodes }, styleIndex { 0 }, keyRoot { 0 }, progressionIndex { 0 };
    std::atomic<float> level { 6.0f };
    std::atomic<int> chords[maxBars] {};
    double rate = 48000.0, stepLen = 7200.0, nextTrigger = 0.0;
    int64_t nextStep = 0;
    uint32_t noiseState = 2463534242u;
    Voice voices[24];
};
}
