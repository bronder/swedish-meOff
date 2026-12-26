/* Tuner -- finds the pitch of the guitar string. STUB: never hears a note; replace the bodies, keep the interface.

   The processor feeds it the mono guitar straight from the input (before the input level knob and before any block),
   whenever the tuner is open on screen. While it is open the UI mutes the output (the processor does that, not this
   class).

   Rules: push() on the audio thread (no allocation, no locks); read() on the message thread, safe while push() runs.
   Guitar range: low B (about 61 Hz, a 5-string/7-string bass note even lower is fine to ignore) up to about 1.3 kHz.
   Stay steady: report a note only once it has held for a moment, and let go of it a little after the sound dies. */
#pragma once
#include <atomic>
#include <cmath>

namespace amp::fx
{
struct TunerReading
{
    bool  valid = false;      // false: no clear note (silence, noise)
    float frequencyHz = 0.0f; // the measured pitch
    int   midiNote = 0;       // nearest equal-tempered note (69 = A4)
    float cents = 0.0f;       // how far from that note, -50..+50 (negative = flat)
    float level = 0.0f;       // input peak, linear, so the UI can show it is listening
};

class Tuner
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        (void) sampleRate; (void) maxBlock;
        reset();
    }

    void reset() { valid.store (false); }

    /** Audio thread: the mono input, `numSamples` of it. */
    void push (const float* mono, int numSamples)
    {
        (void) mono; (void) numSamples;
    }

    /** The concert pitch of A4, 415..466 Hz; the UI sets it (440 by default). Any thread. */
    void setReferenceHz (float hz) { referenceHz.store (hz); }

    /** Message thread. */
    TunerReading read() const
    {
        TunerReading r;
        r.valid = valid.load();
        r.frequencyHz = frequency.load();
        r.midiNote = note.load();
        r.cents = cents.load();
        r.level = level.load();
        return r;
    }

    static const char* noteName (int midiNote)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names[((midiNote % 12) + 12) % 12];
    }

private:
    std::atomic<bool> valid { false };
    std::atomic<float> frequency { 0.0f }, cents { 0.0f }, level { 0.0f }, referenceHz { 440.0f };
    std::atomic<int> note { 0 };
};
}
