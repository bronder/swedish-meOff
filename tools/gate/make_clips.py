"""Cuts an excerpt from a dry guitar recording and renders gate off / gate on pairs, level-matched, for listening.

    python -I tools/gate/make_clips.py <dry guitar.wav> <output folder> [seconds]

Needs numpy and soundfile, and gate_clips built next to this file's repo root (see gate_clips.cpp). The recording and
the clips stay out of the repository.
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
exe = pathlib.Path(__file__).resolve().parents[2] / "gate_clips.exe"
for gain in (6.0, 9.0):
    renders = {}
    for gate in (0, 1):
        dest = out / f"g{gate}_{gain}.raw"
        subprocess.run([str(exe), str(raw), str(dest), str(rate), str(gate), str(gain)], check=True)
        renders[gate] = np.fromfile(dest, dtype="float32")
        dest.unlink()
    # One gain for the pair, set by the louder of the two so neither clips: -3 dBFS peak.
    scale = 10 ** (-3 / 20) / max(abs(renders[0]).max(), abs(renders[1]).max())
    for gate, name in ((0, "gate off"), (1, "gate on")):
        sf.write(out / f"gain {gain:g} - {name}.wav", renders[gate] * scale, int(rate), subtype="PCM_24")
raw.unlink()
print("written to", out)
