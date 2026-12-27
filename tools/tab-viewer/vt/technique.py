"""Bends, vibrato, slides, hammer-ons and pull-offs from the pitch curve and the pick attacks of the clean guitar signal.
Input: the clean mono signal, the notes Basic Pitch found, and optionally a hint from the video about whether the fretting hand
moved along the neck near each note (that is what separates a slide from a bend). Output: the same notes with a 'tech' list."""
import numpy as np, scipy.signal as ss
TARGET_SR = 22050; HOP = TARGET_SR // 100            # pitch curve every 10 ms

def _prep(x, sr):
    import librosa
    x = x if x.ndim == 1 else x.mean(1)
    if sr != TARGET_SR: x = librosa.resample(x, orig_sr=sr, target_sr=TARGET_SR)
    return x.astype(np.float32)
def pitch_curve(x):
    import librosa
    f0, voiced, _ = librosa.pyin(x, fmin=70, fmax=1400, sr=TARGET_SR, frame_length=2048, hop_length=HOP, fill_na=np.nan)
    m = 12 * np.log2(np.where(f0 > 0, f0, np.nan) / 440.0) + 69
    return m                                           # MIDI pitch as a float, NaN where there is no clear pitch
def attack_curve(x):
    f, t, S = ss.stft(x, TARGET_SR, nperseg=1024, noverlap=1024 - HOP // 2); band = (f > 400) & (f < 4000)
    L = np.log1p(abs(S[band]) * 1e3); flux = np.maximum(np.diff(L, axis=1), 0).sum(0); return t[1:], flux
def pick_events(x, min_db=5.0):
    """Times of picked attacks: a jump in loudness of at least min_db within 40 ms (a hammer-on or pull-off barely changes the loudness)."""
    hop = int(TARGET_SR * 0.005); w = int(TARGET_SR * 0.02)
    E = np.array([20 * np.log10(np.sqrt(np.mean(x[i:i + w] ** 2)) + 1e-6) for i in range(0, len(x) - w, hop)])
    if len(E) < 12: return []
    J = np.zeros(len(E)); J[4:-4] = E[8:] - E[:-8]; loud = E[np.minimum(np.arange(len(E)) + 4, len(E) - 1)] >= E.max() - 40   # ignore handling noise far below the playing
    pk, _ = ss.find_peaks(np.where(loud, J, 0), height=min_db, distance=16); return [(p * 0.005 + 0.01, float(J[p])) for p in pk]

def _med(m, a, b):
    seg = m[max(0, int(a * 100)):max(0, int(b * 100))]; seg = seg[~np.isnan(seg)]; return float(np.median(seg)) if len(seg) >= 3 else None

def _vibrato(c, t0):
    """c: cents curve (10 ms steps). Returns (depth peak-to-peak cents, rate Hz) or None."""
    cc = c.copy(); good = ~np.isnan(cc)
    if good.sum() < 25: return None
    cc = np.interp(np.arange(len(cc)), np.where(good)[0], cc[good]); w = 41 if len(cc) > 60 else 21
    d = cc - ss.medfilt(cc, w | 1); d = np.convolve(d, np.ones(3) / 3, "same")
    pk, _ = ss.find_peaks(d, prominence=7, distance=8); tr, _ = ss.find_peaks(-d, prominence=7, distance=8)
    if len(pk) < 3 or len(tr) < 3: return None
    # the longest run of peaks with a steady spacing of 0.11-0.30 s (3.3-9 Hz)
    gaps = np.diff(pk) / 100.0; ok = (gaps > 0.11) & (gaps < 0.30)
    best = cur = 0; bs = 0
    for i, g in enumerate(ok):
        cur = cur + 1 if g else 0
        if cur > best: best, bs = cur, i - cur + 1
    if best < 2: return None                              # fewer than 3 steady cycles
    run = pk[bs:bs + best + 1]; rate = best / ((run[-1] - run[0]) / 100.0)
    amp = np.median([d[p] - d[tr[np.argmin(abs(tr - p))]] for p in run]); return float(amp), float(rate)

def _events(c, step=0.01, start_level=None):
    """Level changes in a cents curve: list of (t_start, t_end, from_cents, to_cents) in seconds from the curve start."""
    good = ~np.isnan(c)
    if good.sum() < 10: return [], None
    ci = np.interp(np.arange(len(c)), np.where(good)[0], c[good]); tr = ss.medfilt(ci, 9 if len(ci) > 20 else 3)
    level = float(np.median(tr[:12])) if start_level is None else float(start_level); evs = []; k = 12; n = len(tr)
    while k < n - 6:
        if abs(tr[k] - level) > 35:
            j = k
            while j > 0 and abs(tr[j] - level) > 12: j -= 1                       # where it left the old level
            e = k
            while e < n - 1 and abs(tr[min(n - 1, e + 5)] - tr[e]) > 10 and e - k < 60: e += 1   # until it settles
            new = float(np.median(tr[e:min(n, e + 10)])); t0, t1 = j * step, e * step
            if abs(new - level) > 35: evs.append((t0, t1, level, new)); level = new
            k = e + 1
        else: k += 1
    merged = []
    for ev in evs:
        if merged and (ev[3] - ev[2]) * (merged[-1][3] - merged[-1][2]) > 0 and ev[0] - merged[-1][1] < 0.15 and abs(merged[-1][1] - merged[-1][0]) < 0.8:
            p = merged[-1]; merged[-1] = (p[0], ev[1], p[2], ev[3])
        else: merged.append(ev)
    return merged, tr

def env_curve(x):
    hop = int(TARGET_SR * 0.005); w = int(TARGET_SR * 0.02)
    return np.array([20 * np.log10(np.sqrt(np.mean(x[i:i + w] ** 2)) + 1e-6) for i in range(0, len(x) - w, hop)])
def _dips(E, a, b, min_dip=8.0):
    """True if the sound dies away between two attacks (a real gap, so two separate picks, even a fast triplet)."""
    if E is None or b - a < 0.06: return False
    ia, ib = int((a - 0.01) / 0.005), int((b - 0.01) / 0.005)
    if ib >= len(E) or ib - ia < 8: return False
    peak = E[ia:ia + 7].max(); low = E[ia + 7:ib - 1].min() if ib - 1 > ia + 7 else peak
    return peak - low >= min_dip and E[min(ib + 4, len(E) - 1)] - low >= min_dip
def _thin(picks, gap=0.15, E=None):
    """Picks closer than `gap` are one gesture: keep the strongest, unless the sound really dies away in between."""
    out = []
    for t, d in picks:
        if out and t - out[-1][0] < gap and not _dips(E, out[-1][0], t):
            if d > out[-1][1]: out[-1] = (t, d)
        else: out.append((t, d))
    return out

LAST_CENTS = 0.0
def _held(m, s0, tb, evs, k, e0, base, b_):
    """Does the pitch stay near the bend's target for a moment (until the release, if there is one)?  Too little left to judge counts as held."""
    from . import ideas as I
    stop = s0 + evs[k + 1][0] if k + 1 < len(evs) else e0
    seg = m[int(tb * 100):int(stop * 100)]
    return len(seg) < 12 or I.holds_pitch(seg, base + b_ / 100.0, min_len=min(0.12, 0.8 * len(seg) * 0.01), tol=0.35)
def analyze(x, sr, notes, video_hint=None, ideas=None):
    """video_hint(t0, t1) -> distance in frets the fretting hand moved along the neck between t0 and t1, or None if unknown.
    Each picked note starts a segment that runs to the next pick; the pitch curve of the segment says what was done with it."""
    global LAST_CENTS
    x = _prep(x, sr); m = pitch_curve(x); at, af = attack_curve(x); ideas = ideas or {}
    if ideas.get("tuning"):                                         # read every pitch against the guitar's own tuning, not the nominal grid
        from . import ideas as I
        LAST_CENTS = I.tuning_cents(m); m = m - LAST_CENTS / 100.0
    picks = pick_events(x); picks = _thin(picks, E=env_curve(x)); pt = np.array([t for t, _ in picks]) if picks else np.array([])
    def pick_for(t):
        d = pt[(pt >= t - 0.15) & (pt <= t + 0.06)] if len(pt) else []
        return float(d[np.argmin(abs(d - t))]) if len(d) else None
    pk_t = [pick_for(n["start"]) for n in notes]
    for i in range(1, len(pk_t)):                                   # one pick starts one gesture: later pieces that map to the same pick are members
        if pk_t[i] is not None and pk_t[i] in pk_t[:i]: pk_t[i] = None
    out = [dict(n, tech=[], hidden=False, picked=pk_t[i] is not None) for i, n in enumerate(notes)]
    if out and not out[0]["picked"]: out[0]["picked"] = True; pk_t[0] = notes[0]["start"]
    heads = [i for i, n in enumerate(out) if n["picked"]]
    for hi, i in enumerate(heads):
        j = heads[hi + 1] if hi + 1 < len(heads) else len(out); members = list(range(i + 1, j))
        s0 = min(notes[i]["start"], pk_t[i] if pk_t[i] is not None else notes[i]["start"]); e0 = notes[j - 1]["end"]; i0 = int(s0 * 100)
        for q in members: out[q]["hidden"] = True                      # re-found pieces of one gesture, until shown otherwise
        v = m[int((s0 + 0.03) * 100):int((s0 + 0.5) * 100)]; v = v[~np.isnan(v)][:6]
        if len(v) < 3 or e0 - s0 < 0.12: continue
        first = float(np.median(v)); seg_m = m[i0:int(e0 * 100)]
        # still climbing when the tracker locks on, and the note really goes well above the semitone it settles on = a bend (a note that merely settles, or wobbles, is not)
        top = (np.nanmax(ss.medfilt(np.where(np.isnan(seg_m), np.nanmedian(seg_m), seg_m), 11)) if len(seg_m) >= 11 and (~np.isnan(seg_m)).any() else np.nan) if ideas.get("plateau") else (np.nanpercentile(seg_m, 90) if (~np.isnan(seg_m)).any() else np.nan)
        rising = (v[-1] - v[0]) > 0.15 and (v[-1] - v[-3]) >= 0.08 and bool(top - round(first) >= (0.5 if ideas.get("plateau") else 0.6))
        base = float(np.floor(first + 0.15)) if rising else (round(first) if abs(first - round(first)) < 0.35 else first)
        c = (m[i0:int(e0 * 100)] - base) * 100.0
        evs, tr = _events(c, start_level=0.0 if rising else None); head = out[i]; used = set()
        vib = None
        if tr is not None and len(c) >= 40 and (~np.isnan(c)).any():
            ci = np.interp(np.arange(len(c)), np.where(~np.isnan(c))[0], c[~np.isnan(c)]); vib = _vibrato(ci, s0)
            if vib and vib[0] >= 18: evs = [e for e in evs if abs(e[3] - e[2]) >= 2.0 * vib[0]]    # a move smaller than twice the vibrato width can't be told from it
            else: vib = None
        k = 0
        while k < len(evs):
            t0, t1, a_, b_ = evs[k]; amt = (b_ - a_) / 100.0; dur = t1 - t0; ta, tb = s0 + t0, s0 + t1
            tgt = next((q for q in members if abs(notes[q]["start"] - tb) < 0.12 or abs(notes[q]["start"] - ta) < 0.12), None)
            hint = video_hint(ta - 0.3, tb + 0.3) if video_hint else None
            if dur <= 0.06 and tgt is not None and int(round(amt)) != 0:
                out[tgt]["hidden"] = False; out[tgt]["tech"].append({"type": "hammer" if amt > 0 else "pull", "semis": int(round(amt))}); used.add(tgt)
            elif amt > 0 and abs(amt) < 3.0 and not (hint is not None and hint >= 0.8) and ideas.get("plateau") and not _held(m, s0, tb, evs, k, e0, base, b_):
                pass                                                 # it touched that pitch but did not stay: a wobble, not a bend
            elif amt > 0 and abs(amt) < 3.0 and not (hint is not None and hint >= 0.8):
                rel = k + 1 < len(evs) and evs[k + 1][3] < 0.4 * b_ and evs[k + 1][3] <= 45
                head["tech"].append({"type": "bend", "semis": max(0.5, round(amt * 2) / 2), "release": bool(rel), "rise_s": round(dur, 2)}); head["conf"] = "video" if hint is not None else "sound only"
                if rel: k += 1
            else:
                last = tgt if tgt is not None else None
                tech = {"type": "slide", "semis": int(round(amt))}
                if last is not None: out[last]["hidden"] = False; out[last]["tech"].append(tech); used.add(last); out[last]["conf"] = "video" if hint is not None else "sound only"
                else: head["tech"].append(tech)
            k += 1
        bs = [t for t in head["tech"] if t["type"] == "bend"]
        if bs and ideas.get("support") and not any(0 < notes[q]["midi"] - notes[i]["midi"] < 3 for q in members):
            head["tech"] = [t for t in head["tech"] if t["type"] != "bend"]; bs = []      # a bend the sound never reached a higher note in: not shown as one
        if bs:                                                          # one gesture, one bend: biggest amount, release if any piece released
            top = dict(max(bs, key=lambda t: t["semis"])); top["release"] = any(t["release"] for t in bs)
            up = max([notes[q]["midi"] - notes[i]["midi"] for q in members] + [0])   # the sound itself found a higher note: bend was at least that big
            if 0 < up < 3: top["semis"] = max(top["semis"], float(up))
            head["tech"] = [t for t in head["tech"] if t["type"] != "bend"] + [top]
            hi_m = max([notes[q]["midi"] for q in members] + [notes[i]["midi"]])
            if hi_m > notes[i]["midi"]:                                 # the sound only locked on part-way up: the note being played is the pitch the bend started from
                head["midi_heard"] = notes[i]["midi"]; head["midi"] = int(hi_m - round(top["semis"]))
        if vib: head["tech"].append({"type": "vibrato", "depth_cents": int(round(vib[0])), "rate_hz": round(vib[1], 1)})
    return out

