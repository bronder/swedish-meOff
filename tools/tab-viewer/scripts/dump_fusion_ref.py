r"""Write what the C++ fusion check needs for one take into TabWork\_engine_ref\<take>\fusion\ , and say whether the Python
reproduces the take's saved result.json from the saved inputs (so the C++ can be held to the same answers).
  python scripts\dump_fusion_ref.py "<work folder>" "<video>" "<out folder>" [tech file, default tech_untouched_v6.json] [result file, default result_untouched_v6.json]
  set DUMP_FRESH=1 to write the current Python method's own answer as the expected one (needed once the method changes; saved results are from the old method)."""
import sys, os, json, numpy as np, cv2
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from vt import fusion
from vt.geometry import Calib
W, video, out = sys.argv[1], sys.argv[2], sys.argv[3]
tech_f = sys.argv[4] if len(sys.argv) > 4 else "tech_untouched_v6.json"; res_f = sys.argv[5] if len(sys.argv) > 5 else "result_untouched_v6.json"
os.makedirs(out, exist_ok=True); L = lambda n: json.load(open(os.path.join(W, n)))
cal = L("calib.json"); calib = Calib(cal["pts"], cal.get("ref_time", 0.0), cal.get("fan_fret")); hands = L("hands.json"); reg = L("reg.json"); notes = L("notes.json"); tech = L(tech_f); expect = L(res_f)
cap = cv2.VideoCapture(video); fps = cap.get(cv2.CAP_PROP_FPS) or 30.0; size = [int(cap.get(3)), int(cap.get(4))]; cap.release(); lag = 0.05
nn = [dict(n, midi=e["midi"], tech=m["tech"], hidden=m["hidden"]) for n, m, e in zip(notes, tech, expect)]   # tech.json has no midi: a bent note was changed to the pitch it starts from, and result.json kept that
mine = fusion.Fuser(calib, hands, reg, fps, size, lag).run(nn); same = 0; diff = []
for a, b in zip(mine, expect):
    if all(a.get(k) == b.get(k) for k in ("string", "fret", "decided", "finger", "fok")): same += 1
    else: diff.append(round(a["start"], 2))
if os.environ.get("DUMP_FRESH"): expect = mine      # the expected answer is a fresh run of the current Python method, not the saved file
print(f"python reproduces saved result: {same}/{len(expect)} notes identical; differing {diff[:10]}")
# files for C++: header, calib, reg, hands, notes, expected
with open(os.path.join(out, "meta.txt"), "w") as f:
    f.write(f"{fps!r} {size[0]} {size[1]} {lag!r} {len(hands)}\n"); P = cal["pts"]; f.write(str(len(P)) + "\n")
    for p in P: f.write(f"{float(p[0])!r} {float(p[1])!r}\n")
    f.write(f"{float(cal.get('ref_time', 0.0))!r} {cal.get('fan_fret') if cal.get('fan_fret') else 0}\n")
with open(os.path.join(out, "reg.txt"), "w") as f:
    for r in reg:
        A = r["A"]; f.write("0\n" if A is None else "1 " + " ".join(repr(float(v)) for row in A for v in row) + "\n")
with open(os.path.join(out, "hands.txt"), "w") as f:
    for fr in hands:
        f.write(str(len(fr)) + "\n")
        for h in fr: f.write(" ".join(repr(float(c)) for p in h for c in p) + "\n")
with open(os.path.join(out, "notes.txt"), "w") as f:
    for n, e in zip(nn, expect):
        bend = 1 if any(t["type"] == "bend" for t in n.get("tech", [])) else 0
        f.write(f"{n['start']!r} {n['end']!r} {n['midi']} {1 if n.get('hidden') else 0} {bend} | {e['string']} {e['fret']} {1 if e.get('decided') else 0} {e.get('finger', -1)} {1 if e.get('fok') else 0} {e.get('score', 0)!r} {e.get('margin', 0)!r} {e.get('fdist') if e.get('fdist') is not None else -1}\n")
bad = [(round(a["start"], 3), a.get("fdist"), b.get("fdist")) for a, b in zip(mine, expect) if (a.get("fdist") is None) != (b.get("fdist") is None) or (a.get("fdist") is not None and abs(a["fdist"] - b["fdist"]) > 0.011)]
print("finger distances differing between a fresh Python run and the saved result:", bad[:5])
