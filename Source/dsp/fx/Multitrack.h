/* Multitrack -- a four-track recorder that lives on the processor's output: record what you hear (the whole chain, after the output
   level), play the other tracks back with it, loop a stretch of bars, and keep the takes lined up with the click.

   Plain C++ (no JUCE), so it can be checked on its own (tests/fx_tests.cpp).

   Threads: process() runs on the audio thread and never allocates or waits. Everything else is called from the message thread: the
   settings are atomics, the transport is a command the audio thread takes at the start of the next block, and the audio memory is
   allocated once, by allocate(), before anything runs (process() does nothing until then). Whole-track actions (clear, undo, load) are
   refused unless the transport is stopped.

   Time: a song is `bars` bars of four beats at a tempo that is fixed when the transport starts (so a knob moved mid-take cannot drift
   the grid). The position is a sample count from the start of bar 1. A count-in of one bar of clicks runs first when recording. The
   click is made here, from the position, so it is exact to the sample and never out of step with the loop.

   Latency: what the player plays is heard late (output latency) and reaches the input late (input latency). A note played on the
   click therefore arrives `latency` samples after its place in the song, so a block recorded at position p is stored at p - latency.
   The processor sets `latency` from the audio device plus the player's own nudge.

   Recording replaces: while a track is recording, what it held there is silent and the new take overwrites it. In a loop every pass
   replaces the last. One track records at a time. Undo gives back the track as it was before the last recording. */
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "Drums.h"
#include "Keys.h"

namespace amp::fx
{
class Multitrack
{
public:
    static constexpr int tracks = 4;
    static constexpr int beatsPerBar = 4;
    enum State { Stopped = 0, CountIn = 1, Playing = 2 };
    enum Command { None = 0, Play, Record, Stop, Rewind };

    // ---- message thread ------------------------------------------------------------------------------------------------------
    /** Allocates the audio memory for `seconds` of stereo on each track (and one more for undo). Once; false if it was done already or failed. */
    bool allocate (double sampleRate, double seconds)
    {
        if (ready.load() || sampleRate <= 0.0)
            return false;

        const auto frames = (int64_t) (sampleRate * seconds);

        try
        {
            for (int t = 0; t <= tracks; ++t)
                for (int c = 0; c < 2; ++c)
                    data[t][c].reset (new float[(size_t) frames]());   // zeroed
        }
        catch (...)
        {
            for (auto& track : data)
                for (auto& channel : track)
                    channel.reset();

            return false;
        }

        rate = sampleRate;
        capacity = frames;
        ready.store (true);
        return true;
    }

    bool isReady() const { return ready.load(); }

    /** The backing drums: their settings are atomics, so they can be changed at any time; they follow the song position. */
    Drums& drums() { return drumKit; }
    const Drums& drums() const { return drumKit; }

    /** The backing keyboard: chords for every bar, played from the song position. */
    Keys& keys() { return keysPlayer; }
    const Keys& keys() const { return keysPlayer; }
    double sampleRate() const { return rate; }
    int64_t capacityFrames() const { return capacity; }

    /** How many bars fit in the memory at this tempo. */
    int maxBars (double bpm) const
    {
        const double barSamples = rate * 60.0 / std::max (1.0, bpm) * beatsPerBar;
        return barSamples > 0.0 ? std::max (1, (int) ((double) capacity / barSamples)) : 1;
    }

    void setTempo (double bpm) { tempo.store ((float) std::clamp (bpm, 30.0, 300.0)); }
    float getTempo() const { return tempo.load(); }
    void setBars (int n) { bars.store (std::clamp (n, 1, 64)); }
    int getBars() const { return bars.load(); }
    /** Loop over bars [start, end) (0-based). `end` is clamped above `start`. */
    void setLoop (bool on, int startBar, int endBar)
    {
        loopStartBar.store (std::max (0, startBar));
        loopEndBar.store (std::max (std::max (0, startBar) + 1, endBar));
        loopOn.store (on);
    }
    bool getLoopOn() const { return loopOn.load(); }
    int getLoopStartBar() const { return loopStartBar.load(); }
    int getLoopEndBar() const { return loopEndBar.load(); }

