import cv2, numpy as np, json, math, sys
import os
S = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', '..', 'Source', 'Tab', 'models') + os.sep   # Python reference of Source/Tab/Hands.cpp
import onnxruntime as ort
det = ort.InferenceSession(S + 'hand_detector.onnx')
lmk = ort.InferenceSession(S + 'hand_landmarks_detector.onnx')

def anchors():
    strides = [8, 16, 16, 16]; out = []; layer = 0
    while layer < 4:
        last = layer; repeats = 0
        while last < 4 and strides[last] == strides[layer]:
            repeats += 2; last += 1   # aspect ratio 1 + interpolated scale
        fm = int(math.ceil(192 / strides[layer]))
        for y in range(fm):
            for x in range(fm):
                for _ in range(repeats):
                    out.append(((x + .5) / fm, (y + .5) / fm))
        layer = last
    return np.array(out, np.float32)
A = anchors(); assert len(A) == 2016, len(A)

def sig(x): return 1 / (1 + np.exp(-x))

def letterbox(img, size):
    h, w = img.shape[:2]; s = size / max(h, w)
    nw, nh = int(round(w * s)), int(round(h * s))
    pt = (size - nh) // 2; pl = (size - nw) // 2
    # point sampling like MediaPipe's warpAffine: dst pixel (x, y) reads src ((x - pl) * w / nw, (y - pt) * h / nh), black outside
    M = np.array([[nw / w, 0, pl], [0, nh / h, pt]], np.float64)
    can = cv2.warpAffine(img, M, (size, size), flags=cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT)
    return can, (pl / size, pt / size, nw / size, nh / size)

def detect(rgb, thr=0.3, nms=0.3):
    can, (l, t, fw, fh) = letterbox(rgb, 192)
    blob = (can.astype(np.float32) / 255.)[None]
    raw, sc = det.run(None, {'input_1': blob})
    raw = raw[0]; sc = sig(sc[0, :, 0]); keep = np.where(sc >= thr)[0]
    dets = []
    for i in keep:
        r = raw[i]; ax, ay = A[i]
        cx = r[0] / 192 + ax; cy = r[1] / 192 + ay; w = r[2] / 192; h = r[3] / 192
        kps = [(r[4 + 2 * k] / 192 + ax, r[5 + 2 * k] / 192 + ay) for k in range(7)]
        dets.append((sc[i], cx, cy, w, h, kps))
    dets.sort(key=lambda d: -d[0]); res = []
    # weighted NMS (MediaPipe) : overlap 0.3
    def iou(a, b):
        ax0, ay0, ax1, ay1 = a[1] - a[3] / 2, a[2] - a[4] / 2, a[1] + a[3] / 2, a[2] + a[4] / 2
        bx0, by0, bx1, by1 = b[1] - b[3] / 2, b[2] - b[4] / 2, b[1] + b[3] / 2, b[2] + b[4] / 2
        iw = max(0, min(ax1, bx1) - max(ax0, bx0)); ih = max(0, min(ay1, by1) - max(ay0, by0)); i = iw * ih
        u = a[3] * a[4] + b[3] * b[4] - i
        return i / u if u > 0 else 0
    rem = dets
    while rem:
        best = rem[0]; grp = [d for d in rem if d is best or iou(best, d) > nms]
        rem = [d for d in rem if d not in grp]
        ws = np.array([d[0] for d in grp]); tot = ws.sum()
        cx = sum(d[0] * d[1] for d in grp) / tot; cy = sum(d[0] * d[2] for d in grp) / tot
        w = sum(d[0] * d[3] for d in grp) / tot; h = sum(d[0] * d[4] for d in grp) / tot
        kps = [(sum(d[0] * d[5][k][0] for d in grp) / tot, sum(d[0] * d[5][k][1] for d in grp) / tot) for k in range(7)]
        res.append((best[0], cx, cy, w, h, kps))
    # undo letterbox -> normalized image coords
    out = []
    for s_, cx, cy, w, h, kps in res:
        f = lambda x, y: ((x - l) / fw, (y - t) / fh)
        out.append((s_, f(cx, cy)[0], f(cx, cy)[1], w / fw, h / fh, [f(*k) for k in kps]))
    return out

def rect_from_det(d, W, H):
    s_, cx, cy, w, h, kps = d
    x0, y0 = kps[0]; x1, y1 = kps[2]
    ang = math.pi / 2 - math.atan2(-(y1 * H - y0 * H), x1 * W - x0 * W)
    ang = ang - 2 * math.pi * math.floor((ang + math.pi) / (2 * math.pi))
    # pixel box
    wp, hp = w * W, h * H; cxp, cyp = cx * W, cy * H
    # shift_y -0.5 along rotation, scale 2.6, square long
    sh = -0.5
    xs = cxp + (-hp * sh * math.sin(ang)); ys = cyp + (hp * sh * math.cos(ang))
    side = max(wp, hp) * 2.6
    return (xs, ys, side, side, ang)

