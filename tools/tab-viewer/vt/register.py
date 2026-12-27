"""Follow the guitar from frame to frame: match features near the neck (not on the hands) to the marked reference frame."""
import cv2, numpy as np
def run(video, calib, hands, progress=lambda f, n: None):
    cap = cv2.VideoCapture(video); fps = cap.get(cv2.CAP_PROP_FPS) or 30.0; total = int(cap.get(cv2.CAP_PROP_FRAME_COUNT))
    W, Hh = int(cap.get(3)), int(cap.get(4)); orb = cv2.ORB_create(2000, fastThreshold=8); bf = cv2.BFMatcher(cv2.NORM_HAMMING, crossCheck=True)
    def hpx(i): return [[(x * W, y * Hh) for x, y in hl] for hl in hands[min(i, len(hands) - 1)]] if hands else []
    def feats(f, i):
        return orb.detectAndCompute(cv2.cvtColor(f, cv2.COLOR_BGR2GRAY), calib.tracking_mask(f.shape, hpx(i)))
    ref_i = max(0, min(total - 1, int(round(calib.ref_time * fps)))); cap.set(cv2.CAP_PROP_POS_FRAMES, ref_i)
    ok, rf = cap.read()
    if not ok: raise RuntimeError("cannot read the reference frame")
    kr, dr = feats(rf, ref_i); krp = [kp.pt for kp in kr]
    cap.set(cv2.CAP_PROP_POS_FRAMES, 0); res = []; i = 0
    while True:
        ok, f = cap.read()
        if not ok: break
        k, d = feats(f, i); A = None; inl = 0
        if d is not None and dr is not None and len(k) > 10:
            m = bf.match(d, dr)
            if len(m) > 10:
                s = np.float32([k[x.queryIdx].pt for x in m]); t = np.float32([krp[x.trainIdx] for x in m])
                A, mask = cv2.estimateAffinePartial2D(s, t, ransacReprojThreshold=2.5); inl = int(mask.sum()) if A is not None else 0
        res.append({"A": A.tolist() if A is not None else None, "inliers": inl}); i += 1
        if i % 20 == 0: progress(i, total)
    return res
