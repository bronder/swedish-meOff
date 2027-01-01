# The modern case: a tall (or wide) satin box with softly rounded edges and plain paint, big knobs on dark seats, one jewel lamp in a black bezel,
# a small steel stomp switch, jacks poking out of the sides and a big name below. Used for the pedals that have 'modern' in their spec.

def build_modern(s):
    init_pedal_mats()
    w, h, r = s['w'], s['h'], s['radius']
    M = 9.0
    body_m = mat_for(s['finish'], s['color'], s)
    ink = new_mat('printed', s['label_ink'], rough=0.5)
    sub_ink = new_mat('subink', s.get('sub_ink', s['label_ink']), rough=0.5)
    rbox('box', M, 0, w - M, h, 0.0, 70, body_m, bevel=r, seg=10)
    if s.get('graphic_path'):
        decal(s['graphic_path'], w, h, -0.12)
    zface = -0.4
    # jacks: chrome barrels poking out of both sides
    jy = s.get('jacks', h * 0.45)
    for side in (0, 1):
        x0, x1 = (0.0, M + 2) if side == 0 else (w - M - 2, float(w))
        rbox('jack', x0, jy - 15, x1, jy + 15, 14, 44, MAT['chrome'], bevel=2.5, seg=3)
        rbox('jackhole', x0 + (0.8 if side == 0 else (x1 - x0) - 3.5), jy - 8, x0 + (3.5 if side == 0 else (x1 - x0) - 0.8), jy + 8, 22, 36, MAT['dark'], bevel=0.4)
    if s.get('step'):
        # a lower step carrying the footswitches: a darker plate set into the case
        y0 = s['step']
        plate_m = paint('stepplate', s['stepcolor'], rough=0.4, coat=0.2, coat_rough=0.2, peel=0.05, smudge=0.05, wear=0.1)
        rbox('step', M + 7, y0, w - M - 7, h - 12, -2.6, 20, plate_m, bevel=7, seg=5)
        line(M + 7, y0 - 0.5, w - M - 7, y0 - 0.5, 1.0, MAT['dark'], depth=-0.3, h=0.3)
        zface = -3.0
    kh = KNOB_H.get(s['knob'], 14.0)
    for (kx, ky, kd) in s['knobs']:
        cylinder('washer', P(kx, ky, zface - 0.4), kd / 2 + 4.2, 1.4, 'y', MAT['dark'], seg=64)
        ring('bushing', kx, ky, kd / 2 + 3.4, 0.5, MAT['alu'], zface - 1.2)
        caster(kx, ky, kd / 2 * 0.97, kh)
        if s.get('ticks'):
            tm = new_mat('ticks', s['ticks'], rough=0.5)
            for i in range(11):
                tick(kx, ky, kd / 2 + 8.5, -math.radians(135) + math.radians(270) * i / 10, tm, zface, length=5.2 if i % 5 == 0 else 3.4, thick=1.5)
    # the sliders of the seven-band EQ: a narrow groove in a chrome rim, with the printed scale beside it (the cap is drawn live)
    for (fx, fy, fl) in s.get('faders', []):
        rbox('sliderrim', fx - 5.2, fy - fl / 2 - 3.5, fx + 5.2, fy + fl / 2 + 3.5, zface - 1.6, 3.0, MAT['chrome'], bevel=2.2, seg=4)
        rbox('slidergroove', fx - 2.2, fy - fl / 2, fx + 2.2, fy + fl / 2, zface - 2.2, 4.0, MAT['dark'], bevel=1.0)
    lx, ly, lr = s['lamp']
    for (qx, qy, qr) in [(lx, ly, lr)] + ([s['lamp2']] if s.get('lamp2') else []):
        cylinder('lampwell', P(qx, qy, zface - 0.8), qr + 4.6, 2.0, 'y', MAT['dark'], seg=48)
        ring('lampring', qx, qy, qr + 4.6, 0.5, MAT['chrome'], zface - 1.6)
    for key in ('foot', 'foot2'):
        if s.get(key):
            fx, fy, fs = s[key]
            cylinder('fwell', P(fx, fy, zface - 0.4), fs / 2 + 2.0, 1.0, 'y', MAT['dark'], seg=64)
            caster(fx, fy, fs / 2 * 0.9, 14.0, seg=48)
    if s.get('display'):
        x0, y0, x1, y1 = s['display']
        rbox('dframe', x0 - 5, y0 - 5, x1 + 5, y1 + 5, zface - 0.2, 6, MAT['chrome'], bevel=3.0, seg=4)
        rbox('dglass', x0, y0, x1, y1, zface - 0.9, 8, MAT['dark'], bevel=1.2)
    icon = s.get('icon')
    if icon == 'bolt':
        cx, cy = s['icon_at']
        for (ax, ay, bx, by) in ((cx + 8, cy - 26, cx - 10, cy + 2), (cx - 10, cy + 2, cx + 10, cy + 2), (cx + 10, cy + 2, cx - 8, cy + 30)):
            L = math.hypot(bx - ax, by - ay) + 4.2
            o = rbox('seg', (ax + bx) / 2 - L / 2, (ay + by) / 2 - 2.1, (ax + bx) / 2 + L / 2, (ay + by) / 2 + 2.1, zface - 0.7, zface + 0.5, sub_ink, bevel=1.0, seg=2)
            o.rotation_euler = (0, -math.atan2(by - ay, bx - ax), 0)
    if False and s.get('subtitle'):   # the second line is drawn live by the app (sharp)
        t, (tx, ty), tsz = s['subtitle']
        inset_text(t, tx, ty, tsz, sub_ink, depth=zface - 0.3, tracking=1.25)
