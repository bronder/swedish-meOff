#pragma once
#include "BasicPitch.h"
#include "Curves.h"

namespace tab
{
struct Note { double start = 0, end = 0; int midi = 0; double strength = 0; bool legato = false, repeat = false; };

// The guitar track's curves, computed once and shared by the rules that need them.
struct Curves { std::vector<float> x22k; std::vector<double> pitch, env; AttackCurve attack; };
Curves computeCurves (const float* mono, size_t n, int sampleRate);

// recover_legato: hammer-ons and pull-offs the model's onset test missed (a new steady pitch that no heard note accounts for).
std::vector<Note> recoverLegato (const Curves& c, std::vector<Note> notes, double minLen = 0.08);
// ideas.recover_repeats (v6): the same string picked again while it still rings.
std::vector<Note> recoverRepeats (const Curves& c, std::vector<Note> notes);

// The whole note finder as frozen in tab-method-v6: model, decode, tidy, legato, repeats.
std::vector<Note> findNotes (const BasicPitch& model, const float* mono, size_t n, int sampleRate, Curves* curvesOut = nullptr);
}
