# A model sheet: one pedal built as a real object (deep die-cast case, side jacks, threaded bushings, hex nuts, plungers with caps,
# jewel lamps, knobs standing on their bushings), photographed from above and to the side. Run with PEDAL_STUDY=1.
BOX_D = 112.0
_studio = studio


def hide_casters():
    for o in list(bpy.data.objects):
        if o.name.startswith('caster'):
            bpy.data.objects.remove(o, do_unlink=True)


def moved(fn, dx, dy, dz, f=1.0):
    """Build something around the origin with fn, then scale it by f and put it at world (dx, dy, dz)."""
    before = set(bpy.data.objects)
    fn()
    for o in set(bpy.data.objects) - before:
        o.location = o.location * f + Vector((dx, dy, dz))
        o.scale = o.scale * f
        if o.type == 'LIGHT':
            bpy.data.objects.remove(o, do_unlink=True)


def knob3d(kind, kx, ky, kd, zface, ang_deg, ink):
    global studio
    studio = lambda *a, **k: None
    try:
        moved(lambda: knob_sprite(kind), kx, zface - 0.2, -ky, f=kd / 56.0)
    finally:
        studio = _studio
    top = {'rubber': 15.5, 'dome': 14.0, 'ivory': 16.5, 'chrome': 13.0}[kind] * kd / 56.0
    a = math.radians(ang_deg)
    tick(kx, ky, kd * 0.22, a, ink, zface - top - 0.2, length=kd * 0.30, thick=max(1.6, kd * 0.045))


def foot3d(fx, fy, fs, zface):
    z = zface
    cylinder('fw', P(fx, fy, z - 0.7), fs * 0.56, 1.4, 'y', MAT['chrome'], seg=80, bevel=0.4)           # flat washer
    cylinder('nut', P(fx, fy, z - 5.4), fs * 0.50, 8.0, 'y', MAT['chrome'], seg=6, bevel=1.3)             # hex nut
    cylinder('nutw', P(fx, fy, z - 10.2), fs * 0.44, 1.6, 'y', MAT['alu'], seg=80, bevel=0.4)             # lock washer
    cylinder('bush', P(fx, fy, z - 17.5), fs * 0.34, 13.0, 'y', MAT['alu'], seg=80, bevel=0.5)            # threaded bushing
    for k in range(7):
        ring('thread', fx, fy, fs * 0.345, 0.55, MAT['dark'], z - 11.8 - k * 1.7)
    cylinder('plunger', P(fx, fy, z - 27.0), fs * 0.18, 9.0, 'y', MAT['chrome'], seg=48)                  # the plunger
    cap = brushed_metal('capalu', (0.80, 0.81, 0.83), rough=0.26, aniso=0.6, streak=0.12, direction='h', ao=False)
    cylinder('cap', P(fx, fy, z - 34.0), fs * 0.40, 10.0, 'y', cap, seg=96, bevel=2.2)                    # the cap
    sphere('capdome', P(fx, fy, z - 39.0), fs * 0.385, cap, scale=(1, 0.18, 1))
    ring('capgroove', fx, fy, fs * 0.40, 0.45, MAT['dark'], z - 31.0)


def jack3d(x, y, d, side):
    """A 1/4 inch jack on the side of the case: nut, barrel and the dark socket."""
    sgn = 1 if side == 'r' else -1
    cylinder('jn', Vector((x + sgn * 2.0, d, -y)), 11.5, 4.0, 'x', MAT['chrome'], seg=6, bevel=0.8)
    cylinder('jb', Vector((x + sgn * 9.0, d, -y)), 8.2, 10.0, 'x', MAT['alu'], seg=48, bevel=0.6)
    cylinder('jh', Vector((x + sgn * 14.2, d, -y)), 5.6, 1.2, 'x', MAT['dark'], seg=32)


def lamp3d(lx, ly, lr, zface, col):
    m = new_mat('jewel', col, rough=0.15)
    nt = m.node_tree; bs = nt.nodes['Principled BSDF']
    bs.inputs['Emission Color'].default_value = (*col, 1); bs.inputs['Emission Strength'].default_value = 2.5
    sphere('jewel', P(lx, ly, zface - 1.4), lr * 1.05, m, scale=(1, 0.75, 1))


def study(name, block):
    s = [p for p in PEDALS if p['block'] == block][0]
    clear()
    build_body(s)
    hide_casters()
    w, h = s['w'], s['h']
    zface = (-0.4 if not s.get('plate') else -3.2) - PLATE_RAISE.get(s['block'], 0.0)
    kinds = {0: 'rubber', 1: 'dome', 2: 'ivory', 3: 'chrome', 4: 'dome'}
    ink = new_mat('ptr', (0.95, 0.95, 0.95), rough=0.4)
    for i, (kx, ky, kd) in enumerate(s['knobs']):
        knob3d(kinds[s['knob']], kx, ky, kd, zface, -100 + 36 * i, ink)
    for key in ('foot', 'foot2'):
        if s.get(key):
            fx, fy, fs = s[key]
            foot3d(fx, fy, fs, zface)
    lamp3d(*s['lamp'], zface, s['led'])
    if s.get('lamp2'):
        lamp3d(*s['lamp2'], zface, s['led2'])
    # the sides: input and output jacks, a power socket on the top edge, and the seam where the base plate closes the case
    jack3d(w, h * 0.30, BOX_D * 0.5, 'r')
    jack3d(0, h * 0.30, BOX_D * 0.5, 'l')
    cylinder('dc', Vector((w * 0.5, BOX_D * 0.5, 2.0)), 7.0, 8.0, 'z' if False else 'y', MAT['dark'], seg=32).rotation_euler = (0, 0, 0)
    rbox('seam', -0.6, 0, w + 0.6, h, BOX_D - 16.0, BOX_D - 14.6, MAT['dark'], bevel=0.0)
    studio(w / 2, -h / 2, w, h)
    cam = bpy.data.cameras.new('c3'); cam.lens = 70; cam.sensor_width = 36; cam.clip_start = 10; cam.clip_end = 20000
    co = bpy.data.objects.new('c3', cam); bpy.context.scene.collection.objects.link(co)
    tgt = bpy.data.objects.new('t3', None); bpy.context.scene.collection.objects.link(tgt)
    tgt.location = (w * 0.5, BOX_D * 0.2, -h * 0.52)
    co.location = (w * 0.5 + 520, -1050, -h * 0.5 + 440)
    tr = co.constraints.new('TRACK_TO'); tr.target = tgt; tr.track_axis = 'TRACK_NEGATIVE_Z'; tr.up_axis = 'UP_Y'
    scene.camera = co
    scene.render.resolution_x = 1000; scene.render.resolution_y = 1100
    render_to(os.path.join(OUTDIR, name + '.png'), 1000, 1100)


for blk, nm in (('Delay', 'study_delay'), ('Reverb', 'study_reverb')):
    if want(blk):
        study(nm, blk)
print('study done')
