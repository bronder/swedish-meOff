"""
The printed pictures on the pedals: one transparent PNG per pedal (4 pixels per design unit), laid on the face under the knobs by render_pedals.py.
All original drawings. Usage: python pedal_graphics.py <outFolder>   (render_pedals.py calls make_all() itself.)
"""
import math, os, random
from PIL import Image, ImageDraw, ImageFilter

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
    hor = 236
    sun = Image.new('RGBA', im.size, (0, 0, 0, 0)); sd = ImageDraw.Draw(sun)
    disc(sd, w / 2, hor, 62, C(1.0, 0.82, 0.42, 1.0))
    # the sun is cut by thin gaps toward the horizon
    for k in range(6):
        y = hor - 30 + k * 9 + k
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


MAKERS = {'jade': jade, 'lemon': lemon, 'gilt': gilt, 'gnaw': gnaw, 'drive': drive, 'gate': gate, 'comp': comp, 'boost': boost, 'trem': trem, 'chorus': chorus, 'flanger': flanger, 'mod': phaser, 'delay': delay, 'reverb': reverb}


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
