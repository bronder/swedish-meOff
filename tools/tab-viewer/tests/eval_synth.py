"""Accuracy of the technique detector on synthetic notes with known techniques (clean and distorted)."""
import sys, os, tempfile, numpy as np, soundfile as sf, collections
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(HERE)); sys.path.insert(0, HERE)
import synth; from vt import audio, technique
KINDS = ["plain", "vibrato", "bend_half", "bend_whole", "bend_release", "slide_up", "slide_down", "hammer", "pull"]
def label(res):
    techs = [(t["type"], t) for n in res for t in n["tech"]]
    for ty, t in techs:
        if ty in ("vibrato", "bend", "slide", "hammer", "pull"): return ty, t
    return "none", {}
def main(N=6, dist=False, hint_mode="none"):
    rng = np.random.default_rng(7); cm = collections.defaultdict(collections.Counter); detail = []; nsplit = collections.Counter()
    for kind in KINDS:
        for k in range(N):
            ev, T, truth = synth.make_case(kind, rng); y, _ = synth.note_track(ev, T, rng, dist)
            p = os.path.join(tempfile.gettempdir(), "synth_eval.wav"); sf.write(p, y, synth.SR)
            notes = audio.run(p); nsplit[kind] += len(notes)
            hint = None
            if hint_mode != "none":
                moved = 3.0 if kind.startswith("slide") else 0.0; hint = (lambda a, b, mv=moved: mv)
            res = technique.analyze(y, synth.SR, notes, hint); ty, t = label(res)
            want = truth["type"] if truth["type"] != "none" else "none"; cm[kind][ty] += 1
            if want == "bend" and ty == "bend": detail.append((kind, t.get("semis"), t.get("release"), truth["semis"], truth["release"]))
    print(f"{'distorted' if dist else 'clean'} signal, video hint: {hint_mode}")
    want_of = {"plain": "none", "vibrato": "vibrato", "bend_half": "bend", "bend_whole": "bend", "bend_release": "bend", "slide_up": "slide", "slide_down": "slide", "hammer": "hammer", "pull": "pull"}
    right = 0
    for kind in KINDS:
        ok = cm[kind][want_of[kind]]; right += ok
        print(f"  {kind:13s} right {ok}/{N}  notes Basic Pitch returned (avg) {nsplit[kind] / N:.1f}  got: {dict(cm[kind])}")
    print(f"  overall {right}/{N * len(KINDS)}")
    for d in detail: print("   bend detail", d)
if __name__ == "__main__":
    main(dist=len(sys.argv) > 1 and sys.argv[1] == "dist", hint_mode=sys.argv[2] if len(sys.argv) > 2 else "none")
