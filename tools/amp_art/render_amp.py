"""
Renders the amp head art for shred-meOff in Blender (Cycles), headless:

    blender -b -P tools/amp_art/render_amp.py -- <outFolder> [quality 0..2]

Writes amp_head.png (2400 x 1032: the head standing on a cab, front view, light from the top left), amp_knob.png (one knob, no pointer),
amp_toggle_up.png / amp_toggle_down.png (the channel switch). 1 Blender unit = 1 design pixel of the app's 1200 x 880 grid.
The layout numbers below (KNOBS, TOGGLE, ...) are also used by Source/UI/AmpFace.cpp: keep them in step.
Original design: no brand marks, script or artwork.
"""
import bpy, bmesh, math, sys, os
from mathutils import Vector, Euler

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = argv[0] if argv else os.path.abspath('.')
Q = int(argv[1]) if len(argv) > 1 else 1          # 0 draft, 1 normal, 2 final
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Source', 'UI', 'fonts')
os.makedirs(OUT, exist_ok=True)

# ---- the layout (design pixels, y down, origin top left of the 1200 x 500 canvas) ----
W, H = 1200, 516
BODY = (6, 34, 1194, 372)               # x0, y0, x1, y1 of the head's front
GRILLE = (30, 58, 1170, 238)
PLATE = (34, 246, 1166, 364)
KNOB_Y = 316
KNOBS = {'gain1': 300, 'volume1': 392, 'gain2': 484, 'volume2': 576, 'bass': 706, 'mid': 800, 'treble': 894, 'presence': 988}
TOGGLE = (198, 312)
JACK = (96, 312)
LAMP = (1074, 306)
ROCKER = (1124, 306)

# ---------------------------------------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def P(x, y, d=0.0):
    """Design pixel (x right, y down) and depth (towards the back) to a world point."""
    return Vector((x, d, -y))


def new_mat(name, base, rough=0.5, metal=0.0, **kw):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value = (*base, 1)
    bsdf.inputs['Roughness'].default_value = rough
    bsdf.inputs['Metallic'].default_value = metal
    for k, v in kw.items():
        sock = bsdf.inputs.get(k.replace('_', ' '))
        if sock is not None:
            sock.default_value = v
    return m


def bump_from(m, tex_out_fn, strength=0.4, distance=0.5):
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    bump = nt.nodes.new('ShaderNodeBump')
    bump.inputs['Strength'].default_value = strength
    bump.inputs['Distance'].default_value = distance
    tex_out_fn(nt, bump.inputs['Height'])
    nt.links.new(bump.outputs['Normal'], bsdf.inputs['Normal'])


def texcoord_mapping(nt, scale):
    tc = nt.nodes.new('ShaderNodeTexCoord')
    mp = nt.nodes.new('ShaderNodeMapping')
    mp.inputs['Scale'].default_value = scale
    nt.links.new(tc.outputs['Object'], mp.inputs['Vector'])
    return mp


# ---- materials ----
def make_tolex():
    m = new_mat('tolex', (0.03, 0.03, 0.032), rough=0.42, Specular_IOR_Level=0.7)

    def tex(nt, sock):
        mp = texcoord_mapping(nt, (1, 1, 1))
        v = nt.nodes.new('ShaderNodeTexVoronoi')
        v.inputs['Scale'].default_value = 0.32
        v.feature = 'F1'
        nt.links.new(mp.outputs['Vector'], v.inputs['Vector'])
        n = nt.nodes.new('ShaderNodeTexNoise')
        n.inputs['Scale'].default_value = 0.9
        nt.links.new(mp.outputs['Vector'], n.inputs['Vector'])
        mix = nt.nodes.new('ShaderNodeMath')
        mix.operation = 'MULTIPLY_ADD'
        nt.links.new(v.outputs['Distance'], mix.inputs[0])
        mix.inputs[1].default_value = 1.0
        nt.links.new(n.outputs['Fac'], mix.inputs[2])
        nt.links.new(mix.outputs['Value'], sock)
    bump_from(m, tex, 1.6, 1.6)
    return m


