/*
    FactoryPresets.h -- the rig presets that come with the app, as plain data (no JUCE, so tests can read them).

    Each preset is a list of parameter values over the app's defaults (knob units 0..10, switches 0 or 1, a few real units such as
    the delay's tempo). Anything not listed is at its default, so a preset also switches off everything it does not name, and it
    always uses the built-in cabinet (it never leans on an IR file you may or may not have). Loading one leaves the input and output
    levels and the metronome alone, and goes through the same path as a whole-rig preset, so Undo takes it back.

    The aim, from the sound target: sustain without more gain, a clear pick attack, smooth mids and a top that is not thin or fizzy.
    They are starting points to tweak, level-matched to each other by measurement (see docs/ROUNDS.md, round 7), not a judgement of taste.
    Names are original.
*/
#pragma once

#include <vector>

namespace factory
{
struct Value { const char* id; float value; };

struct Preset
{
    const char* name;
    const char* about;          // one line: what it is for
    std::vector<Value> values;
};

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> all =
    {
        { "Clean Shimmer", "Open, glassy clean with a touch of sustain and a small room",
          { { "channel", 0 }, { "gain1", 2.5f }, { "volume1", 8.0f }, { "bass", 4.8f }, { "mid", 5.0f }, { "treble", 5.8f }, { "presence", 5.5f },
            { "comp.on", 1 }, { "comp.sustain", 3.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 7.0f },
            { "cab.level", 5.9f }, { "room", 4.5f } } },

        { "Warm Blues", "A clean amp pushed to the edge, a little drive, a short slap echo",
          { { "channel", 0 }, { "gain1", 5.0f }, { "volume1", 8.5f }, { "bass", 5.5f }, { "mid", 6.0f }, { "treble", 4.5f }, { "presence", 4.0f },
            { "drive.on", 1 }, { "drive.drive", 3.0f }, { "drive.tone", 4.5f }, { "drive.level", 5.0f },
            { "delay.on", 1 }, { "delay.time", 2.4f }, { "delay.feedback", 1.5f }, { "delay.mix", 2.0f }, { "delay.tone", 4.5f }, { "delay.pingpong", 0 },
            { "cab.level", 6.4f }, { "room", 4.5f } } },

        { "Edge Of Breakup", "The amp just starting to growl: touch-sensitive, plenty of dynamics",
          { { "channel", 1 }, { "gain2", 3.5f }, { "volume2", 8.5f }, { "bass", 5.0f }, { "mid", 5.5f }, { "treble", 5.0f }, { "presence", 4.5f },
            { "cab.level", 8.1f }, { "room", 3.5f } } },

        { "Tight Rhythm", "Palm mutes that stay clear: gate on, a boost that trims the lows",
          { { "channel", 1 }, { "gain2", 4.8f }, { "volume2", 8.0f }, { "bass", 4.5f }, { "mid", 5.5f }, { "treble", 5.5f }, { "presence", 5.0f },
            { "gate.on", 1 }, { "gate.threshold", 4.5f }, { "gate.release", 3.0f }, { "gate.depth", 8.0f },
            { "boost.on", 1 }, { "boost.level", 3.0f }, { "boost.bass", 3.0f }, { "boost.tone", 5.5f }, { "boost.out", 6.0f },
            { "cab.level", 4.7f }, { "room", 2.0f } } },

        { "Singing Lead", "Sustain without piling on gain: slow compressor, soft mids, dark short echo",
          { { "channel", 1 }, { "gain2", 5.6f }, { "volume2", 5.5f }, { "bass", 5.0f }, { "mid", 6.5f }, { "treble", 4.5f }, { "presence", 4.0f },
            { "comp.on", 1 }, { "comp.sustain", 5.5f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 8.0f },
            { "boost.on", 1 }, { "boost.level", 4.0f }, { "boost.tone", 4.5f }, { "boost.bass", 5.0f }, { "boost.out", 7.0f },
            { "eq.on", 1 }, { "eq.b5", 5.8f }, { "eq.b7", 4.2f }, { "eq.b8", 3.6f },
            { "delay.on", 1 }, { "delay.time", 5.5f }, { "delay.feedback", 3.0f }, { "delay.mix", 2.4f }, { "delay.tone", 3.8f }, { "delay.pingpong", 0 },
            { "reverb.decay", 6.0f }, { "reverb.size", 5.5f }, { "reverb.tone", 4.5f }, { "cab.level", 5.0f }, { "room", 5.5f } } },

        { "Creamy Solo", "More gain, still smooth: a mid-focused drive in front, treble kept low",
          { { "channel", 1 }, { "gain2", 6.5f }, { "volume2", 5.0f }, { "bass", 5.0f }, { "mid", 6.8f }, { "treble", 4.0f }, { "presence", 3.5f },
            { "comp.on", 1 }, { "comp.sustain", 4.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 8.0f },
            { "drive.on", 1 }, { "drive.drive", 3.0f }, { "drive.tone", 4.0f }, { "drive.level", 5.0f },
            { "delay.on", 1 }, { "delay.time", 5.8f }, { "delay.feedback", 3.0f }, { "delay.mix", 2.0f }, { "delay.tone", 3.5f }, { "delay.pingpong", 0 },
            { "reverb.decay", 6.0f }, { "cab.level", 5.8f }, { "room", 5.0f } } },

        { "Wall Of Gain", "High gain that stays focused: gate, tight lows, the top rolled off so it never fizzes",
          { { "channel", 1 }, { "gain2", 8.2f }, { "volume2", 7.0f }, { "bass", 4.5f }, { "mid", 5.5f }, { "treble", 4.2f }, { "presence", 3.5f },
            { "gate.on", 1 }, { "gate.threshold", 4.8f }, { "gate.release", 3.5f }, { "gate.depth", 9.0f },
            { "boost.on", 1 }, { "boost.level", 3.0f }, { "boost.bass", 3.2f }, { "boost.tone", 4.5f }, { "boost.out", 6.0f },
            { "cab.highcut", 8.0f }, { "cab.level", 4.0f },
            { "room", 2.5f } } },

        { "Open Space", "A wide, slow clean for chords and pads: long echo, big room",
          { { "channel", 0 }, { "gain1", 2.0f }, { "volume1", 7.5f }, { "bass", 5.0f }, { "mid", 4.8f }, { "treble", 5.5f }, { "presence", 5.0f },
            { "comp.on", 1 }, { "comp.sustain", 3.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 7.0f },
            { "delay.on", 1 }, { "delay.time", 6.5f }, { "delay.feedback", 5.5f }, { "delay.mix", 4.0f }, { "delay.tone", 5.0f }, { "delay.pingpong", 1 },
            { "reverb.decay", 8.0f }, { "reverb.size", 7.5f }, { "reverb.tone", 4.0f }, { "cab.level", 6.6f }, { "room", 7.5f } } },

        { "Surf Tremolo", "Bright clean with a rocking tremolo and a deep room",
          { { "channel", 0 }, { "gain1", 3.0f }, { "volume1", 8.0f }, { "bass", 4.5f }, { "mid", 4.5f }, { "treble", 6.5f }, { "presence", 6.0f },
            { "trem.on", 1 }, { "trem.rate", 6.5f }, { "trem.depth", 6.5f }, { "trem.shape", 3.0f },
            { "reverb.decay", 6.5f }, { "reverb.size", 6.0f }, { "cab.level", 9.3f }, { "room", 6.0f } } },

        // Round 13: one for each pedal added since the first nine, so a new player hears them. They come after the first nine, so MIDI program change 0 to 8 is unchanged (9 to 15 are the new ones).
        { "Cocked Wah", "A wah parked half way for a vocal, nasal lead tone; rock it with an expression pedal on MIDI control change 11",
          { { "channel", 1 }, { "gain2", 5.2f }, { "volume2", 6.0f }, { "bass", 4.8f }, { "mid", 5.5f }, { "treble", 4.5f }, { "presence", 4.2f },
            { "wah.on", 1 }, { "wah.pedal", 5.5f }, { "wah.peak", 6.0f }, { "wah.auto", 0.0f }, { "wah.level", 5.0f },
            { "comp.on", 1 }, { "comp.sustain", 3.5f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 8.0f },
            { "delay.on", 1 }, { "delay.time", 5.2f }, { "delay.feedback", 2.8f }, { "delay.mix", 2.2f }, { "delay.tone", 4.0f }, { "delay.pingpong", 0 },
            { "cab.level", 6.6f }, { "room", 4.0f } } },

        { "Ducked Echo Lead", "A singing lead whose echoes stay under the note and bloom in the gaps (Duck) after a short pre-delay",
          { { "channel", 1 }, { "gain2", 5.8f }, { "volume2", 5.5f }, { "bass", 5.0f }, { "mid", 6.5f }, { "treble", 4.5f }, { "presence", 4.0f },
            { "comp.on", 1 }, { "comp.sustain", 5.5f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 8.0f },
            { "boost.on", 1 }, { "boost.level", 4.0f }, { "boost.tone", 4.5f }, { "boost.bass", 5.0f }, { "boost.out", 7.0f },
            { "delay.on", 1 }, { "delay.time", 6.0f }, { "delay.feedback", 5.0f }, { "delay.mix", 4.5f }, { "delay.tone", 3.8f }, { "delay.duck", 6.5f }, { "delay.pingpong", 0 },
            { "reverb.decay", 6.0f }, { "reverb.size", 5.5f }, { "reverb.tone", 4.5f }, { "reverb.predelay", 3.0f }, { "cab.level", 5.8f }, { "room", 5.5f } } },

        { "Octave Fuzz", "Fat and vintage: a fuzz with an octave below it on a lightly driven amp",
          { { "channel", 1 }, { "gain2", 3.0f }, { "volume2", 8.0f }, { "bass", 4.5f }, { "mid", 5.5f }, { "treble", 4.5f }, { "presence", 4.0f },
            { "octave.on", 1 }, { "octave.down", 5.5f }, { "octave.up", 0.0f }, { "octave.dry", 7.5f }, { "octave.tone", 5.0f },
            { "fuzz.on", 1 }, { "fuzz.fuzz", 6.0f }, { "fuzz.tone", 5.0f }, { "fuzz.level", 6.5f },
            { "cab.level", 6.8f }, { "room", 3.0f } } },

        { "Twin Harmony", "A second voice a third above in the key and scale set on the pedal (A): single notes only, it is silent on chords",
          { { "channel", 1 }, { "gain2", 5.0f }, { "volume2", 6.0f }, { "bass", 5.0f }, { "mid", 6.0f }, { "treble", 4.5f }, { "presence", 4.0f },
            { "harmonizer.on", 1 }, { "harmonizer.key", 8.1818f }, { "harmonizer.scale", 2.0f }, { "harmonizer.interval", 4.2857f }, { "harmonizer.harmony", 5.0f }, { "harmonizer.tone", 6.0f },
            { "comp.on", 1 }, { "comp.sustain", 4.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 8.0f },
            { "delay.on", 1 }, { "delay.time", 5.0f }, { "delay.feedback", 2.5f }, { "delay.mix", 2.0f }, { "delay.tone", 4.0f }, { "delay.pingpong", 0 },
            { "cab.level", 6.2f }, { "room", 4.5f } } },

        { "Chorus Clean", "A shimmering clean with a slow chorus, for arpeggios and ballads",
          { { "channel", 0 }, { "gain1", 2.5f }, { "volume1", 8.0f }, { "bass", 4.8f }, { "mid", 4.8f }, { "treble", 5.5f }, { "presence", 5.0f },
            { "comp.on", 1 }, { "comp.sustain", 3.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 7.0f },
            { "chorus.on", 1 }, { "chorus.rate", 3.0f }, { "chorus.depth", 5.0f }, { "chorus.mix", 2.8f },
            { "reverb.decay", 6.0f }, { "reverb.size", 5.5f }, { "cab.level", 6.6f }, { "room", 5.0f } } },

        { "Jade Crunch", "A green mid-hump overdrive into a clean amp: pushes the front of the amp without fizz",
          { { "channel", 0 }, { "gain1", 3.5f }, { "volume1", 8.0f }, { "bass", 5.0f }, { "mid", 5.5f }, { "treble", 4.8f }, { "presence", 4.5f },
            { "jade.on", 1 }, { "jade.drive", 5.0f }, { "jade.tone", 5.0f }, { "jade.level", 5.0f },
            { "delay.on", 1 }, { "delay.time", 2.6f }, { "delay.feedback", 1.5f }, { "delay.mix", 1.8f }, { "delay.tone", 4.5f }, { "delay.pingpong", 0 },
            { "cab.level", 6.6f }, { "room", 3.5f } } },

        { "Bloom Pad", "A slow clean that blooms: shimmer in a big room after a long pre-delay, for swells and pads",
          { { "channel", 0 }, { "gain1", 2.0f }, { "volume1", 7.5f }, { "bass", 5.0f }, { "mid", 4.8f }, { "treble", 5.2f }, { "presence", 4.8f },
            { "comp.on", 1 }, { "comp.sustain", 4.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 7.0f },
            { "reverb.decay", 8.0f }, { "reverb.size", 7.0f }, { "reverb.tone", 4.0f }, { "reverb.shimmer", 4.0f }, { "reverb.shdelay", 3.0f }, { "reverb.shswell", 6.0f },
            { "reverb.shtone", 5.0f }, { "reverb.shlow", 3.0f }, { "reverb.predelay", 4.0f }, { "cab.level", 5.8f }, { "room", 7.0f } } },

        // Round 24: one for each control added since round 13, at the end so program changes 0 to 15 are unchanged (16 to 19 are new).
        { "Bowed Lead", "A lead whose notes fade in like a bowed string (Sustainer with Swell), held as they die, with a dark short echo",
          { { "channel", 1 }, { "gain2", 5.6f }, { "volume2", 5.5f }, { "bass", 5.0f }, { "mid", 6.5f }, { "treble", 4.5f }, { "presence", 4.0f },
            { "sustain.on", 1 }, { "sustain.sustain", 6.0f }, { "sustain.tone", 5.0f }, { "sustain.bloom", 6.0f }, { "sustain.level", 5.0f }, { "sustain.swell", 4.5f },
            { "delay.on", 1 }, { "delay.time", 5.5f }, { "delay.feedback", 3.0f }, { "delay.mix", 2.4f }, { "delay.tone", 3.8f }, { "delay.pingpong", 0 },
            { "reverb.decay", 6.0f }, { "reverb.size", 5.5f }, { "reverb.tone", 4.5f }, { "cab.level", 8.5f }, { "room", 5.5f } } },

        { "Twin Strum", "Strummed chords with a harmony a third above (Harmonizer with Chords up, in A minor), 32 ms behind the chord",
          { { "channel", 0 }, { "gain1", 3.0f }, { "volume1", 8.0f }, { "bass", 4.8f }, { "mid", 5.0f }, { "treble", 5.5f }, { "presence", 5.0f },
            { "harmonizer.on", 1 }, { "harmonizer.key", 8.1818f }, { "harmonizer.scale", 2.0f }, { "harmonizer.interval", 4.2857f }, { "harmonizer.harmony", 4.0f }, { "harmonizer.tone", 6.0f }, { "harmonizer.chords", 5.0f },
            { "comp.on", 1 }, { "comp.sustain", 3.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 7.0f },
            { "reverb.decay", 5.5f }, { "reverb.size", 5.5f }, { "cab.level", 4.7f }, { "room", 4.5f } } },

        { "Auto Pan Clean", "A clean that pans left and right in time (Tremolo with Pan up): put headphones on",
          { { "channel", 0 }, { "gain1", 2.5f }, { "volume1", 8.0f }, { "bass", 4.8f }, { "mid", 4.8f }, { "treble", 5.6f }, { "presence", 5.0f },
            { "trem.on", 1 }, { "trem.rate", 4.0f }, { "trem.depth", 7.0f }, { "trem.shape", 0.0f }, { "trem.pan", 10.0f },
            { "reverb.decay", 5.5f }, { "reverb.size", 5.5f }, { "cab.level", 9.5f }, { "room", 4.5f } } },

        { "Wide Chorus", "A clean with the chorus swept opposite on the two sides (Width 10): the widest on headphones, thin on a mono speaker",
          { { "channel", 0 }, { "gain1", 2.5f }, { "volume1", 8.0f }, { "bass", 4.8f }, { "mid", 4.8f }, { "treble", 5.5f }, { "presence", 5.0f },
            { "comp.on", 1 }, { "comp.sustain", 3.0f }, { "comp.level", 5.0f }, { "comp.attack", 10.0f }, { "comp.blend", 7.0f },
            { "chorus.on", 1 }, { "chorus.rate", 2.5f }, { "chorus.depth", 6.0f }, { "chorus.mix", 3.2f }, { "chorus.width", 10.0f },
            { "reverb.decay", 6.0f }, { "reverb.size", 5.5f }, { "cab.level", 6.9f }, { "room", 5.0f } } },
    };

    return all;
}
}
