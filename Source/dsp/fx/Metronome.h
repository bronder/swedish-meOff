/* Metronome -- a click on the beat. STUB: makes no sound; replace the bodies, keep the interface.

   The click is mixed into the final output, AFTER the output level knob and after the whole chain, so it never goes
   through the amp or an effect. It adds into the buffer (it never replaces what is there).

   Rules: process() on the audio thread (no allocation, no locks), setParams() once per block from the same thread.
   Clicks must be sample-accurate: count samples, don't use a timer. Changing the tempo mid-bar must not click or
   double a beat. When stopped, the next start begins on beat 1 at once. */
#pragma once
#include <atomic>

namespace amp::fx
{
struct MetronomeParams
{
    bool  running = false;
    float bpm = 100.0f;        // 30..300
    int   beatsPerBar = 4;     // 1..12 (1 = every click the same)
    float level = 0.5f;        // 0..1, click loudness; 0.5 is a comfortable level at 0 dB output
    bool  accent = true;       // a higher, louder click on beat 1
};

class Metronome
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        (void) sampleRate; (void) maxBlock; (void) numChannels;
        reset();
    }

    void reset() { beat.store (0); }

    void setParams (const MetronomeParams& p) { params = p; }

    /** Audio thread: adds the click to every channel. */
    void process (float* const* channels, int numChannels, int numSamples)
    {
        (void) channels; (void) numChannels; (void) numSamples;
    }

    /** Message thread: the beat that last sounded, 1-based, or 0 when stopped. For a blinking light. */
    int getBeat() const { return beat.load(); }

private:
    MetronomeParams params;
    std::atomic<int> beat { 0 };
};
}
