r"""Helpers for lining up the neck by eye. Run with the viewer's python:  .venv\\Scripts\\python scripts\\neck_tools.py <command> ...
  frame  "<video.mp4>" <seconds> <out.png>                      one full-size frame to look at
  crop   <png> x0 y0 x1 y1 scale <out.png>                      zoomed crop with a labelled pixel grid every 50 px (to read exact pixel positions)
  autofit <png> pts.json                                         fan fit from the 4 taps in pts.json ({"pts":[nutBass,nutTreble,f12Bass,f12Treble,...],"t":sec})
                                                                 prints the fan numbers and the full 8-point list to post; writes pts_8.json next to pts.json
  draw   <png> pts.json <out.png>                                fret lines (0-22) and strings from a point list drawn over the frame, to check against the real wires
  post   <port> pts.json                                         send the points to the running viewer (/api/calibrate)
pts.json: {"pts": [[x,y] x8], "t": 4.0, "fan_fret": 2}.  Point order: nut bass edge, nut treble edge, 12th-fret bass edge, 12th-fret treble edge,
low-E string and high-e string where they cross the 12th fret wire (or computed at 10% and 90% across), then the fan wire (fret `fan_fret`) at the bass and treble edge."""
import sys, os, json, subprocess, urllib.request
import numpy as np, cv2
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from vt.geometry import Calib

def frame(video, t, out):
    p = subprocess.run(["ffmpeg", "-v", "error", "-y", "-ss", str(t), "-i", video, "-frames:v", "1", out]); print("wrote", out)
def crop(png, x0, y0, x1, y1, sc, out):
    img = cv2.imread(png); c = cv2.resize(img[y0:y1, x0:x1].copy(), None, fx=sc, fy=sc, interpolation=cv2.INTER_CUBIC)
    for x in range((x0 // 50 + 1) * 50, x1, 50): X = int((x - x0) * sc); cv2.line(c, (X, 0), (X, c.shape[0]), (0, 255, 255), 1); cv2.putText(c, str(x), (X + 2, 12), 0, 0.45, (0, 255, 255), 1)
    for y in range((y0 // 50 + 1) * 50, y1, 50): Y = int((y - y0) * sc); cv2.line(c, (0, Y), (c.shape[1], Y), (0, 255, 255), 1); cv2.putText(c, str(y), (2, Y - 2), 0, 0.45, (0, 255, 255), 1)
    cv2.imwrite(out, c); print("wrote", out)
def _mk(p4, cb, ct):
    b, t = np.array(p4[2], float), np.array(p4[3], float)
    c = Calib([list(map(float, q)) for q in p4[:4]] + [(b + 0.1 * (t - b)).tolist(), (b + 0.9 * (t - b)).tolist()], 0, None); c.cb, c.ct = cb, ct; return c
def _ridge(img, s1, s2):
    g = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY).astype(np.float32); return np.maximum(cv2.GaussianBlur(g, (0, 0), s1) - cv2.GaussianBlur(g, (0, 0), s2), 0)
def _score(R, c):
    tot = n = 0; h, w = R.shape
    for f in range(1, 22):
        ub, ut = c.u_edge(f, 0), c.u_edge(f, 1)
        for v in (0.18, 0.34, 0.5, 0.66, 0.82):
            x, y = c.to_image(ub + (ut - ub) * v, v); xi, yi = int(round(x)), int(round(y)); n += 1
            if 2 <= xi < w - 2 and 2 <= yi < h - 2: tot += R[yi - 1:yi + 2, xi - 1:xi + 2].max()
    return tot / n
def autofit(png, pj):
    d = json.load(open(pj)); p4 = d["pts"][:4]; img = cv2.imread(png); out = None
    for s1, s2 in ((3.0, 9.0), (1.8, 5.0), (1.2, 4.0)):
        R = _ridge(img, s1, s2)
        if out is None:
            out = max(((_score(R, _mk(p4, cb, ct)), cb, ct) for cb in np.linspace(-0.3, 0.8, 23) for ct in np.linspace(-0.3, 0.8, 23)))
        s, cb, ct = out
        for st in (0.05, 0.025, 0.01):
            for dcb in np.linspace(-5 * st, 5 * st, 11):
                for dct in np.linspace(-5 * st, 5 * st, 11):
                    sc = _score(R, _mk(p4, cb + dcb, ct + dct))
                    if sc > s: s, cb2, ct2 = sc, cb + dcb, ct + dct; out = (s, cb2, ct2)
            s, cb, ct = out
    R = _ridge(img, 3.0, 9.0); s, cb, ct = out; base = _score(R, _mk(p4, 0, 0)); fit = _score(R, _mk(p4, cb, ct))
    c = _mk(p4, cb, ct); F = 18
    b, t = np.array(p4[2], float), np.array(p4[3], float)
    pts = [list(map(float, q)) for q in p4] + [(b + 0.1 * (t - b)).tolist(), (b + 0.9 * (t - b)).tolist(), c.to_image(c.u_edge(F, 0), 0.0).tolist(), c.to_image(c.u_edge(F, 1), 1.0).tolist()]
    print(f"fan fit: bass {cb:.3f}, treble {ct:.3f}; ridge match score {fit:.1f} (no fan {base:.1f}).  A gain under ~1.5x means the fit found no clear wires: do not trust it.")
    json.dump(dict(pts=pts, t=d.get("t", 0.0), fan_fret=F), open(os.path.join(os.path.dirname(pj) or ".", "pts_8.json"), "w")); print("wrote pts_8.json (fan wire expressed at fret 18)")
def draw(png, pj, out):
    d = json.load(open(pj)); c = Calib(d["pts"], d.get("t", 0), d.get("fan_fret")); img = cv2.imread(png)
    for n in range(0, 23):
        a = c.to_image(c.u_edge(n, 0), 0.0); b = c.to_image(c.u_edge(n, 1), 1.0)
        cv2.line(img, (int(a[0]), int(a[1])), (int(b[0]), int(b[1])), (0, 255, 0) if n in (0, 12) else (0, 200, 255), 1); cv2.putText(img, str(n), (int(a[0]), int(a[1]) - 6), 0, 0.5, (0, 255, 0), 1)
    for i in range(6): v = c.string_v(i); a = c.to_image(0, v); b = c.to_image(0.75, v); cv2.line(img, (int(a[0]), int(a[1])), (int(b[0]), int(b[1])), (255, 0, 255), 1)
    cv2.imwrite(out, img); print("wrote", out, "fan numbers", round(c.cb, 3), round(c.ct, 3))
def post(port, pj):
    d = json.load(open(pj)); body = json.dumps(dict(pts=d["pts"], t=d.get("t", 0.0), fan_fret=d.get("fan_fret"))).encode()
    r = urllib.request.urlopen(urllib.request.Request(f"http://localhost:{port}/api/calibrate", body, {"Content-Type": "application/json"})); print("posted", r.status)
if __name__ == "__main__":
    a = sys.argv[1:]; cmd = a[0] if a else ""
    if cmd == "frame": frame(a[1], a[2], a[3])
    elif cmd == "crop": crop(a[1], *map(int, a[2:6]), float(a[6]), a[7])
    elif cmd == "autofit": autofit(a[1], a[2])
    elif cmd == "draw": draw(a[1], a[2], a[3])
    elif cmd == "post": post(a[1], a[2])
    else: print(__doc__)
