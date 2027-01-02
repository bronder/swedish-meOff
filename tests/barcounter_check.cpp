/*
    barcounter_check.cpp -- Play along's bar counter (Source/dsp/fx/BarCounter.h).
      g++ -std=c++17 -O2 -I Source tests/barcounter_check.cpp -o barcounter_check
*/
#include "dsp/fx/BarCounter.h"

#include <cstdio>

using amp::fx::BarCounter;

static int failures = 0;
static void check (bool ok, const char* what, double a = 0.0, double b = 0.0)
{
    std::printf ("  %s  %s (%.3f, %.3f)\n", ok ? "ok  " : "FAIL", what, a, b);
    failures += ok ? 0 : 1;
}

int main()
{
    BarCounter c;
    c.setBpm (120.0);       // a beat is 0.5 s, a 4/4 bar 2 s
    c.firstBeat = 1.0;

    auto p = c.locate (0.4);
    check (p.beforeStart && std::abs (p.secondsToStart - 0.6) < 1e-9, "before the first beat it is a count-in with 0.6 s to go", p.secondsToStart);
    p = c.locate (1.0);
    check (! p.beforeStart && p.bar == 1 && p.beat == 1, "the first beat is bar 1 beat 1");
    p = c.locate (1.49);
    check (p.bar == 1 && p.beat == 1, "just before the second beat is still beat 1", p.beat);
    p = c.locate (1.5);
    check (p.bar == 1 && p.beat == 2, "half a second on is beat 2", p.beat);
    p = c.locate (2.9);
    check (p.bar == 1 && p.beat == 4, "beat 4 of bar 1", p.beat);
    p = c.locate (3.0);
    check (p.bar == 2 && p.beat == 1, "two seconds on is bar 2 beat 1", p.bar);
    p = c.locate (1.0 + 2.0 * 99 + 0.75);
    check (p.bar == 100 && p.beat == 2, "bar 100 beat 2 far into the song", p.bar, p.beat);

    c.setBeatsPerBar (3);
    p = c.locate (1.0 + 1.5);
    check (p.bar == 2 && p.beat == 1, "in 3/4 a bar is 1.5 s", p.bar, p.beat);
    c.setBeatsPerBar (9);
    check (c.beatsPerBar == 7, "beats per bar stop at 7");
    c.setBeatsPerBar (1);
    check (c.beatsPerBar == 2, "and at 2");
    c.setBeatsPerBar (4);

    c.setBpm (1000.0);
    check (c.bpm == 240.0, "tempo stops at 240");
    c.setBpm (5.0);
    check (c.bpm == 40.0, "and at 40");
    c.setBpm (93.0);
    check (std::abs (c.secondsPerBeat() - 60.0 / 93.0) < 1e-12, "a beat at 93 BPM", c.secondsPerBeat());

    c.setBpm (100.0);
    for (int bar : { 1, 2, 7, 33 })
    {
        const double t = c.startOfBar (bar);
        const auto q = c.locate (t);
        check (q.bar == bar && q.beat == 1, "startOfBar and locate agree", bar, q.bar);
        const auto before = c.locate (t - 0.01);
        check (bar == 1 ? before.beforeStart : (before.bar == bar - 1 && before.beat == 4), "a hair before a bar is the last beat of the one before (or the count-in)", bar);
    }

    {   // what it remembers per track
        amp::fx::BarCounterStore store;
        BarCounter a; a.setBpm (97.0); a.firstBeat = 1.25; a.setBeatsPerBar (3);
        BarCounter b; b.setBpm (143.5); b.firstBeat = 0.0; b.setBeatsPerBar (7);
        store.put ("C:\\music\\song one.wav", a);
        store.put ("C:\\music\\song two.wav", b);
        check (store.size() == 2 && store.find ("nothing") == nullptr, "two tracks in, an unknown one is not found");
        amp::fx::BarCounterStore again;
        again.fromText (store.toText());
        const auto* x = again.find ("C:\\music\\song one.wav");
        const auto* y = again.find ("C:\\music\\song two.wav");
        check (x != nullptr && y != nullptr && again.size() == 2, "the text reads back to the same two tracks");
        check (x != nullptr && std::abs (x->bpm - 97.0) < 1e-3 && std::abs (x->firstBeat - 1.25) < 1e-3 && x->beatsPerBar == 3, "track one: 97 BPM, beat 1 at 1.25 s, three beats");
        check (y != nullptr && std::abs (y->bpm - 143.5) < 1e-3 && y->firstBeat == 0.0 && y->beatsPerBar == 7, "track two: 143.5 BPM, seven beats");
        b.setBpm (100.0);
        store.put ("C:\\music\\song two.wav", b);
        check (store.size() == 2 && std::abs (store.find ("C:\\music\\song two.wav")->bpm - 100.0) < 1e-9, "putting a track again replaces it, it does not add a second");
        amp::fx::BarCounterStore bad;
        bad.fromText ("no tabs here\nC:\\x.wav\t999\t0\t4\nC:\\y.wav\t100\t-3\t4\nC:\\z.wav\t100\t0\t9\nC:\\ok.wav\t100\t2\t4\n\n");
        check (bad.size() == 1 && bad.find ("C:\\ok.wav") != nullptr, "lines with nonsense are skipped, the good one stays", (double) bad.size());
        amp::fx::BarCounterStore many;
        for (int i = 0; i < 250; ++i) many.put ("t" + std::to_string (i), a);
        check (many.size() == 200 && many.find ("t0") == nullptr && many.find ("t249") != nullptr, "only the newest 200 tracks are kept", (double) many.size());
        amp::fx::BarCounterStore tabs;
        tabs.fromText (std::string ("a\tb.wav\t100\t0\t4\n"));
        check (tabs.find ("a\tb.wav") != nullptr, "a tab inside the path is fine (the fields are read from the end)");
    }

    std::printf (failures == 0 ? "all passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
