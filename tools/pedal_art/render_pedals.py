"""
Renders the eight pedal bodies, the four knob sprites and the two extra footswitches for shred-meOff (Blender, Cycles, headless):

    blender -b -P tools/pedal_art/render_pedals.py -- <absolute outFolder> [quality 0..2] [only,comma,list]

Same lighting, camera and look as the amp (it uses the amp script's helpers). Bodies are drawn without names, knobs, lamps' light
and footswitch caps: the app puts those on top (live), so they turn, light up and press. Original designs only.
"""
import bpy, bmesh, math, sys, os, json
from mathutils import Vector

here = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUTDIR = argv[0] if argv else os.path.abspath('.')
QUAL = int(argv[1]) if len(argv) > 1 else 1
ONLY = argv[2].split(',') if len(argv) > 2 and argv[2] else None
src = open(os.path.join(here, '..', 'amp_art', 'render_amp.py')).read().split("samples = (24")[0]
sys.argv = ['x', '--', OUTDIR, str(QUAL)]
exec(compile(src, 'render_amp', 'exec'))
exec(open(os.path.join(here, 'pedals_spec.py')).read())

SAMPLES = (24, 96, 200)[QUAL]
PX = (1, 2, 2)[QUAL]        # pixels per design unit for the bodies


def mat_for(kind, col):
    if kind == 'enamel':
        return new_mat('enamel', col, rough=0.2, Coat_Weight=1.0, Coat_Roughness=0.05)
    if kind == 'matte':
        m = new_mat('matte', col, rough=0.62)
        def tex(nt, sock):
            mp = texcoord_mapping(nt, (1, 1, 1))
            n = nt.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = 0.9; n.inputs['Detail'].default_value = 6.0
            nt.links.new(mp.outputs['Vector'], n.inputs['Vector']); nt.links.new(n.outputs['Fac'], sock)
        bump_from(m, tex, 0.5, 0.5)
        return m
    if kind == 'hammer':
        m = new_mat('hammer', col, rough=0.38, metal=0.25, Coat_Weight=0.5, Coat_Roughness=0.2)
        def tex(nt, sock):
            mp = texcoord_mapping(nt, (1, 1, 1))
            v = nt.nodes.new('ShaderNodeTexVoronoi'); v.inputs['Scale'].default_value = 0.75; v.feature = 'DISTANCE_TO_EDGE'
            nt.links.new(mp.outputs['Vector'], v.inputs['Vector'])
            r = nt.nodes.new('ShaderNodeMath'); r.operation = 'SQRT'
            nt.links.new(v.outputs['Distance'], r.inputs[0]); nt.links.new(r.outputs['Value'], sock)
        bump_from(m, tex, 1.1, 0.8)
        return m
    if kind == 'brushed':
        m = new_mat('brushed', col, rough=0.28, metal=1.0, Anisotropic=0.7)
        def tex(nt, sock):
            mp = texcoord_mapping(nt, (0.9, 1.0, 0.004))
            n = nt.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = 1.0; n.inputs['Detail'].default_value = 8.0
            nt.links.new(mp.outputs['Vector'], n.inputs['Vector']); nt.links.new(n.outputs['Fac'], sock)
        bump_from(m, tex, 0.5, 0.4)
        return m
    if kind == 'satin':
        return new_mat('satin', col, rough=0.36, metal=0.55, Anisotropic=0.5, Coat_Weight=0.25, Coat_Roughness=0.3)
    if kind == 'chrome':
        return new_mat('pchrome', col, rough=0.12, metal=1.0)
    return new_mat('plain', col, rough=0.4)


def ring(name, x, y, major, minor, mat, depth=-1.0):
    return torus(name, P(x, y, depth), major, minor, 'y', mat)


def tick(cx, cy, R, ang, mat, depth, length=5.0, thick=1.4):
    px, py = cx + R * math.sin(ang), cy - R * math.cos(ang)
    o = rbox('tick', px - thick / 2, py - length / 2, px + thick / 2, py + length / 2, depth - 0.3, depth, mat)
    o.rotation_euler = (0, ang, 0)      # about the depth axis, so the tick points along the radius (checked in the first render)
    return o


