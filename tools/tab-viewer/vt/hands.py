import cv2, numpy as np
def run(video, model_path, progress=lambda f, n: None):
    import mediapipe as mp
    from mediapipe.tasks import python as mpp
    from mediapipe.tasks.python import vision
    opt = vision.HandLandmarkerOptions(base_options=mpp.BaseOptions(model_asset_path=model_path), running_mode=vision.RunningMode.VIDEO,
                                       num_hands=2, min_hand_detection_confidence=.3, min_hand_presence_confidence=.3, min_tracking_confidence=.3)
    lm = vision.HandLandmarker.create_from_options(opt)
    # When the whole-frame search finds nothing (a hand seen from the side with curled fingers is often missed), search again in a
    # crop around where the hand was last seen. This is a second, still image detector; it only runs on frames the first one missed.
    opt2 = vision.HandLandmarkerOptions(base_options=mpp.BaseOptions(model_asset_path=model_path), running_mode=vision.RunningMode.IMAGE,
                                        num_hands=1, min_hand_detection_confidence=.1, min_hand_presence_confidence=.1, min_tracking_confidence=.1)
    lm2 = vision.HandLandmarker.create_from_options(opt2)
    cap = cv2.VideoCapture(video); fps = cap.get(cv2.CAP_PROP_FPS) or 30.0; total = int(cap.get(cv2.CAP_PROP_FRAME_COUNT)); out = []; n = 0; last = None; last_span = 1.0; last_n = -10**9; rescued = 0
    while True:
        ok, f = cap.read()
        if not ok: break
        h, w = f.shape[:2]; rgb = cv2.cvtColor(f, cv2.COLOR_BGR2RGB)
        r = lm.detect_for_video(mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb), int(n * 1000 / fps))
        hands = [[(p.x, p.y) for p in hl] for hl in r.hand_landmarks]
        if not hands and last is not None and n - last_n <= 3 * fps:
            span0 = last_span
            for size, scale in ((500, 1), (350, 1), (300, 3)):               # a few crop sizes, accepted only if the hand looks like the one we were following
                cx, cy = int(last[0] * w), int(last[1] * h); x0, y0 = max(0, min(w - size, cx - size // 2)), max(0, min(h - size, cy - size // 2))
                crop = np.ascontiguousarray(rgb[y0:y0 + size, x0:x0 + size])
                if scale != 1: crop = cv2.resize(crop, None, fx=scale, fy=scale, interpolation=cv2.INTER_CUBIC)
                r2 = lm2.detect(mp.Image(image_format=mp.ImageFormat.SRGB, data=np.ascontiguousarray(crop)))
                if not r2.hand_landmarks: continue
                cand = [((x0 + p.x * size) / w, (y0 + p.y * size) / h) for p in r2.hand_landmarks[0]]
                a_ = np.array(cand); c2 = a_.mean(0); span = float(np.hypot(*(a_.max(0) - a_.min(0))))
                if np.hypot((c2[0] - last[0]) * w, (c2[1] - last[1]) * h) <= 170 and 0.6 <= span / span0 <= 1.6:
                    hands = [cand]; rescued += 1; break
        if hands: a_ = np.array(hands[0]); last = a_.mean(0); last_span = float(np.hypot(*(a_.max(0) - a_.min(0)))); last_n = n
        out.append(hands); n += 1
        if n % 20 == 0: progress(n, total)
    print("hands rescued by the crop search:", rescued, flush=True)
    return {"fps": fps, "size": [int(cap.get(3)), int(cap.get(4))], "frames": out}
