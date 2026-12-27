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
def recover_legato(x, sr, notes, min_len=0.08):
    """Hammer-ons and pull-offs start softly, so Basic Pitch's onset test can miss them. The pitch curve still shows them as a new, steady
    pitch. Add a note wherever the sound holds a steady semitone for min_len that no heard note at that pitch accounts for."""
    from . import technique
    m = technique.pitch_curve(technique._prep(x, sr)); n = len(m); r = np.round(m)
    added = []; i = 0
    while i < n:
        if np.isnan(m[i]): i += 1; continue
        j = i
        while j + 1 < n and not np.isnan(m[j + 1]) and r[j + 1] == r[i]: j += 1
        t0, t1 = i / 100.0, (j + 1) / 100.0; mid = int(r[i])
        if (j - i + 1) * 0.01 >= min_len and 40 <= mid <= 88 and float(np.nanmean(abs(m[i:j + 1] - r[i]))) < 0.3:
            near = any(nt["midi"] == mid and nt["start"] <= t1 and nt["end"] + 0.12 >= t0 for nt in notes)
            before = [nt for nt in notes if nt["start"] < t0]
            octave = any(abs(nt["midi"] - mid) in (12, 19, 24) and nt["start"] <= t0 <= nt["end"] + 0.12 for nt in notes)
            prior = m[max(0, i - 8):max(0, i - 2)]; prior = prior[~np.isnan(prior)]
            step = len(prior) >= 3 and 0.6 <= abs(float(np.median(prior)) - mid) <= 7.0      # a new note steps away from what was sounding; a sustain does not
            if not near and not octave and step and before and before[-1]["end"] + 0.5 >= t0 and before[-1]["midi"] != mid:
                added.append(dict(start=round(t0, 3), end=round(t1, 3), midi=mid, strength=0.3, legato=True))
        i = j + 1
    return sorted(notes + added, key=lambda e: e["start"])
def recover_repeats(x, sr, notes):
    """The same string picked again while it still rings (a fast repeat or triplet): Basic Pitch folds it into the one before.
    A strong new attack, with the sound dying away just before it, and no heard note starting there, is a note of its own at the pitch then sounding."""
    from . import technique as T
    xp = T._prep(x, sr); E = T.env_curve(xp); m = T.pitch_curve(xp); at, af = T.attack_curve(xp)
    import scipy.signal as ss
    pk, _ = ss.find_peaks(af, prominence=max(float(np.percentile(af, 75)), 4.0), distance=int(0.05 / (at[1] - at[0])))
    added = []
    for p in pk:
        t = float(at[p])
        if af[p] < 18: continue
        if any(-0.06 <= nt["start"] - t <= 0.15 for nt in notes + added): continue                  # a heard note already starts here
        prior = [nt for nt in notes if nt["start"] < t]
        if not prior or t - prior[-1]["start"] > 0.6 or t - prior[-1]["start"] < 0.06: continue
        if not T._dips(E, t - 0.12, t + 0.0, 6.0) and not T._dips(E, max(prior[-1]["start"], t - 0.2), t, 6.0): continue
        seg = m[int((t + 0.03) * 100):int((t + 0.12) * 100)]; seg = seg[~np.isnan(seg)]
        if len(seg) < 4: continue
        mid = int(round(float(np.median(seg))))
        if not 40 <= mid <= 88: continue
        added.append(dict(start=round(t, 3), end=round(t + 0.12, 3), midi=mid, strength=0.3, repeat=True))
    return sorted(notes + added, key=lambda e: e["start"])
def run(wav, onset=0.7, frame=0.4, minlen=60):
    from basic_pitch.inference import predict
    from basic_pitch import ICASSP_2022_MODEL_PATH as M
    x, sr = sf.read(wav, always_2d=True); x = x.mean(1); x = x / max(abs(x).max(), 1e-9) * .7
    tmp = os.path.join(tempfile.gettempdir(), "tabviewer_in.wav"); sf.write(tmp, x, sr, subtype="PCM_24")
    try: _, _, ev = predict(tmp, M, onset_threshold=onset, frame_threshold=frame, minimum_note_length=minlen, minimum_frequency=75, maximum_frequency=1400)
    finally: os.remove(tmp)
    notes = [dict(start=round(a, 3), end=round(b, 3), midi=int(p), strength=float(s)) for a, b, p, s in tidy([(s, e, p, amp) for s, e, p, amp, _ in ev])]
    xs, srs = sf.read(wav, always_2d=True); xs = xs.mean(1)
    xs = xs / max(abs(xs).max(), 1e-9) * .7
    from . import ideas
    legato = recover_legato(xs, srs, notes)
    return ideas.recover_repeats(xs, srs, legato) if ideas.IDEAS.get("repeats") else recover_repeats(xs, srs, legato)
