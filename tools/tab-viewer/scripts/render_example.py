r"""Make a web-ready example clip: the take's video and sound with the tab moving in time underneath (and fingertip markers).
  .venv\Scripts\python scripts\render_example.py "<take>.mp4" "<work folder>" <state.json> <out folder> [--fps 30] [--width 1280] [--no-hands]
state.json = a saved /api/state of the take (the notes as corrected by the person). Writes <out folder>\<name>.mp4 (H.264 + AAC, faststart, no metadata)
and <name>_poster.jpg. --crop-top N cuts N source pixels off the top (keeps a face out of frame). Needs ffmpeg on PATH. Nothing in the files names the person or the PC."""
import sys, os, json, subprocess, argparse
import numpy as np, cv2
from PIL import Image, ImageDraw, ImageFont
ap = argparse.ArgumentParser(); ap.add_argument("video"); ap.add_argument("work"); ap.add_argument("state"); ap.add_argument("out"); ap.add_argument("--fps", type=float, default=30); ap.add_argument("--width", type=int, default=1280); ap.add_argument("--no-hands", action="store_true"); ap.add_argument("--poster-at", type=float, default=4.0); ap.add_argument("--crop-top", type=int, default=0, help="cut this many source pixels off the top (e.g. to keep a face out of the picture)"); ap.add_argument("--name", default="example"); ap.add_argument("--question-marks", action="store_true", help="show ? after notes the camera was unsure of")
a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
st = json.load(open(a.state)); notes = [n for n in st["notes"] if not n.get("hidden")]; lag = st.get("lag", 0.05)
hands = [] if a.no_hands else json.load(open(os.path.join(a.work, "hands.json")))
cap = cv2.VideoCapture(a.video); sfps = cap.get(cv2.CAP_PROP_FPS); n_src = int(cap.get(cv2.CAP_PROP_FRAME_COUNT)); sw, sh = int(cap.get(3)), int(cap.get(4)); CT = a.crop_top; sh -= CT
W = a.width; VH = int(round(W * sh / sw / 2)) * 2; TH = 330; H = VH + TH
step = max(1, int(round(sfps / a.fps))); ofps = sfps / step
F = lambda p, s: ImageFont.truetype(p, s)
f14, f16b, f12b, f11 = F("C:/Windows/Fonts/segoeui.ttf", 15), F("C:/Windows/Fonts/segoeuib.ttf", 32), F("C:/Windows/Fonts/segoeuib.ttf", 13), F("C:/Windows/Fonts/segoeuib.ttf", 20)
NAMES = ["e", "B", "G", "D", "A", "E"]; WIN = 4.0
def label(n):
    pre = post = ""; core = str(n["fret"])
    for t in n.get("tech") or []:
        k = t["type"]
        if k == "bend": s = t["semis"]; post += "b" + ("½" if s <= 1.25 else "full" if s <= 2.25 else "1½" if s <= 3.25 else str(s))
        elif k == "vibrato": post += " ~~~"
        elif k == "slide": f0 = n["fret"] - t["semis"]; pre = (str(f0) if f0 >= 0 and f0 != n["fret"] else "") + ("/" if t["semis"] > 0 else "\\")
        elif k == "hammer": pre = "h"
        elif k == "pull": pre = "p"
        elif k == "tap": pre = "t"
        elif k == "palm_mute": post += " PM"
        elif k == "harmonic": core = "<" + core + ">"
        elif k == "dead": core = "x"
    return pre + core + ("?" if (a.question_marks and not (n.get("decided") or n.get("edited"))) else "") + post
FC = [(255, 107, 107), (255, 200, 87), (123, 216, 143), (108, 182, 255)]
EDGES = []
def tab_panel(t):
    im = Image.new("RGB", (W, TH), (26, 29, 33)); d = ImageDraw.Draw(im); top = 56; gap = (TH - 100) / 5; px = W / WIN
    for i in range(6):
        y = top + i * gap; d.line([(0, y), (W, y)], fill=(74, 82, 91), width=1); d.text((8, y - 24), NAMES[i], fill=(154, 163, 173), font=f11)
    for n in notes:
        x = W / 2 + (n["start"] - t) * px
        if x < -60 or x > W + 60: continue
        y = top + (5 - n["string"]) * gap; s = label(n); w = d.textlength(s, font=f16b) + 14
        on = n["start"] - 0.02 <= t <= max(n["end"], n["start"] + 0.2)
        d.rectangle([x - w / 2, y - 20, x + w / 2, y + 20], fill=(21, 23, 26), outline=(255, 159, 28) if on else None, width=2)
        d.text((x, y), s, fill=(255, 200, 87) if on else (123, 216, 143), font=f16b, anchor="mm")
        if n.get("finger", -1) > 0: d.text((x, y - 31), str(n["finger"]), fill=(207, 214, 221), font=f11, anchor="mm")
    d.line([(W / 2, 10), (W / 2, TH - 10)], fill=(255, 159, 28), width=2)
    return np.array(im)
def finger_dots(img, fi):
    if fi >= len(hands) or not hands[fi]: return
    for h in hands[fi]:
        for k, idx in enumerate([8, 12, 16, 20]):
            x, y = int(h[idx][0] * W), int((h[idx][1] * (sh + CT) - CT) / sh * VH); col = FC[k][::-1]
            cv2.circle(img, (x, y), 9, (255, 255, 255), 2, cv2.LINE_AA); cv2.circle(img, (x, y), 7, col, -1, cv2.LINE_AA)
            cv2.putText(img, str(k + 1), (x + 11, y - 9), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255, 255, 255), 2, cv2.LINE_AA)
out = os.path.join(a.out, a.name + ".mp4")
cmd = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{W}x{H}", "-r", f"{ofps}", "-i", "-", "-i", a.video, "-map", "0:v", "-map", "1:a",
       "-c:v", "libx264", "-preset", "slow", "-crf", "27", "-pix_fmt", "yuv420p", "-profile:v", "high", "-movflags", "+faststart", "-c:a", "aac", "-b:a", "128k", "-ac", "2",
       "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:v", "+bitexact", "-flags:a", "+bitexact", "-shortest", out]
p = subprocess.Popen(cmd, stdin=subprocess.PIPE); fi = 0; wrote = 0; poster = None
while True:
    ok, fr = cap.read()
    if not ok: break
    fr = fr[CT:]
    if fi % step == 0:
        t = fi / sfps - lag; v = cv2.resize(fr, (W, VH), interpolation=cv2.INTER_AREA); finger_dots(v, fi)
        comp = np.vstack([v, tab_panel(t)[:, :, ::-1]]); p.stdin.write(comp.tobytes()); wrote += 1
        if poster is None and fi / sfps >= a.poster_at: poster = comp.copy()
    fi += 1
p.stdin.close(); p.wait(); cv2.imwrite(os.path.join(a.out, a.name + "_poster.jpg"), poster, [cv2.IMWRITE_JPEG_QUALITY, 82])
print(f"wrote {wrote} frames at {ofps:g} fps, {W}x{H}: {out} ({os.path.getsize(out) / 1e6:.1f} MB), poster.jpg")