    void setCountIn (bool on) { countInOn.store (on); }
    bool getCountIn() const { return countInOn.load(); }
    void setClickDuring (bool on) { clickOn.store (on); }
    /** The click's own volume, 0..10 (7 is the default): heard on the output only, never on a track, in a take or in the saved mix. */
    void setClickVolume (float v) { clickVol.store (std::clamp (v, 0.0f, 10.0f)); }
    float getClickVolume() const { return clickVol.load(); }
    bool getClickDuring() const { return clickOn.load(); }
    void setLatencySamples (int samples) { latency.store (std::clamp (samples, 0, 48000)); }
    int getLatencySamples() const { return latency.load(); }

    void arm (int track)      // -1 arms none. Only one track records at a time.
    {
        if (state.load() == Stopped || track < 0) armed.store (track < 0 ? -1 : std::clamp (track, 0, tracks - 1));
    }
    int getArmed() const { return armed.load(); }
    void setLevel (int track, float level0to10) { trackLevel[track].store (std::clamp (level0to10, 0.0f, 10.0f)); }
    float getLevel (int track) const { return trackLevel[track].load(); }
    void setMute (int track, bool m) { trackMute[track].store (m); }
    bool getMute (int track) const { return trackMute[track].load(); }
    void setSolo (int track, bool s) { trackSolo[track].store (s); }
    bool getSolo (int track) const { return trackSolo[track].load(); }

    void command (Command c) { cmd.store (c); }
    /** Moves the playhead to a sample (only while stopped). */
    void seek (int64_t samples) { if (state.load() == Stopped) seekTo.store (samples < 0 ? 0 : samples); }

    State getState() const { return (State) state.load(); }
    bool isRecording() const { return recordingNow.load(); }
    int64_t getPosition() const { return position.load(); }
    /** 0..1 on a decibel scale, the track's last output peak; read and reset by the meter. */
    float takeMeter (int track) { return meter[track].exchange (0.0f); }
    /** The song length in samples at the tempo in force (the running one while the transport runs). */
    int64_t songSamples() const { return (int64_t) std::llround (barSamplesFor (running.load() ? runTempo.load() : tempo.load()) * bars.load()); }
    double barSamplesFor (double bpm) const { return rate * 60.0 / std::max (1.0, bpm) * beatsPerBar; }
    /** A counter that goes up whenever a track's sound changes, for the waveform drawing. */
    uint32_t version (int track) const { return trackVersion[track].load(); }
    /** True once a track holds a take (or a loaded file). */
    bool hasAudio (int track) const { return used[track].load() > 0; }
    /** How many frames of the track have been written (or loaded). */
    int64_t usedFrames (int track) const { return used[track].load(); }

    const float* channel (int track, int c) const { return data[track][c].get(); }
    float* channelForLoad (int track, int c) { return state.load() == Stopped ? data[track][c].get() : nullptr; }
    void noteLoaded (int track, int64_t frames)
    {
        used[track].store (std::min<int64_t> (frames, capacity));
        ++trackVersion[track];
    }

    bool clearTrack (int track)
    {
        if (! ready.load() || state.load() != Stopped) return false;
        backup (track);
        zero (track);
        return true;
    }

    /** Called just before a recording starts: keeps the track as it was, for undo. */
    bool backup (int track)
    {
        if (! ready.load() || state.load() != Stopped) return false;
        for (int c = 0; c < 2; ++c)
            std::memcpy (data[tracks][c].get(), data[track][c].get(), (size_t) capacity * sizeof (float));
        undoTrack.store (track);
        undoUsed = used[track].load();
        return true;
    }

    bool canUndo() const { return undoTrack.load() >= 0; }
    int undoTarget() const { return undoTrack.load(); }