def build_body(s):
    w, h, r = s['w'], s['h'], s['radius']
    body_m = mat_for(s['finish'], s['color'])
    ink = new_mat('printed', s['label_ink'], rough=0.5)
    box = rbox('box', 0, 0, w, h, -0.0, 44, body_m, bevel=r, seg=8)
    if s.get('lip'):
        lm = mat_for('enamel' if s['finish'] == 'enamel' else s['finish'], s['lipcolor'])
        rbox('lip', 1.0, h - s['lip'], w - 1.0, h, -7.0, 40, lm, bevel=min(r, 9), seg=6)
        line(r, h - s['lip'] - 0.4, w - r, h - s['lip'] - 0.4, 1.2, MAT['dark'], depth=-0.4, h=0.3)   # the seam above the lip
    if s.get('plate'):
        x0, y0, x1, y1, pc = s['plate']
        rbox('plate', x0, y0, x1, y1, -3.0, 10, mat_for('enamel', pc), bevel=3, seg=5)
    if s.get('screws'):
        for sx in (12, w - 12):
            for sy in (12, h - 12):
                cylinder('screw', P(sx, sy, -3.4), 4.4, 2.6, 'y', MAT['chrome'], seg=24, bevel=0.5)
                line(sx - 2.8, sy, sx + 2.8, sy, 1.1, MAT['dark'], depth=-4.8, h=0.3)
    if s.get('rule'):
        line(18, 46, w - 18, 46, 1.1, new_mat('rule', (0.9, 0.9, 0.92), rough=0.4), depth=-0.5, h=0.4)
    if s.get('stripes'):
        for yy in (80, 92):
            line(24, yy, w - 24, yy, 1.4, MAT['chrome'], depth=-0.5, h=0.5)
    # the seat of each knob: a dark washer a little bigger than the knob, and the printed scale round it
    zface = -0.4 if not s.get('plate') else -3.2
    for (kx, ky, kd) in s['knobs']:
        cylinder('washer', P(kx, ky, zface - 0.4), kd / 2 + 3.2, 1.2, 'y', MAT['dark'], seg=48)
        n = 11
        for i in range(n):
            tick(kx, ky, kd / 2 + 7.0, -math.radians(135) + math.radians(270) * i / (n - 1), ink, zface, length=4.6 if i % 5 == 0 else 3.2)
    # the lamp: a bezel (the light itself is drawn live)
    lx, ly, lr = s['lamp']
    ls = s['lampstyle']
    for (qx, qy, qr) in [(lx, ly, lr)] + ([s['lamp2']] if s.get('lamp2') else []):
        qx, qy, qr = (qx, qy, qr) if len((qx, qy, qr)) == 3 else (lx, ly, lr)
        if ls == 'square':
            rbox('bezel', qx - qr - 3, qy - qr - 3, qx + qr + 3, qy + qr + 3, zface - 1.8, zface + 1, MAT['chrome'], bevel=1.2)
            rbox('well', qx - qr, qy - qr, qx + qr, qy + qr, zface - 2.2, zface + 1.5, MAT['dark'], bevel=0.4)
        else:
            ring('bezel', qx, qy, qr + 2.2, 1.5 if ls == 'round' else 2.4, MAT['chrome'], zface - 1.2)
            cylinder('well', P(qx, qy, zface - 0.8), qr + 1.0, 1.6, 'y', MAT['dark'], seg=40)
    # the footswitches: a recessed well under each (the cap is drawn live)
    for key in ('foot', 'foot2'):
        if s.get(key):
            fx, fy, fs = s[key]
            cylinder('fwell', P(fx, fy, zface - 0.5), fs / 2 + 5.0, 1.6, 'y', MAT['dark'], seg=64)
            ring('frim', fx, fy, fs / 2 + 5.4, 1.8, MAT['chrome'], zface - 1.0)
    if s.get('display'):
        x0, y0, x1, y1 = s['display']
        rbox('dframe', x0 - 5, y0 - 5, x1 + 5, y1 + 5, -3.0, 6, MAT['chrome'], bevel=2.4, seg=4)
        rbox('dglass', x0, y0, x1, y1, -3.7, 8, MAT['dark'], bevel=1.0)
    if s.get('selector'):
        sx, sy = s['selector']
        rbox('slot', sx - 66, sy - 20, sx + 66, sy + 20, zface - 2.4, 4, MAT['chrome'], bevel=2.4, seg=4)
        rbox('slotwell', sx - 62, sy - 16, sx + 62, sy + 16, zface - 2.8, 6, MAT['dark'], bevel=1.2)


