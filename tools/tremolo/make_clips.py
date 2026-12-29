"""Cuts an excerpt from a dry guitar recording and renders tremolo clips for listening: off, then a sine, a triangle and a square
at the same rate and depth, then tempo mode (1/8 at 100 BPM). One shared gain for the whole set (the tremolo never makes it louder), so only the tremolo differs.

    python -I tools/tremolo/make_clips.py <dry guitar.wav> <output folder> [seconds]

Needs numpy and soundfile, and tremolo_clips built at the repo root (see tremolo_clips.cpp). The recording and the clips
stay out of the repository.
"""
import subprocess, sys, pathlib
import numpy as np
import soundfile as sf

src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
seconds = float(sys.argv[3]) if len(sys.argv) > 3 else 14.0
out.mkdir(parents=True, exist_ok=True)
x, rate = sf.read(src, dtype="float32")
if x.ndim > 1:
    x = x[:, 0]
x = x[: int(seconds * rate)]
raw = out / "in.raw"
x.tofile(raw)
exe = pathlib.Path(__file__).resolve().parents[2] / "tremolo_clips.exe"
gain = 6.0
# rate knob 6.5 is 0.4 * 35^0.65 = 4.0 Hz; depth 6; 1/8 at 100 BPM is 3.33 Hz
sets = [
    ("1 off", ["0"]),
    ("2 sine 4 Hz depth 6", ["1", "6.5", "6", "0"]),
    ("3 triangle 4 Hz depth 6", ["1", "6.5", "6", "5"]),
    ("4 square 4 Hz depth 6", ["1", "6.5", "6", "10"]),
    ("5 sine 1-8 at 100 BPM depth 6", ["1", "0", "6", "0", str(100 / 60 / 0.5)]),
]
renders = {}
for name, args in sets:
    dest = out / "tmp.raw"
    subprocess.run([str(exe), str(raw), str(dest), str(rate), str(gain), *args], check=True)
    renders[name] = np.fromfile(dest, dtype="float32")
    dest.unlink()
scale = 10 ** (-3 / 20) / max(abs(v).max() for v in renders.values())
for name, v in renders.items():
    sf.write(out / f"{name}.wav", v * scale, int(rate), subtype="PCM_24")
raw.unlink()
print("written to", out)