    /** Gives back the track as it was before the last recording (and keeps what was there, so a second undo redoes it). */
    bool undo()
    {
        const int t = undoTrack.load();
        if (! ready.load() || t < 0 || state.load() != Stopped) return false;
        for (int c = 0; c < 2; ++c)
            for (int64_t i = 0; i < capacity; ++i)
                std::swap (data[tracks][c][(size_t) i], data[t][c][(size_t) i]);
        const auto now = used[t].load();
        used[t].store (undoUsed);
        undoUsed = now;
        ++trackVersion[t];
        return true;
    }

    // ---- audio thread --------------------------------------------------------------------------------------------------------
    void prepare (double sampleRate, int maxBlock = 2048)
    {
        drumKit.prepare (sampleRate);
        keysPlayer.prepare (sampleRate);
        clickBuffer.assign ((size_t) std::max (1, maxBlock), 0.0f);
        (void) sampleRate;   // the memory is sized for the rate it was allocated at; the processor decides whether the recorder may open
        clickPhase = 0.0; clickAmp = 0.0f;
    }

    /** The block in `buffer` is what you hear (the wet signal): it is recorded on the armed track, and the other tracks and the click are added to it. */
    void process (float* const* buffer, int numChannels, int numSamples)
    {
        numSamples = std::min (numSamples, (int) clickBuffer.size());
        std::fill (clickBuffer.begin(), clickBuffer.begin() + numSamples, 0.0f);
        const float clickVolume = clickVol.load() * 0.1f;

        if (! ready.load() || numChannels < 1)
            return;

        applyCommand();
        float* const left = buffer[0];
        float* const right = numChannels > 1 ? buffer[1] : buffer[0];
        const bool stereo = numChannels > 1;

        bool anySolo = false;
        for (int t = 0; t < tracks; ++t) anySolo = anySolo || trackSolo[t].load();

        float target[tracks];
        for (int t = 0; t < tracks; ++t)
        {
            const float lv = trackLevel[t].load();
            const bool audible = ! trackMute[t].load() && (! anySolo || trackSolo[t].load());
            // 7 is unity, 3 dB a step (10 is +9 dB), and the bottom step fades to silence.
            target[t] = ! audible ? 0.0f : lv < 1.0f ? lv * 0.1259f : std::pow (10.0f, (lv - 7.0f) * 3.0f / 20.0f);
        }

        const int64_t songEnd = songLength();
        const int rec = recordingNow.load() ? armed.load() : -1;
        const int lat = latency.load();

        for (int i = 0; i < numSamples; ++i)
        {
            const int s = state.load (std::memory_order_relaxed);

            if (s == Stopped)
                break;

            if (s == CountIn)
            {
                if ((double) countPos >= nextBeat)
                {
                    trigger (countBeat % beatsPerBar == 0);
                    nextBeat += samplesPerBeat;
                    ++countBeat;
                }

                clickBuffer[(size_t) i] = clickSample (clickVolume);

                if (++countPos >= countLen)
                    beginPlaying (startPos);

                continue;
            }

            // Playing: record the wet sample first, then add the playback.
            const int64_t p = pos;

            if (snapGains)
            {
                for (int t = 0; t < tracks; ++t) gain[t] = target[t];   // a start never fades in
                snapGains = false;
            }

            if (rec >= 0)
            {
                peak[rec] = std::max (peak[rec], std::max (std::abs (left[i]), std::abs (right[i])));   // the meter shows what is being played in
                int64_t at = p - lat;

                if (wrappedOnce && loopActive && at < loopStart)
                    at += loopEnd - loopStart;   // a note that belongs to the end of the loop, heard just after the wrap

                if (at >= 0 && at < capacity && at < songEnd)
                {
                    data[rec][0][(size_t) at] = left[i];
                    data[rec][1][(size_t) at] = right[i];
                    if (at >= used[rec].load(std::memory_order_relaxed)) used[rec].store (at + 1, std::memory_order_relaxed);
                }
            }

            float mixL = 0.0f, mixR = 0.0f;

            for (int t = 0; t < tracks; ++t)
            {
                gain[t] += (target[t] - gain[t]) * 0.0015f;
                if (t == rec) continue;          // the track being recorded is heard live, not from memory
                if (p < used[t].load (std::memory_order_relaxed) && gain[t] > 1.0e-5f)
                {
                    const float l = data[t][0][(size_t) p] * gain[t], r = data[t][1][(size_t) p] * gain[t];
                    mixL += l; mixR += r;
                    const float pk = std::max (std::abs (l), std::abs (r));
                    if (pk > peak[t]) peak[t] = pk;
                }
            }

            drumKit.tick (p, mixL, mixR);     // after the recording above, so they are never on a track
            keysPlayer.tick (p, mixL, mixR);

            if ((double) p >= nextBeat && clickOn.load (std::memory_order_relaxed))
                trigger (beatIndexAt (nextBeat) % beatsPerBar == 0);
            if ((double) p >= nextBeat)
                nextBeat += samplesPerBeat;

            if (clickOn.load (std::memory_order_relaxed))
                clickBuffer[(size_t) i] = clickSample (clickVolume);
            else
                clickAmp = 0.0f;

            left[i] += mixL;
            if (stereo) right[i] += mixR;

            // Advance, wrapping at the end of the loop or stopping at the end of the song.
            ++pos;

            if (loopActive && pos >= loopEnd)
            {
                pos = loopStart;
                wrappedOnce = true;
                resyncBeat();
                drumKit.locate (pos, samplesPerBeat);
                keysPlayer.locate (pos, samplesPerBeat);
            }
            else if (! loopActive && pos >= songEnd)
            {
                pos = 0;
                finish();
                break;
            }
        }

        position.store (pos);

        for (int t = 0; t < tracks; ++t)
        {
            if (peak[t] > meter[t].load()) meter[t].store (peak[t]);
            peak[t] = 0.0f;
            if (recordingNow.load() && t == armed.load()) ++trackVersion[t];
        }
    }

