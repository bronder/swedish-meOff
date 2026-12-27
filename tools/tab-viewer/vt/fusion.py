"""Choose, for every heard note, the string and fret the camera supports, using only the sound for pitch and time."""
import numpy as np
from .geometry import fret_of_u
from .audio import cands

OPEN_RULE = True; OPEN_FRET_WIN = 1.0; OPEN_STR_WIN = 2.0
class Fuser:
    def __init__(self, calib, hands, reg, fps, size, lag=0.05):
        self.c, self.hands, self.reg, self.fps, self.size, self.lag = calib, hands, reg, fps, size, lag
    def _plane(self, fi, pt):
        A = self.reg[fi]["A"] if 0 <= fi < len(self.reg) else None
        if A is None: return None
        q = np.array(A) @ np.array([pt[0] * self.size[0], pt[1] * self.size[1], 1.0]); return self.c.to_plane(q)
    def fingertips(self, fi):
        """Fret and string coordinates of the four fretting fingertips (index..pinky). The fretting hand is the one nearer the nut."""
        if not (0 <= fi < len(self.hands)): return None
        best = None
        for hl in self.hands[fi]:
            pl = [self._plane(fi, p) for p in hl]
            if any(p is None for p in pl): return None
            palm_u = np.mean([pl[i][0] for i in (0, 5, 9, 13, 17)])
            if best is None or palm_u < best[0]: best = (palm_u, pl)
        if best is None: return None
        out = []
        for j in (8, 12, 16, 20):
            u, v = best[1][j]
            if not (-0.05 <= u < 0.74): return None            # off the neck (beyond the 24th fret or past the nut)
            out.append((float(self.c.fret_of(u, v)), float(self.c.string_coord(v))))
        return out
    def state(self, t):
        f0 = int(round((t + self.lag) * self.fps)); sets = [s for s in (self.fingertips(f) for f in (f0 - 1, f0, f0 + 1)) if s]
        if not sets: return None
        return [(float(np.median([s[j][0] for s in sets])), float(np.median([s[j][1] for s in sets]))) for j in range(4)]
    @staticmethod
    def cost(c, fs, open_cost=1.0):
        i, k = c
        if k == 0: return open_cost
        return min(np.hypot(f - (k - 0.45), 0.8 * (s - i)) for f, s in fs)
    @staticmethod
    def _dists(c, fs, wstr):
        i, k = c
        d = []
        for f, st in fs:
            on_board = -0.8 <= st <= 5.8                              # a fingertip tucked below the neck's edge is not fretting anything
            d.append(float(np.hypot(f - (k - 0.45), wstr * (st - i))) if on_board else 9.0)
        return d
    def finger(self, c, t0, t1, bend=False):
        """Which fingertip (1 index .. 4 pinky) fingers this string and fret, voted over the frames the note sounds, and how sure that is.
        While a string is bent the fingertip drifts across strings, so the across-neck distance counts less."""
        i, k = c
        if k == 0: return dict(finger=0, fdist=None, fok=False)
        wstr = 0.4 if bend else 0.8; votes = [0] * 4; ds = []; n = 0
        for t in np.arange(t0, max(t1, t0 + 0.05), 0.04):
            fs = self.state(t)
            if not fs: continue
            d = self._dists(c, fs, wstr); n += 1; o = int(np.argmin(d))
            if d[o] <= 1.2: votes[o] += 1; ds.append(d[o])
        if n == 0 or sum(votes) == 0: return dict(finger=-1, fdist=None, fok=False)
        w = int(np.argmax(votes)); share = votes[w] / n
        return dict(finger=w + 1, fdist=round(float(np.mean(ds)), 2), fok=bool(share >= 0.6 and np.mean(ds) <= 0.8), fmargin=round(share, 2), fvotes=votes)
    def hand_moved(self, t0, t1):
        """How many frets the fretting hand travelled along the neck between two times, or None if unseen."""
        a, b = self.state(t0), self.state(t1)
        if not a or not b: return None
        return abs(float(np.mean([f for f, _ in b]) - np.mean([f for f, _ in a])))
    def run(self, notes):
        out = []
        vis = [m for m in notes if not m.get("hidden")]
        for n in notes:
            fs = self.state(n["start"]); cs = cands(n["midi"])
            if not cs: out.append(dict(n, string=0, fret=0, decided=False, alts=[], evidence="no playable place")); continue
            if fs is None:
                out.append(dict(n, string=cs[0][0], fret=cs[0][1], decided=len(cs) == 1, alts=[list(c) for c in cs], evidence="hand not on the neck")); continue
            sc = sorted(((self.cost(c, fs), c) for c in cs), key=lambda x: x[0]); b = sc[0]; margin = (sc[1][0] - b[0]) if len(sc) > 1 else 9.0
            opened = False
            if b[1][1] == 0 and OPEN_RULE:     # an open string sounds the same as a fretted note one string lower: if a fingertip sits at that fret, it is probably fretted
                alt = [x for x in sc[1:] if x[1][1] > 0 and any(abs(f - (x[1][1] - 0.45)) <= OPEN_FRET_WIN and abs(s - x[1][0]) <= OPEN_STR_WIN for f, s in fs)]
                if alt: b = alt[0]; opened = True; margin = 0.0
            only = len(cs) == 1       # the pitch fits just one place on the neck, so the sound alone settles it
            nxt = next((m["start"] for m in vis if m["start"] > n["start"] + 0.01), n["start"] + 0.8)
            fin = self.finger(b[1], n["start"] + 0.03, min(n["start"] + 0.8, nxt - 0.05), any(t["type"] == "bend" for t in n.get("tech", [])))
            out.append(dict(n, string=b[1][0], fret=b[1][1], decided=bool(only or (not opened and b[0] <= 0.8 and margin >= 0.4 and b[1][1] > 0)),
                            score=round(float(b[0]), 2), margin=round(float(margin), 2), alts=[[c[1][0], c[1][1], round(float(c[0]), 2)] for c in sc],
                            evidence="camera", **fin))
        return out

def audio_only(notes):
    """Before the neck is marked: the playable place nearest the previous note (a guess, so never 'decided')."""
    out = []; prev = (1, 3)
    for n in notes:
        cs = cands(n["midi"])
        if not cs: out.append(dict(n, string=0, fret=0, decided=False, alts=[], evidence="no playable place")); continue
        b = min(cs, key=lambda c: abs(c[1] - prev[1]) + 0.3 * abs(c[0] - prev[0]) + (0.2 if c[1] == 0 else 0)); prev = b
        out.append(dict(n, string=b[0], fret=b[1], decided=False, alts=[[c[0], c[1], 0] for c in cs], evidence="sound only"))
    return out
