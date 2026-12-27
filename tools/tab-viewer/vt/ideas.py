"""Three ideas for reading the clean guitar better, written from the idea (not from anyone's code) and kept apart from the v5 method.
Each can be switched off, so each can be tested alone.  IDEAS (below) is the default switch set; tests pass their own.

  repeats   'new since a moment ago': a string picked again while it still rings barely changes at its fundamental, but its upper
            partials jump back up and the pick noise bursts.  Count that as a note of its own, at the pitch that rose.
  plateau   a bend must HOLD its higher pitch for a moment.  A pitch that only touches a higher value (settling after the pick,
            the top of a vibrato swing) is judged on a 0.1 s running median, so it does not count.
  tuning    measure how far the guitar sits from A = 440 in cents and read every pitch against that, not against the nominal grid.
"""
import numpy as np, scipy.signal as ss
from . import technique as T

# What the corrected takes showed (see the tests in the thread): repeats and support help; plateau and tuning changed nothing useful, so they stay off.
#   support   a bend is kept only if the sound itself found a note 1-2 semitones above its start (a real bend always did; a wobble never did)
IDEAS = dict(repeats=True, support=True, plateau=False, tuning=False)


def settled(m, a, b, k=10):
    """pitch of the calmest 0.1 s inside [a, b) seconds of the 10 ms pitch curve: what the ear takes as the note (the first
    50 ms after a hard pick sit sharp).  None when there is nothing steady."""
    seg = m[max(0, int(a * 100)):max(0, int(b * 100))]
    if len(seg) < k or np.isnan(seg).sum() > len(seg) // 2: return None
    best = None
    for i in range(0, len(seg) - k + 1):
        w = seg[i:i + k]
        if np.isnan(w).any(): continue
        sd = float(w.std())
        if best is None or sd <= best[0]: best = (sd, float(np.median(w)))
    return best[1] if best else None


def tuning_cents(m):
    """Offset of the guitar from A = 440, in cents (negative = flat).  Taken from steady stretches of the pitch curve only,
    as the circular mean of each stretch's distance from the nearest semitone."""
    d = []
    for i in range(0, len(m) - 12, 6):
        w = m[i:i + 12]
        if np.isnan(w).any() or w.std() > 0.05: continue
        c = float(np.median(w)); d.append(c - round(c))
    if len(d) < 10: return 0.0
    return float(np.angle(np.exp(2j * np.pi * np.array(d)).mean()) / (2 * np.pi) * 100.0)


def partial_rise(xp, t, midi, after=(0.02, 0.08), before=(-0.10, -0.03), harmonics=(2, 3, 4)):
    """How much louder (dB) the partials of `midi` are just after t than just before it.  The strongest of the upper partials."""
    sr = T.TARGET_SR; f0 = 440.0 * 2 ** ((midi - 69) / 12.0); N = 16384; df = sr / N
    def level(u0, u1):
        s = xp[int(max(0.0, u0) * sr):int(max(0.0, u1) * sr)]
        if len(s) < 256: return None
        w = np.hanning(len(s)); A = np.abs(np.fft.rfft(s * w, N)) / (w.sum() / 2)
        return np.array([A[int(f0 * h * 0.985 / df):int(f0 * h * 1.015 / df) + 1].max() for h in harmonics])
    a, b = level(t + after[0], t + after[1]), level(t + before[0], t + before[1])
    if a is None or b is None: return -99.0
    return float((20 * np.log10((a + 1e-6) / (b + 1e-6))).max())


def recover_repeats(x, sr, notes, cents=0.0):
    """Notes the heard list folded away because the same string was picked again while ringing.  An attack no heard note starts at,
    soon after a heard note, counts when ONE of these holds:
      (a) the sound dies away in between and the attack is strong (the v5 rule),
      (b) the attack is very strong and the partials of the previous pitch jump back up (>= 7 dB),
      (c) the attack is clear and those partials jump a lot (>= 20 dB),
      (d) the attack is clear and the loudness jumps >= 9 dB over the quietest moment just before it (a pick on a ringing string).
    The pitch is the one just sounding, corrected to the calm part of the pitch curve after the pick."""
    xp = T._prep(x, sr); E = T.env_curve(xp); at, af = T.attack_curve(xp); m = T.pitch_curve(xp) - cents / 100.0
    pk, _ = ss.find_peaks(af, prominence=max(float(np.percentile(af, 75)), 4.0), distance=int(0.05 / (at[1] - at[0])))
    added = []
    for p in pk:
        t = float(at[p])
        if af[p] < 12: continue
        if any(-0.06 <= nt["start"] - t <= 0.15 for nt in notes + added): continue
        prior = sorted([nt for nt in notes + added if nt["start"] < t], key=lambda e: e["start"])
        if not prior or not (0.06 <= t - prior[-1]["start"] <= 0.6): continue
        dip = T._dips(E, t - 0.12, t, 6.0) or T._dips(E, max(prior[-1]["start"], t - 0.2), t, 6.0)
        mid = prior[-1]["midi"]; rise = partial_rise(xp, t, mid)             # a repeat is the same string again: the pitch that was just sounding
        i5 = int(t / 0.005); jump = float(E[i5 + 2:i5 + 9].max() - E[max(0, i5 - 18):max(1, i5 - 2)].min()) if 18 < i5 < len(E) - 10 else 0.0
        ok = (af[p] >= 18 and dip) or (af[p] >= 25 and rise >= 7.0) or rise >= 20.0 or (af[p] >= 20 and jump >= 9.0)   # (d) a clear pick on top of a ringing string
        if not ok: continue
        nxt = min([float(at[q]) for q in pk if at[q] > t + 0.03] + [nt["start"] for nt in notes if nt["start"] > t + 0.03] + [t + 0.30])
        late = m[int((t + 0.10) * 100):int(min(t + 0.30, nxt - 0.02) * 100)]; late = late[~np.isnan(late)]   # the first 100 ms after a hard pick read sharp
        if len(late) >= 3:
            med = float(np.median(late[len(late) // 2:]))
            if med <= mid - 0.45: mid -= 1
            elif med >= mid + 1.4: mid = int(round(med))
        added.append(dict(start=round(t, 3), end=round(t + 0.12, 3), midi=int(mid), strength=0.3, repeat=True, evidence=round(rise, 1)))
    return sorted(notes + added, key=lambda e: e["start"])


def holds_pitch(seg, target, min_len=0.12, tol=0.30, win=11):
    """True if the pitch curve sits within `tol` semitones of `target` on a 0.1 s running median for at least `min_len` seconds."""
    seg = np.asarray(seg, float)
    if (~np.isnan(seg)).sum() < win: return False
    s = ss.medfilt(np.where(np.isnan(seg), np.nanmedian(seg), seg), win)
    ok = np.abs(s - target) <= tol; run = best = 0
    for v in ok:
        run = run + 1 if v else 0; best = max(best, run)
    return best * 0.01 >= min_len