    /** Adds this block's click to the output. Call after anything that copies the output (a take), so the click is heard and never recorded. */
    void addClick (float* const* buffer, int numChannels, int numSamples) const
    {
        const int n = std::min (numSamples, (int) clickBuffer.size());
        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < n; ++i)
                buffer[c][i] += clickBuffer[(size_t) i];
    }

private:
    void applyCommand()
    {
        const int sk = seekTo.exchange (-1);
        if (sk >= 0 && state.load() == Stopped)
        {
            pos = std::min<int64_t> (sk, songLength());
            position.store (pos);
        }

        const int c = cmd.exchange (None);
        if (c == None) return;

        const int s = state.load();

        if (c == Rewind)
        {
            if (s == Stopped) { pos = 0; position.store (0); }
            return;
        }

        if (c == Stop)
        {
            if (s != Stopped) finish();
            return;
        }

        if (s != Stopped)
        {
            if (c == Record && s == Playing && ! recordingNow.load() && armed.load() >= 0)
                recordingNow.store (true);       // drop in while playing
            return;
        }

        // Play or Record from a stopped transport.
        runTempo.store (tempo.load());
        running.store (true);
        samplesPerBeat = rate * 60.0 / (double) runTempo.load();
        const double barLen = samplesPerBeat * beatsPerBar;
        songLen = (int64_t) std::llround (barLen * bars.load());
        loopActive = loopOn.load();

        if (loopActive)
        {
            const int endBar = std::min (loopEndBar.load(), bars.load());
            const int startBar = std::min (loopStartBar.load(), endBar - 1);
            loopStart = (int64_t) std::llround (barLen * std::max (0, startBar));
            loopEnd = (int64_t) std::llround (barLen * endBar);
        }

        startPos = std::min<int64_t> (pos, songLen - 1);
        if (loopActive && (startPos < loopStart || startPos >= loopEnd)) startPos = loopStart;
        wrappedOnce = false;
        recordingNow.store (c == Record && armed.load() >= 0);

        if (recordingNow.load() && countInOn.load())
        {
            countLen = (int64_t) std::llround (barLen);
            countPos = 0;
            countBeat = 0;
            nextBeat = 0.0;
            state.store (CountIn);
        }
        else
            beginPlaying (startPos);
    }

