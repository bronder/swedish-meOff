"""Cuts an excerpt from a dry guitar recording and renders modulation clips for listening, in stereo: off, then two choruses (slow and thick,
quick and light), a flanger and a phaser. One shared gain for the whole set, so only the effect differs.

    python -I tools/modulation/make_clips.py <dry guitar.wav> <output folder> [seconds]

Needs numpy and soundfile, and modulation_clips built at the repo root (see modulation_clips.cpp). The recording and the clips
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
exe = pathlib.Path(__file__).resolve().parents[2] / "modulation_clips.exe"
gain = 6.0
# arguments: on, mode (0 chorus, 1 flanger, 2 phaser), rate, depth, mix (knobs 0..10)
sets = [
    ("1 off", ["0"]),
    ("2 chorus slow and thick", ["1", "0", "3", "6", "6"]),
    ("3 chorus quick and light", ["1", "0", "6", "3", "4"]),
    ("4 flanger", ["1", "1", "3", "6", "6"]),
    ("5 phaser", ["1", "2", "3", "6", "6"]),
]
renders = {}
for name, args in sets:
    dest = out / "tmp.raw"
    subprocess.run([str(exe), str(raw), str(dest), str(rate), str(gain), *args], check=True)
    renders[name] = np.fromfile(dest, dtype="float32").reshape(-1, 2)
    dest.unlink()
scale = 10 ** (-3 / 20) / max(abs(v).max() for v in renders.values())
for name, v in renders.items():
    sf.write(out / f"{name}.wav", v * scale, int(rate), subtype="PCM_24")
raw.unlink()
print("written to", out)
