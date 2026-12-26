"""How far the picture runs behind the sound, from the picking hand.   python estimate_lag.py --video take.mp4 --clean clean.wav --work <work folder>
Needs the neck marked in the viewer first (calib.json) and hands.json. Repeated frames (the camera sometimes sends the same picture twice) are
treated as missing. Prints the match for each lag from -200 to +300 ms; a clear single peak is trustworthy, a flat curve is not."""
import argparse, json, os, sys, cv2, numpy as np, soundfile as sf, scipy.signal as ss
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vt.geometry import Calib
ap = argparse.ArgumentParser(); ap.add_argument("--video", required=True); ap.add_argument("--clean", required=True); ap.add_argument("--work", required=True)
a = ap.parse_args(); c = json.load(open(os.path.join(a.work, "calib.json"))); reg = json.load(open(os.path.join(a.work, "reg.json"))); cal = Calib(c["pts"], c["ref_time"])
cap = cv2.VideoCapture(a.video); fps = cap.get(cv2.CAP_PROP_FPS); W, H = int(cap.get(3)), int(cap.get(4))
# region around the picking hand: from the 14th fret (u 0.55) to past the bridge (u 1.2), a little beyond the strings, in the picture of the reference frame
corners = [cal.to_image(u, v) for u, v in [(0.55, -0.7), (1.2, -0.7), (1.2, 1.7), (0.55, 1.7)]]
en = []; prev = None; dup = []; i = 0
while True:
    ok, f = cap.read()
    if not ok: break
    g = cv2.cvtColor(f, cv2.COLOR_BGR2GRAY).astype(np.float32); A = reg[i]["A"] if i < len(reg) else None
    if prev is None or A is None: en.append(0.0); dup.append(False)
    else:
        M = np.vstack([np.array(A), [0, 0, 1]]); Mi = np.linalg.inv(M); poly = np.array([(Mi @ [x, y, 1.0])[:2] for x, y in corners], np.int32)   # ref -> this frame
        m = np.zeros(g.shape, np.uint8); cv2.fillPoly(m, [poly], 255); d = np.abs(g - prev)
        dup.append(float(d.mean()) < 0.05); en.append(float(d[m > 0].mean()) if m.any() else 0.0)
    prev = g; i += 1
en = np.array(en); dup = np.array(dup); en[dup] = np.nan; idx = np.arange(len(en)); good = ~np.isnan(en); en = np.interp(idx, idx[good], en[good])
x, sr = sf.read(a.clean, always_2d=True); x = x.mean(1); hop = sr // 300
f_, t_, S = ss.stft(x, sr, nperseg=2048, noverlap=2048 - hop); M = np.log1p(abs(S) * 1e3); flux = np.maximum(np.diff(M, axis=1), 0).sum(0); tt = t_[1:]
ft = idx / fps; fl = np.array([flux[(tt >= t - 0.5 / fps) & (tt < t + 0.5 / fps)].sum() for t in ft])
b, aa = ss.butter(2, 1.5 / (fps / 2), "high"); z = lambda v: (v - v.mean()) / (v.std() + 1e-9); v = z(ss.filtfilt(b, aa, en)); au = z(ss.filtfilt(b, aa, fl)); n = len(v)
print(f"{fps:.1f} fps, {int(dup.sum())} repeated frames ({dup.mean():.0%})")
best = (None, -9)
for l in range(int(-0.2 * fps), int(0.3 * fps) + 1):
    cc = float(np.mean(au[max(0, -l):n - max(0, l)] * v[max(0, l):n - max(0, -l)])); print(f"  video behind sound by {l / fps * 1000:+5.0f} ms: {cc:+.2f}")
    if cc > best[1]: best = (l / fps, cc)
print(f"best: {best[0] * 1000:+.0f} ms (match {best[1]:.2f})")
