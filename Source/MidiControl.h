/*
    MidiControl.h -- what the plugin does with incoming MIDI, in plain C++ (no JUCE) so it can be unit-tested.

    A fixed map, the same in the standalone app and in a DAW, aimed at a footswitch board or a keyboard's knobs and buttons:

      Control change 20 to 30   press (value 64 or more) switches a block on or off, in the order the blocks were added:
                                20 Comp, 21 Boost, 22 Drive, (23 is the amp, which has no switch), 24 Cabinet, 25 EQ, 26 Delay, 27 Reverb,
                                28 Gate, 29 Tremolo, 30 Phaser, then 32 Chorus, 33 Flanger, 34 Jade, 35 Lemon, 36 Gilt, 37 Gnaw, 38 Fuzz, 39 Octave, 40 Harmonizer, 41 Contour, 42 Wah and 43 Sustainer. Releasing (a value under 64) does nothing, so a momentary footswitch toggles once.
      Control change 11         moves the Wah pedal (the standard expression-pedal control): 0 is heel down, 127 toe down, any value, followed smoothly.
      Control change 31         press taps the tempo: the Metronome's tempo and the Delay's tempo follow (the average of the last five taps).
      Control change 46         press switches the amp channel: clean (channel 1) to gain (channel 2) and back.
      Control change 47 / 48    press switches the Doubler / the output Limiter on or off.
      Control change 49         press flips the rig between slot A and slot B (the two versions of the whole rig on the preset bar).
      Control change 44 / 45    press steps to the next / previous preset (the favourites if you have marked any, else your own presets and then the factory ones).
      Program change 0 to 15    loads the factory preset with that number (in the order they are listed).

    MIDI learn: any control change your own controller sends can be made to do any of the controls above (CcRemap): the audio thread
    turns the incoming number into the one above before reading it, so everything else stays as it is.

    A MIDI channel can be chosen (0 = any, 1 to 16). Everything else is ignored, so notes played into the plugin do nothing.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <atomic>
#include <deque>

namespace midictl
{
enum class Kind { None, ToggleBlock, Tap, Preset, Expression, StepPreset, ToggleSwitch };

struct Action
{
    Kind kind = Kind::None;
    int index = 0;      // the block, or the program number
    double time = 0.0;  // seconds on the audio thread's clock (set by the caller; used by Tap)
    float value = 0.0f; // Expression: the controller's position, 0..1
};

inline constexpr int firstBlockCc = 20, lastBlockCc = 30, tapCc = 31, expressionCc = 11;
/** The switches that are not blocks: 46 the amp channel, 47 the Doubler, 48 the Limiter, 49 the A/B slot (Action index 0 to 3 of Kind::ToggleSwitch). */
inline constexpr int channelCc = 46, doublerCc = 47, limiterCc = 48, abCc = 49;

/** The control numbers a controller can be taught to send: the block switches (not 23), the wah pedal, tap tempo, next and previous preset. */
inline bool isTarget (int cc)
{
    return (cc >= firstBlockCc && cc <= lastBlockCc && cc != 23) || (cc >= 32 && cc <= 43) || cc == expressionCc || cc == tapCc || cc == 44 || cc == 45 || (cc >= channelCc && cc <= abCc);
}

/** Which block a switch number belongs to (an index into the blocks), or -1. */
inline int blockForCc (int cc)
{
    if (cc >= firstBlockCc && cc <= lastBlockCc && cc != 23) return cc - firstBlockCc;
    if (cc >= 32 && cc <= 43)                               return 11 + (cc - 32);
    return -1;
}

/** "Control 70 does what control 42 does": a table of 128, readable on the audio thread while the message thread changes it. A number with no entry does its own job. */
class CcRemap
{
public:
    CcRemap() { clear(); }

    int map (int cc) const { const int t = cc >= 0 && cc < 128 ? to[cc].load (std::memory_order_relaxed) : -1; return t >= 0 ? t : cc; }
    int target (int cc) const { return cc >= 0 && cc < 128 ? to[cc].load (std::memory_order_relaxed) : -1; }

    /** Makes `incoming` do what `target` does. Only one number does it: an earlier one for the same target is let go. */
    void set (int incoming, int target)
    {
        if (incoming < 0 || incoming > 127 || ! isTarget (target))
            return;

        for (int i = 0; i < 128; ++i)
            if (to[i].load() == target)
                to[i].store (-1);

        if (incoming != target)
            to[incoming].store (target);
    }

    void clearOne (int incoming) { if (incoming >= 0 && incoming < 128) to[incoming].store (-1); }
    void clear() { for (auto& t : to) t.store (-1); }

private:
    std::atomic<int> to[128];
};

/** Reads one three-byte message. `channel` is 0 for any, else 1 to 16. A two-byte message (program change) has d2 = 0. */
inline Action parse (int status, int d1, int d2, int channel)
{
    Action a;

    if (status < 0x80 || status >= 0xF0)
        return a;

    if (channel > 0 && (status & 0x0f) + 1 != channel)
        return a;

    const int type = status & 0xf0;

    if (type == 0xB0 && d1 == expressionCc)   // continuous: every value counts, not just a press
    {
        a.kind = Kind::Expression;
        a.value = (float) std::max (0, std::min (127, d2)) / 127.0f;
        return a;
    }

    if (type == 0xB0 && d2 >= 64)
    {
        if (d1 >= firstBlockCc && d1 <= lastBlockCc)
            return { Kind::ToggleBlock, d1 - firstBlockCc, 0.0 };

        if (d1 >= 32 && d1 <= 43 && d1 != tapCc)   // the chorus, the flanger (blocks 11 and 12), then Jade, Lemon, Gilt and Gnaw (13 to 16), then Fuzz, Octave and Harmonizer (17 to 19), then Contour (20) and Wah (21), added after the tap
            return { Kind::ToggleBlock, 11 + (d1 - 32), 0.0 };

        if (d1 == tapCc)
            return { Kind::Tap, 0, 0.0 };

        if (d1 >= channelCc && d1 <= abCc)   // the amp channel, the Doubler, the Limiter, A/B
            return { Kind::ToggleSwitch, d1 - channelCc, 0.0 };

        if (d1 == 44 || d1 == 45)   // next (+1) and previous (-1) preset
            return { Kind::StepPreset, d1 == 44 ? 1 : -1, 0.0 };
    }
    else if (type == 0xC0)
        return { Kind::Preset, d1, 0.0 };

    return a;
}

/** Tap tempo: the average spacing of the last five taps, forgotten after two seconds of quiet. The answer is limited to 40..240 BPM. */
class TapTempo
{
public:
    /** Returns the tempo after this tap, or 0 while there is only one tap. */
    double tap (double seconds)
    {
        if (! taps.empty() && seconds - taps.back() > 2.0)
            taps.clear();

        taps.push_back (seconds);

        if (taps.size() > 5)
            taps.pop_front();

        if (taps.size() < 2)
            return 0.0;

        const double interval = (taps.back() - taps.front()) / (double) (taps.size() - 1);
        return std::min (240.0, std::max (40.0, 60.0 / std::max (interval, 1.0e-6)));
    }

private:
    std::deque<double> taps;
};
}
