"""Synthetic guitar-like notes with known techniques (bends, vibrato, slides, hammer-ons, pull-offs) for testing the detector."""
import numpy as np
SR = 22050
def _voice(f0_hz, amp, sr=SR, bright=1.0):
    """Harmonic tone with a time-varying pitch; phase stays continuous."""
    ph = 2 * np.pi * np.cumsum(f0_hz) / sr; y = np.zeros_like(f0_hz)
    for h in range(1, 14):
        y += np.sin(h * ph) / (h ** (1.0 + 0.4 * (1 - bright)))
    return y * amp
def note_track(events, total, rng, dist=False):
    """events: dicts with midi, start, dur, kind and parameters. Returns audio. 'legato' events continue the previous voice (no pick)."""
    n = int(SR * total); y = np.zeros(n); f0 = np.zeros(n); amp = np.zeros(n); picks = []
    t = np.arange(n) / SR
    cur_f = None
    for e in events:
        i0, i1 = int(e["start"] * SR), min(n, int((e["start"] + e["dur"]) * SR)); tt = t[i0:i1] - e["start"]
        base = 440 * 2 ** ((e["midi"] - 69) / 12); cents = np.zeros(i1 - i0); k = e["kind"]
        if k == "vibrato":
            d, r = e["depth"], e["rate"]; onset = np.clip((tt - 0.25) / 0.2, 0, 1)
            cents = d / 2 * np.sin(2 * np.pi * r * tt) * onset
        elif k in ("bend", "bend_release"):
            amt = e["semis"] * 100; rise = np.clip((tt - e["t0"]) / e["rt"], 0, 1); cents = amt * rise
            if k == "bend_release": cents = cents * (1 - np.clip((tt - e["t1"]) / e["rt"], 0, 1))
        elif k == "slide":
            amt = e["semis"] * 100; cents = amt * np.clip((tt - e["t0"]) / e["rt"], 0, 1)
        elif k == "step":
            cents = e["semis"] * 100 * np.clip((tt - e["t0"]) / 0.008, 0, 1) + 0 * tt
        elif k == "plain": cents = rng.normal(0, 1.5, 1)[0] * np.ones(i1 - i0) + 4 * np.sin(2 * np.pi * rng.uniform(0.5, 2) * tt)
        f = base * 2 ** (cents / 1200)
        if e.get("legato") and cur_f is not None:       # same string vibrating, new pitch, no new pick
            pass
        env = np.exp(-tt / e.get("decay", 0.9))
        if k == "step": env = env * (1 + e["boost"] * np.exp(-np.clip(tt - e["t0"], 0, None) / 0.04) * (tt >= e["t0"]))
        env[:int(0.003 * SR)] *= np.linspace(0.2, 1, min(len(env), int(0.003 * SR)))
        seg = _voice(f, 1.0) * env
        if not e.get("legato"):
            m = int(0.006 * SR); seg[:m] += rng.normal(0, 1.2, m) * np.linspace(1, 0, m)   # pick click
            picks.append(e["start"])
        y[i0:i1] += seg * (e.get("gain", 1.0)); f0[i0:i1] = f; amp[i0:i1] = env
    y /= max(abs(y).max(), 1e-9)
    if dist: y = np.tanh(6 * y); y /= abs(y).max()
    return (y * 0.7).astype(np.float32), picks
def make_case(kind, rng, midi=None):
    """One labelled test: returns events, total length, truth dict."""
    midi = midi or int(rng.integers(52, 72)); s = 0.4
    if kind == "plain":   return [dict(midi=midi, start=s, dur=1.0, kind="plain")], 1.7, {"type": "none"}
    if kind == "vibrato":
        d, r = rng.uniform(25, 70), rng.uniform(4.5, 7.5); return [dict(midi=midi, start=s, dur=1.6, kind="vibrato", depth=d, rate=r)], 2.3, {"type": "vibrato", "depth": d, "rate": r}
    if kind in ("bend_half", "bend_whole", "bend_release"):
        semis = {"bend_half": 1, "bend_whole": 2, "bend_release": 2}[kind]; rel = kind == "bend_release"
        ev = dict(midi=midi, start=s, dur=1.5, kind="bend_release" if rel else "bend", semis=semis, t0=0.15, rt=rng.uniform(0.12, 0.3), t1=0.9)
        return [ev], 2.2, {"type": "bend", "semis": semis, "release": rel}
    if kind in ("slide_up", "slide_down"):
        semis = int(rng.integers(3, 6)) * (1 if kind == "slide_up" else -1)
        return [dict(midi=midi, start=s, dur=1.3, kind="slide", semis=semis, t0=0.3, rt=rng.uniform(0.12, 0.25))], 2.0, {"type": "slide", "semis": semis}
    if kind in ("hammer", "pull"):
        d = int(rng.integers(1, 4)) * (1 if kind == "hammer" else -1)
        return [dict(midi=midi, start=s, dur=1.3, kind="step", semis=d, t0=0.5, boost=0.12 if kind == "hammer" else -0.12, decay=1.0)], 1.9, {"type": kind, "semis": d}
