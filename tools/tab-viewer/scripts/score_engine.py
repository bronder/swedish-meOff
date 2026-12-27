r"""Score the C++ engine's answers against the person's corrected take, next to the prototype's. The C++ run writes one line per note
(ENGINE_OUT=file with engine_check); this puts those into a copy of the take's result file and runs score_version on both.
  python scripts\score_engine.py "<work folder>" --truth state_final_XXXX.json --proto result_untouched_v6.json --tech tech_untouched_v6.json --cpp lines.txt"""
import sys, os, json, subprocess, argparse
ap = argparse.ArgumentParser(); ap.add_argument("work"); ap.add_argument("--truth", required=True); ap.add_argument("--proto", required=True); ap.add_argument("--tech", required=True); ap.add_argument("--cpp", required=True); ap.add_argument("--out", required=True)
a = ap.parse_args(); W = a.work; res = json.load(open(os.path.join(W, a.proto))); lines = [l.split() for l in open(a.cpp) if l.strip()]
assert len(lines) == len(res), (len(lines), len(res))
for r, l in zip(res, lines): r["string"], r["fret"], r["decided"], r["finger"], r["fok"] = int(l[0]), int(l[1]), bool(int(l[2])), int(l[3]), bool(int(l[4]))
json.dump(res, open(os.path.join(W, a.out), "w"))
here = os.path.dirname(os.path.abspath(__file__))
for label, rf in [("prototype v6", a.proto), ("C++ engine", a.out)]:
    print("==", label); sys.stdout.flush()
    subprocess.run([sys.executable, os.path.join(here, "score_version.py"), W, "--truth", a.truth, "--result", rf, "--tech", a.tech, "--limit", "999"])
