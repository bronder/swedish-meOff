"""
Logo options for the amp's grille, rendered on the real amp (needs render_amp.py next to it):

    blender -b -P tools/amp_art/render_logos.py -- <outFolder> [samples]

The lettering is our own: the script is a pen path drawn point by point below (nothing traced, no font); option D uses Archivo Bold
(SIL Open Font License) which ships with the app.
"""
import bpy, math, sys, os
from mathutils import Vector

here = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = argv[0] if argv else os.path.abspath('.')
SAMPLES = int(argv[1]) if len(argv) > 1 else 48
src = open(os.path.join(here, 'render_amp.py')).read().split("samples = (24")[0]
sys.argv = ['x', '--', OUT, '1']
exec(compile(src, 'render_amp', 'exec'))

# ---- the pen path, in letter units: x right, y up, baseline 0, x-height 1 ----
# each letter: width, and strokes (the first joins on to the letter before, the others start a new line); None as first = new run
LETTERS = {
 's': (0.95, [None, [(0.62,0.92),(0.38,1.02),(0.14,0.88),(0.2,0.62),(0.5,0.45),(0.66,0.26),(0.52,0.03),(0.24,0.02),(0.04,0.16)]]),
 'h': (1.15, [[(0,0.25),(0.2,0.9),(0.4,1.7),(0.58,2.05),(0.66,1.75),(0.45,0.9),(0.12,0.0)],
              [(0.12,0.0),(0.2,0.5),(0.4,0.88),(0.65,0.9),(0.78,0.6),(0.75,0.2),(0.9,0.12),(1.15,0.25)]]),
 'r': (0.8,  [[(0,0.25),(0.15,0.75),(0.28,0.95),(0.25,0.55),(0.2,0.08),(0.3,0.5),(0.5,0.85),(0.68,0.9),(0.8,0.7)]]),
 'e': (0.9,  [[(0,0.28),(0.35,0.5),(0.6,0.82),(0.4,1.0),(0.14,0.78),(0.15,0.3),(0.38,0.05),(0.65,0.2),(0.9,0.28)]]),
 'd': (1.15, [[(0,0.28),(0.2,0.6),(0.38,0.92),(0.14,0.95),(0.0,0.55),(0.12,0.12),(0.38,0.1),(0.52,0.6),(0.66,1.5),(0.82,2.05),(0.9,1.7),(0.74,0.8),(0.68,0.15),(0.9,0.12),(1.15,0.25)]]),
 '-': (0.8,  [None, [(0.05,0.7),(0.4,0.78),(0.75,0.74)]]),
 'm': (1.65, [[(0,0.25),(0.15,0.8),(0.22,0.95),(0.17,0.45),(0.1,0.04),(0.32,0.62),(0.5,0.88),(0.6,0.78),(0.52,0.3),(0.5,0.05),(0.74,0.62),(0.92,0.88),(1.04,0.78),(0.97,0.3),(1.05,0.12),(1.3,0.2),(1.65,0.25)]]),
 'O': (1.9,  [None, [(1.6,0.45),(1.35,0.15),(0.95,0.0),(0.5,0.15),(0.22,0.7),(0.3,1.4),(0.65,1.9),(1.05,2.0),(1.35,1.7),(1.45,1.1),(1.3,0.45),(1.0,0.12),(1.1,0.0),(1.5,0.1),(1.9,0.25)]]),
 'f': (1.0,  [[(0,0.25),(0.28,0.95),(0.5,1.75),(0.68,2.1),(0.86,1.95),(0.62,1.2),(0.3,0.1),(0.14,-0.45),(-0.05,-0.62),(-0.2,-0.42),(0.0,-0.1),(0.4,0.45),(0.75,0.35),(1.0,0.3)],
              None, [(0.0,1.0),(0.45,1.08),(0.95,1.1)]]),
}
WORD = 'shred-meOff'


def pen_runs():
    runs, x = [], 0.0
    for ch in WORD:
        w, strokes = LETTERS[ch]
        for si, st in enumerate(strokes):
            if st is None:
                runs.append(None)
                continue
            pts = [(x + px, py) for px, py in st]
            if runs and runs[-1] is not None and si == 0:
                runs[-1].extend(pts)
            else:
                if not runs or runs[-1] is not None:
                    runs.append(None)
                runs[-1] = pts if runs[-1] is None else runs[-1]
        x += w
    return [r for r in runs if r], x


def catmull(pts, n=10):
    out = []
    P_ = [pts[0]] + pts + [pts[-1]]
    for i in range(1, len(P_) - 2):
        p0, p1, p2, p3 = P_[i - 1], P_[i], P_[i + 1], P_[i + 2]
        for k in range(n):
            t = k / n
            t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * ((2 * p1[j]) + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2 + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3) for j in (0, 1)))
    out.append(pts[-1])
    return out


