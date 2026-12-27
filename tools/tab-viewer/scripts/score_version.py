r"""Score a method version against the person's final answers.
  python scripts\score_version.py "<work folder>" --truth state_final_XXXX.json [--result result_v5.json --tech tech_v5.json] [--limit 25]
--truth is a saved /api/state of the take AFTER the person reviewed it. Notes whose review is "confirmed" or "edited" are checked; the rest were only
SEEN (left alone), and are reported apart: never merge "checked" and "seen" into one percentage.
Default version = result.json + tech.json in the folder (the latest run). Run with the viewer's python: .venv\Scripts\python scripts\score_version.py ..."""
import sys, os, json, argparse
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import tabviewer as tv
ap = argparse.ArgumentParser(); ap.add_argument("work"); ap.add_argument("--truth", required=True); ap.add_argument("--result", default="result.json"); ap.add_argument("--tech", default="tech.json"); ap.add_argument("--limit", type=float, default=1e9)
a = ap.parse_args(); W = a.work
truth = json.load(open(os.path.join(W, a.truth)))["notes"]; F = [n for n in truth if not n.get("hidden") and n["start"] < a.limit]
res = json.load(open(os.path.join(W, a.result))); tech = json.load(open(os.path.join(W, a.tech))) if a.tech else [{}] * len(res); V = []
for i, n in enumerate(res):
    n = dict(n); n.update(tech[i] if i < len(tech) else {})
    if n.get("tech"): n["tech"] = tv.Job._plausible_tech(n)
    if not n.get("hidden") and n["start"] < a.limit: V.append(n)
def ts(n): return sorted((t["type"], t.get("semis") if t["type"] in ("bend", "slide", "hammer", "pull") else None) for t in (n.get("tech") or []))
used = set(); pairs = []; extra = []
for v in V:
    m = [(abs(f["start"] - v["start"]), i) for i, f in enumerate(F) if i not in used and abs(f["start"] - v["start"]) < 0.04]
    if m: i = min(m)[1]; used.add(i); pairs.append((v, F[i]))
    else: extra.append(round(v["start"], 2))
missed = [round(f["start"], 2) for i, f in enumerate(F) if i not in used]
pos = lambda v, f: (v.get("string"), v.get("fret")) == (f["string"], f["fret"])
print(f"truth notes {len(F)}; version shows {len(V)}; matched {len(pairs)}; missed {len(missed)} {missed}; extra {len(extra)} {extra}")
for label, sel in [("camera-sure", lambda v, f: v.get("decided")), ("guesses", lambda v, f: not v.get("decided"))]:
    for kind, k in [("checked (confirmed/edited)", lambda f: f.get("review") in ("confirmed", "edited")), ("only seen", lambda f: f.get("review") not in ("confirmed", "edited"))]:
        S = [(v, f) for v, f in pairs if sel(v, f) and k(f)]
        print(f"  {label}, {kind}: position right {sum(pos(v, f) for v, f in S)}/{len(S)}")
fi = [(v, f) for v, f in pairs if f.get("finger", -1) > 0 and v.get("finger", -1) > 0]
print(f"  fingers right {sum(v['finger'] == f['finger'] for v, f in fi)}/{len(fi)}; techniques exactly right {sum(ts(v) == ts(f) for v, f in pairs)}/{len(pairs)}")
print(f"  false bends {sum(1 for v, f in pairs for t in v.get('tech', []) if t['type'] == 'bend' and not any(x['type'] == 'bend' for x in f.get('tech', [])))}")
SN = "EADGBe"
for v, f in pairs:
    bad = []
    if not pos(v, f): bad.append(f"pos {SN[v['string']]}{v['fret']} -> {SN[f['string']]}{f['fret']} ({'sure' if v.get('decided') else 'guess'}, {f.get('review') or 'seen'})")
    if ts(v) != ts(f): bad.append(f"tech {ts(v)} -> {ts(f)}")
    if bad: print("   ", round(v["start"], 2), "; ".join(bad))
