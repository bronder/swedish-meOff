"""
Renders the eight pedal bodies, the four knob sprites and the extra footswitches for shred-meOff (Blender, Cycles, headless):

    blender -b -P tools/pedal_art/render_pedals.py -- <absolute outFolder> [quality 0..2] [only,comma,list]

Same camera as the amp (it uses the amp script's helpers), lit as in a small photo studio: a key light from the top left, a big soft
reflector in front (so enamel, chrome and brushed metal pick up a real sheen), paint with orange peel, metal flake and worn edges,
screws, raised face plates, and the soft shadows the knobs and footswitches cast on the face (hidden stand-ins cast them: the app puts
the real knobs, lamps and footswitch caps on top, live, so they turn, light up and press). Original designs only.
"""
import bpy, bmesh, math, sys, os, json, random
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

SAMPLES = (24, 96, 220)[QUAL]
PX = (1, 2, 2)[QUAL]        # pixels per design unit for the bodies
random.seed(7)

KEY2 = (0.27, 0.82, -0.42)  # the key light's way: from the top left and front, steep enough for short soft shadows
CASE_STEP = True
BOX_D = 44.0                 # how deep the case is behind the face (the study renders a deeper one)
KNOB_H = {0: 15.0, 1: 13.0, 2: 12.0, 3: 15.0, 4: 13.0}   # how tall each knob type stands (for its shadow)


# ----------------------------------------------------------------------------------------------------------------------------
# materials
def _n(nt, kind, **kw):
    node = nt.nodes.new(kind)
    for k, v in kw.items():
        setattr(node, k, v)
    return node


def _math(nt, op, a=None, b=None, c=None):
    n = nt.nodes.new('ShaderNodeMath')
    n.operation = op
    for i, v in enumerate((a, b, c)):
        if v is None:
            continue
        if isinstance(v, (int, float)):
            n.inputs[i].default_value = v
        else:
            nt.links.new(v, n.inputs[i])
    return n


