"""
Renders the 4x12 cabinet front and the ten-band equaliser rack face for shred-meOff (Blender, Cycles, headless):

    blender -b -P tools/cab_eq_art/render_cab_eq.py -- <absolute outFolder> [quality 0..2] [only: cab,eq]

Same lighting, camera and look as the amp and the pedals. Original designs only.
Cab: 340 x 372 design pixels (2 per unit). Eq: 1096 x 318 (2 per unit).
"""
import bpy, bmesh, math, sys, os
from mathutils import Vector

here = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUTDIR = argv[0] if argv else os.path.abspath('.')
QUAL = int(argv[1]) if len(argv) > 1 else 1
ONLY = argv[2].split(',') if len(argv) > 2 and argv[2] else None
src = open(os.path.join(here, '..', 'amp_art', 'render_amp.py')).read().split("samples = (24")[0]
sys.argv = ['x', '--', OUTDIR, str(QUAL)]
exec(compile(src, 'render_amp', 'exec'))

SAMPLES = (24, 96, 200)[QUAL]
PX = (1, 2, 2)[QUAL]


def want(n):
    return ONLY is None or n in ONLY


def render_to(path):
    scene.render.filepath = path
    setup_render(SAMPLES)
    bpy.ops.render.render(write_still=True)


def ring(name, x, y, major, minor, mat, depth=-1.0):
    return torus(name, P(x, y, depth), major, minor, 'y', mat)


def frustum(name, cx, cy, r_front, r_back, d_front, d_back, mat, seg=96):
    me = bpy.data.meshes.new(name); bm = bmesh.new()
    f = [bm.verts.new((r_front * math.cos(2 * math.pi * i / seg), d_front, -(r_front * math.sin(2 * math.pi * i / seg)))) for i in range(seg)]
    b = [bm.verts.new((r_back * math.cos(2 * math.pi * i / seg), d_back, -(r_back * math.sin(2 * math.pi * i / seg)))) for i in range(seg)]
    for i in range(seg):
        j = (i + 1) % seg
        bm.faces.new([f[i], f[j], b[j], b[i]])
    bm.faces.new(list(reversed(b)))
    bm.to_mesh(me); bm.free()
    o = link(bpy.data.objects.new(name, me), mat)
    o.location = P(cx, cy, 0)
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.shade_smooth()
    return o


def screw(x, y, d, r=5.0):
    cylinder('screw', P(x, y, d), r, 3.0, 'y', MAT['chrome'], seg=32, bevel=0.5)
    rbox('slot', x - r * 0.75, y - 0.7, x + r * 0.75, y + 0.7, d - 2.0, d + 0.5, MAT['dark'])


def build_cab():
    init_mats()
    W, H = 340, 372
    steel = new_mat('steel', (0.05, 0.05, 0.056), rough=0.35, metal=0.9)
    paper = new_mat('cone', (0.028, 0.024, 0.02), rough=0.75)
    cap = new_mat('dustcap', (0.07, 0.065, 0.06), rough=0.38, metal=0.6)
    # the cabinet: tolex box with a rounded front, the baffle opening cut in
    body = rbox('cab', 0, 0, W, H, 0, 200, MAT['tolex'], bevel=12, seg=8)
    OX0, OY0, OX1, OY1 = 26, 26, W - 26, H - 26
    cut(body, OX0, OY0, OX1, OY1, -4, 30, bevel=4)
    # gold piping round the opening
    t = 3.4
    for (a, b, c, d) in ((OX0 - 6, OY0 - 6, OX1 + 6, OY0 - 6 + t), (OX0 - 6, OY1 + 6 - t, OX1 + 6, OY1 + 6), (OX0 - 6, OY0 - 6, OX0 - 6 + t, OY1 + 6), (OX1 + 6 - t, OY0 - 6, OX1 + 6, OY1 + 6)):
        rbox('pipe', a, b, c, d, -3, 2, MAT['gold'], bevel=1.1, seg=3)
    # the baffle behind the opening, in the amp's grille cloth
    rbox('baffle', OX0 - 3, OY0 - 3, OX1 + 3, OY1 + 3, 26, 34, MAT['cloth'])
    # four speakers, two columns: left column is IR 1, right column is IR 2
    for cx in (97, 243):
        for cy in (104, 268):
            ring('basket', cx, cy, 64.5, 3.2, steel, 16)
            ring('surround', cx, cy, 55.5, 5.5, MAT['rubber'], 17)
            frustum('cone', cx, cy, 50.5, 13.0, 18, 36, paper)
            for rr, dd in ((38, 23), (27, 28.5)):
                ring('rib', cx, cy, rr, 0.9, MAT['rubber'], dd)
            sphere('dustcap', P(cx, cy, 33), 15.5, cap, scale=(1, 0.3, 1))
            for k in range(4):
                a = math.radians(45 + 90 * k)
                cylinder('bolt', P(cx + 64.5 * math.cos(a), cy + 64.5 * math.sin(a), 14), 3.0, 3.2, 'y', MAT['chrome'], seg=16, bevel=0.4)
    # corner caps and a small gold plate between the columns
    for (x, y) in ((11, 11), (W - 11, 11), (11, H - 11), (W - 11, H - 11)):
        rbox('cap', x - 9, y - 9, x + 9, y + 9, -4.5, 6, MAT['chrome'], bevel=3.2, seg=4)
        cylinder('capdot', P(x, y, -5), 2.4, 1.4, 'y', MAT['dark'], seg=16)


