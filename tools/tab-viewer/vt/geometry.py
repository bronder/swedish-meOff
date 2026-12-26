"""Fretboard geometry from a few clicks. Plane coordinates: u along the neck as a fraction of the scale length
(nut 0, 12th fret 0.5, 24th fret 0.75), v across it (0 = bass side, 1 = treble side). A homography maps plane to picture."""
import numpy as np, cv2

def u_of_fret(n): return 1.0 - 2.0 ** (-np.asarray(n, float) / 12.0)
def fret_of_u(u): return -12.0 * np.log2(np.clip(1.0 - np.asarray(u, float), 1e-6, None))

class Calib:
    """pts (picture pixels, in this order): nut bass edge, nut treble edge, 12th-fret bass edge, 12th-fret treble edge,
    then optionally the low E string and the high e string where they cross the 12th fret wire."""
    def __init__(self, pts, ref_time=0.0):
        P = np.array(pts, np.float32)
        plane = np.float32([[0, 0], [0, 1], [0.5, 0], [0.5, 1]])
        self.H = cv2.getPerspectiveTransform(plane, P[:4]); self.Hi = np.linalg.inv(self.H)
        self.pts = [list(map(float, p)) for p in pts]; self.ref_time = ref_time
        self.vE, self.ve = 0.10, 0.90
        if len(P) >= 6: self.vE, self.ve = self.to_plane(P[4])[1], self.to_plane(P[5])[1]
        if not (0 <= self.vE < self.ve <= 1.2): self.vE, self.ve = 0.10, 0.90
    def to_plane(self, p):
        q = self.Hi @ np.array([p[0], p[1], 1.0]); return q[:2] / q[2]
    def to_image(self, u, v):
        q = self.H @ np.array([u, v, 1.0]); return q[:2] / q[2]
    def string_v(self, i):            # i = 0 (low E) .. 5 (high e)
        return self.vE + (self.ve - self.vE) * i / 5.0
    def string_coord(self, v): return (v - self.vE) / (self.ve - self.vE) * 5.0
    def tracking_mask(self, shape, hands_px=()):
        """Where to look for features that move with the guitar: the neck plus a margin, and the body end."""
        m = np.zeros(shape[:2], np.uint8)
        poly = np.array([self.to_image(u, v) for u, v in [(-0.10, -0.5), (1.35, -0.5), (1.35, 1.5), (-0.10, 1.5)]], np.int32)
        cv2.fillPoly(m, [poly], 255)
        for pts in hands_px:
            cv2.fillPoly(m, [cv2.convexHull(np.array(pts, np.int32))], 0)
            cv2.circle(m, tuple(np.mean(pts, 0).astype(int)), 60, 0, -1)
        return m