def rect_from_lms(pts, W, H):
    x0, y0 = pts[0]; x1 = (pts[5][0] + pts[13][0]) / 2; y1 = (pts[5][1] + pts[13][1]) / 2
    rot = math.pi / 2 - math.atan2(-(y1 - y0), x1 - x0)
    rot = rot - 2 * math.pi * math.floor((rot + math.pi) / (2 * math.pi))
    sub = pts[[0, 1, 2, 3, 5, 6, 9, 10, 13, 14, 17, 18]]
    ra = -rot; c, s = math.cos(ra), math.sin(ra)
    rx = sub[:, 0] * c - sub[:, 1] * s; ry = sub[:, 0] * s + sub[:, 1] * c
    mnx, mxx, mny, mxy = rx.min(), rx.max(), ry.min(), ry.max()
    acx, acy = (mnx + mxx) / 2, (mny + mxy) / 2
    cx = acx * math.cos(rot) - acy * math.sin(rot); cy = acx * math.sin(rot) + acy * math.cos(rot)
    w, h = mxx - mnx, mxy - mny
    sh = -0.1
    xs = cx + (-h * sh * math.sin(rot)); ys = cy + (h * sh * math.cos(rot))
    side = max(w, h) * 2.0
    return (xs, ys, side, side, rot)

def run_lm(rgb, rect, W, H):
    cx, cy, w, h, ang = rect
    ca, sa = math.cos(ang), math.sin(ang)
    # affine mapping from 224x224 output to image
    sx = w / 224; sy = h / 224
    M = np.array([[ca * sx, -sa * sy, cx - (ca * sx * 112 - sa * sy * 112)],
                  [sa * sx, ca * sy, cy - (sa * sx * 112 + ca * sy * 112)]], np.float64)
    crop = cv2.warpAffine(rgb, M, (224, 224), flags=cv2.INTER_LINEAR | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_CONSTANT)
    blob = (crop.astype(np.float32) / 255.)[None]
    o = lmk.run(None, {'input_1': blob})
    pts = o[0].reshape(21, 3)[:, :2].astype(np.float64); pres = float(o[1].ravel()[0])
    pres = pres if 0 <= pres <= 1 else float(sig(pres))
    # to image
    p = np.zeros((21, 2))
    for i in range(21):
        x, y = pts[i]
        p[i, 0] = M[0, 0] * x + M[0, 1] * y + M[0, 2]; p[i, 1] = M[1, 0] * x + M[1, 1] * y + M[1, 2]
    return p, pres, o


def rect_iou(a, b):
    # axis-aligned approx of rotated squares (good enough for dedup)
    ax0, ay0, ax1, ay1 = a[0]-a[2]/2, a[1]-a[3]/2, a[0]+a[2]/2, a[1]+a[3]/2
    bx0, by0, bx1, by1 = b[0]-b[2]/2, b[1]-b[3]/2, b[0]+b[2]/2, b[1]+b[3]/2
    iw = max(0, min(ax1, bx1)-max(ax0, bx0)); ih = max(0, min(ay1, by1)-max(ay0, by0)); i = iw*ih
    u = a[2]*a[3]+b[2]*b[3]-i
    return i/u if u > 0 else 0

def process(rgb, prev, W, H, num_hands=2, thr=0.3):
    rects = list(prev or [])
    if len(rects) < num_hands:
        for d in detect(rgb):
            r = rect_from_det(d, W, H)
            if all(rect_iou(r, q) < 0.5 and math.hypot(r[0]-q[0], r[1]-q[1]) > 0.5*q[2] for q in rects): rects.append(r)
    rects = rects[:num_hands]
    res = []; newprev = []
    for rc in rects:
        p, pres, o = run_lm(rgb, rc, W, H)
        if pres > thr:
            res.append(p); newprev.append(rect_from_lms(p, W, H))
    return res, newprev

if __name__ == '__main__':
    video = sys.argv[1]; ref = json.load(open(sys.argv[2])); n = int(sys.argv[3])
    cap = cv2.VideoCapture(video); errs = []; prev = None; miss = 0; extra = 0
    for i in range(n):
        ok, f = cap.read(); H, W = f.shape[:2]; rgb = cv2.cvtColor(f, cv2.COLOR_BGR2RGB)
        res, prev = process(rgb, prev, W, H)
        r = ref[i]
        for h in r:
            a = np.array(h) * [W, H]
            if res: errs.append(min(np.hypot(*(q - a).T).mean() for q in res))
            else: miss += 1
        extra += max(0, len(res) - len(r)); miss += max(0, len(r) - len(res)) if res else 0
    e = np.array(errs)
    print('frames', n, 'hand-matches', len(e), 'median err px', round(float(np.median(e)), 2), 'mean', round(float(e.mean()), 2), 'p95', round(float(np.percentile(e, 95)), 2), 'max', round(float(e.max()), 1), 'miss', miss, 'extra', extra)
