r"""Writes what the prototype's technique step (v7) says for a take, for the C++ port to be held to:  techin.txt (the notes going in) and techref.txt (what comes out)
into the take's fusion reference folder.
  python scripts\dump_tech_ref.py "<work folder>" "<video>" "<clean guitar wav>" "<out folder>"
The hand-movement hint is taken from the take's saved hands and neck tracking, exactly as the viewer does."""
import sys, os, json
import numpy as np, cv2, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from vt import fusion, technique, ideas
from vt.geometry import Calib
W, video, wav, out = sys.argv[1:5]; L = lambda n: json.load(open(os.path.join(W, n)))
cal = L("calib.json"); calib = Calib(cal["pts"], cal.get("ref_time", 0.0), cal.get("fan_fret")); notes = L("notes.json")
cap = cv2.VideoCapture(video); fps = cap.get(cv2.CAP_PROP_FPS) or 30.0; size = [int(cap.get(3)), int(cap.get(4))]; cap.release()
fz = fusion.Fuser(calib, L("hands.json"), L("reg.json"), fps, size, 0.05)
x, sr = sf.read(wav); x = x if x.ndim == 1 else x.mean(1)
t = technique.analyze(x, sr, notes, fz.hand_moved, ideas.IDEAS); prev = None
for n in t:                      # the viewer's own step after the analysis (tabviewer.py)
    if n.get("legato") and prev is not None:
        n["hidden"] = False; d = n["midi"] - prev["midi"]
        if not any(q["type"] in ("hammer", "pull", "slide") for q in n["tech"]) and 0 < abs(d) <= 5: n["tech"].append({"type": "hammer" if d > 0 else "pull", "semis": int(d)})
    if not n["hidden"]: prev = n
os.makedirs(out, exist_ok=True)
with open(os.path.join(out, "techin.txt"), "w") as f:
    for n in notes: f.write(f"{n['start']!r} {n['end']!r} {n['midi']} {1 if n.get('legato') else 0} {1 if n.get('repeat') else 0} {n.get('strength', 0)!r}\n")
TY = {"bend": 0, "vibrato": 1, "slide": 2, "hammer": 3, "pull": 4}; CF = {None: 0, "sound only": 1, "video": 2}
with open(os.path.join(out, "techref.txt"), "w") as f:
    for n in t:
        f.write(f"{1 if n['hidden'] else 0} {1 if n['picked'] else 0} {n['midi']} {n.get('midi_heard', -1)} {CF[n.get('conf')]} {len(n['tech'])}\n")
        for k in n["tech"]: f.write(f"  {TY[k['type']]} {float(k.get('semis', 0))!r} {1 if k.get('release') else 0} {float(k.get('rise_s', 0))!r} {int(k.get('depth_cents', 0))} {float(k.get('rate_hz', 0))!r}\n")
print(len(t), "notes;", sum(1 for n in t if n["tech"]), "with marks;", sum(1 for n in t if n["hidden"]), "hidden")
