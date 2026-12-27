"""Score a take against what you left in the viewer.   python evaluate.py "<work folder>"
Treats the tab as you left it (your corrections, everything else as shown) as the truth, so only use it on a take you have fully reviewed."""
import json, sys, os
w = sys.argv[1]; res = json.load(open(os.path.join(w, "result.json"))); corr = json.load(open(os.path.join(w, "corrections.json"))) if os.path.exists(os.path.join(w, "corrections.json")) else {}
dec = [n for n in res if n["decided"]]; gue = [n for n in res if not n["decided"]]
def changed(n):
    c = corr.get(f"{n['start']:.3f}"); return bool(c) and (c["string"], c["fret"]) != (n["string"], n["fret"])
print(f"{len(res)} notes: {len(dec)} decided, {len(gue)} guesses")
print(f"decided notes you changed: {sum(map(changed, dec))} of {len(dec)}")
print(f"guesses you changed: {sum(map(changed, gue))} of {len(gue)}")
