#pragma once
#include <vector>
#include <string>
#include <memory>
#include <cstdint>

namespace tab
{
// What the model says, one row per frame of 256 samples at 22.05 kHz (86.13 per second): note activation and onset
// activation for the 88 piano keys (MIDI 21..108).
struct ModelOutput
{
    int frames = 0;
    std::vector<float> note, onset;          // frames x 88, row major
};

struct NoteEvent { double start, end; int midi; double strength; };

// Basic Pitch (Spotify, Apache-2.0) through ONNX Runtime, plus the note decoding of its Python package, ported.
class BasicPitch
{
public:
    explicit BasicPitch (const std::string& onnxPath);
    ~BasicPitch();
    // Mono guitar track at any rate in; peak-normalised to 0.7 first, as the prototype does.
    ModelOutput run (const float* mono, size_t n, int sampleRate) const;
    static ModelOutput runOnAudio22k (const BasicPitch& self, const std::vector<float>& audio22k);   // exposed for the checks
    ModelOutput runOnAudio22k (const std::vector<float>& audio22k) const;
private:
    struct Impl; std::unique_ptr<Impl> impl;
};

// Decode activations to notes: onset peaks, melodia pass, as basic_pitch.note_creation.output_to_notes_polyphonic. Times in seconds.
struct DecodeOptions { double onsetThresh = 0.7, frameThresh = 0.4; int minNoteFrames = 5; double minHz = 75.0, maxHz = 1400.0; int energyTol = 11; };
std::vector<NoteEvent> decodeNotes (const ModelOutput& out, const DecodeOptions& opt = {});
// The prototype's tidy step for single notes (drops doubles within 70 ms and octave echoes, ends each note where the next starts).
std::vector<NoteEvent> tidyNotes (std::vector<NoteEvent> ev);
}
