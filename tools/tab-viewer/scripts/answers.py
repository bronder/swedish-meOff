r"""Look after the person's answers for a take.
  python scripts\answers.py backup "<work folder>" [label]       copy corrections.json, extra_notes.json, checklist.json to <name>_<label|backup>_<timestamp>.json
  python scripts\answers.py verify "<work folder>" "<backup corrections.json>"   every answer in the backup must still be there, unchanged
Always back up before any re-run of a take, and verify after."""
import sys, os, json, shutil, time, hashlib
NAMES = ["corrections", "extra_notes", "checklist"]
def sha(p): return hashlib.sha256(open(p, "rb").read()).hexdigest()[:16]
def backup(w, label="backup"):
    ts = time.strftime("%Y%m%d_%H%M%S"); out = []
    for n in NAMES:
        p = os.path.join(w, n + ".json")
        if os.path.exists(p): q = os.path.join(w, f"{n}_{label}_{ts}.json"); shutil.copy2(p, q); out.append((os.path.basename(q), sha(p)))
    for o in out: print("saved", o[0], "sha256", o[1])
    if not out: print("nothing to back up (no answers saved yet)")
def verify(w, bak):
    cur = json.load(open(os.path.join(w, "corrections.json"))); old = json.load(open(bak)); lost = [k for k in old if k not in cur]; diff = [k for k in old if k in cur and cur[k] != old[k]]
    print(f"{len(old)} answers in the backup; {len(cur)} now; missing {len(lost)} {lost}; changed {len(diff)} {diff}")
    print("OK: nothing lost or altered" if not lost and not diff else "CHECK: differences above (a change is fine only if the person made it on purpose)")
if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) >= 2 and a[0] == "backup": backup(a[1], a[2] if len(a) > 2 else "backup")
    elif len(a) == 3 and a[0] == "verify": verify(a[1], a[2])
    else: print(__doc__)