def paint(name, col, rough=0.22, metal=0.0, coat=1.0, coat_rough=0.04, peel=0.25, flake=0.0, flake_col=None, wear=0.0, under=(0.62, 0.62, 0.64),
          ao=True, smudge=0.07, stain=0.0, **kw):
    """A painted (or plated) surface: orange peel, metal flake, soft smudges in the gloss, darkening in the creases, and paint worn through to bare metal on the edges."""
    m = new_mat(name, col, rough=rough, metal=metal, Coat_Weight=coat, Coat_Roughness=coat_rough, **kw)
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    out = nt.nodes['Material Output']
    tc = _n(nt, 'ShaderNodeTexCoord')

    colour = None
    if flake > 0.0:
        mp = _n(nt, 'ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1.0, 1.0, 1.0)
        nt.links.new(tc.outputs['Object'], mp.inputs['Vector'])
        v = _n(nt, 'ShaderNodeTexVoronoi'); v.feature = 'F1'; v.inputs['Scale'].default_value = 3.2
        nt.links.new(mp.outputs['Vector'], v.inputs['Vector'])
        sep = _n(nt, 'ShaderNodeSeparateColor')
        nt.links.new(v.outputs['Color'], sep.inputs['Color'])
        ramp = _n(nt, 'ShaderNodeValToRGB')
        ramp.color_ramp.elements[0].position = 0.70
        ramp.color_ramp.elements[1].position = 0.80
        nt.links.new(sep.outputs['Red'], ramp.inputs['Fac'])
        fl = _n(nt, 'ShaderNodeMath'); fl.operation = 'MULTIPLY'; fl.inputs[1].default_value = flake
        nt.links.new(ramp.outputs['Color'], fl.inputs[0])
        mix = _n(nt, 'ShaderNodeMix'); mix.data_type = 'RGBA'
        fc = flake_col or tuple(min(1.0, c * 1.9 + 0.05) for c in col)
        mix.inputs[6].default_value = (*col, 1); mix.inputs[7].default_value = (*fc, 1)
        nt.links.new(fl.outputs['Value'], mix.inputs[0])
        colour = mix.outputs[2]
        met = _math(nt, 'MULTIPLY', fl.outputs['Value'], 0.9)
        nt.links.new(met.outputs['Value'], bsdf.inputs['Metallic'])

    if stain > 0.0:
        # age: a slow, blotchy darkening toward warm brown
        mp2 = _n(nt, 'ShaderNodeMapping'); mp2.inputs['Scale'].default_value = (1, 1, 1)
        nt.links.new(tc.outputs['Object'], mp2.inputs['Vector'])
        nz = _n(nt, 'ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 0.035; nz.inputs['Detail'].default_value = 5.0
        nt.links.new(mp2.outputs['Vector'], nz.inputs['Vector'])
        mx = _n(nt, 'ShaderNodeMix'); mx.data_type = 'RGBA'
        mx.inputs[6].default_value = (*col, 1)
        mx.inputs[7].default_value = (col[0] * 0.72, col[1] * 0.62, col[2] * 0.46, 1)
        sm = _math(nt, 'MULTIPLY', nz.outputs['Fac'], stain * 1.6)
        nt.links.new(sm.outputs['Value'], mx.inputs[0])
        if colour is not None:
            nt.links.new(colour, mx.inputs[6])
        colour = mx.outputs[2]

    if ao:
        a = _n(nt, 'ShaderNodeAmbientOcclusion'); a.samples = 12
        a.inputs['Distance'].default_value = 5.0
        if colour is not None:
            nt.links.new(colour, a.inputs['Color'])
        else:
            a.inputs['Color'].default_value = (*col, 1)
        nt.links.new(a.outputs['Color'], bsdf.inputs['Base Color'])
    elif colour is not None:
        nt.links.new(colour, bsdf.inputs['Base Color'])

    # the surface texture: orange peel, a little unevenness in the gloss (finger smudges)
    mp3 = _n(nt, 'ShaderNodeMapping'); mp3.inputs['Scale'].default_value = (1, 1, 1)
    nt.links.new(tc.outputs['Object'], mp3.inputs['Vector'])
    if peel > 0.0:
        pn = _n(nt, 'ShaderNodeTexNoise'); pn.inputs['Scale'].default_value = 1.7; pn.inputs['Detail'].default_value = 4.0
        nt.links.new(mp3.outputs['Vector'], pn.inputs['Vector'])
        bp = _n(nt, 'ShaderNodeBump'); bp.inputs['Strength'].default_value = peel; bp.inputs['Distance'].default_value = 0.25
        nt.links.new(pn.outputs['Fac'], bp.inputs['Height'])
        nt.links.new(bp.outputs['Normal'], bsdf.inputs['Normal'])
    if smudge > 0.0:
        sn = _n(nt, 'ShaderNodeTexNoise'); sn.inputs['Scale'].default_value = 0.05; sn.inputs['Detail'].default_value = 6.0
        nt.links.new(mp3.outputs['Vector'], sn.inputs['Vector'])
        r = _math(nt, 'MULTIPLY_ADD', sn.outputs['Fac'], smudge * 2.0, max(0.0, rough - smudge))
        nt.links.new(r.outputs['Value'], bsdf.inputs['Roughness'])

    if wear > 0.0:
        # paint worn through to bare metal where an edge is knocked: the bevel normal differs from the flat one at the rim, and a noise decides where it chipped
        bev = _n(nt, 'ShaderNodeBevel'); bev.samples = 10; bev.inputs['Radius'].default_value = 1.6
        geo = _n(nt, 'ShaderNodeNewGeometry')
        dot = _n(nt, 'ShaderNodeVectorMath'); dot.operation = 'DOT_PRODUCT'
        nt.links.new(bev.outputs['Normal'], dot.inputs[0]); nt.links.new(geo.outputs['Normal'], dot.inputs[1])
        inv = _math(nt, 'SUBTRACT', 1.0, dot.outputs['Value'])
        edge = _math(nt, 'MULTIPLY', inv.outputs['Value'], 60.0 * wear)
        cn = _n(nt, 'ShaderNodeTexNoise'); cn.inputs['Scale'].default_value = 0.45; cn.inputs['Detail'].default_value = 7.0
        nt.links.new(mp3.outputs['Vector'], cn.inputs['Vector'])
        cr = _n(nt, 'ShaderNodeValToRGB')
        cr.color_ramp.elements[0].position = 0.5; cr.color_ramp.elements[1].position = 0.56
        nt.links.new(cn.outputs['Fac'], cr.inputs['Fac'])
        chip = _math(nt, 'MULTIPLY', edge.outputs['Value'], cr.outputs['Color'])
        sharp = _n(nt, 'ShaderNodeValToRGB')
        sharp.color_ramp.elements[0].position = 0.08; sharp.color_ramp.elements[1].position = 0.2
        nt.links.new(chip.outputs['Value'], sharp.inputs['Fac'])
        bare = _n(nt, 'ShaderNodeBsdfPrincipled')
        bare.inputs['Base Color'].default_value = (*under, 1); bare.inputs['Metallic'].default_value = 1.0; bare.inputs['Roughness'].default_value = 0.38
        mixs = _n(nt, 'ShaderNodeMixShader')
        nt.links.new(sharp.outputs['Color'], mixs.inputs[0])
        nt.links.new(bsdf.outputs['BSDF'], mixs.inputs[1])
        nt.links.new(bare.outputs['BSDF'], mixs.inputs[2])
        nt.links.new(mixs.outputs['Shader'], out.inputs['Surface'])
    return m


def brushed_metal(name, col, rough=0.3, aniso=0.8, streak=0.55, direction='v', wear=0.0, ao=True):
    m = new_mat(name, col, rough=rough, metal=1.0, Anisotropic=aniso)
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    tc = _n(nt, 'ShaderNodeTexCoord')
    mp = _n(nt, 'ShaderNodeMapping')
    mp.inputs['Scale'].default_value = (0.9, 1.0, 0.004) if direction == 'v' else (0.004, 1.0, 0.9)
    nt.links.new(tc.outputs['Object'], mp.inputs['Vector'])
    n1 = _n(nt, 'ShaderNodeTexNoise'); n1.inputs['Scale'].default_value = 1.0; n1.inputs['Detail'].default_value = 9.0
    nt.links.new(mp.outputs['Vector'], n1.inputs['Vector'])
    bp = _n(nt, 'ShaderNodeBump'); bp.inputs['Strength'].default_value = streak; bp.inputs['Distance'].default_value = 0.3
    nt.links.new(n1.outputs['Fac'], bp.inputs['Height'])
    nt.links.new(bp.outputs['Normal'], bsdf.inputs['Normal'])
    mp2 = _n(nt, 'ShaderNodeMapping'); mp2.inputs['Scale'].default_value = (1, 1, 1)
    nt.links.new(tc.outputs['Object'], mp2.inputs['Vector'])
    sn = _n(nt, 'ShaderNodeTexNoise'); sn.inputs['Scale'].default_value = 0.04; sn.inputs['Detail'].default_value = 5.0
    nt.links.new(mp2.outputs['Vector'], sn.inputs['Vector'])
    r = _math(nt, 'MULTIPLY_ADD', sn.outputs['Fac'], 0.16, rough - 0.08)
    nt.links.new(r.outputs['Value'], bsdf.inputs['Roughness'])
    if ao:
        a = _n(nt, 'ShaderNodeAmbientOcclusion'); a.samples = 12; a.inputs['Distance'].default_value = 5.0
        a.inputs['Color'].default_value = (*col, 1)
        nt.links.new(a.outputs['Color'], bsdf.inputs['Base Color'])
    return m


def mat_for(kind, col, s=None):
    s = s or {}
    wear = s.get('wear', 0.0)
    if kind == 'enamel':
        return paint('enamel', col, rough=0.18, coat=1.0, coat_rough=0.03, peel=s.get('peel', 0.3), flake=s.get('flake', 0.0), wear=wear)
    if kind == 'matte':
        m = paint('matte', col, rough=0.58, coat=0.0, peel=0.0, wear=wear, smudge=0.05)
        nt = m.node_tree
        bsdf = nt.nodes['Principled BSDF']
        tc = _n(nt, 'ShaderNodeTexCoord')
        mp = _n(nt, 'ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1, 1, 1)
        nt.links.new(tc.outputs['Object'], mp.inputs['Vector'])
        # a wrinkle-coat finish: a fine crinkle, and a coarser one over it
        v = _n(nt, 'ShaderNodeTexVoronoi'); v.feature = 'DISTANCE_TO_EDGE'; v.inputs['Scale'].default_value = 1.4
        nt.links.new(mp.outputs['Vector'], v.inputs['Vector'])
        nz = _n(nt, 'ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 2.6; nz.inputs['Detail'].default_value = 8.0
        nt.links.new(mp.outputs['Vector'], nz.inputs['Vector'])
        add = _math(nt, 'ADD', v.outputs['Distance'], nz.outputs['Fac'])
        bp = _n(nt, 'ShaderNodeBump'); bp.inputs['Strength'].default_value = 0.85; bp.inputs['Distance'].default_value = 0.5
        nt.links.new(add.outputs['Value'], bp.inputs['Height'])
        nt.links.new(bp.outputs['Normal'], bsdf.inputs['Normal'])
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
        return brushed_metal('brushed', col, rough=0.3, aniso=0.85, streak=0.6)
    if kind == 'satin':
        # a powder-coated steel box: satin black, a fine grain, a little bare steel on the corners
        m = paint('satin', col, rough=0.46, metal=0.0, coat=0.12, coat_rough=0.3, peel=0.0, wear=wear, smudge=0.06)
        nt = m.node_tree
        bsdf = nt.nodes['Principled BSDF']
        tc = _n(nt, 'ShaderNodeTexCoord')
        mp = _n(nt, 'ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1, 1, 1)
        nt.links.new(tc.outputs['Object'], mp.inputs['Vector'])
        nz = _n(nt, 'ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 60.0; nz.inputs['Detail'].default_value = 5.0
        nt.links.new(mp.outputs['Vector'], nz.inputs['Vector'])
        bp = _n(nt, 'ShaderNodeBump'); bp.inputs['Strength'].default_value = 0.35; bp.inputs['Distance'].default_value = 0.3
        nt.links.new(nz.outputs['Fac'], bp.inputs['Height'])
        nt.links.new(bp.outputs['Normal'], bsdf.inputs['Normal'])
        return m
    if kind == 'chrome':
        return paint('pchrome', col, rough=0.1, metal=1.0, coat=0.0, peel=0.0, smudge=0.05)
    return new_mat('plain', col, rough=0.4)


MATS = {}
PLATE_RAISE = {'Comp': 1.2, 'Drive': 1.4, 'Mod': 1.2, 'Reverb': 1.3, 'Flanger': 1.2}   # the raised face plates (see decorate): printing and hardware sit on top of them


def init_pedal_mats():
    init_mats()
    MAT['chrome'] = paint('chrome', (0.84, 0.85, 0.87), rough=0.12, metal=1.0, coat=0.0, peel=0.0, smudge=0.05, ao=False)
    MAT['alu'] = brushed_metal('alu', (0.78, 0.79, 0.81), rough=0.34, aniso=0.7, streak=0.2, ao=False)
    MAT['dark'] = new_mat('dark', (0.003, 0.003, 0.004), rough=0.8)
    MAT['rubber'] = paint('rubber', (0.012, 0.012, 0.013), rough=0.62, coat=0.0, peel=0.0, smudge=0.08, ao=False)
    MAT['plastic'] = paint('plastic', (0.016, 0.016, 0.018), rough=0.3, coat=0.5, coat_rough=0.08, peel=0.0, smudge=0.05, ao=False)
    MAT['brass'] = paint('brass', (0.86, 0.64, 0.26), rough=0.3, metal=1.0, coat=0.0, peel=0.0, smudge=0.06, ao=False)
    MAT['blackoxide'] = paint('blackoxide', (0.02, 0.02, 0.022), rough=0.35, metal=1.0, coat=0.0, peel=0.0, ao=False)


# ----------------------------------------------------------------------------------------------------------------------------
# the studio
def studio(cx, cz, w, h, reflector=True, sun_e=3.6, fill_e=2.2e6, world_e=1.4):
    """Key light from the top left, a world that is bright above and dark below, and a big gradient reflector behind the camera that only shows in reflections."""
    sun = bpy.data.lights.new('key', 'SUN')
    sun.energy = sun_e
    sun.angle = math.radians(11)
    o = bpy.data.objects.new('key', sun)
    bpy.context.scene.collection.objects.link(o)
    o.rotation_euler = Vector(KEY2).to_track_quat('-Z', 'Y').to_euler()
    fill = bpy.data.lights.new('fill', 'AREA')
    fill.energy = fill_e
    fill.size = 1800
    fo = bpy.data.objects.new('fill', fill)
    bpy.context.scene.collection.objects.link(fo)
    fo.location = (cx + 500, -2600, cz - 500)
    fo.rotation_euler = (math.radians(90), 0, 0)

    wd = bpy.data.worlds.new('w')
    wd.use_nodes = True
    nt = wd.node_tree
    bg = nt.nodes['Background']
    tc = _n(nt, 'ShaderNodeTexCoord')
    sep = _n(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(tc.outputs['Generated'], sep.inputs['Vector'])
    up = _math(nt, 'MULTIPLY', sep.outputs['Z'], 0.6)
    fr = _math(nt, 'MULTIPLY', sep.outputs['Y'], -0.4)
    t = _math(nt, 'ADD', up.outputs['Value'], fr.outputs['Value'])
    t2 = _math(nt, 'MULTIPLY_ADD', t.outputs['Value'], 0.5, 0.5)
    ramp = _n(nt, 'ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].position = 0.2; ramp.color_ramp.elements[0].color = (0.03, 0.03, 0.035, 1)
    ramp.color_ramp.elements[1].position = 0.95; ramp.color_ramp.elements[1].color = (1.0, 0.97, 0.92, 1)
    nt.links.new(t2.outputs['Value'], ramp.inputs['Fac'])
    nt.links.new(ramp.outputs['Color'], bg.inputs['Color'])
    bg.inputs['Strength'].default_value = world_e
    scene.world = wd
    if not reflector:
        return

    # the reflector: positions are world coordinates (x right, z up), u runs from the top left (0) to the bottom right (1)
    me = bpy.data.meshes.new('refl')
    bm = bmesh.new()
    R = 700.0
    ys = -1800.0
    vs = [bm.verts.new((cx - w / 2 - R, ys, cz + h / 2 + R)), bm.verts.new((cx + w / 2 + R, ys, cz + h / 2 + R)),
          bm.verts.new((cx + w / 2 + R, ys, cz - h / 2 - R)), bm.verts.new((cx - w / 2 - R, ys, cz - h / 2 - R))]
    bm.faces.new(vs)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new('refl', me)
    bpy.context.scene.collection.objects.link(ob)
    ob.visible_camera = False
    mat = bpy.data.materials.new('refl')
    mat.use_nodes = True
    mt = mat.node_tree
    for n in list(mt.nodes):
        if n.bl_idname != 'ShaderNodeOutputMaterial':
            mt.nodes.remove(n)
    outn = mt.nodes['Material Output']
    geo = _n(mt, 'ShaderNodeNewGeometry')
    sp = _n(mt, 'ShaderNodeSeparateXYZ')
    mt.links.new(geo.outputs['Position'], sp.inputs['Vector'])
    ux = _math(mt, 'MULTIPLY_ADD', sp.outputs['X'], 1.0 / w, 0.5 - cx / w)           # 0..1 across the pedal
    uz = _math(mt, 'MULTIPLY_ADD', sp.outputs['Z'], -1.0 / h, 0.5 + cz / h)           # 0 top .. 1 bottom
    ux2 = _math(mt, 'MULTIPLY', ux.outputs['Value'], 0.45)
    uz2 = _math(mt, 'MULTIPLY', uz.outputs['Value'], 0.55)
    u = _math(mt, 'ADD', ux2.outputs['Value'], uz2.outputs['Value'])
    rp = _n(mt, 'ShaderNodeValToRGB')
    cols = [(0.0, 2.2), (0.35, 1.0), (0.7, 0.3), (1.0, 0.1)]
    rp.color_ramp.elements.remove(rp.color_ramp.elements[1])
    rp.color_ramp.elements[0].position = cols[0][0]; rp.color_ramp.elements[0].color = (cols[0][1],) * 3 + (1,)
    rp.color_ramp.elements[0].color = (1, 1, 1, 1)
    e = rp.color_ramp.elements.new(cols[1][0]); e.color = (0.46, 0.46, 0.46, 1)
    e = rp.color_ramp.elements.new(cols[2][0]); e.color = (0.14, 0.14, 0.14, 1)
    e = rp.color_ramp.elements.new(cols[3][0]); e.color = (0.05, 0.05, 0.05, 1)
    mt.links.new(u.outputs['Value'], rp.inputs['Fac'])
    # a soft diagonal bar of light across it: the window the pedal is photographed under
    d1 = _math(mt, 'SUBTRACT', u.outputs['Value'], 0.2)
    sq = _math(mt, 'MULTIPLY', d1.outputs['Value'], d1.outputs['Value'])
    ex = _math(mt, 'MULTIPLY', sq.outputs['Value'], -260.0)
    bar = _math(mt, 'POWER', 2.718, ex.outputs['Value'])
    barw = _math(mt, 'MULTIPLY', bar.outputs['Value'], 1.7)
    tot = _math(mt, 'MULTIPLY_ADD', rp.outputs['Color'], 2.2, barw.outputs['Value'])
    em = _n(mt, 'ShaderNodeEmission')
    mt.links.new(tot.outputs['Value'], em.inputs['Strength'])
    mt.links.new(em.outputs['Emission'], outn.inputs['Surface'])
    ob.data.materials.append(mat)


def caster(x, y, r, height, seg=40):
    """A stand-in for a knob or a footswitch cap: invisible to the camera, but it casts its shadow on the face."""
    o = cylinder('caster', P(x, y, -height / 2 - 0.2), r, height, 'y', MAT['dark'], seg=seg)
    o.visible_camera = False
    return o


# ----------------------------------------------------------------------------------------------------------------------------
# details
def ring(name, x, y, major, minor, mat, depth=-1.0):
    return torus(name, P(x, y, depth), major, minor, 'y', mat)


def tick(cx, cy, R, ang, mat, depth, length=5.0, thick=1.4):
    px, py = cx + R * math.sin(ang), cy - R * math.cos(ang)
    o = rbox('tick', px - thick / 2, py - length / 2, px + thick / 2, py + length / 2, depth - 0.3, depth, mat)
    o.rotation_euler = (0, ang, 0)      # about the depth axis, so the tick points along the radius (checked in the first render)
    return o


def spun(o, deg):
    o.rotation_euler = (o.rotation_euler[0], math.radians(deg), o.rotation_euler[2])
    return o


def screw(x, y, r, kind='phillips', mat=None, depth=-0.4):
    """A countersunk-looking screw: a chamfered head in a dark seat, with its recess cut dark. The angle of the recess differs a little from screw to screw, as it does by hand."""
    mat = mat or MAT['chrome']
    cylinder('seat', P(x, y, depth + 0.2), r + 1.1, 0.8, 'y', MAT['dark'], seg=32)
    cylinder('head', P(x, y, depth - 1.0), r, 2.0, 'y', mat, seg=40, bevel=0.55)
    ang = random.uniform(-40, 40)
    if kind == 'phillips':
        for a in (0, 90):
            o = rbox('recess', x - r * 0.12, y - r * 0.68, x + r * 0.12, y + r * 0.68, depth - 2.3, depth - 1.7, MAT['dark'])
            o.rotation_euler = (0, math.radians(ang + a), 0)
            o.location = P(x, y, depth - 2.0)
    elif kind == 'slot':
        o = rbox('slot', x - r * 0.14, y - r * 0.8, x + r * 0.14, y + r * 0.8, depth - 2.3, depth - 1.7, MAT['dark'])
        o.rotation_euler = (0, math.radians(ang), 0)
        o.location = P(x, y, depth - 2.0)
    else:   # hex socket
        cylinder('recess', P(x, y, depth - 2.1), r * 0.46, 0.6, 'y', MAT['dark'], seg=6)


def rivet(x, y, r, mat=None, depth=-0.4):
    cylinder('rivet', P(x, y, depth - 0.9), r, 1.8, 'y', mat or MAT['brass'], seg=32, bevel=0.5)
    sphere('rivetdome', P(x - r * 0.15, y - r * 0.15, depth - 1.6), r * 0.55, mat or MAT['brass'], scale=(1, 0.3, 1))


def printed_frame(x0, y0, x1, y1, ink, thick=1.1, depth=-0.4, gap=0.0):
    for (a, b, c, d) in [(x0, y0, x1, y0), (x0, y1, x1, y1), (x0, y0, x0, y1), (x1, y0, x1, y1)]:
        line(a, b, c, d, thick, ink, depth=depth, h=0.35)


def plate(x0, y0, x1, y1, mat, bevel=2.0, raise_=1.3, depth=0.0):
    """A face plate standing a little proud of the box: its edge catches the light."""
    return rbox('plate', x0, y0, x1, y1, depth - raise_, depth + 6, mat, bevel=bevel, seg=5)


def inset_text(body, x, y, size, ink, depth=-0.5, font='Archivo-Bold.ttf', tracking=1.15):
    return text(body, x, y, size, ink, depth=depth, font=font, extrude=0.18, tracking=tracking)


def decorate(s, body_m, ink, w, h, zface):
    """What makes each pedal its own: plates, screws, rivets, printed rules."""
    b = s['block']
    if b == 'Gate':
        for (sx, sy) in [(11, 11), (w - 11, 11), (11, h - 11), (w - 11, h - 11)]:
            screw(sx, sy, 3.6, 'hex', MAT['blackoxide'])
    elif b == 'Comp':
        plate(6, 6, w - 6, h - 20, body_m, bevel=3.0, raise_=1.2)
        for (sx, sy) in [(15, 15), (w - 15, 15)]:
            screw(sx, sy, 3.7, 'phillips', MAT['chrome'], depth=-1.6)
        rbox('chromebar', 20, 62, w - 20, 64.4, -2.6, 1.0, MAT['chrome'], bevel=0.9, seg=3)
    elif b == 'Boost':
        for (sx, sy) in [(15, 15), (w - 15, 15), (15, h - 15), (w - 15, h - 15)]:
            screw(sx, sy, 4.0, 'phillips', MAT['blackoxide'])
        rbox('engr', 18, 242, w - 18, 243.3, -0.9, 0.5, MAT['dark'], bevel=0.3)
    elif b == 'Drive':
        plate(8, 8, w - 8, h - 22, body_m, bevel=3.2, raise_=1.4)
        for (sx, sy) in [(18, 18), (w - 18, h - 38)]:
            screw(sx, sy, 3.9, 'phillips', MAT['chrome'], depth=-1.8)
        rbox('stripe', 24, 82, w - 24, 84, -2.8, 1.0, MAT['rubber'], bevel=0.8, seg=3)
    elif b == 'Mod':
        plate(7, 7, w - 7, h - 21, body_m, bevel=3.0, raise_=1.2)
        for (sx, sy) in [(18, 18), (w - 18, 18)]:
            screw(sx, sy, 3.8, 'hex', MAT['chrome'], depth=-1.6)
        for yy in (60, 66):
            rbox('pipe', 22, yy, w - 22, yy + 1.5, -3.0, 1.0, MAT['chrome'], bevel=0.7, seg=3)
    elif b == 'Chorus':
        for (sx, sy) in [(w / 2 - 22, h - 15), (w / 2 + 22, h - 15)]:
            screw(sx, sy, 3.4, 'hex', MAT['chrome'], depth=-0.8)
        line(24, 62, w - 24, 62, 1.1, ink, depth=-0.6, h=0.3)
    elif b == 'Flanger':
        plate(7, 7, w - 7, h - 21, body_m, bevel=3.0, raise_=1.2)
        for (sx, sy) in [(19, 19), (w - 19, 19), (19, h - 40), (w - 19, h - 40)]:
            screw(sx, sy, 3.8, 'phillips', MAT['chrome'], depth=-1.6)
        for yy in (72, 77):
            rbox('pipe', 24, yy, w - 24, yy + 1.2, -3.0, 1.0, MAT['brass'], bevel=0.6, seg=3)
    elif b == 'Trem':
        for (sx, sy) in [(27, 27), (w - 27, 27), (27, h - 27), (w - 27, h - 27)]:
            rivet(sx, sy, 3.6, MAT['brass'], depth=-3.0)
        printed_frame(24, 24, w - 24, h - 24, ink, thick=1.0, depth=-3.4)
        printed_frame(28, 28, w - 28, h - 28, ink, thick=0.5, depth=-3.4)
        for yy in (66,):
            line(36, yy, w - 36, yy, 1.0, ink, depth=-3.4, h=0.3)
    elif b == 'Delay':
        for (sx, sy) in [(w / 2 - 24, h - 16), (w / 2 + 24, h - 16)]:
            screw(sx, sy, 3.4, 'hex', MAT['blackoxide'], depth=-0.4)
    elif b == 'Reverb':
        plate(7, 7, w - 7, h - 21, body_m, bevel=3.2, raise_=1.3)
        for (sx, sy) in [(20, 20), (w - 20, 20), (20, h - 40), (w - 20, h - 40)]:
            screw(sx, sy, 3.9, 'phillips', MAT['chrome'], depth=-1.7)


# ----------------------------------------------------------------------------------------------------------------------------
exec(open(os.path.join(here, 'pedal_modern.py')).read())


def decal(path, w, h, depth=-0.12):
    """A printed picture laid on the face: a plane with a transparent image on it, just in front of the paint."""
    me = bpy.data.meshes.new('decal')
    bm = bmesh.new()
    vs = [bm.verts.new(P(x, y, depth)) for (x, y) in ((0, 0), (w, 0), (w, h), (0, h))]
    f = bm.faces.new(vs)
    uv = bm.loops.layers.uv.new('uv')
    for loop, (u, v) in zip(f.loops, ((0, 1), (1, 1), (1, 0), (0, 0))):
        loop[uv].uv = (u, v)
    bm.to_mesh(me); bm.free()
    m = bpy.data.materials.new('decal'); m.use_nodes = True
    nt = m.node_tree; bsdf = nt.nodes['Principled BSDF']
    tex = nt.nodes.new('ShaderNodeTexImage'); tex.image = bpy.data.images.load(path); tex.image.alpha_mode = 'STRAIGHT'
    nt.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.45
    tr = nt.nodes.new('ShaderNodeBsdfTransparent')
    mix = nt.nodes.new('ShaderNodeMixShader')
    nt.links.new(tex.outputs['Alpha'], mix.inputs[0])
    nt.links.new(tr.outputs['BSDF'], mix.inputs[1])
    nt.links.new(bsdf.outputs['BSDF'], mix.inputs[2])
    nt.links.new(mix.outputs['Shader'], nt.nodes['Material Output'].inputs['Surface'])
    o = bpy.data.objects.new('decal', me)
    o.visible_shadow = False
    o.data.materials.append(m)
    bpy.context.collection.objects.link(o)
    return o


def build_body(s):
    if s.get('modern'):
        build_modern(s)
        return
    init_pedal_mats()
    w, h, r = s['w'], s['h'], s['radius']
    body_m = mat_for(s['finish'], s['color'], s)
    ink = new_mat('printed', s['label_ink'], rough=0.5)
    box = rbox('box', 0, 0, w, h, 4.0 if CASE_STEP else 0.0, BOX_D, body_m, bevel=r, seg=10)
    if CASE_STEP:
        # the casting: a second, smaller body stands proud of the first by a chamfered step, so the edge reads as thick metal from the front
        rbox('step', 8, 8, w - 8, h - 8, -0.2, 12, body_m, bevel=5.0, seg=3)
    if s.get('lip'):
        lm = mat_for('enamel' if s['finish'] == 'enamel' else s['finish'], s['lipcolor'], s)
        rbox('lip', 1.0, h - s['lip'], w - 1.0, h, -7.0, 40, lm, bevel=min(r, 9), seg=8)
        line(r, h - s['lip'] - 0.4, w - r, h - s['lip'] - 0.4, 1.2, MAT['dark'], depth=-0.4, h=0.3)   # the seam above the lip
    if s.get('plate'):
        x0, y0, x1, y1, pc = s['plate']
        rbox('plate', x0, y0, x1, y1, -3.0, 10, mat_for('enamel', pc, dict(stain=0.7)) if False else paint('plateenamel', pc, rough=0.24, coat=0.9, peel=0.12, stain=0.8, wear=0.45), bevel=3, seg=6)
    if s.get('screws'):
        for sx in (12, w - 12):
            for sy in (12, h - 12):
                screw(sx, sy, 4.4, 'slot', MAT['chrome'], depth=-3.2 if s.get('plate') else -0.4)
    if s.get('rule'):
        line(18, 46, w - 18, 46, 1.1, new_mat('rule', (0.9, 0.9, 0.92), rough=0.4), depth=-0.5, h=0.4)
    if s.get('stripes'):
        for yy in (80, 92):
            rbox('stripe', 24, yy - 0.9, w - 24, yy + 0.9, -2.2, 1.0, MAT['chrome'], bevel=0.8, seg=3)
    # the seat of each knob: a dark washer a little bigger than the knob, a polished bushing ring, and the printed scale round it
    zface = (-0.4 if not s.get('plate') else -3.2) - PLATE_RAISE.get(s['block'], 0.0)
    kh = KNOB_H.get(s['knob'], 14.0)
    for (kx, ky, kd) in s['knobs']:
        cylinder('washer', P(kx, ky, zface - 0.4), kd / 2 + 3.4, 1.2, 'y', MAT['dark'], seg=48)
        ring('bushing', kx, ky, kd / 2 + 3.1, 0.55, MAT['chrome'], zface - 1.0)
        n = 11
        for i in range(n):
            tick(kx, ky, kd / 2 + 7.0, -math.radians(135) + math.radians(270) * i / (n - 1), ink, zface, length=4.6 if i % 5 == 0 else 3.2)
        caster(kx, ky, kd / 2 * 0.97, kh)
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
    # the footswitches: a recessed well under each, a rim, and the threaded bushing; the cap is drawn live
    for key in ('foot', 'foot2'):
        if s.get(key):
            fx, fy, fs = s[key]
            cylinder('fwell', P(fx, fy, zface - 0.5), fs / 2 + 5.0, 1.6, 'y', MAT['dark'], seg=64)
            ring('frim', fx, fy, fs / 2 + 5.4, 1.8, MAT['chrome'], zface - 1.0)
            ring('frim2', fx, fy, fs / 2 + 2.6, 0.5, MAT['alu'], zface - 1.2)
            caster(fx, fy, fs / 2 * 0.96, 17.0, seg=48)
    if s.get('display'):
        x0, y0, x1, y1 = s['display']
        rbox('dframe', x0 - 5, y0 - 5, x1 + 5, y1 + 5, -3.0, 6, MAT['chrome'], bevel=2.4, seg=4)
        rbox('dglass', x0, y0, x1, y1, -3.7, 8, MAT['dark'], bevel=1.0)
        for (sx, sy) in [(x0 - 2, y0 - 2), (x1 + 2, y0 - 2), (x0 - 2, y1 + 2), (x1 + 2, y1 + 2)]:
            cylinder('dscrew', P(sx, sy, -4.4), 1.7, 1.2, 'y', MAT['blackoxide'], seg=16)
    if s.get('selector'):
        sx, sy = s['selector']
        rbox('slot', sx - 66, sy - 20, sx + 66, sy + 20, zface - 2.4, 4, MAT['chrome'], bevel=2.4, seg=4)
        rbox('slotwell', sx - 62, sy - 16, sx + 62, sy + 16, zface - 2.8, 6, MAT['dark'], bevel=1.2)
    decorate(s, body_m, ink, w, h, zface)


# ----------------------------------------------------------------------------------------------------------------------------
def toothed(name, r_out, r_in, teeth, z0, z1, mat, shrink=1.0):
    """A knurled cylinder: a ring of fine teeth, from depth z0 (back) to z1 (front, towards the viewer)."""
    me = bpy.data.meshes.new(name); bm = bmesh.new(); ringp = []
    for i in range(teeth * 2):
        a = 2 * math.pi * i / (teeth * 2); rr = r_out if i % 2 == 0 else r_in
        ringp.append((rr * math.cos(a), rr * math.sin(a)))
    b0 = [bm.verts.new((x, y, 0)) for x, y in ringp]; b1 = [bm.verts.new((x * shrink, y * shrink, z1 - z0)) for x, y in ringp]
    for i in range(len(ringp)):
        j = (i + 1) % len(ringp); bm.faces.new([b0[i], b0[j], b1[j], b1[i]])
    bm.faces.new(b1); bm.faces.new(list(reversed(b0))); bm.to_mesh(me); bm.free()
    o = link(bpy.data.objects.new(name, me), mat); o.rotation_euler = (math.radians(90), 0, 0)
    o.location = (0, -z0, 0)
    bv = o.modifiers.new('bev', 'BEVEL'); bv.width = 0.5; bv.segments = 2; bv.limit_method = 'ANGLE'
    for f in me.polygons: f.use_smooth = True
    return o


def spun_metal(name, col, rough=0.32, aniso=0.85):
    """Lathe-turned metal: the highlight is a bow-tie across the face, as on a real spun knob."""
    m = new_mat(name, col, rough=rough, metal=1.0, Anisotropic=aniso)
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    tg = _n(nt, 'ShaderNodeTangent'); tg.direction_type = 'RADIAL'; tg.axis = 'Y'
    nt.links.new(tg.outputs['Tangent'], bsdf.inputs['Tangent'])
    tc = _n(nt, 'ShaderNodeTexCoord')
    wv = _n(nt, 'ShaderNodeTexWave'); wv.wave_type = 'RINGS'; wv.rings_direction = 'Y'
    wv.inputs['Scale'].default_value = 9.0; wv.inputs['Distortion'].default_value = 0.8; wv.inputs['Detail'].default_value = 2.0
    nt.links.new(tc.outputs['Object'], wv.inputs['Vector'])
    bp = _n(nt, 'ShaderNodeBump'); bp.inputs['Strength'].default_value = 0.08; bp.inputs['Distance'].default_value = 0.1
    nt.links.new(wv.outputs['Fac'], bp.inputs['Height']); nt.links.new(bp.outputs['Normal'], bsdf.inputs['Normal'])
    return m


def knob_sprite(kind):
    init_pedal_mats()
    studio(0, 0, 80, 80, reflector=False, sun_e=2.4, fill_e=0.0, world_e=1.0)
    black = paint('knobblack', (0.014, 0.014, 0.016), rough=0.4, coat=0.25, coat_rough=0.2, peel=0.0, smudge=0.05, ao=False)
    if kind == 'rubber':
        # a black knurled knob with a rolled shoulder and a turned aluminium insert, a dark groove round it
        toothed('skirt', 29.0, 28.0, 60, 0, 12, black, shrink=0.97)
        cylinder('shoulder', Vector((0, -12.5, 0)), 26.2, 3.0, 'y', black, seg=96, bevel=1.5)
        cylinder('groove', Vector((0, -14.0, 0)), 19.4, 0.7, 'y', MAT['dark'], seg=96)
        cyl = cylinder('insert', Vector((0, -14.6, 0)), 18.0, 1.4, 'y', spun_metal('insertalu', (0.34, 0.35, 0.37), 0.36, 0.85), seg=96, bevel=0.5)
        sphere('insertdome', Vector((0, -15.2, 0)), 17.4, spun_metal('insertdome', (0.38, 0.39, 0.41), 0.34, 0.85), scale=(1, 0.06, 1))
    elif kind == 'dome':
        # a spun-aluminium knob: knurled skirt, a shallow dome with turned rings
        am = spun_metal('spunalu', (0.66, 0.67, 0.69), 0.34, 0.85)
        toothed('skirt', 29.0, 28.2, 66, 0, 9, am, shrink=0.98)
        sphere('dome', Vector((0, -9.0, 0)), 26.8, am, scale=(1, 0.26, 1))
        for rr, dd in ((9.0, 0.5), (18.0, 0.5)):
            ring('turned', 0, 0, rr, 0.2, MAT['dark'], -9.0 - 7.0 * (1 - (rr / 26.8) ** 2) ** 0.5 - 0.1)
        ring('chamfer', 0, 0, 27.6, 0.5, MAT['chrome'], -8.0)
    elif kind == 'ivory':
        # a cream bakelite knob: fine flutes, a dished top with a brass cap in a dark ring
        iv = paint('ivory', (0.62, 0.54, 0.38), rough=0.36, coat=0.35, coat_rough=0.12, peel=0.0, smudge=0.05, ao=False)
        nt = iv.node_tree
        bsdf = nt.nodes['Principled BSDF']
        tcn = _n(nt, 'ShaderNodeTexCoord'); mpn = _n(nt, 'ShaderNodeMapping'); mpn.inputs['Scale'].default_value = (1, 1, 1)
        nt.links.new(tcn.outputs['Object'], mpn.inputs['Vector'])
        vn = _n(nt, 'ShaderNodeTexVoronoi'); vn.inputs['Scale'].default_value = 1.2; vn.feature = 'F1'
        nt.links.new(mpn.outputs['Vector'], vn.inputs['Vector'])
        bp = _n(nt, 'ShaderNodeBump'); bp.inputs['Strength'].default_value = 0.05; bp.inputs['Distance'].default_value = 0.1
        nt.links.new(vn.outputs['Distance'], bp.inputs['Height']); nt.links.new(bp.outputs['Normal'], bsdf.inputs['Normal'])
        toothed('skirt', 29.0, 28.0, 24, 0, 13, iv, shrink=0.9)
        cylinder('shoulder', Vector((0, -12.0, 0)), 25.4, 2.4, 'y', iv, seg=96, bevel=1.1)
        sphere('dish', Vector((0, -14.2, 0)), 22.5, iv, scale=(1, 0.08, 1))
        ring('inring', 0, 0, 17.5, 0.55, MAT['dark'], -14.8)
        cylinder('cap', Vector((0, -16.2, 0)), 9.5, 1.8, 'y', MAT['brass'], seg=64, bevel=0.7)
    elif kind == 'chrome':
        # a polished chrome dome on a black collar
        cylinder('foot', Vector((0, -3, 0)), 29, 6, 'y', black, seg=96, bevel=1.0)
        cylinder('collar', Vector((0, -7.5, 0)), 28.2, 3.0, 'y', MAT['chrome'], seg=96, bevel=0.9)
        ch = paint('knobchrome', (0.74, 0.75, 0.78), rough=0.16, metal=1.0, coat=0.0, peel=0.0, smudge=0.02, ao=False)
        sphere('dome', Vector((0, -8.5, 0)), 27.4, ch, scale=(1, 0.55, 1))


def thread_rings(r0, r1, n, z, mat):
    for k in range(n):
        ring('thread', 0, 0, r0 + (r1 - r0) * k / max(1, n - 1), 0.3, mat, z)


def foot_sprite(kind):
    """The stomp switches: a hex nut on a threaded bushing, and a smooth domed cap in chrome, brushed aluminium or black."""
    init_pedal_mats()
    studio(0, 0, 90, 90, reflector=(kind == 'steel'), sun_e=2.6, fill_e=0.0, world_e=1.1)
    black = paint('stompblack', (0.012, 0.012, 0.014), rough=0.26, coat=0.7, coat_rough=0.06, peel=0.0, smudge=0.03, ao=False)
    if kind == 'hex':
        hexm = brushed_metal('hexnut', (0.8, 0.8, 0.82), rough=0.28, aniso=0.7, streak=0.3, direction='h', ao=False)
        cylinder('hex', Vector((0, -4, 0)), 36, 8, 'y', hexm, seg=6, bevel=1.6)
        cylinder('washer', Vector((0, -9.5, 0)), 29.5, 2.4, 'y', MAT['chrome'], seg=96, bevel=0.6)
        thread_rings(25.0, 28.0, 4, -11.0, MAT['dark'])
        cylinder('barrel', Vector((0, -17, 0)), 24, 12, 'y', MAT['chrome'], seg=96, bevel=1.2)
        sat = brushed_metal('stompcap', (0.74, 0.75, 0.77), rough=0.3, aniso=0.5, streak=0.15, ao=False)
        toothed('cap', 22.6, 21.6, 72, 19.0, 29.0, sat, shrink=0.97)
        sphere('capdome', Vector((0, -29.0, 0)), 20.6, sat, scale=(1, 0.2, 1))
        ring('capgroove', 0, 0, 14.5, 0.5, MAT['dark'], -31.6)
        cylinder('plungerneck', Vector((0, -20, 0)), 15.5, 2.0, 'y', MAT['dark'], seg=64)
    elif kind == 'steel':
        # a thin polished chrome nut with small points, round a dark gap; the smooth pale steel cap fills most of it, one soft gradient
        chm = paint('steelnut', (0.9, 0.91, 0.93), rough=0.08, metal=1.0, coat=0.0, peel=0.0, smudge=0.0, ao=False)
        cylinder('hex', Vector((0, -4, 0)), 31, 6, 'y', chm, seg=6, bevel=3.6)
        cylinder('ringbase', Vector((0, -8.5, 0)), 28.0, 3.0, 'y', chm, seg=96, bevel=1.6)
        cylinder('well', Vector((0, -9.7, 0)), 24.5, 1.0, 'y', MAT['dark'], seg=96)
        st = paint('steelcap', (0.50, 0.52, 0.55), rough=0.26, metal=1.0, coat=0.0, peel=0.0, smudge=0.0, ao=False)
        cylinder('cap', Vector((0, -13.0, 0)), 20.5, 7.0, 'y', st, seg=96, bevel=4.5)
        sphere('capdome', Vector((0, -16.0, 0)), 19.2, st, scale=(1, 0.18, 1))
    elif kind == 'black':
        cylinder('collar', Vector((0, -4, 0)), 33.5, 7, 'y', MAT['chrome'], seg=96, bevel=1.4)
        thread_rings(30.0, 31.6, 2, -8.0, MAT['dark'])
        cylinder('barrel', Vector((0, -13, 0)), 25.5, 13, 'y', MAT['chrome'], seg=96, bevel=1.2)
        toothed('cap', 24.4, 23.4, 80, 17.0, 27.0, black, shrink=0.97)
        sphere('capdome', Vector((0, -27.0, 0)), 22.4, black, scale=(1, 0.24, 1))
        ring('capgroove', 0, 0, 15.0, 0.45, MAT['alu'], -29.6)
        cylinder('plungerneck', Vector((0, -17.5, 0)), 17.0, 2.0, 'y', MAT['dark'], seg=64)
    else:   # chrome: the classic 3PDT stomp button
        hexm = paint('hexchrome', (0.82, 0.83, 0.85), rough=0.22, metal=1.0, coat=0.0, peel=0.0, smudge=0.02, ao=False)
        cylinder('hex', Vector((0, -4, 0)), 34, 7, 'y', hexm, seg=6, bevel=1.5)
        cylinder('washer', Vector((0, -9.5, 0)), 29, 2.6, 'y', MAT['chrome'], seg=96, bevel=0.7)
        cylinder('barrel', Vector((0, -17, 0)), 24.4, 13, 'y', MAT['chrome'], seg=96, bevel=1.4)
        ch = paint('stompchrome', (0.82, 0.83, 0.86), rough=0.1, metal=1.0, coat=0.0, peel=0.0, smudge=0.02, ao=False)
        toothed('cap', 22.4, 21.4, 72, 20.0, 29.5, ch, shrink=0.97)
        sphere('capdome', Vector((0, -29.5, 0)), 20.6, ch, scale=(1, 0.3, 1))
        ring('capgroove', 0, 0, 13.5, 0.5, MAT['dark'], -33.0)
        cylinder('plungerneck', Vector((0, -21, 0)), 15.0, 2.0, 'y', MAT['dark'], seg=64)


def render_to(path, rw, rh):
    scene.render.filepath = path
    setup_render(SAMPLES)
    scene.cycles.max_bounces = 8
    bpy.ops.render.render(write_still=True)


def want(name):
    return ONLY is None or name in ONLY


def render_all():
    os.makedirs(OUTDIR, exist_ok=True)
    for s in PEDALS:
        if not want(s['block']):
            continue
        clear()
        s = dict(s)
        if s.get('graphic'):
            s['graphic_path'] = os.path.join(OUTDIR, 'graphic_%s.png' % s['art'][6:])   # made by pedal_graphics.py before this runs
        build_body(s)
        studio(s['w'] / 2, -s['h'] / 2, s['w'], s['h'])
        camera(s['w'] / 2, s['h'] / 2, max(s['w'], s['h']), s['w'] * PX, s['h'] * PX)
        render_to(os.path.join(OUTDIR, s['art'] + '.png'), s['w'] * PX, s['h'] * PX)

    for kind in ('rubber', 'dome', 'ivory', 'chrome'):
        if not want('knobs'):
            break
        clear(); knob_sprite(kind)
        camera(0, 0, 76, 228, 228); scene.camera.location = (0, -4000, 0)
        render_to(os.path.join(OUTDIR, 'pk_%s.png' % kind), 228, 228)

    for kind in ('hex', 'black', 'chrome', 'steel'):
        if not want('foot'):
            break
        clear(); foot_sprite(kind)
        if kind == 'chrome':
            camera(0, 0, 109.5, 356, 356); scene.camera.location = (0, -4000, 0)
            render_to(os.path.join(OUTDIR, 'footswitch.png'), 356, 356)
        else:
            camera(0, 0, 80, 240, 240); scene.camera.location = (0, -4000, 0)
            render_to(os.path.join(OUTDIR, 'foot_%s.png' % kind), 240, 240)
    print('pedals done')


if os.environ.get('PEDAL_STUDY'):
    exec(open(os.path.join(here, 'pedal_study.py')).read())
else:
    render_all()
