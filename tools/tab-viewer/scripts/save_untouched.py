r"""Freeze what a method version produced, BEFORE the viewer is used on it.
  python scripts\save_untouched.py "<work folder>" <tag> <port>
Copies notes/tech/result/hands/reg/calib.json to <name>_untouched_<tag>.json and saves the viewer's state and the text tab (needs the viewer
running on <port> with this take). Refuses to overwrite an existing untouched file."""
import sys, os, shutil, urllib.request
w, tag, port = sys.argv[1], sys.argv[2], sys.argv[3]
for n in ["notes", "tech", "result", "hands", "reg", "calib"]:
    src = os.path.join(w, n + ".json"); dst = os.path.join(w, f"{n}_untouched_{tag}.json")
    if not os.path.exists(src): print("missing", n); continue
    if os.path.exists(dst): sys.exit(f"{dst} already exists: untouched files are never overwritten")
    shutil.copy2(src, dst); print("saved", os.path.basename(dst))
for url, name in [("/api/state", f"state_untouched_{tag}.json"), ("/api/tab.txt", f"tab_untouched_{tag}.txt")]:
    dst = os.path.join(w, name)
    if os.path.exists(dst): sys.exit(f"{dst} already exists")
    open(dst, "wb").write(urllib.request.urlopen(f"http://localhost:{port}{url}").read()); print("saved", name)
