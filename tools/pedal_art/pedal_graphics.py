"""
The printed pictures on the pedals: one transparent PNG per pedal (4 pixels per design unit), laid on the face under the knobs by render_pedals.py.
All original drawings. Usage: python pedal_graphics.py <outFolder>   (render_pedals.py calls make_all() itself.)
"""
import math, os, random
from PIL import ImageFont, Image, ImageDraw, ImageFilter

K = 4   # pixels per design unit


def canvas(w, h):
    return Image.new('RGBA', (int(w * K), int(h * K)), (0, 0, 0, 0))


def C(r, g, b, a=1.0):
    return (int(r * 255), int(g * 255), int(b * 255), int(a * 255))


def pts(seq):
    return [(x * K, y * K) for x, y in seq]


def poly(d, seq, fill):
    d.polygon(pts(seq), fill=fill)


def thick(d, seq, width, fill):
    d.line(pts(seq), fill=fill, width=int(width * K), joint='curve')
    r = width * K / 2
    for x, y in pts(seq)[::max(1, len(seq) - 1)]:
        d.ellipse((x - r, y - r, x + r, y + r), fill=fill)


def disc(d, cx, cy, r, fill):
    d.ellipse(((cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K), fill=fill)


def ringline(d, cx, cy, r, width, fill):
    d.ellipse(((cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K), outline=fill, width=int(width * K))


def flame(d, x0, y0, x1, y1, tip, bend, fill):
    """A flame tongue from base (x0,y0)-(x1,y0) up to the tip, leaning by bend."""
    n = 18
    left, right = [], []
    for i in range(n + 1):
        t = i / n
        y = y0 + (tip[1] - y0) * t
        cx = (x0 + x1) / 2 + (tip[0] - (x0 + x1) / 2) * t + math.sin(t * math.pi) * bend
        half = (x1 - x0) / 2 * (1 - t) ** 0.8
        left.append((cx - half, y))
        right.append((cx + half, y))
    poly(d, left + right[::-1], fill)


# ---------------------------------------------------------------------------------------------------------------------
def drive(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    # hot-rod flames licking up both sides from the bottom, red under orange under yellow; the middle stays clear for the name
    for side in (0, 1):
        sx = 1 if side == 0 else -1
        ox = 0 if side == 0 else w
        for col, grow in ((C(0.55, 0.06, 0.02, 0.96), 1.0), (C(0.90, 0.30, 0.03, 0.97), 0.76), (C(1.0, 0.70, 0.10, 0.98), 0.50)):
            for bx, tipx, tipy, lean in ((0, 10, 225, 8), (20, 26, 268, -7)):
                tipy2 = h - (h - tipy) * grow
                flame(d, ox + sx * bx, h - 8, ox + sx * (bx + 26 * grow), h - 8, (ox + sx * (tipx + 8 * (1 - grow)), tipy2), sx * lean * grow, col)
    return im


def gate(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    bar = C(0.34, 0.36, 0.40, 0.95); hi = C(0.55, 0.58, 0.63, 0.95)
    x0, x1, top, bot = 14, w - 14, 160, 276
    # a portcullis: the frame, vertical bars ending in spikes, cross bars
    d.rounded_rectangle((x0 * K, top * K, x1 * K, (bot - 14) * K), radius=int(6 * K), outline=bar, width=int(4 * K))
    n = 7
    for i in range(n):
        x = x0 + 10 + i * (x1 - x0 - 20) / (n - 1)
        d.rectangle(((x - 2.4) * K, top * K, (x + 2.4) * K, (bot - 14) * K), fill=bar)
        poly(d, [(x - 4.2, bot - 14), (x + 4.2, bot - 14), (x, bot + 8)], bar)
        d.rectangle(((x - 0.9) * K, (top + 4) * K, (x + 0.2) * K, (bot - 14) * K), fill=hi)
    for y in (top + 28, top + 56, top + 84):
        d.rectangle(((x0 + 3) * K, (y - 2.2) * K, (x1 - 3) * K, (y + 2.2) * K), fill=bar)
    return im


def comp(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    a = C(0.70, 0.82, 1.0, 0.95); b = C(0.20, 0.36, 0.70, 0.95)
    cy = 222
    # two jaws closing on a squashed waveform: a vice
    for side in (0, 1):
        s = 1 if side == 0 else -1
        ox = 0 if side == 0 else w
        poly(d, [(ox + s * 8, cy - 48), (ox + s * 64, cy - 34), (ox + s * 64, cy + 34), (ox + s * 8, cy + 48)], b)
        poly(d, [(ox + s * 8, cy - 48), (ox + s * 64, cy - 34), (ox + s * 60, cy - 28), (ox + s * 8, cy - 40)], a)
        for k in range(5):
            y = cy - 24 + k * 12
            d.rectangle(((ox + s * 62 - (0 if s > 0 else 14)) * K, (y - 2) * K, (ox + s * 62 + (14 if s > 0 else 0)) * K, (y + 2) * K), fill=a)
    # the signal, squeezed flat between them
    xs = [x for x in range(70, w - 69, 2)]
    for amp, col, wd in ((14, C(0.75, 0.88, 1.0, 0.35), 3), (5, C(0.95, 0.98, 1.0, 0.95), 3.2)):
        thick(d, [(x, cy + amp * math.sin((x - 70) / 8.0) * math.exp(-((x - w / 2) / 40.0) ** 2)) for x in xs], wd, col)
    return im


def boost(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    cx = w / 2
    bolt = [(cx + 20, 160), (cx - 44, 232), (cx - 8, 232), (cx - 34, 318), (cx + 50, 206), (cx + 12, 206), (cx + 40, 160)]
    poly(d, [(x + 5, y + 5) for x, y in bolt], C(0.05, 0.05, 0.06, 0.45))
    poly(d, bolt, C(0.07, 0.07, 0.08, 1.0))
    inner = [(cx + 21, 166), (cx - 36, 228), (cx - 2, 228), (cx - 28, 306), (cx + 42, 210), (cx + 6, 210), (cx + 34, 166)]
    poly(d, inner, C(1.0, 0.78, 0.10, 1.0))
    return im


def trem(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    cols = [C(0.78, 0.25, 0.08, 0.95), C(0.90, 0.50, 0.10, 0.95), C(0.15, 0.45, 0.50, 0.95), C(0.35, 0.18, 0.08, 0.95)]
    # retro ripples: stacked sine bands that settle toward the bottom
    for i, col in enumerate(cols):
        amp = 20 - i * 4.5
        base = 160 + i * 15
        top = [(x, base + amp * math.sin(x / 15.0 + i * 0.7)) for x in range(-2, int(w) + 3, 2)]
        poly(d, top + [(w + 2, base + 16), (-2, base + 16)][::1] if False else top + [(top[-1][0], top[-1][1] + 9)] + [(x, y + 9) for x, y in top[::-1]], col)
    return im


def chorus(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    hor = 312   # low on the case, under the type selector, so the two never compete
    sun = Image.new('RGBA', im.size, (0, 0, 0, 0)); sd = ImageDraw.Draw(sun)
    disc(sd, w / 2, hor, 46, C(1.0, 0.82, 0.42, 1.0))
    # the sun is cut by thin gaps toward the horizon
    for k in range(5):
        y = hor - 22 + k * 7 + k
        sd.rectangle((0, y * K, w * K, (y + 1.2 + k * 0.6) * K), fill=(0, 0, 0, 0))
    sd.rectangle((0, hor * K, w * K, h * K), fill=(0, 0, 0, 0))
    im.alpha_composite(sun)
    for k in range(5):   # wave lines below the horizon
        y = hor + 8 + k * 9
        thick(d, [(x, y + 2.5 * math.sin(x / (9.0 + k * 2) + k)) for x in range(0, int(w) + 2, 3)], 1.6 + k * 0.2, C(1.0, 0.86, 0.58, 0.9 - k * 0.12))
    return im


def flanger(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    # a jet at the top right and its trail corkscrewing back across the case, spreading and fading as it goes
    jx, jy = w - 42, 50
    tx, ty = 22, 250
    dx, dy = jx - tx, jy - ty
    L = math.hypot(dx, dy); ux, uy = dx / L, dy / L; px, py = -uy, ux
    N = 360
    for layer, (wd, a0) in enumerate(((11, 0.22), (6, 0.35), (2.6, 0.7))):
        prev = None
        for i in range(N):
            t = i / (N - 1.0)
            amp = 4 + 34 * (1 - t) ** 1.2
            x = tx + dx * t + px * amp * math.sin(t * 26.0)
            y = ty + dy * t + py * amp * math.sin(t * 26.0)
            col = C(1.0, 0.72, 0.5, a0 * (0.25 + 0.75 * t))
            if prev:
                d.line([(prev[0] * K, prev[1] * K), (x * K, y * K)], fill=col, width=int(wd * K))
            prev = (x, y)
    cx, cy, ang = jx, jy, math.atan2(dy, dx)
    def rot(px_, py_):
        return (cx + px_ * math.cos(ang) - py_ * math.sin(ang), cy + px_ * math.sin(ang) + py_ * math.cos(ang))
    body = [rot(*p) for p in [(34, 0), (-6, -5), (-16, -24), (-26, -24), (-18, -4), (-28, -3), (-32, -11), (-37, -11), (-30, 0), (-37, 11), (-32, 11), (-28, 3), (-18, 4), (-26, 24), (-16, 24), (-6, 5)]]
    poly(d, [(x + 3, y + 3) for x, y in body], C(0.05, 0.0, 0.01, 0.5))
    poly(d, body, C(0.98, 0.86, 0.55, 1.0))
    return im


def phaser(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    cx, cy = w / 2, 138
    # a hypnotic spiral behind the four knobs, light teal on teal
    path = []
    for i in range(0, 900):
        t = i / 899.0
        r = 4 + t * 118
        a = t * 11.0 * math.pi
        path.append((cx + r * math.cos(a), cy + r * 0.92 * math.sin(a)))
    thick(d, path, 6.0, C(0.38, 0.86, 0.84, 0.28))
    thick(d, path, 1.8, C(0.80, 1.0, 0.98, 0.34))
    return im


def delay(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    cx, cy = 330, 104
    # echoes: rings spreading from the knob grid, each fainter than the last
    for k in range(7):
        r = 44 + k * 17
        ringline(d, cx, cy, r, 2.6 - k * 0.2, C(0.98, 0.58, 0.12, 0.55 - k * 0.07))
    mask = Image.new('L', im.size, 0); md = ImageDraw.Draw(mask)
    md.rounded_rectangle((246 * K, 18 * K, 408 * K, 198 * K), radius=14 * K, fill=255)
    im.putalpha(Image.composite(im.getchannel('A'), Image.new('L', im.size, 0), mask))
    return im


def reverb(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    line = C(0.60, 0.68, 1.0, 0.55); glow = C(0.50, 0.58, 1.0, 0.22)
    cx = w / 2
    apex, spring, bot, half = 70, 274, 318, 118
    for wd, col in ((9, glow), (2.4, line)):
        thick(d, [(cx - half, bot), (cx - half, spring)], wd, col)
        thick(d, [(cx + half, bot), (cx + half, spring)], wd, col)
        arc_l = [(cx + half - 2 * half * math.cos(a), spring - 2 * half * math.sin(a)) for a in [i * (math.pi / 3) / 40 for i in range(41)]]
        arc_r = [(cx - half + 2 * half * math.cos(a), spring - 2 * half * math.sin(a)) for a in [i * (math.pi / 3) / 40 for i in range(41)]]
        thick(d, arc_l, wd, col)
        thick(d, arc_r, wd, col)
    top = 40
    # tracery: a rose and two small lancets
    ringline(d, cx, 150, 24, 2.0, line)
    for k in range(8):
        a = k * math.pi / 4
        thick(d, [(cx + 6 * math.cos(a), 150 + 6 * math.sin(a)), (cx + 24 * math.cos(a), 150 + 24 * math.sin(a))], 1.4, line)
    for dx in (-52, 52):
        thick(d, [(cx + dx - 13, bot - 6), (cx + dx - 13, 214), (cx + dx, 192), (cx + dx + 13, 214), (cx + dx + 13, bot - 6)], 1.8, line)
    # stars
    rng = random.Random(5)
    for i in range(46):
        x, y = rng.uniform(14, w - 14), rng.uniform(14, 330)
        if abs(x - cx) < half + 8 and y > 60 and y < bot:
            continue
        r = rng.choice((1.0, 1.3, 1.8))
        a = rng.uniform(0.35, 0.9)
        disc(d, x, y, r, C(0.92, 0.95, 1.0, a))
        if r > 1.7:
            thick(d, [(x - 4, y), (x + 4, y)], 0.7, C(0.92, 0.95, 1.0, a * 0.8)); thick(d, [(x, y - 4), (x, y + 4)], 0.7, C(0.92, 0.95, 1.0, a * 0.8))
    return im


def jade(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    cx = w / 2
    # a carved disc (a ring with a round hole) behind the lower half, with fine cut lines, and two leaves growing up the sides
    ringcol = C(0.62, 0.90, 0.62, 0.55)
    ringline(d, cx, 205, 58, 5, ringcol)
    ringline(d, cx, 205, 40, 2, ringcol)
    for a in range(0, 360, 15):
        r0, r1 = 44, 54
        x0, y0 = cx + r0 * math.cos(math.radians(a)), 205 + r0 * math.sin(math.radians(a))
        x1, y1 = cx + r1 * math.cos(math.radians(a)), 205 + r1 * math.sin(math.radians(a))
        thick(d, [(x0, y0), (x1, y1)], 1.4, ringcol)
    for side in (0, 1):
        sx = 1 if side == 0 else -1
        ox = 12 if side == 0 else w - 12
        for k, (by, ln) in enumerate(((300, 70), (250, 56))):
            tipx, tipy = ox + sx * ln * 0.5, by - ln
            left = [(ox, by), (ox + sx * ln * 0.55, by - ln * 0.35), (tipx, tipy)]
            right = [(ox, by), (ox + sx * ln * 0.12, by - ln * 0.6), (tipx, tipy)]
            poly(d, left + right[::-1][1:], C(0.58, 0.88, 0.60, 0.50))
    return im


def lemon(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    ink = C(0.10, 0.08, 0.02, 0.88); pale = C(1.0, 0.96, 0.66, 0.92)
    # a citrus slice cut off by the case, lower left, and a smaller one upper right behind the knobs' corner
    for cx, cy, r in ((6, 238, 50), (w - 14, 186, 34)):
        disc(d, cx, cy, r, ink)
        disc(d, cx, cy, r - 5, pale)
        for a in range(0, 360, 40):
            x1, y1 = cx + (r - 8) * math.cos(math.radians(a)), cy + (r - 8) * math.sin(math.radians(a))
            thick(d, [(cx, cy), (x1, y1)], 2.4, ink)
        disc(d, cx, cy, 7, ink)
    return im


def gilt(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    gold = C(0.98, 0.84, 0.48, 0.85); dark = C(0.20, 0.11, 0.03, 0.8)
    # an art-deco fan of rays rising from the footswitch, with stepped arcs across them
    cx, cy = w / 2, 300
    for a in range(200, 341, 10):
        x1, y1 = cx + 150 * math.cos(math.radians(a)), cy + 150 * math.sin(math.radians(a))
        x0, y0 = cx + 34 * math.cos(math.radians(a)), cy + 34 * math.sin(math.radians(a))
        thick(d, [(x0, y0), (x1, y1)], 1.6 if a % 20 else 2.6, gold)
    for r in (60, 86, 112):
        d.arc(((cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K), 200, 340, fill=dark, width=int(2.2 * K))
    return im


def gnaw(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    white = C(0.92, 0.92, 0.94, 0.92); red = C(0.85, 0.10, 0.08, 0.95)
    # a band of teeth across the face, and three claw scratches slanting down through it
    top, bot = 166, 216
    n = 6
    for i in range(n):
        x0 = 14 + i * (w - 28) / n
        poly(d, [(x0, top), (x0 + (w - 28) / n, top), (x0 + (w - 28) / (2 * n), top + 38)], white)
    for i in range(n):
        x0 = 14 + i * (w - 28) / n
        poly(d, [(x0, bot + 14), (x0 + (w - 28) / n, bot + 14), (x0 + (w - 28) / (2 * n), bot - 24)], white)
    for k in range(3):
        x = 18 + k * 13
        thick(d, [(x, 150), (x + 36, 240)], 4.2 - k * 0.6, red)
    return im


def fuzz(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    rng = random.Random(11)
    pale = C(0.92, 0.78, 1.0, 0.55); hot = C(1.0, 0.86, 0.45, 0.85); dim = C(0.75, 0.55, 0.95, 0.35)
    # a sunburst behind the lower face, rays of two lengths from the footswitch
    cx, cy = w / 2, 292
    for a in range(0, 360, 12):
        r1 = 150 if a % 24 == 0 else 112
        x0, y0 = cx + 26 * math.cos(math.radians(a)), cy + 26 * math.sin(math.radians(a))
        x1, y1 = cx + r1 * math.cos(math.radians(a)), cy + r1 * math.sin(math.radians(a))
        thick(d, [(x0, y0), (x1, y1)], 1.3, dim)
    # a sine driven into a square: the flat tops and bottoms grow fur (short hairs standing up off the clip)
    y0, amp, left, right = 190, 22, 14, w - 14
    path = []
    n = 240
    for i in range(n + 1):
        t = i / n
        x = left + t * (right - left)
        v = math.sin(t * math.pi * 5) * 2.6
        v = max(-1.0, min(1.0, v))
        v = v - 0.08 * math.sin(t * math.pi * 40) * (abs(v) > 0.97)
        path.append((x, y0 - v * amp))
        if abs(v) > 0.97 and i % 2 == 0:
            up = -1 if v > 0 else 1
            hl = rng.uniform(3.0, 8.0)
            thick(d, [(x, y0 - v * amp), (x + rng.uniform(-1.6, 1.6), y0 - v * amp + up * hl)], 1.0, hot)
    thick(d, path, 2.6, hot)
    thick(d, [(left, y0), (right, y0)], 0.8, pale)
    # sparks at the corners
    for x, y, r in ((22, 150, 3.0), (w - 22, 150, 3.0), (30, 262, 2.2), (w - 30, 262, 2.2), (w / 2 - 60, 160, 2.0), (w / 2 + 60, 160, 2.0)):
        disc(d, x, y, r, hot)
        thick(d, [(x - r * 2.2, y), (x + r * 2.2, y)], 0.8, hot); thick(d, [(x, y - r * 2.2), (x, y + r * 2.2)], 0.8, hot)
    return im


def octave(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    ink = C(0.11, 0.09, 0.06, 0.55); red = C(0.72, 0.16, 0.10, 0.80); teal = C(0.05, 0.36, 0.40, 0.75)
    # three waves of the same note: half the speed, the note, twice the speed (one octave each way), stacked across the lower face
    for k, (y0, cycles, col, amp) in enumerate(((228, 1, teal, 12), (248, 2, ink, 10), (268, 4, red, 8))):
        pts_ = []
        n = 200
        for i in range(n + 1):
            t = i / n
            pts_.append((16 + t * (w - 32), y0 + math.sin(t * math.pi * 2 * cycles * 1.5 + 0.4) * amp))
        thick(d, pts_, 2.4 if k == 1 else 2.0, col)
    # an arrow up and an arrow down either side of the lamp
    for sx, up in ((38, True), (w - 38, False)):
        col = red if up else teal
        if up:
            poly(d, [(sx, 156), (sx - 9, 172), (sx + 9, 172)], col)
            thick(d, [(sx, 172), (sx, 198)], 3.2, col)
        else:
            poly(d, [(sx, 200), (sx - 9, 184), (sx + 9, 184)], col)
            thick(d, [(sx, 158), (sx, 184)], 3.2, col)
    # a ladder of short rungs down the middle between the knobs (the pitch scale)
    for i in range(9):
        y = 66 + i * 14
        thick(d, [(w / 2 - (10 if i % 2 == 0 else 6), y), (w / 2 + (10 if i % 2 == 0 else 6), y)], 1.6, ink)
    return im


def harmonizer(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    cream = C(0.99, 0.92, 0.80, 0.85); faint = C(0.99, 0.92, 0.80, 0.30); gold = C(1.0, 0.80, 0.40, 0.9)
    # a staff across the face with four pairs of notes, each pair a third apart (the lead and its harmony), joined by a beam
    top, gap = 232, 8
    for i in range(5):
        thick(d, [(12, top + i * gap), (w - 12, top + i * gap)], 1.1, cream)
    xs = [50, 98, 148, 198]
    steps = [(4, 2), (3, 1), (2, 0), (3, 1)]   # (lead, harmony) in half-lines up from the bottom line
    beam = top - 18
    for x, (a, b) in zip(xs, steps):
        ya, yb = top + 4 * gap - a * gap / 2, top + 4 * gap - b * gap / 2
        for yy, col in ((ya, cream), (yb, gold)):
            d.ellipse(((x - 6.4) * K, (yy - 4.4) * K, (x + 6.4) * K, (yy + 4.4) * K), fill=col)
        thick(d, [(x + 6.0, yb), (x + 6.0, beam)], 1.7, cream)
    thick(d, [(xs[0] + 6.0, beam), (xs[-1] + 6.0, beam)], 3.6, cream)
    # two interleaved waves rising from the staff to the top of the face behind the knobs: the player and the second voice
    for phase, col in ((0.0, faint), (math.pi * 0.7, C(1.0, 0.80, 0.40, 0.28))):
        pts_ = []
        for i in range(121):
            t = i / 120
            pts_.append((w / 2 + math.sin(t * math.pi * 3 + phase) * 86 * (0.35 + 0.65 * t), 215 - t * 212))
        thick(d, pts_, 2.2, col)
    return im


def label(d, xy, text, size, fill):
    """Small printed text (design units), in a bold sans from the system."""
    font = None
    for name in ('C:/Windows/Fonts/arialbd.ttf', 'C:/Windows/Fonts/segoeuib.ttf', 'DejaVuSans-Bold.ttf'):
        try:
            font = ImageFont.truetype(name, int(size * K))
            break
        except OSError:
            continue
    d.text((xy[0] * K, xy[1] * K), text, font=font or ImageFont.load_default(), fill=fill)


def contour(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    silver = C(0.80, 0.86, 0.92, 0.80); faint = C(0.80, 0.86, 0.92, 0.26); teal = C(0.25, 0.85, 0.78, 0.9)
    # the scale the seven sliders share: a line at +15, 0 and -15 dB right across the face, with the numbers in the margins
    for y, txt in ((70, '+15'), (150, '0'), (230, '-15')):
        thick(d, [(28, y), (w - 28, y)], 1.0 if y != 150 else 1.6, faint if y != 150 else silver)
        for x in (11.5, w - 26.5):
            label(d, (x + (5 if txt == '0' else 0), y - 5), txt, 8, silver)
    # a gentle equaliser curve across the top of the face, with a dot over each slider
    pts_ = []
    for i in range(121):
        t = i / 120
        pts_.append((20 + t * (w - 40), 40 - math.sin(t * math.pi * 2.3 + 0.6) * 11 * (0.5 + 0.5 * math.sin(t * math.pi))))
    thick(d, pts_, 2.2, teal)
    for i in range(8):
        x = 36 + 34 * i
        t = (x - 20) / (w - 40)
        y = 40 - math.sin(t * math.pi * 2.3 + 0.6) * 11 * (0.5 + 0.5 * math.sin(t * math.pi))
        d.ellipse(((x - 2.6) * K, (y - 2.6) * K, (x + 2.6) * K, (y + 2.6) * K), fill=silver)
    return im


def wah(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    ink = C(0.99, 0.92, 0.80, 0.85); faint = C(0.99, 0.92, 0.80, 0.30); red = C(1.0, 0.84, 0.34, 0.95)
    # the treadle's travel: a line for the pitch of the filter (low on the left, high on the right) and the peak of the filter sitting at five places along it
    base = 252
    thick(d, [(22, base), (w - 22, base)], 1.4, ink)
    for i in range(11):
        x = 22 + i * (w - 44) / 10
        thick(d, [(x, base), (x, base + (6 if i % 5 == 0 else 3.5))], 1.2, ink)
    for k in range(5):
        cx = 40 + k * (w - 80) / 4
        pts_ = []
        for i in range(81):
            t = (i - 40) / 40.0
            pts_.append((cx + t * 34, base - 2 - 30 * math.exp(-(t * 3.2) ** 2)))
        thick(d, pts_, 2.6 if k == 3 else 1.5, red if k == 3 else faint)
    label(d, (20, base + 12), 'HEEL', 8, ink)
    label(d, (w - 20 - 24, base + 12), 'TOE', 8, ink)
    # a rocker's ribs either side of the big knob
    for i in range(7):
        y = 50 + i * 9
        thick(d, [(16, y), (40, y)], 1.6, faint)
        thick(d, [(w - 40, y), (w - 16, y)], 1.6, faint)
    return im


def sustain(w, h):
    im = canvas(w, h); d = ImageDraw.Draw(im)
    ink = C(0.92, 0.95, 1.0, 0.85); faint = C(0.92, 0.95, 1.0, 0.30); amber = C(1.0, 0.78, 0.30, 0.95)
    # two dying notes between the knobs and the footswitch: the bottom one falls away, the top one is held level (that is what the pedal does)
    base = 222
    for k, (y0, col, width, held) in enumerate(((base, faint, 1.6, False), (base, amber, 2.6, True))):
        pts_ = []
        n = 220
        for i in range(n + 1):
            t = i / n
            env = 1.0 - 0.80 * t if not held else 1.0 - 0.10 * t
            pts_.append((18 + t * (w - 36), y0 + math.sin(t * math.pi * 2 * 9) * 15 * env * (1.0 if held else 1.0)))
        thick(d, pts_, width, col)
    label(d, (20, base + 24), 'HELD', 8, amber)
    label(d, (w - 20 - 24, base + 24), 'FADE', 8, ink)
    # a short level line either side of the knobs, like a VU scale
    for i in range(6):
        y = 46 + i * 15
        thick(d, [(14, y), (30 if i % 2 == 0 else 24, y)], 1.4, faint)
        thick(d, [(w - 14, y), (w - (30 if i % 2 == 0 else 24), y)], 1.4, faint)
    return im


MAKERS = {'sustain': sustain, 'wah': wah, 'contour': contour, 'fuzz': fuzz, 'octave': octave, 'harmonizer': harmonizer, 'jade': jade, 'lemon': lemon, 'gilt': gilt, 'gnaw': gnaw, 'drive': drive, 'gate': gate, 'comp': comp, 'boost': boost, 'trem': trem, 'chorus': chorus, 'flanger': flanger, 'mod': phaser, 'delay': delay, 'reverb': reverb}


def make(kind, w, h, outdir, margin=9.0, radius=16.0):
    im = MAKERS[kind](w, h)
    # keep the picture inside the case: the same rounded box the case is cut from, a hair smaller
    mask = Image.new('L', im.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle(((margin + 1.2) * K, 1.2 * K, (w - margin - 1.2) * K, (h - 1.2) * K), radius=int((radius - 1.0) * K), fill=255)
    im.putalpha(Image.composite(im.getchannel('A'), Image.new('L', im.size, 0), mask))
    path = os.path.join(outdir, 'graphic_%s.png' % kind)
    im.save(path)
    return path


if __name__ == '__main__':
    import sys
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    here = os.path.dirname(os.path.abspath(__file__))
    ns = {}
    exec(open(os.path.join(here, 'pedals_spec.py')).read(), ns)
    for s in ns['PEDALS']:
        if s.get('graphic'):
            make(s['art'][6:], s['w'], s['h'], out, radius=s['radius'])
    print('graphics made')
