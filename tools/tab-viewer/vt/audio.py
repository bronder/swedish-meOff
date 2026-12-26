"""Notes (start, end, MIDI pitch, strength) from the clean guitar WAV with Basic Pitch, tidied for single notes."""
import os, tempfile, numpy as np, soundfile as sf
OPEN = [40, 45, 50, 55, 59, 64]        # standard tuning, low E .. high e
def cands(m, maxfret=22): return [(s, m - OPEN[s]) for s in range(6) if 0 <= m - OPEN[s] <= maxfret]
def tidy(ev):
    ev = sorted([e for e in ev if 40 <= e[2] <= 88], key=lambda e: e[0]); keep = []
    for e in sorted(ev, key=lambda e: -e[3]):
        if any(abs(e[0] - k[0]) < 0.07 for k in keep): continue
        if any(k[0] < e[0] < k[1] and (e[2] - k[2]) in (12, 19, 24) and e[3] < k[3] for k in keep): continue
        keep.append(e)
    keep.sort(); out = []
    for i, e in enumerate(keep): out.append((e[0], min(e[1], keep[i + 1][0]) if i + 1 < len(keep) else e[1], e[2], e[3]))
    return out
def run(wav, onset=0.7, frame=0.4, minlen=60):
    from basic_pitch.inference import predict
    from basic_pitch import ICASSP_2022_MODEL_PATH as M
    x, sr = sf.read(wav, always_2d=True); x = x.mean(1); x = x / max(abs(x).max(), 1e-9) * .7
    tmp = os.path.join(tempfile.gettempdir(), "tabviewer_in.wav"); sf.write(tmp, x, sr, subtype="PCM_24")
    try: _, _, ev = predict(tmp, M, onset_threshold=onset, frame_threshold=frame, minimum_note_length=minlen, minimum_frequency=75, maximum_frequency=1400)
    finally: os.remove(tmp)
    return [dict(start=round(a, 3), end=round(b, 3), midi=int(p), strength=float(s)) for a, b, p, s in tidy([(s, e, p, amp) for s, e, p, amp, _ in ev])]
