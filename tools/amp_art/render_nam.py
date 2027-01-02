"""
The NAM unit: what the stage shows when a channel plays a NAM profile instead of the built-in preamp. Black and brushed steel, a dark glass
display where the gold head has its grille (the app draws the profile name and buttons on that glass), six knobs.

    blender -b -P tools/amp_art/render_nam.py -- <outFolder> [quality 0..2]

Writes nam_head.png (same size and light as amp_head.png) and nam_knob.png. Needs render_amp.py next to it. The numbers below are used by
Source/UI/Pages.cpp and Source/UI/Stage.cpp.
"""
import bpy, math, sys, os

here = os.path.dirname(os.path.abspath(__file__))
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = argv[0] if argv else os.path.abspath('.')
Q = int(argv[1]) if len(argv) > 1 else 1
src = open(os.path.join(here, 'render_amp.py')).read().split("samples = (24")[0]
sys.argv = ['x', '--', OUT, str(Q)]
exec(compile(src, 'render_amp', 'exec'))

DISPLAY = (110, 64, 1090, 230)
NAM_KNOBS = {'trim': 304, 'thresh': 396, 'level': 488, 'color': 580, 'bass': 698, 'mid': 790, 'treble': 882, 'presence': 974}

_orig_init = init_mats


def make_steel():
    m = new_mat('steel', (0.74, 0.75, 0.78), rough=0.3, metal=1.0, Anisotropic=0.75)

    def tex(nt, sock):
        mp = texcoord_mapping(nt, (0.9, 1.0, 0.004))
        n = nt.nodes.new('ShaderNodeTexNoise')
        n.inputs['Scale'].default_value = 1.0
        n.inputs['Detail'].default_value = 8.0
        nt.links.new(mp.outputs['Vector'], n.inputs['Vector'])
        nt.links.new(n.outputs['Fac'], sock)
    bump_from(m, tex, 0.45, 0.4)
    return m


def init_mats():
    _orig_init()
    MAT['plate'] = make_steel()
    MAT['gold'] = new_mat('trim', (0.82, 0.84, 0.88), rough=0.2, metal=1.0)
    MAT['cloth'] = make_cloth((0.36, 0.37, 0.40))
    MAT['glass'] = new_mat('glass', (0.004, 0.008, 0.01), rough=0.06, Coat_Weight=1.0, Coat_Roughness=0.03)