def make_gold_plate():
    m = new_mat('plate', (1.0, 0.80, 0.38), rough=0.26, metal=1.0, Anisotropic=0.7)

    def tex(nt, sock):
        mp = texcoord_mapping(nt, (0.9, 1.0, 0.004))
        n = nt.nodes.new('ShaderNodeTexNoise')
        n.inputs['Scale'].default_value = 1.0
        n.inputs['Detail'].default_value = 8.0
        nt.links.new(mp.outputs['Vector'], n.inputs['Vector'])
        nt.links.new(n.outputs['Fac'], sock)
    bump_from(m, tex, 0.45, 0.4)
    return m


def make_cloth(thread=(0.70, 0.55, 0.24)):
    m = new_mat('cloth', (0.035, 0.03, 0.026), rough=1.0)
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    mp = texcoord_mapping(nt, (1, 1, 1))

    def wave(direction, scale):
        w = nt.nodes.new('ShaderNodeTexWave')
        w.wave_type = 'BANDS'
        w.bands_direction = direction
        w.wave_profile = 'SIN'
        w.inputs['Scale'].default_value = scale
        w.inputs['Distortion'].default_value = 0.0
        nt.links.new(mp.outputs['Vector'], w.inputs['Vector'])
        return w

    a, b = wave('X', 0.085), wave('Z', 0.085)
    add = nt.nodes.new('ShaderNodeMath')
    add.operation = 'MAXIMUM'
    nt.links.new(a.outputs['Fac'], add.inputs[0])
    nt.links.new(b.outputs['Fac'], add.inputs[1])
    bump = nt.nodes.new('ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.9
    bump.inputs['Distance'].default_value = 0.6
    nt.links.new(add.outputs['Value'], bump.inputs['Height'])
    nt.links.new(bump.outputs['Normal'], bsdf.inputs['Normal'])
    # thread colour: lighter where the weave is high
    ramp = nt.nodes.new('ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].color = (0.03, 0.026, 0.022, 1)
    ramp.color_ramp.elements[1].color = (*thread, 1)
    ramp.color_ramp.elements[0].position = 0.62
    ramp.color_ramp.elements[1].position = 0.86
    nt.links.new(add.outputs['Value'], ramp.inputs['Fac'])
    nt.links.new(ramp.outputs['Color'], bsdf.inputs['Base Color'])
    return m


MAT = {}


def init_mats():
    MAT['tolex'] = make_tolex()
    MAT['plate'] = make_gold_plate()
    MAT['cloth'] = make_cloth()
    MAT['gold'] = new_mat('gold', (0.9, 0.7, 0.3), rough=0.22, metal=1.0)
    MAT['chrome'] = new_mat('chrome', (0.8, 0.8, 0.82), rough=0.18, metal=1.0)
    MAT['alu'] = new_mat('alu', (0.78, 0.78, 0.8), rough=0.34, metal=1.0, Anisotropic=0.7)
    MAT['rubber'] = new_mat('rubber', (0.01, 0.01, 0.011), rough=0.6)
    MAT['plastic'] = new_mat('plastic', (0.015, 0.015, 0.016), rough=0.28, Coat_Weight=0.4)
    MAT['ink'] = new_mat('ink', (0.008, 0.005, 0.002), rough=0.6)
    MAT['dark'] = new_mat('dark', (0.002, 0.002, 0.002), rough=0.9)
    lamp = new_mat('lamp', (0.9, 0.05, 0.02), rough=0.15)
    b = lamp.node_tree.nodes['Principled BSDF']
    b.inputs['Emission Color'].default_value = (1.0, 0.12, 0.05, 1)
    b.inputs['Emission Strength'].default_value = 6.0
    MAT['lamp'] = lamp


# ---- geometry helpers ----
def link(obj, mat=None):
    bpy.context.scene.collection.objects.link(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return obj


def rbox(name, x0, y0, x1, y1, d0, d1, mat, bevel=0.0, seg=6):
    """A box from design pixels (x0,y0)-(x1,y1) and depths d0 (front) to d1 (back), with rounded edges."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bm.to_mesh(me)
    bm.free()
    o = link(bpy.data.objects.new(name, me), mat)
    c = P((x0 + x1) / 2, (y0 + y1) / 2, (d0 + d1) / 2)
    o.location = c
    o.scale = (x1 - x0, d1 - d0, y1 - y0)
    bpy.context.view_layer.objects.active = o
    # apply the scale so the bevel is in pixels
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel > 0:
        m = o.modifiers.new('bevel', 'BEVEL')
        m.width = bevel
        m.segments = seg
        m.limit_method = 'ANGLE'
        m.angle_limit = math.radians(30)
        m.profile = 0.6
    bpy.ops.object.shade_smooth()
    return o


def cut(target, x0, y0, x1, y1, d0, d1, bevel=0.0):
    """Cuts a pocket out of an object."""
    tool = rbox('cut', x0, y0, x1, y1, d0, d1, None, bevel)
    m = target.modifiers.new('cut', 'BOOLEAN')
    m.operation = 'DIFFERENCE'
    m.solver = 'EXACT'
    m.object = tool
    tool.hide_render = True
    tool.hide_viewport = True
    return tool


def cylinder(name, centre, radius, length, axis, mat, seg=48, bevel=0.0):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=radius, radius2=radius, depth=length)
    bm.to_mesh(me)
    bm.free()
    o = link(bpy.data.objects.new(name, me), mat)
    o.location = centre
    if axis == 'y':
        o.rotation_euler = (math.radians(90), 0, 0)
    elif axis == 'x':
        o.rotation_euler = (0, math.radians(90), 0)
    if bevel > 0:
        m = o.modifiers.new('bevel', 'BEVEL')
        m.width = bevel
        m.segments = 4
        m.limit_method = 'ANGLE'
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.shade_smooth()
    return o


def sphere(name, centre, radius, mat, scale=(1, 1, 1)):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=48, v_segments=24, radius=radius)
    bm.to_mesh(me)
    bm.free()
    o = link(bpy.data.objects.new(name, me), mat)
    o.location = centre
    o.scale = scale
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.shade_smooth()
    return o


def torus(name, centre, major, minor, axis, mat):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    segs, rings = 64, 16
    for i in range(segs):
        a = 2 * math.pi * i / segs
        for j in range(rings):
            b = 2 * math.pi * j / rings
            r = major + minor * math.cos(b)
            bm.verts.new((r * math.cos(a), r * math.sin(a), minor * math.sin(b)))
    bm.verts.ensure_lookup_table()
    for i in range(segs):
        for j in range(rings):
            bm.faces.new([bm.verts[i * rings + j], bm.verts[((i + 1) % segs) * rings + j],
                          bm.verts[((i + 1) % segs) * rings + (j + 1) % rings], bm.verts[i * rings + (j + 1) % rings]])
    bm.to_mesh(me)
    bm.free()
    o = link(bpy.data.objects.new(name, me), mat)
    o.location = centre
    if axis == 'y':
        o.rotation_euler = (math.radians(90), 0, 0)
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.shade_smooth()
    return o


def text(body, x, y, size, mat, depth=0.0, align='CENTER', font='Archivo-Bold.ttf', extrude=0.12, tracking=1.0):
    cu = bpy.data.curves.new('t', 'FONT')
    cu.body = body
    cu.size = size
    cu.extrude = extrude
    cu.align_x = align
    cu.align_y = 'CENTER'
    cu.space_character = tracking
    path = os.path.join(FONT, font)
    if os.path.exists(path):
        cu.font = bpy.data.fonts.load(path)
    o = link(bpy.data.objects.new('t', cu), mat)
    o.location = P(x, y, depth)
    o.rotation_euler = (math.radians(90), 0, 0)    # reads from the front (-y)
    return o


def line(x0, y0, x1, y1, thick, mat, depth=0.0, h=0.15):
    return rbox('line', min(x0, x1) - thick / 2, min(y0, y1) - thick / 2, max(x0, x1) + thick / 2, max(y0, y1) + thick / 2, depth - h, depth, mat)


# ---- the scene ----
def lighting(dir_vec, strength=3.4):
    sun = bpy.data.lights.new('key', 'SUN')
    sun.energy = strength
    sun.angle = math.radians(14)
    o = bpy.data.objects.new('key', sun)
    bpy.context.scene.collection.objects.link(o)
    o.rotation_euler = Vector(dir_vec).to_track_quat('-Z', 'Y').to_euler()
    fill = bpy.data.lights.new('fill', 'AREA')
    fill.energy = 4e6
    fill.size = 1600
    fo = bpy.data.objects.new('fill', fill)
    bpy.context.scene.collection.objects.link(fo)
    fo.location = (-300, -2500, 0)
    fo.rotation_euler = (math.radians(90), 0, 0)
    w = bpy.data.worlds.new('w')
    w.use_nodes = True
    bg = w.node_tree.nodes['Background']
    bg.inputs['Color'].default_value = (0.55, 0.5, 0.42, 1)
    bg.inputs['Strength'].default_value = 0.4
    scene.world = w


def camera(cx, cy, width, rw, rh):
    cam = bpy.data.cameras.new('cam')
    cam.type = 'ORTHO'
    cam.ortho_scale = width
    cam.clip_start = 10
    cam.clip_end = 20000
    o = bpy.data.objects.new('cam', cam)
    bpy.context.scene.collection.objects.link(o)
    o.location = (cx, -4000, -cy)
    o.rotation_euler = (math.radians(90), 0, 0)
    scene.camera = o
    scene.render.resolution_x = rw
    scene.render.resolution_y = rh
    scene.render.resolution_percentage = 100


def setup_render(samples):
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 6
    scene.render.film_transparent = True
    scene.view_settings.view_transform = 'Standard'
    scene.view_settings.look = 'None'
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'


def clear():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)


KEY_DIR = (0.42, 0.62, -0.66)     # the way the light travels: from the top left, in front


def build_head():
    init_mats()
    # the cab the head stands on: only its top front is in the picture
    cab = rbox('cab', -40, 392, 1240, 760, 14, 330, MAT['tolex'], bevel=14, seg=8)
    rbox('cab_pipe', -40, 394, 1240, 399, 12, 16, MAT['gold'], bevel=1.5, seg=3)
    cg = rbox('cab_grille', 24, 424, 1176, 760, 12, 18, MAT['cloth'])
    rbox('cab_grille_frame_t', 22, 420, 1178, 427, 10, 18, MAT['gold'], bevel=1.2, seg=3)
    # feet
    for x in (70, 1050):
        rbox('foot', x, 372, x + 86, 392, 24, 84, MAT['rubber'], bevel=5, seg=4)
    # the head
    body = rbox('body', *BODY[:2], BODY[2], BODY[3], -2, 300, MAT['tolex'], bevel=22, seg=10)
    cut(body, GRILLE[0] - 4, GRILLE[1] - 4, GRILLE[2] + 4, GRILLE[3] + 4, -6, 6, bevel=3)
    cut(body, PLATE[0] - 4, PLATE[1] - 4, PLATE[2] + 4, PLATE[3] + 4, -6, 6, bevel=3)
    # piping round the two openings
    for (x0, y0, x1, y1) in (GRILLE, PLATE):
        t = 3.2
        for (a, b, c, d) in ((x0 - 6, y0 - 6, x1 + 6, y0 - 6 + t), (x0 - 6, y1 + 6 - t, x1 + 6, y1 + 6), (x0 - 6, y0 - 6, x0 - 6 + t, y1 + 6), (x1 + 6 - t, y0 - 6, x1 + 6, y1 + 6)):
            rbox('pipe', a, b, c, d, -5, 1, MAT['gold'], bevel=1.1, seg=3)
    # grille cloth behind its frame, the plate in front of its pocket
    rbox('grille', GRILLE[0] - 2, GRILLE[1] - 2, GRILLE[2] + 2, GRILLE[3] + 2, 3, 6, MAT['cloth'])
    rbox('plate', PLATE[0] - 2, PLATE[1] - 2, PLATE[2] + 2, PLATE[3] + 2, -3.5, 4, MAT['plate'], bevel=2.2, seg=3)
    # the handle: a leather strap on two chrome brackets
    for x in (452, 724):
        rbox('bracket', x, 20, x + 24, 44, -4, 40, MAT['chrome'], bevel=4, seg=4)
        cylinder('bolt', P(x + 12, 32, -6), 4.2, 3, 'y', MAT['chrome'], seg=6)
    rbox('strap', 440, 6, 760, 26, 2, 34, MAT['rubber'], bevel=9, seg=8)
    rbox('strap_hi', 452, 8, 748, 12, -1, 3, MAT['plastic'], bevel=1.5, seg=3)
    # corners: chrome caps, and the engraved print on the plate
    build_plate_details()


def knob_ticks(cx, cy):
    for i in range(11):
        a = math.radians(-135 + 27 * i)
        major = i in (0, 5, 10)
        r0, r1 = 37, 43 if major else 41
        x0, y0 = cx + r0 * math.sin(a), cy - r0 * math.cos(a)
        x1, y1 = cx + r1 * math.sin(a), cy - r1 * math.cos(a)
        # a thin ink bar along the radius
        me = bpy.data.meshes.new('tick')
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bm.to_mesh(me)
        bm.free()
        o = link(bpy.data.objects.new('tick', me), MAT['ink'])
        o.location = P((x0 + x1) / 2, (y0 + y1) / 2, -3.6)
        o.scale = (1.5 if not major else 2.0, 0.2, r1 - r0)
        o.rotation_euler = (0, -a, 0)


def build_plate_details():
    ink = MAT['ink']
    d = -3.7
    for name, x in KNOBS.items():
        knob_ticks(x, KNOB_Y)
        # a nut-and-washer base under every knob: a dark ring the knob sits in
        torus('ring', P(x, KNOB_Y, -3.8), 31.5, 1.6, 'y', MAT['dark'])
    labels = {'gain1': 'GAIN', 'volume1': 'VOLUME', 'gain2': 'GAIN', 'volume2': 'VOLUME', 'bass': 'BASS', 'mid': 'MIDDLE', 'treble': 'TREBLE', 'presence': 'PRESENCE'}
    for k, x in KNOBS.items():
        text(labels[k], x, 266, 13.5, ink, d, tracking=1.08, extrude=0.5)
    # group headings with a rule either side
    for title, x0, x1 in (('CHANNEL 1', 262, 430), ('CHANNEL 2', 446, 614), ('TONE', 668, 1026)):
        cx = (x0 + x1) / 2
        w = 13.0 * len(title) * 0.78
        text(title, cx, 252, 11.0, ink, d, tracking=1.3, extrude=0.5)
        line(x0, 252, cx - w / 2 - 6, 252, 1.8, ink, d)
        line(cx + w / 2 + 6, 252, x1, 252, 1.8, ink, d)
    # the input jack and its label
    text('INPUT', JACK[0], 268, 12.5, ink, d, tracking=1.2, extrude=0.5)
    cylinder('jack_nut', P(*JACK, -5), 17, 4, 'y', MAT['chrome'], seg=6)
    cylinder('jack_ring', P(*JACK, -7), 11.5, 3, 'y', MAT['alu'], seg=48, bevel=0.6)
    cylinder('jack_hole', P(*JACK, -8.4), 7.2, 2, 'y', MAT['dark'], seg=40)
    # the channel switch: nut and washer (the lever is a separate picture), its labels
    text('CHANNEL', TOGGLE[0], 266, 12.0, ink, d, tracking=1.2, extrude=0.5)
    text('1', TOGGLE[0] + 26, 296, 15.0, ink, d, extrude=0.5)
    text('2', TOGGLE[0] + 26, 330, 15.0, ink, d, extrude=0.5)
    cylinder('tog_washer', P(*TOGGLE, -4.6), 15, 2, 'y', MAT['alu'], seg=48, bevel=0.5)
    cylinder('tog_nut', P(*TOGGLE, -7.2), 11, 4, 'y', MAT['chrome'], seg=6)
    # power: a jewel lamp and a rocker
    text('POWER', (LAMP[0] + ROCKER[0]) / 2, 266, 12.0, ink, d, tracking=1.2, extrude=0.5)
    torus('lamp_bezel', P(*LAMP, -7), 11.5, 2.6, 'y', MAT['chrome'])
    sphere('lamp_glass', P(*LAMP, -7.5), 10, MAT['lamp'], scale=(1, 0.55, 1))
    rbox('rocker_frame', ROCKER[0] - 15, ROCKER[1] - 22, ROCKER[0] + 15, ROCKER[1] + 22, -9, -4, MAT['chrome'], bevel=2.5, seg=3)
    rk = rbox('rocker', ROCKER[0] - 11, ROCKER[1] - 18, ROCKER[0] + 11, ROCKER[1] + 18, -14, -6, MAT['plastic'], bevel=4, seg=4)
    rk.rotation_euler = (math.radians(-14), 0, 0)
    # the cable: a right-angle plug in the jack and the lead hanging down
    cylinder('plug_barrel', P(*JACK, -13), 7, 12, 'y', MAT['chrome'], seg=32)
    boot = cylinder('plug_boot', P(JACK[0], JACK[1] + 32, -20), 10.5, 64, 'z', MAT['rubber'], seg=36, bevel=3)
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
    # the dummy knobs that only cast their shadows into the plate (they are not in the picture)
    for name, x in KNOBS.items():
        o = cylinder('shadow_knob', P(x, KNOB_Y, -17), 29, 26, 'y', MAT['dark'], seg=32)
        o.visible_camera = False
        o.hide_render = False


def build_knob(skirt_r=29.0, cap_r=20.5):
    init_mats()
    # fluted black skirt
    me = bpy.data.meshes.new('skirt')
    bm = bmesh.new()
    n = 36
    ring = []
    for i in range(n * 2):
        a = 2 * math.pi * i / (n * 2)
        r = skirt_r if i % 2 == 0 else skirt_r - 1.7
        ring.append((r * math.cos(a), r * math.sin(a)))
    bottom = [bm.verts.new((x, y, 0)) for x, y in ring]
    top = [bm.verts.new((x * 0.93, y * 0.93, 15)) for x, y in ring]
    for i in range(len(ring)):
        j = (i + 1) % len(ring)
        bm.faces.new([bottom[i], bottom[j], top[j], top[i]])
    bm.faces.new(top)
    bm.faces.new(list(reversed(bottom)))
    bm.to_mesh(me)
    bm.free()
    sk = link(bpy.data.objects.new('skirt', me), MAT['plastic'])
    sk.rotation_euler = (math.radians(90), 0, 0)
    sk.location = (0, 0, 0)
    m = sk.modifiers.new('sub', 'SUBSURF')
    m.levels = 1
    b = sk.modifiers.new('bev', 'BEVEL')
    b.width = 1.2
    b.segments = 3
    b.limit_method = 'ANGLE'
    for f in me.polygons:
        f.use_smooth = True
    # the brushed aluminium cap with a rounded rim
    cap = cylinder('cap', Vector((0, -17, 0)), cap_r, 5, 'y', MAT['alu'], seg=96, bevel=1.4)
    cu = bpy.data.materials['alu']

    def rings(nt, sock):
        mp = texcoord_mapping(nt, (1, 1, 1))
        w = nt.nodes.new('ShaderNodeTexWave')
        w.wave_type = 'RINGS'
        w.rings_direction = 'Y'
        w.inputs['Scale'].default_value = 3.2
        w.inputs['Distortion'].default_value = 2.0
        w.inputs['Detail'].default_value = 3.0
        nt.links.new(mp.outputs['Vector'], w.inputs['Vector'])
        nt.links.new(w.outputs['Fac'], sock)
    if 'Bump' not in [n.bl_idname[-4:] for n in cu.node_tree.nodes]:
        bump_from(cu, rings, 0.12, 0.2)
    # a dished top
    d = cylinder('dish', Vector((0, -20, 0)), cap_r - 6, 1.4, 'y', MAT['alu'], seg=64)
    # a thin gold ring where the cap meets the skirt
    cylinder('gold', Vector((0, -15.6, 0)), cap_r + 1.2, 1.2, 'y', MAT['gold'], seg=96)


def build_toggle(angle_deg):
    init_mats()
    cylinder('washer', Vector((0, -2.4, 0)), 15, 2, 'y', MAT['alu'], seg=48, bevel=0.5)
    cylinder('nut', Vector((0, -5, 0)), 11, 4, 'y', MAT['chrome'], seg=6)
    cylinder('collar', Vector((0, -9, 0)), 6, 6, 'y', MAT['chrome'], seg=32)
    holder = bpy.data.objects.new('lever', None)
    bpy.context.scene.collection.objects.link(holder)
    holder.location = Vector((0, -10, 0))
    holder.rotation_euler = (math.radians(angle_deg), 0, 0)   # 30: lever up, leaning towards the viewer; 150: lever down
    lever = cylinder('stem', Vector((0, 0, 0)), 2.6, 38, 'z', MAT['chrome'], seg=24)
    lever.location = Vector((0, 0, 19))
    lever.parent = holder
    ball = sphere('tip', Vector((0, 0, 40)), 6.2, MAT['chrome'])
    ball.parent = holder


def render(path, rw, rh, samples):
    scene.render.filepath = path
    setup_render(samples)
    bpy.ops.render.render(write_still=True)


samples = (24, 96, 256)[Q]
scale = (1, 2, 2)[Q]

# 1. the head
clear()
build_head()
lighting(KEY_DIR)
camera(W / 2, H / 2, W, W * scale, H * scale)
render(os.path.join(OUT, 'amp_head.png'), W * scale, H * scale, samples)

# 2. the knob (no pointer: the app draws that, turning with the value), 72 x 72 design pixels, at three pixels to one
for suffix, ang in (('', None),):
    clear()
    build_knob()
    lighting(KEY_DIR)
    camera(0, 0, 76, 76 * 3 if Q else 76, 76 * 3 if Q else 76)
    cam = scene.camera
    cam.location = (0, -4000, 0)
    render(os.path.join(OUT, 'amp_knob.png'), 228, 228, samples)

# 3. the channel switch, lever up and down, 80 x 110
for name, ang in (('up', 30), ('down', 150)):
    clear()
    build_toggle(ang)
    lighting(KEY_DIR)
    camera(0, 0, 110, 110 * 3 if Q else 110, 110 * 3 if Q else 110)
    scene.camera.location = (0, -4000, 0)
    render(os.path.join(OUT, 'amp_toggle_%s.png' % name), 330, 330, samples)

print('rendered to', OUT)