    void beginPlaying (int64_t from)
    {
        pos = from;
        snapGains = true;
        state.store (Playing);
        resyncBeat();
        drumKit.reset();
        drumKit.locate (pos, samplesPerBeat);
        keysPlayer.reset();
        keysPlayer.locate (pos, samplesPerBeat);
    }

    void resyncBeat() { nextBeat = std::ceil (((double) pos - 0.5) / samplesPerBeat) * samplesPerBeat; }
    int beatIndexAt (double at) const { return (int) std::llround (at / samplesPerBeat); }

    void finish()
    {
        state.store (Stopped);
        recordingNow.store (false);
        running.store (false);
        drumKit.reset();
        keysPlayer.reset();
        for (int t = 0; t < tracks; ++t) ++trackVersion[t];
        clickAmp = 0.0f;
    }

    int64_t songLength() const { return running.load() ? songLen : (int64_t) std::llround (barSamplesFor (tempo.load()) * bars.load()); }

    void zero (int t)
    {
        for (int c = 0; c < 2; ++c)
            std::memset (data[t][c].get(), 0, (size_t) capacity * sizeof (float));
        used[t].store (0);
        ++trackVersion[t];
    }

    void trigger (bool accent)
    {
        clickPhase = 0.0;
        clickAmp = accent ? 1.0f : 0.65f;
        clickFreq = accent ? 1500.0 : 1000.0;
    }

    float clickSample (float volume)
    {
        if (clickAmp < 1.0e-4f) return 0.0f;
        const float v = (float) std::sin (clickPhase) * clickAmp * 0.6f * volume;
        clickPhase += 6.283185307179586 * clickFreq / rate;
        clickAmp *= 0.9985f;     // about 15 ms to a tenth at 48 kHz
        return v;
    }

    std::unique_ptr<float[]> data[tracks + 1][2];   // the last one is the undo copy
    double rate = 0.0;
    int64_t capacity = 0;
    std::atomic<bool> ready { false };

    std::atomic<float> tempo { 100.0f }, runTempo { 100.0f }, clickVol { 7.0f };
    std::vector<float> clickBuffer;
    Drums drumKit;
    Keys keysPlayer;
    std::atomic<int> bars { 8 }, loopStartBar { 0 }, loopEndBar { 8 }, latency { 0 }, armed { -1 };
    std::atomic<bool> loopOn { false }, countInOn { true }, clickOn { true }, running { false }, recordingNow { false };
    std::atomic<float> trackLevel[tracks] { { 7.0f }, { 7.0f }, { 7.0f }, { 7.0f } };
    std::atomic<bool> trackMute[tracks] {}, trackSolo[tracks] {};
    std::atomic<int> cmd { None }, state { Stopped }, undoTrack { -1 };
    std::atomic<int64_t> seekTo { -1 }, position { 0 }, used[tracks] {};
    std::atomic<uint32_t> trackVersion[tracks] {};
    std::atomic<float> meter[tracks] {};
    int64_t undoUsed = 0;

    // audio thread only
    int64_t pos = 0, startPos = 0, songLen = 0, loopStart = 0, loopEnd = 0, countPos = 0, countLen = 0;
    int countBeat = 0;
    bool loopActive = false, wrappedOnce = false, snapGains = true;
    double samplesPerBeat = 28800.0, nextBeat = 0.0;
    float gain[tracks] {}, peak[tracks] {};
    double clickPhase = 0.0, clickFreq = 1000.0;
    float clickAmp = 0.0f;
};
}