def knob_sprite(kind):
    init_mats()
    if kind == 'rubber':
        cylinder('base', Vector((0, -7, 0)), 29, 14, 'y', MAT['plastic'], seg=96, bevel=2.8)
        cylinder('flute', Vector((0, -13.5, 0)), 24.5, 3, 'y', MAT['rubber'], seg=96, bevel=1.2)
        ring('r', 0, 0, 22.5, 0.7, MAT['alu'], -15.2)
    elif kind == 'dome':
        me = bpy.data.meshes.new('flute'); bm = bmesh.new(); n = 40; ringp = []
        for i in range(n * 2):
            a = 2 * math.pi * i / (n * 2); rr = 29.0 if i % 2 == 0 else 28.0
            ringp.append((rr * math.cos(a), rr * math.sin(a)))
        b0 = [bm.verts.new((x, y, 0)) for x, y in ringp]; b1 = [bm.verts.new((x, y, 12)) for x, y in ringp]
        for i in range(len(ringp)):
            j = (i + 1) % len(ringp); bm.faces.new([b0[i], b0[j], b1[j], b1[i]])
        bm.faces.new(b1); bm.faces.new(list(reversed(b0))); bm.to_mesh(me); bm.free()
        o = link(bpy.data.objects.new('flute', me), MAT['alu']); o.rotation_euler = (math.radians(90), 0, 0)
        for f in me.polygons: f.use_smooth = True
        sphere('dome', Vector((0, -11, 0)), 26.5, new_mat('satinalu', (0.78, 0.78, 0.8), rough=0.42, metal=1.0), scale=(1, 0.28, 1))
    elif kind == 'ivory':
        iv = new_mat('ivory', (0.82, 0.76, 0.58), rough=0.32, Coat_Weight=0.3)
        cylinder('base', Vector((0, -6, 0)), 29, 12, 'y', iv, seg=96, bevel=3.0)
        sphere('top', Vector((0, -10, 0)), 25.5, iv, scale=(1, 0.22, 1))
    elif kind == 'chrome':
        cylinder('foot', Vector((0, -3, 0)), 29, 6, 'y', MAT['dark'], seg=96, bevel=1.0)
        sphere('dome', Vector((0, -5, 0)), 29.0, new_mat('satinchrome', (0.8, 0.8, 0.82), rough=0.38, metal=1.0), scale=(1, 0.62, 1))


def foot_sprite(kind):
    init_mats()
    if kind == 'hex':
        cylinder('hex', Vector((0, -4, 0)), 36, 8, 'y', MAT['chrome'], seg=6, bevel=1.4)
        cylinder('cap', Vector((0, -13, 0)), 25, 18, 'y', MAT['alu'], seg=96, bevel=4)
        ring('groove', 0, 0, 22.5, 0.7, MAT['dark'], -22.2)
    else:   # black cap
        ring('ring', 0, 0, 31, 2.6, MAT['chrome'], -4)
        cylinder('cap', Vector((0, -9, 0)), 27, 16, 'y', MAT['plastic'], seg=96, bevel=5)
        ring('lip', 0, 0, 20, 0.9, MAT['alu'], -17.5)


def render_to(path, rw, rh):
    scene.render.filepath = path
    setup_render(SAMPLES)
    bpy.ops.render.render(write_still=True)


def want(name):
    return ONLY is None or name in ONLY


os.makedirs(OUTDIR, exist_ok=True)
for s in PEDALS:
    if not want(s['block']):
        continue
    clear(); init_mats()
    build_body(s)
    lighting(KEY_DIR)
    camera(s['w'] / 2, s['h'] / 2, max(s['w'], s['h']), s['w'] * PX, s['h'] * PX)
    render_to(os.path.join(OUTDIR, s['art'] + '.png'), s['w'] * PX, s['h'] * PX)

for kind in ('rubber', 'dome', 'ivory', 'chrome'):
    if not want('knobs'):
        break
    clear(); knob_sprite(kind); lighting(KEY_DIR)
    camera(0, 0, 76, 228, 228); scene.camera.location = (0, -4000, 0)
    render_to(os.path.join(OUTDIR, 'pk_%s.png' % kind), 228, 228)

for kind in ('hex', 'black'):
    if not want('foot'):
        break
    clear(); foot_sprite(kind); lighting(KEY_DIR)
    camera(0, 0, 80, 240, 240); scene.camera.location = (0, -4000, 0)
    render_to(os.path.join(OUTDIR, 'foot_%s.png' % kind), 240, 240)
print('pedals done')