def build_plate_details():
    ink = MAT['ink']
    d = -3.7
    for name, x in NAM_KNOBS.items():
        knob_ticks(x, KNOB_Y)
        torus('ring', P(x, KNOB_Y, -3.8), 31.5, 1.6, 'y', MAT['dark'])
    labels = {'trim': 'INPUT', 'thresh': 'THRESHOLD', 'level': 'LEVEL', 'color': 'COLOR', 'bass': 'BASS', 'mid': 'MIDDLE', 'treble': 'TREBLE', 'presence': 'PRESENCE'}
    for k, x in NAM_KNOBS.items():
        text(labels[k], x, 266, 11.0 if k == 'thresh' else 13.5, ink, d, tracking=1.08, extrude=0.5)
    for title, x0, x1, left in (('NAM PROFILE', 268, 526, True), ('TONE', 650, 1022, False)):
        w = 13.0 * len(title) * 0.78
        cx = x0 + 6 + w / 2 if left else (x0 + x1) / 2   # the profile's title sits at the left end: the noise gate's lamp is above Threshold
        text(title, cx, 252, 11.0, ink, d, tracking=1.3, extrude=0.5)
        if not left:
            line(x0, 252, cx - w / 2 - 6, 252, 1.8, ink, d)
        line(cx + w / 2 + 6, 252, x1, 252, 1.8, ink, d)
    text('INPUT', JACK[0], 268, 12.5, ink, d, tracking=1.2, extrude=0.5)
    cylinder('jack_nut', P(*JACK, -5), 17, 4, 'y', MAT['chrome'], seg=6)
    cylinder('jack_ring', P(*JACK, -7), 11.5, 3, 'y', MAT['alu'], seg=48, bevel=0.6)
    cylinder('jack_hole', P(*JACK, -8.4), 7.2, 2, 'y', MAT['dark'], seg=40)
    text('CHANNEL', TOGGLE[0], 266, 12.0, ink, d, tracking=1.2, extrude=0.5)
    text('1', TOGGLE[0] + 26, 296, 15.0, ink, d, extrude=0.5)
    text('2', TOGGLE[0] + 26, 330, 15.0, ink, d, extrude=0.5)
    cylinder('tog_washer', P(*TOGGLE, -4.6), 15, 2, 'y', MAT['alu'], seg=48, bevel=0.5)
    cylinder('tog_nut', P(*TOGGLE, -7.2), 11, 4, 'y', MAT['chrome'], seg=6)
    text('POWER', (LAMP[0] + ROCKER[0]) / 2, 266, 12.0, ink, d, tracking=1.2, extrude=0.5)
    torus('lamp_bezel', P(*LAMP, -7), 11.5, 2.6, 'y', MAT['chrome'])
    sphere('lamp_glass', P(*LAMP, -7.5), 10, MAT['lamp'], scale=(1, 0.55, 1))
    rbox('rocker_frame', ROCKER[0] - 15, ROCKER[1] - 22, ROCKER[0] + 15, ROCKER[1] + 22, -9, -4, MAT['chrome'], bevel=2.5, seg=3)
    rk = rbox('rocker', ROCKER[0] - 11, ROCKER[1] - 18, ROCKER[0] + 11, ROCKER[1] + 18, -14, -6, MAT['plastic'], bevel=4, seg=4)
    rk.rotation_euler = (math.radians(-14), 0, 0)
    cylinder('plug_barrel', P(*JACK, -13), 7, 12, 'y', MAT['chrome'], seg=32)
    cylinder('plug_boot', P(JACK[0], JACK[1] + 32, -20), 10.5, 64, 'z', MAT['rubber'], seg=36, bevel=3)
    cylinder('plug_ring', P(JACK[0], JACK[1] + 2, -20), 11.6, 5, 'z', MAT['chrome'], seg=36, bevel=0.8)
    cu = bpy.data.curves.new('cable', 'CURVE')
    cu.dimensions = '3D'
    cu.bevel_depth = 4.6
    cu.bevel_resolution = 6
    sp = cu.splines.new('BEZIER')
    pts = [P(JACK[0], JACK[1] + 66, -20), P(JACK[0] - 4, JACK[1] + 100, -24), P(JACK[0] - 30, 420, -40), P(JACK[0] - 60, 520, -34), P(JACK[0] - 70, 640, -30)]
    sp.bezier_points.add(len(pts) - 1)
    for bp, pt in zip(sp.bezier_points, pts):
        bp.co = pt
        bp.handle_left_type = bp.handle_right_type = 'AUTO'
    link(bpy.data.objects.new('cable', cu), MAT['rubber'])
    for name, x in NAM_KNOBS.items():
        o = cylinder('shadow_knob', P(x, KNOB_Y, -17), 29, 26, 'y', MAT['dark'], seg=32)
        o.visible_camera = False


def build_nam():
    build_head()
    # a brushed steel panel where the gold head has its grille, with a recessed black glass display
    panel = rbox('panel', GRILLE[0] - 2, GRILLE[1] - 2, GRILLE[2] + 2, GRILLE[3] + 2, -2.5, 4, MAT['plate'], bevel=2.0, seg=3)
    cut(panel, DISPLAY[0], DISPLAY[1], DISPLAY[2], DISPLAY[3], -4, 5, bevel=5)
    rbox('glass', DISPLAY[0] + 1, DISPLAY[1] + 1, DISPLAY[2] - 1, DISPLAY[3] - 1, 2.4, 4.4, MAT['glass'], bevel=4, seg=4)
    for (x0, y0, x1, y1) in ((DISPLAY[0] - 5, DISPLAY[1] - 5, DISPLAY[2] + 5, DISPLAY[3] + 5),):
        t = 2.4
        for (a, b, c, d_) in ((x0, y0, x1, y0 + t), (x0, y1 - t, x1, y1), (x0, y0, x0 + t, y1), (x1 - t, y0, x1, y1)):
            rbox('bezel', a, b, c, d_, -4.5, 0, MAT['gold'], bevel=1.0, seg=3)
    # four screws in the panel's corners
    for sx in (GRILLE[0] + 14, GRILLE[2] - 14):
        for sy in (GRILLE[1] + 14, GRILLE[3] - 14):
            cylinder('screw', P(sx, sy, -4), 4.6, 3, 'y', MAT['chrome'], seg=24, bevel=0.5)


samples = (24, 96, 256)[Q]
scale = (1, 2, 2)[Q]

clear()
build_nam()
lighting(KEY_DIR)
camera(W / 2, H / 2, W, W * scale, H * scale)
render(os.path.join(OUT, 'nam_head.png'), W * scale, H * scale, samples)

clear()
build_knob()
lighting(KEY_DIR)
camera(0, 0, 76, 76 * 3 if Q else 76, 76 * 3 if Q else 76)
scene.camera.location = (0, -4000, 0)
render(os.path.join(OUT, 'nam_knob.png'), 228, 228, samples)
print('nam done')
