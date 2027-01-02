/*
    Blocks.h -- the blocks of the signal chain and their parameters, in plain C++
    (no JUCE) so the order rules can be unit-tested.

    The chain is: input, then every block once in a user-chosen order, then output.
    The amp and the cabinet are anchors: they cannot be dragged, and the cabinet
    always stays after the amp. Everything else can sit anywhere, including
    before the amp (where it works on the mono guitar signal).

    Parameter IDs belong to the block, never to a position, so reordering never
    changes what an automation lane controls. Existing IDs never change; new
    ones are only ever added (so "boost.level" is the Gain knob and "boost.tone" the Treble knob; "comp.attack" is a
    two-way switch, 0 fast and 10 slow, and "comp.blend" is no longer on screen). Knob values run 0..10 and are divided by ten
    before they reach the DSP.
*/
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace blocks
{
// Gate, Trem and Mod are last in this list (the ids index the table, and a block's id never changes) but sit elsewhere in the default chain order.
// Mod is the Phaser (it was one Modulation block with a chorus, flanger and phaser mode; the chorus and the flanger are now pedals of their own).
// Jade, Lemon, Gilt and Gnaw are the four extra drive pedals (a green mid-hump overdrive, a plain op-amp overdrive, a transparent overdrive and a
// hard-clipping distortion); they start off the board and sit after Drive in the default order.
// Fuzz, Octave and Harmonizer come after them (a two-transistor fuzz, an analog-style octave up and down, and a key-and-scale harmony voice). They start off
// the board too. Contour is the seven-band EQ pedal (sliders at 100 Hz to 6.4 kHz and a Level slider, each +-15 dB); it works before or after the amp and starts off the board too.
// Wah is the filter pedal swept by the Pedal knob, by MIDI control change 11 (an expression pedal) or by how hard you pick (Auto); it sits before the drives, after the pitch pedals, and starts off the board too.
// Sustain is the sustainer: it holds a note at one level as it dies away (compressor-like, with a blooming release and a little saturation), so it sings without more gain; it sits after the compressor, before the pitch pedals, and starts off the board too.
// Octave and Harmonizer listen to one note, so they sit in front of the drives in the default order, where the guitar is still clean.
enum Id : int { Comp, Boost, Drive, Amp, Cab, Eq, Delay, Reverb, Gate, Trem, Mod, Chorus, Flanger, Jade, Lemon, Gilt, Gnaw, Fuzz, Octave, Harmonizer, Contour, Wah, Sustain, Count };
constexpr Id Phaser = Mod;

constexpr int maxKnobs = 11;

struct Knob
{
    const char* id;
    const char* label;
    float def;          // default, in knob units (0..10)
};

struct Info
{
    const char* key;         // saved in the chain order
    const char* name;        // page title
    const char* shortName;   // chain strip label
    const char* onId;        // the on/off parameter; nullptr for the amp, which is always on
    bool movable;            // can be dragged in the strip
    bool defaultOn;
    bool ready;              // shown in the interface (an effect is hidden until its processing exists)
    int numKnobs;
    Knob knobs[maxKnobs];
};

// Not "ready" means the block is declared (parameters exist, saved states carry them) but not shown yet.
inline constexpr Info table[Count] =
{
    { "comp",   "Compressor", "Comp",   "comp.on",   true,  false, true, 4,
      { { "comp.sustain", "Comp", 5.0f }, { "comp.level", "Level", 5.0f }, { "comp.attack", "Attack", 0.0f }, { "comp.blend", "Blend", 10.0f } } },
    { "boost",  "Boost",      "Boost",  "boost.on",  true,  false, true, 4,
      { { "boost.level", "Gain", 6.0f }, { "boost.tone", "Treble", 5.0f }, { "boost.out", "Level", 8.0f }, { "boost.bass", "Bass", 5.0f } } },
    { "drive",  "Drive",      "Drive",  "drive.on",  true,  false, true, 3,
      { { "drive.drive", "Drive", 4.0f }, { "drive.tone", "Tone", 7.5f }, { "drive.level", "Level", 5.0f } } },
    { "amp",    "Amp",        "Amp",    nullptr,     false, true,  true,  0, {} },
    { "cab",    "Cabinet",    "Cab",    "cab",       false, true,  true,  7,
      { { "cab.blend", "IR 2 blend", 0.0f }, { "cab.level", "Level", 5.0f }, { "cab.align", "Align", 5.0f }, { "cab.position", "Position", 5.0f },
        { "cab.distance", "Distance", 5.0f }, { "cab.lowcut", "Low cut", 0.0f }, { "cab.highcut", "High cut", 10.0f } } },
    { "eq",     "EQ",         "EQ",     "eq.on",     true,  false, true, 11,
      { { "eq.b0", "31", 5.0f }, { "eq.b1", "62", 5.0f }, { "eq.b2", "125", 5.0f }, { "eq.b3", "250", 5.0f }, { "eq.b4", "500", 5.0f },
        { "eq.b5", "1k", 5.0f }, { "eq.b6", "2k", 5.0f }, { "eq.b7", "4k", 5.0f }, { "eq.b8", "8k", 5.0f }, { "eq.b9", "16k", 5.0f },
        { "eq.level", "Level", 5.0f } } },
    { "delay",  "Delay",      "Delay",  "delay.on",  true,  false, true, 8,
      { { "delay.time", "Time", 3.5f }, { "delay.feedback", "Repeats", 3.0f }, { "delay.mix", "Mix", 3.0f }, { "delay.tone", "Tone", 6.0f }, { "delay.duck", "Duck", 0.0f }, { "delay.return", "Return", 5.0f }, { "delay.wobble", "Wobble", 5.0f }, { "delay.lowcut", "Low cut", 0.0f } } },
    { "reverb", "Reverb",     "Reverb", "reverb.on", true,  true,  true,  11,
      { { "room", "Mix", 5.0f }, { "reverb.decay", "Decay", 5.0f }, { "reverb.size", "Size", 5.0f }, { "reverb.tone", "Tone", 5.0f }, { "reverb.shimmer", "Shimmer", 0.0f },
        { "reverb.shdelay", "Shim Delay", 0.0f }, { "reverb.shswell", "Shim Swell", 5.0f }, { "reverb.shtone", "Shim Tone", 5.0f }, { "reverb.shlow", "Shim Low", 5.0f }, { "reverb.predelay", "Pre-delay", 0.0f }, { "reverb.lowcut", "Low cut", 0.0f } } },
    { "gate",   "Noise Gate", "Gate",   "gate.on",   true,  false, true, 4,
      { { "gate.threshold", "Threshold", 4.1f }, { "gate.release", "Release", 4.0f }, { "gate.depth", "Depth", 7.0f }, { "gate.hold", "Hold", 5.0f } } },
    { "trem",   "Tremolo",    "Trem",   "trem.on",   true,  false, true, 4,
      { { "trem.rate", "Rate", 6.0f }, { "trem.depth", "Depth", 5.0f }, { "trem.shape", "Shape", 0.0f }, { "trem.pan", "Pan", 0.0f } } },
    { "mod",    "Phaser",     "Phaser", "mod.on",    true,  false, true, 6,
      { { "mod.rate", "Rate", 4.0f }, { "mod.depth", "Depth", 5.0f }, { "mod.mix", "Mix", 6.0f }, { "mod.feedback", "Feedback", 5.0f }, { "mod.width", "Width", 5.0f }, { "mod.lowcut", "Low cut", 0.0f } } },
    { "chorus", "Chorus",     "Chorus", "chorus.on", true,  false, true, 6,
      { { "chorus.rate", "Rate", 4.0f }, { "chorus.depth", "Depth", 5.0f }, { "chorus.mix", "Mix", 6.0f }, { "chorus.width", "Width", 5.0f }, { "chorus.lowcut", "Low cut", 0.0f }, { "chorus.tone", "Tone", 10.0f } } },
    { "flanger", "Flanger",   "Flanger", "flanger.on", true, false, true, 7,
      { { "flanger.rate", "Rate", 3.0f }, { "flanger.depth", "Depth", 6.0f }, { "flanger.mix", "Mix", 6.0f }, { "flanger.manual", "Manual", 3.0f },
        { "flanger.feedback", "Feedback", 5.0f }, { "flanger.width", "Width", 5.0f }, { "flanger.lowcut", "Low cut", 0.0f } } },
    { "jade",   "Jade Overdrive", "Jade", "jade.on", true, false, true, 3,
      { { "jade.drive", "Drive", 4.0f }, { "jade.tone", "Tone", 5.0f }, { "jade.level", "Level", 5.0f } } },
    { "lemon",  "Lemon Overdrive", "Lemon", "lemon.on", true, false, true, 2,
      { { "lemon.gain", "Gain", 6.0f }, { "lemon.level", "Level", 5.0f } } },
    { "gilt",   "Gilt Overdrive", "Gilt", "gilt.on", true, false, true, 3,
      { { "gilt.gain", "Gain", 4.0f }, { "gilt.treble", "Treble", 5.0f }, { "gilt.level", "Level", 5.0f } } },
    { "gnaw",   "Gnaw Distortion", "Gnaw", "gnaw.on", true, false, true, 3,
      { { "gnaw.distortion", "Distortion", 5.0f }, { "gnaw.filter", "Filter", 3.0f }, { "gnaw.volume", "Volume", 5.0f } } },
    { "fuzz",   "Fuzz", "Fuzz", "fuzz.on", true, false, true, 3,
      { { "fuzz.fuzz", "Fuzz", 6.0f }, { "fuzz.tone", "Tone", 6.0f }, { "fuzz.level", "Level", 5.0f } } },
    { "octave", "Octave", "Octave", "octave.on", true, false, true, 4,
      { { "octave.down", "Down", 6.0f }, { "octave.up", "Up", 3.0f }, { "octave.dry", "Dry", 7.0f }, { "octave.tone", "Tone", 6.0f } } },
    { "harmonizer", "Harmonizer", "Harmony", "harmonizer.on", true, false, true, 6,
      { { "harmonizer.key", "Key", 8.1818f }, { "harmonizer.scale", "Scale", 2.0f }, { "harmonizer.interval", "Interval", 4.2857f },
        { "harmonizer.harmony", "Harmony", 5.0f }, { "harmonizer.tone", "Tone", 6.0f }, { "harmonizer.chords", "Chords", 0.0f } } },
    { "contour", "Contour", "Contour", "contour.on", true, false, true, 8,
      { { "contour.b0", "100", 5.0f }, { "contour.b1", "200", 5.0f }, { "contour.b2", "400", 5.0f }, { "contour.b3", "800", 5.0f }, { "contour.b4", "1.6k", 5.0f },
        { "contour.b5", "3.2k", 5.0f }, { "contour.b6", "6.4k", 5.0f }, { "contour.level", "Level", 5.0f } } },
    { "wah", "Wah", "Wah", "wah.on", true, false, true, 4,
      { { "wah.pedal", "Pedal", 5.0f }, { "wah.peak", "Peak", 5.0f }, { "wah.auto", "Auto", 0.0f }, { "wah.level", "Level", 5.0f } } },
    { "sustain", "Sustainer", "Sustain", "sustain.on", true, false, true, 5,
      { { "sustain.sustain", "Sustain", 5.0f }, { "sustain.tone", "Tone", 5.0f }, { "sustain.bloom", "Bloom", 5.0f }, { "sustain.level", "Level", 5.0f }, { "sustain.swell", "Swell", 0.0f } } },
};

inline const Info& info (int id) { return table[id]; }

using Order = std::array<int, Count>;

inline Order defaultOrder() { return { Gate, Comp, Sustain, Octave, Harmonizer, Wah, Boost, Drive, Jade, Lemon, Gilt, Gnaw, Fuzz, Amp, Cab, Contour, Eq, Trem, Chorus, Flanger, Mod, Delay, Reverb }; }

inline int indexOf (const Order& order, int block)
{
    for (int i = 0; i < Count; ++i)
        if (order[(size_t) i] == block)
            return i;

    return -1;
}

/** Every block exactly once, and the cabinet after the amp. */
inline bool isValid (const Order& order)
{
    std::array<bool, Count> seen {};

    for (int b : order)
    {
        if (b < 0 || b >= Count || seen[(size_t) b])
            return false;

        seen[(size_t) b] = true;
    }

    return indexOf (order, Amp) < indexOf (order, Cab);
}

inline std::string toString (const Order& order)
{
    std::string text;

    for (int b : order)
    {
        if (! text.empty())
            text += ',';

        text += table[b].key;
    }

    return text;
}

/** Reads a saved order. Blocks the text doesn't mention (added by a newer version) are put where the default order
    has them; anything unreadable gives the default order. */
inline Order fromString (const std::string& text)
{
    Order order {};
    int count = 0;
    std::array<bool, Count> seen {};
    size_t start = 0;

    while (start <= text.size())
    {
        size_t end = text.find (',', start);

        if (end == std::string::npos)
            end = text.size();

        const std::string key = text.substr (start, end - start);
        int found = -1;

        for (int b = 0; b < Count; ++b)
            if (key == table[b].key)
                found = b;

        if (found >= 0 && ! seen[(size_t) found] && count < Count)
        {
            seen[(size_t) found] = true;
            order[(size_t) count++] = found;
        }

        start = end + 1;
    }

    // Missing blocks: place each just after the block that precedes it in the default order, else at the front.
    const Order fallback = defaultOrder();

    for (int i = 0; i < Count; ++i)
    {
        const int b = fallback[(size_t) i];

        if (seen[(size_t) b])
            continue;

        int insertAt = 0;

        for (int j = i - 1; j >= 0; --j)
        {
            const int previous = indexOf (order, fallback[(size_t) j]);

            if (previous >= 0 && previous < count)
            {
                insertAt = previous + 1;
                break;
            }
        }

        for (int k = count; k > insertAt; --k)
            order[(size_t) k] = order[(size_t) k - 1];

        order[(size_t) insertAt] = b;
        ++count;
        seen[(size_t) b] = true;
    }

    return isValid (order) ? order : fallback;
}

/** Moves a block so it sits just before `beforeBlock`, or at the very end if that is -1.
    Anchors don't move, and a move that would break the rules is refused (the order is returned unchanged). */
inline Order moved (const Order& order, int block, int beforeBlock)
{
    if (! table[block].movable || block == beforeBlock)
        return order;

    Order result {};
    int count = 0;

    for (int b : order)
        if (b != block)
            result[(size_t) count++] = b;

    int at = count;

    if (beforeBlock >= 0)
        for (int i = 0; i < count; ++i)
            if (result[(size_t) i] == beforeBlock)
                at = i;

    for (int k = count; k > at; --k)
        result[(size_t) k] = result[(size_t) k - 1];

    result[(size_t) at] = block;
    return isValid (result) ? result : order;
}

/** The chorus, the flanger and the phaser: one sweeping effect in three pedals. */
inline bool isModulation (int b) { return b == Chorus || b == Flanger || b == Mod; }

/** The drive pedals other than Drive itself. */
inline bool isDrivePedal (int b) { return b == Jade || b == Lemon || b == Gilt || b == Gnaw || b == Fuzz; }

/** The two pitch pedals, which follow one note: they belong in front of the amp, ahead of the drives. */
inline bool isPitchPedal (int b) { return b == Octave || b == Harmonizer; }

/** Is this kind of block usually found before the amp (gate, compressor, boost, drive)? */
inline bool isBeforeKind (int b) { return b == Gate || b == Comp || b == Boost || b == Drive || b == Wah || b == Sustain || isDrivePedal (b) || isPitchPedal (b); }

/** Tidy up: before-the-amp kinds go in front of the amp, everything else goes after the cabinet, each group keeping its own order. */
inline Order tidied (const Order& order)
{
    std::array<int, Count> pre {}, post {};
    int nPre = 0, nPost = 0;

    for (int b : order)
    {
        if (b == Amp || b == Cab)
            continue;

        if (isBeforeKind (b)) pre[(size_t) nPre++] = b;
        else                  post[(size_t) nPost++] = b;
    }

    Order result {};
    int k = 0;

    for (int i = 0; i < nPre; ++i)  result[(size_t) k++] = pre[(size_t) i];
    result[(size_t) k++] = Amp;
    result[(size_t) k++] = Cab;
    for (int i = 0; i < nPost; ++i) result[(size_t) k++] = post[(size_t) i];

    return isValid (result) ? result : order;
}
}