def build_eq():
    init_mats()
    W, H = 1096, 318
    panel = new_mat('rack', (0.022, 0.024, 0.028), rough=0.34, metal=0.5, Anisotropic=0.5, Coat_Weight=0.3, Coat_Roughness=0.25)
    ear = new_mat('ear', (0.5, 0.5, 0.52), rough=0.32, metal=1.0, Anisotropic=0.7)
    rbox('face', 0, 0, W, H, 0, 60, panel, bevel=9, seg=6)
    # rack ears with screw slots
    for (x0, x1) in ((0, 26), (W - 26, W)):
        rbox('ear', x0, 0, x1, H, -2.5, 8, ear, bevel=3, seg=3)
        for y in (34, H / 2, H - 34):
            rbox('slot', (x0 + x1) / 2 - 6.5, y - 9, (x0 + x1) / 2 + 6.5, y + 9, -3.2, 10, MAT['dark'], bevel=6, seg=4)
            screw((x0 + x1) / 2, y, -3.0, 4.2)
    # gold trim lines along the top and bottom of the face
    for y in (2.5, H - 5):
        rbox('trim', 34, y, W - 34, y + 2.6, -1.2, 2, MAT['gold'], bevel=0.8, seg=3)
    # ten fader slots: a chrome rim with a dark well; the track and the thumb are drawn live
    for i in range(10):
        cx = 48 + 80 * i
        rbox('rim', cx - 11, 8, cx + 11, 238, -2.0, 6, MAT['chrome'], bevel=4, seg=4)
        rbox('well', cx - 8, 11, cx + 8, 235, -2.6, 8, MAT['dark'], bevel=3, seg=3)
    # the divider and the level bezel
    rbox('groove', 838, 20, 842, H - 20, -1.0, 4, MAT['dark'], bevel=1.2, seg=3)
    ring('lvl_rim', 966, 150, 80, 3.4, MAT['chrome'], -1.8)
    cylinder('lvl_well', P(966, 150, -0.5), 77, 1.6, 'y', MAT['dark'], seg=96)
    for k in range(11):
        a = -math.radians(135) + math.radians(270) * k / 10
        px, py = 966 + 94 * math.sin(a), 150 - 94 * math.cos(a)
        o = rbox('tick', px - 1.1, py - (3.0 if k % 5 else 4.6), px + 1.1, py + (3.0 if k % 5 else 4.6), -1.6, 0, MAT['gold'])
        o.rotation_euler = (0, a, 0)


os.makedirs(OUTDIR, exist_ok=True)
if want('cab'):
    clear(); build_cab(); lighting(KEY_DIR)
    camera(170, 186, 372, 340 * PX, 372 * PX)
    render_to(os.path.join(OUTDIR, 'cab_4x12.png'))
if want('eq'):
    clear(); build_eq(); lighting(KEY_DIR)
    camera(548, 159, 1096, 1096 * PX, 318 * PX)
    render_to(os.path.join(OUTDIR, 'eq_rack.png'))
print('cab/eq done')