def script_curve(name, cx, cy, unit, slant, radius, mat, depth=0.0, flat=0.45, vary=0.0, xscale=1.0):
    runs, total = pen_runs()
    cu = bpy.data.curves.new(name, 'CURVE')
    cu.dimensions = '3D'
    cu.bevel_depth = 1.0
    cu.bevel_resolution = 6
    cu.use_fill_caps = True
    for run in runs:
        pts = catmull(run)
        sp = cu.splines.new('POLY')
        sp.points.add(len(pts) - 1)
        for i, (u, v) in enumerate(pts):
            x = cx + ((u - total / 2) * xscale + slant * (v - 0.8)) * unit
            y = cy - (v - 0.8) * unit
            sp.points[i].co = (x, 0, -y, 1)
            if vary and i > 0:
                dv = pts[i][1] - pts[i - 1][1]
                du = pts[i][0] - pts[i - 1][0]
                heavy = max(0.0, min(1.0, -dv * 6.0))   # downstrokes are thicker, like a brush
                sp.points[i].radius = radius * (1.0 + vary * heavy)
            else:
                sp.points[i].radius = radius
    o = link(bpy.data.objects.new(name, cu), mat)
    o.location = (0, depth, 0)
    o.scale = (1, flat, 1)
    return o


def logo(style, cx=600, cy=138):
    init_mats()
    white = new_mat('plastic_white', (0.9, 0.88, 0.82), rough=0.3, Coat_Weight=0.5, Coat_Roughness=0.1)
    goldm = MAT['gold']
    if style == 'A':      # thin white monoline script with a gold edge
        script_curve('rim', cx, cy, 40, 0.28, 3.6, goldm, 0.6, 0.4)
        script_curve('body', cx, cy, 40, 0.28, 2.6, white, -0.8, 0.55)
    elif style == 'B':    # heavy brush script, steeper, white with a dark rim and a gold line
        script_curve('rim', cx, cy, 38, 0.42, 7.0, MAT['dark'], 1.2, 0.35, vary=0.55, xscale=1.08)
        script_curve('gold', cx, cy, 38, 0.42, 6.0, goldm, 0.2, 0.4, vary=0.55, xscale=1.08)
        script_curve('body', cx, cy, 38, 0.42, 4.8, white, -1.4, 0.55, vary=0.55, xscale=1.08)
    elif style == 'C':    # gold metal script
        script_curve('rim', cx, cy, 40, 0.28, 4.4, MAT['dark'], 1.0, 0.4)
        script_curve('body', cx, cy, 40, 0.28, 3.6, goldm, -0.6, 0.6)
    else:                 # D: gold metal block capitals-and-lower, slanted (Archivo Bold, OFL)
        cu = bpy.data.curves.new('d', 'FONT')
        cu.body = 'shred-meOff'
        cu.size = 96
        cu.extrude = 4.0
        cu.bevel_depth = 0.9
        cu.bevel_resolution = 3
        cu.align_x = 'CENTER'
        cu.align_y = 'CENTER'
        cu.shear = 0.0
        cu.font = bpy.data.fonts.load(os.path.join(here, '..', '..', 'Source', 'UI', 'fonts', 'Archivo-Bold.ttf'))
        o = link(bpy.data.objects.new('d', cu), goldm)
        o.location = P(cx, cy + 4, -3)
        o.rotation_euler = (math.radians(90), 0, 0)
        bpy.context.view_layer.update()
        o.data.shear = 0.0
        bpy.ops.object.select_all(action='DESELECT')
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.convert(target='MESH')
        import bmesh as _bm
        bm = _bm.new(); bm.from_mesh(o.data)
        for v in bm.verts:
            v.co.x += 0.22 * v.co.y   # lean to the right
        bm.to_mesh(o.data); bm.free()


def shoot(style, kind):
    clear()
    if kind == 'flat':
        init_mats()
        logo(style)
        lighting(KEY_DIR)
        camera(600, 138, 560, 1120, 300)
        cam = scene.camera
        cam.location = (600, -4000, -138)
        setup_render(SAMPLES)
        scene.render.filepath = os.path.join(OUT, 'logo_%s_flat.png' % style)
        scene.render.resolution_x, scene.render.resolution_y = 1120, 300
    else:
        build_head()
        logo(style)
        lighting(KEY_DIR)
        if kind == 'full':
            camera(W / 2, H / 2, W, W * 2, H * 2)
        else:
            camera(600, 138, 700, 1600, 700)
        setup_render(SAMPLES)
        scene.render.filepath = os.path.join(OUT, 'logo_%s_%s.png' % (style, kind))
    bpy.ops.render.render(write_still=True)


for style in 'ABCD':
    for kind in ('close', 'full', 'flat'):
        shoot(style, kind)
print('logos done')
