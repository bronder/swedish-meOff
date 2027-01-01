/* RecorderSession -- keeping the four-track recorder's work between runs: each track as a 24-bit stereo WAV in one folder, and the
   settings that make the takes mean something (tempo, length in bars, the loop, the click) in a small XML file beside them.
   All of it runs on the message thread, with the transport stopped. */
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include "dsp/fx/Multitrack.h"

namespace recorder
{
struct Settings
{
    float tempo = 100.0f;
    int bars = 8;
    bool loop = false;
    int loopStart = 0, loopEnd = 8;     // bars, 0-based, end exclusive
    bool countIn = true, clickDuring = true;
    float clickVolume = 7.0f;           // the recorder's own click, 0..10
    float nudgeMs = 0.0f;               // the player's own correction on top of what the audio device reports
    float levels[amp::fx::Multitrack::tracks] { 7.0f, 7.0f, 7.0f, 7.0f };
    bool mutes[amp::fx::Multitrack::tracks] {};
    bool drumsOn = false;               // the backing drums
    int drumPattern = 0;
    int drumFill = 0;                   // a fill every this many bars (0 = none)
    float drumSwing = 0.0f;
    float drumLevel = 6.0f;
    bool keysOn = false;                // the backing keyboard
    int keysSound = 1, keysStyle = 0, keysKey = 0, keysProgression = 0;
    float keysLevel = 6.0f;
    int chords[amp::fx::Keys::maxBars] {};     // the chord of each bar (see Keys::code), 0 for none
};

/** The folder the session is kept in (AmpSim/Recorder). */
juce::File folder();

/** Writes every track that holds sound, and the settings. Returns an empty string, or what went wrong. */
juce::String save (const amp::fx::Multitrack&, const Settings&);

/** Reads the settings (defaults if there are none) and loads the track files that belong to them. Returns false if there was nothing saved. */
bool load (amp::fx::Multitrack&, Settings&);

/** Mixes the tracks as they sound now (levels, mutes) to a 24-bit stereo WAV, `bars` bars long at `tempo`. */
juce::String exportMix (const amp::fx::Multitrack&, const Settings&, const juce::File& destination);
}
