import cv2, numpy as np
def run(video, model_path, progress=lambda f, n: None):
    import mediapipe as mp
    from mediapipe.tasks import python as mpp
    from mediapipe.tasks.python import vision
    opt = vision.HandLandmarkerOptions(base_options=mpp.BaseOptions(model_asset_path=model_path), running_mode=vision.RunningMode.VIDEO,
                                       num_hands=2, min_hand_detection_confidence=.3, min_hand_presence_confidence=.3, min_tracking_confidence=.3)
    lm = vision.HandLandmarker.create_from_options(opt)
    cap = cv2.VideoCapture(video); fps = cap.get(cv2.CAP_PROP_FPS) or 30.0; total = int(cap.get(cv2.CAP_PROP_FRAME_COUNT)); out = []; n = 0
    while True:
        ok, f = cap.read()
        if not ok: break
        r = lm.detect_for_video(mp.Image(image_format=mp.ImageFormat.SRGB, data=cv2.cvtColor(f, cv2.COLOR_BGR2RGB)), int(n * 1000 / fps))
        out.append([[(p.x, p.y) for p in hl] for hl in r.hand_landmarks]); n += 1
        if n % 20 == 0: progress(n, total)
    return {"fps": fps, "size": [int(cap.get(3)), int(cap.get(4))], "frames": out}
