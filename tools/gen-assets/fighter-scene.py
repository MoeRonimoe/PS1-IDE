# fighter-scene.py - renders the art of the fighting game template with Blender (Cycles):
#   * a 360 degree panorama band (1536 x 128, equirectangular, horizon in row 104) of a highland
#     at sunset: hills, mountains, a lake, conifers, distant standing stones and clouds
#   * the floor of the arena (256 x 256, top view of 10 x 10 m): stone slabs in rings, grass around
#
#   blender -b --factory-startup --python tools/gen-assets/fighter-scene.py -- <outdir> [samples]
#
# Writes <outdir>/pano_raw.png and <outdir>/floor_raw.png. tools/gen-assets/fighter-art.js turns them
# into the template's images (panorama rolled so that column 0 looks towards +y = game +z, and cut
# into two bands stacked on top of each other, see ps1lib/pano.h).
import bpy
import bmesh
import math
import os
import random
import sys
from mathutils import Vector, noise

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = os.path.abspath(argv[0] if argv else '.')
SAMPLES = int(argv[1]) if len(argv) > 1 else 96
os.makedirs(OUT, exist_ok=True)

PANO_W, PANO_H, HORIZON = 1536, 128, 104
SUN_AZ = math.radians(35)        # sun direction (Blender: 0 = +x, counter-clockwise), over the lake
SUN_EL = math.radians(2.3)
HAZE = (0.85, 0.36, 0.22)        # colour of the air towards the horizon

random.seed(7)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.view_settings.view_transform = 'AgX'
looks = [i.identifier for i in scene.view_settings.bl_rna.properties['look'].enum_items]
scene.view_settings.look = next((l for l in looks if 'High Contrast' in l and 'Medium' not in l), 'None')
scene.render.film_transparent = False


def material(name, color, rough=0.9, emission=None, strength=1.0):
    m = bpy.data.materials.new(name)
    if bpy.app.version < (5, 0, 0):
        m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value = (*color, 1)
    bsdf.inputs['Roughness'].default_value = rough
    if emission:
        bsdf.inputs['Emission Color'].default_value = (*emission, 1)
        bsdf.inputs['Emission Strength'].default_value = strength
    return m


def aerial(m, start=150.0, scale=4200.0, strength=1.0):
    """Mix the surface towards the haze colour with the distance to the camera (aerial perspective)."""
    nt = m.node_tree
    out = nt.nodes['Material Output']
    bsdf = nt.nodes.get('Principled BSDF')
    cam = nt.nodes.new('ShaderNodeCameraData')
    sub = nt.nodes.new('ShaderNodeMath'); sub.operation = 'SUBTRACT'; sub.inputs[1].default_value = start
    div = nt.nodes.new('ShaderNodeMath'); div.operation = 'DIVIDE'; div.inputs[1].default_value = scale
    neg = nt.nodes.new('ShaderNodeMath'); neg.operation = 'MULTIPLY'; neg.inputs[1].default_value = -1
    ex = nt.nodes.new('ShaderNodeMath'); ex.operation = 'EXPONENT'
    one = nt.nodes.new('ShaderNodeMath'); one.operation = 'SUBTRACT'; one.inputs[0].default_value = 1.0
    clamp = nt.nodes.new('ShaderNodeClamp')
    em = nt.nodes.new('ShaderNodeEmission'); em.inputs[0].default_value = (*HAZE, 1); em.inputs[1].default_value = strength
    mix = nt.nodes.new('ShaderNodeMixShader')
    L = nt.links
    L.new(cam.outputs['View Distance'], sub.inputs[0])
    L.new(sub.outputs[0], div.inputs[0])
    L.new(div.outputs[0], neg.inputs[0])
    L.new(neg.outputs[0], ex.inputs[0])
    L.new(ex.outputs[0], one.inputs[1])
    L.new(one.outputs[0], clamp.inputs[0])
    L.new(clamp.outputs[0], mix.inputs[0])
    L.new(bsdf.outputs[0], mix.inputs[1])
    L.new(em.outputs[0], mix.inputs[2])
    L.new(mix.outputs[0], out.inputs[0])
    return m


def link(obj):
    scene.collection.objects.link(obj)
    return obj


def mesh_object(name, verts, faces, mat):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(mat)
    return link(bpy.data.objects.new(name, me))


# ------------------------------------------------------------------ sky, sun
world = bpy.data.worlds.new('Abendhimmel')
scene.world = world
if bpy.app.version < (5, 0, 0):
    world.use_nodes = True
wn = world.node_tree
sky = wn.nodes.new('ShaderNodeTexSky')
sky.sky_type = 'MULTIPLE_SCATTERING' if bpy.app.version >= (5, 0, 0) else 'NISHITA'
sky.sun_elevation = SUN_EL
sky.sun_rotation = SUN_AZ
sky.altitude = 900
sky.air_density = 1.6
sky.aerosol_density = 2.2
sky.sun_intensity = 0.6
wn.links.new(sky.outputs[0], wn.nodes['Background'].inputs[0])
wn.nodes['Background'].inputs[1].default_value = 0.28

sun = bpy.data.lights.new('Sonne', 'SUN')
sun.energy = 2.2
sun.color = (1.0, 0.62, 0.38)
sun.angle = math.radians(2)
so = link(bpy.data.objects.new('Sonne', sun))
sd = Vector((math.cos(SUN_AZ) * math.cos(SUN_EL), math.sin(SUN_AZ) * math.cos(SUN_EL), math.sin(SUN_EL)))
so.rotation_euler = (-sd).to_track_quat('-Z', 'Y').to_euler()

# ------------------------------------------------------------------ terrain (rings around the arena)
LAKE_DIR = SUN_AZ               # the lake lies in a valley towards the setting sun
LAKE_DIST, LAKE_R, LAKE_Z = 1500.0, 650.0, -48.0


def angle_off(a, b):
    return abs((a - b + math.pi) % (2 * math.pi) - math.pi)


def height(x, y):
    r = math.hypot(x, y)
    a = math.atan2(y, x)
    p = Vector((x / 900.0, y / 900.0, 0.3))
    open_ = 1 - 0.9 * math.exp(-(angle_off(a, LAKE_DIR) / 0.5) ** 2)   # free view down to the lake
    h = noise.fractal(Vector((x / 160.0, y / 160.0, 1.7)), 0.6, 2.1, 4) * 9 * min(1.0, r / 120) * open_
    # mountain ranges far away, higher in some directions
    m = noise.ridged_multi_fractal(p, 0.9, 2.0, 5, 1.0, 2.0)
    ridge = max(0.0, min(1.0, (r - 700) / 900))
    range_ = 0.55 + 0.45 * math.sin(a * 2 + 1.3)
    gap = math.exp(-(angle_off(a, LAKE_DIR) / 0.45) ** 2)        # no mountains behind the lake
    h += ridge * ridge * m * 380 * range_ * (1 - 0.85 * gap)
    # the plateau falls off into the valley of the lake
    valley = max(0.0, min(1.0, (r - 250) / 500)) * math.exp(-(angle_off(a, LAKE_DIR) / 0.6) ** 2)
    h -= valley * 60
    return h


rings = [10 + (3000 - 10) * (i / 70) ** 2.2 for i in range(71)]
segs = 360
verts, faces = [], []
for r in rings:
    for s in range(segs):
        a = 2 * math.pi * s / segs
        x, y = r * math.cos(a), r * math.sin(a)
        verts.append((x, y, height(x, y)))
for i in range(len(rings) - 1):
    for s in range(segs):
        a0, a1 = i * segs + s, i * segs + (s + 1) % segs
        faces.append((a0, a1, a1 + segs, a0 + segs))

ground = material('Gelaende', (0.2, 0.2, 0.1))
gn = ground.node_tree
bsdf = gn.nodes['Principled BSDF']
# colour by height and slope: grass, heather, rock, snow
geo = gn.nodes.new('ShaderNodeNewGeometry')
sep = gn.nodes.new('ShaderNodeSeparateXYZ')
gn.links.new(geo.outputs['Position'], sep.inputs[0])
ramp = gn.nodes.new('ShaderNodeValToRGB')
cr = ramp.color_ramp
cr.elements[0].position = 0.0; cr.elements[0].color = (0.1, 0.12, 0.04, 1)
cr.elements[1].position = 0.08; cr.elements[1].color = (0.14, 0.1, 0.06, 1)
e = cr.elements.new(0.3); e.color = (0.12, 0.11, 0.12, 1)
e = cr.elements.new(0.62); e.color = (0.18, 0.17, 0.2, 1)
e = cr.elements.new(0.74); e.color = (0.8, 0.78, 0.85, 1)
mapr = gn.nodes.new('ShaderNodeMapRange')
mapr.inputs['From Min'].default_value = -5
mapr.inputs['From Max'].default_value = 480
gn.links.new(sep.outputs['Z'], mapr.inputs['Value'])
nz = gn.nodes.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 0.08
mixc = gn.nodes.new('ShaderNodeMath'); mixc.operation = 'MULTIPLY_ADD'
mixc.inputs[1].default_value = 0.12
gn.links.new(nz.outputs['Fac'], mixc.inputs[0])
gn.links.new(mapr.outputs['Result'], mixc.inputs[2])
gn.links.new(mixc.outputs[0], ramp.inputs['Fac'])
gn.links.new(ramp.outputs['Color'], bsdf.inputs['Base Color'])
aerial(ground)
mesh_object('Gelaende', verts, faces, ground)

# lake: a disc of water in the basin
water = material('Wasser', (0.02, 0.03, 0.05), rough=0.03)
wv, wf = [], []
cx, cy = math.cos(LAKE_DIR) * LAKE_DIST, math.sin(LAKE_DIR) * LAKE_DIST
wv.append((cx, cy, LAKE_Z))
for s in range(64):
    a = 2 * math.pi * s / 64
    wv.append((cx + math.cos(a) * LAKE_R * 1.6, cy + math.sin(a) * LAKE_R, LAKE_Z))
for s in range(64):
    wf.append((0, 1 + s, 1 + (s + 1) % 64))
aerial(water, start=400, scale=9000, strength=0.6)
mesh_object('See', wv, wf, water)

# conifers in a few groves
tree_mat = aerial(material('Nadelbaum', (0.02, 0.04, 0.02)))
tv, tf = [], []
for grove in range(9):
    ga = random.uniform(0, 2 * math.pi)
    while angle_off(ga, LAKE_DIR) < math.radians(40):
        ga = random.uniform(0, 2 * math.pi)
    gr = random.uniform(70, 420)
    for _ in range(random.randint(14, 40)):
        a = ga + random.uniform(-0.25, 0.25) * 120 / gr
        r = gr + random.uniform(-30, 30)
        x, y = r * math.cos(a), r * math.sin(a)
        h = height(x, y)
        if h < -6:
            continue
        th, tr = random.uniform(9, 18), random.uniform(2, 3.4)
        base = len(tv)
        tv.append((x, y, h + th))
        for k in range(6):
            b = 2 * math.pi * k / 6
            tv.append((x + math.cos(b) * tr, y + math.sin(b) * tr, h + 1.5))
        for k in range(6):
            tf.append((base, base + 1 + k, base + 1 + (k + 1) % 6))
mesh_object('Baeume', tv, tf, tree_mat)

# distant standing stones on a hill (they echo the arena)
stone_mat = aerial(material('Fernstein', (0.32, 0.3, 0.28)))
sv, sf = [], []
hx, hy = math.cos(math.radians(200)) * 160, math.sin(math.radians(200)) * 160
for k in range(9):
    a = 2 * math.pi * k / 9
    x, y = hx + math.cos(a) * 9, hy + math.sin(a) * 9
    h = height(x, y)
    w, d, t = 0.9, 0.6, random.uniform(2.6, 4.2)
    base = len(sv)
    for (dx, dy) in ((-w, -d), (w, -d), (w, d), (-w, d)):
        sv.append((x + dx, y + dy, h - 0.5))
    for (dx, dy) in ((-w, -d), (w, -d), (w, d), (-w, d)):
        sv.append((x + dx * 0.7, y + dy * 0.7, h + t))
    for q in ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)):
        sf.append(tuple(base + i for i in q))
mesh_object('Fernsteine', sv, sf, stone_mat)

# clouds: a high layer with holes, lit from below by the setting sun
cloud = bpy.data.materials.new('Wolken')
if bpy.app.version < (5, 0, 0):
    cloud.use_nodes = True
cn = cloud.node_tree
cn.nodes.remove(cn.nodes['Principled BSDF'])
tex = cn.nodes.new('ShaderNodeTexNoise')
tex.inputs['Scale'].default_value = 0.0011
tex.inputs['Detail'].default_value = 8
tex.inputs['Roughness'].default_value = 0.62
stretch = cn.nodes.new('ShaderNodeMapping')
stretch.inputs['Scale'].default_value = (1.0, 3.2, 1.0)
tc = cn.nodes.new('ShaderNodeTexCoord')
cn.links.new(tc.outputs['Object'], stretch.inputs[0])
cn.links.new(stretch.outputs[0], tex.inputs['Vector'])
cramp = cn.nodes.new('ShaderNodeValToRGB')
cramp.color_ramp.elements[0].position = 0.56
cramp.color_ramp.elements[1].position = 0.66
cn.links.new(tex.outputs['Fac'], cramp.inputs['Fac'])
emit = cn.nodes.new('ShaderNodeEmission')
emit.inputs[1].default_value = 1.1
# looking towards the sun the clouds glow golden, away from it they turn purple
geo2 = cn.nodes.new('ShaderNodeNewGeometry')
neg = cn.nodes.new('ShaderNodeVectorMath'); neg.operation = 'SCALE'; neg.inputs['Scale'].default_value = -1
dotp = cn.nodes.new('ShaderNodeVectorMath'); dotp.operation = 'DOT_PRODUCT'
dotp.inputs[1].default_value = (math.cos(SUN_AZ), math.sin(SUN_AZ), 0.0)
sunr = cn.nodes.new('ShaderNodeValToRGB')
sunr.color_ramp.elements[0].position = 0.0; sunr.color_ramp.elements[0].color = (0.35, 0.16, 0.3, 1)
e2 = sunr.color_ramp.elements.new(0.55); e2.color = (0.95, 0.32, 0.22, 1)
sunr.color_ramp.elements[1].position = 0.95; sunr.color_ramp.elements[1].color = (1.0, 0.72, 0.35, 1)
cn.links.new(geo2.outputs['Incoming'], neg.inputs[0])
cn.links.new(neg.outputs['Vector'], dotp.inputs[0])
cn.links.new(dotp.outputs['Value'], sunr.inputs['Fac'])
cn.links.new(sunr.outputs['Color'], emit.inputs[0])
transp = cn.nodes.new('ShaderNodeBsdfTransparent')
cmix = cn.nodes.new('ShaderNodeMixShader')
cn.links.new(cramp.outputs['Color'], cmix.inputs[0])
cn.links.new(transp.outputs[0], cmix.inputs[1])
cn.links.new(emit.outputs[0], cmix.inputs[2])
cn.links.new(cmix.outputs[0], cn.nodes['Material Output'].inputs[0])
cv = [(-9000, -9000, 1400), (9000, -9000, 1400), (9000, 9000, 1400), (-9000, 9000, 1400)]
mesh_object('Wolken', cv, [(0, 1, 2, 3)], cloud)

# ------------------------------------------------------------------ panorama camera
cd = bpy.data.cameras.new('Panorama')
cd.type = 'PANO'
cd.panorama_type = 'EQUIRECTANGULAR'
cd.latitude_max = math.radians(HORIZON * 360 / PANO_W)
cd.latitude_min = math.radians(-(PANO_H - HORIZON) * 360 / PANO_W)
cd.clip_end = 20000
cam = link(bpy.data.objects.new('Panorama', cd))
cam.location = (0, 0, 1.7)
cam.rotation_euler = (math.radians(90), 0, 0)        # image centre looks along +y
scene.camera = cam
scene.render.resolution_x, scene.render.resolution_y = PANO_W, PANO_H
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = 'PNG'
scene.render.image_settings.color_mode = 'RGB'
scene.render.filepath = os.path.join(OUT, 'pano_raw.png')
bpy.ops.render.render(write_still=True)
print('geschrieben', scene.render.filepath)

# ------------------------------------------------------------------ arena floor (top view)
for o in list(scene.collection.objects):
    o.hide_render = True
fl = bpy.data.worlds.new('Grau')
scene.world = fl
if bpy.app.version < (5, 0, 0):
    fl.use_nodes = True
fl.node_tree.nodes['Background'].inputs[0].default_value = (0.5, 0.5, 0.5, 1)
fl.node_tree.nodes['Background'].inputs[1].default_value = 0.55
key = bpy.data.lights.new('Licht', 'SUN')
key.energy = 2.0
key.angle = math.radians(25)
ko = link(bpy.data.objects.new('Licht', key))
ko.rotation_euler = (math.radians(35), 0, math.radians(-40))


grass = material('Gras', (0.2, 0.24, 0.09))
gnn = grass.node_tree
gb = gnn.nodes['Principled BSDF']
gnz = gnn.nodes.new('ShaderNodeTexNoise'); gnz.inputs['Scale'].default_value = 5.0; gnz.inputs['Detail'].default_value = 10
gnz.inputs['Roughness'].default_value = 0.7
gramp = gnn.nodes.new('ShaderNodeValToRGB')
gramp.color_ramp.elements[0].position = 0.3; gramp.color_ramp.elements[0].color = (0.07, 0.1, 0.03, 1)
ge = gramp.color_ramp.elements.new(0.55); ge.color = (0.14, 0.17, 0.05, 1)
gramp.color_ramp.elements[1].position = 0.75; gramp.color_ramp.elements[1].color = (0.24, 0.22, 0.09, 1)
gnn.links.new(gnz.outputs['Fac'], gramp.inputs['Fac'])
gnn.links.new(gramp.outputs['Color'], gb.inputs['Base Color'])
# grass outside the stone circle (a disc with a hole and ragged inner edge)
gv, gf = [], []
for s in range(96):
    a = 2 * math.pi * s / 96
    ri = 4.9 + noise.noise(Vector((math.cos(a) * 3, math.sin(a) * 3, 0.5))) * 0.3
    gv.append((math.cos(a) * ri, math.sin(a) * ri, 0.03))
    gv.append((math.cos(a) * 9, math.sin(a) * 9, 0.03))
for s in range(96):
    i, j = s * 2, ((s + 1) % 96) * 2
    gf.append((i, j, j + 1, i + 1))
mesh_object('Gras', gv, gf, grass)
# under the slabs: grass as well (gaps and missing slabs)
mesh_object('Grund', [(-6, -6, 0), (6, -6, 0), (6, 6, 0), (-6, 6, 0)], [(0, 1, 2, 3)], grass)

# stone slabs in rings, each with its own shade
bm = bmesh.new()
ring_def = [(0.0, 0.75, 1), (0.82, 1.75, 7), (1.82, 2.8, 12), (2.87, 3.85, 17), (3.92, 4.85, 22)]
slabs = []
for r0, r1, n in ring_def:
    off = random.uniform(0, 1)
    for k in range(n):
        if n == 1:
            pts = [(math.cos(a) * r1, math.sin(a) * r1) for a in [2 * math.pi * i / 10 for i in range(10)]]
        else:
            gap = 0.05 / ((r0 + r1) / 2)
            a0 = 2 * math.pi * (k + off) / n + gap
            a1 = 2 * math.pi * (k + 1 + off) / n - gap
            pts = []
            for t in range(4):
                a = a0 + (a1 - a0) * t / 3
                pts.append((math.cos(a) * r1, math.sin(a) * r1))
            for t in range(4):
                a = a1 - (a1 - a0) * t / 3
                pts.append((math.cos(a) * (r0 + 0.04), math.sin(a) * (r0 + 0.04)))
        if n > 1 and random.random() < 0.07:
            continue                                  # a slab is missing: grass grows there
        hgt = random.uniform(0.03, 0.1)
        # laid by hand: corners jitter a little, slabs tilt
        j = 0.035
        pts = [(x + random.uniform(-j, j), y + random.uniform(-j, j)) for x, y in pts]
        tilt = (random.uniform(-0.02, 0.02), random.uniform(-0.02, 0.02))
        top = [bm.verts.new((x, y, hgt + x * tilt[0] + y * tilt[1])) for x, y in pts]
        bot = [bm.verts.new((x * 1.01, y * 1.01, 0)) for x, y in pts]
        f = bm.faces.new(top)
        mi = random.randrange(4)
        f.material_index = mi
        for i in range(len(pts)):
            j = (i + 1) % len(pts)
            bm.faces.new((bot[i], bot[j], top[j], top[i])).material_index = mi
        slabs.append(f)
me = bpy.data.meshes.new('Platten')
bm.to_mesh(me)
bm.free()
for i, col in enumerate([(0.3, 0.29, 0.27), (0.25, 0.25, 0.24), (0.34, 0.31, 0.27), (0.22, 0.23, 0.21)]):
    sm = material('Stein%d' % i, col, rough=0.8)
    snt = sm.node_tree
    sb = snt.nodes['Principled BSDF']
    # weathered surface with moss in the cracks
    vz = snt.nodes.new('ShaderNodeTexNoise'); vz.inputs['Scale'].default_value = 7.0; vz.inputs['Detail'].default_value = 8
    mr = snt.nodes.new('ShaderNodeValToRGB')
    mr.color_ramp.elements[0].position = 0.35; mr.color_ramp.elements[0].color = (*[c * 0.75 for c in col], 1)
    mr.color_ramp.elements[1].position = 0.75; mr.color_ramp.elements[1].color = (*[min(1, c * 1.15) for c in col], 1)
    moss = snt.nodes.new('ShaderNodeTexNoise'); moss.inputs['Scale'].default_value = 2.2; moss.inputs['Detail'].default_value = 6
    mmr = snt.nodes.new('ShaderNodeValToRGB')
    mmr.color_ramp.elements[0].position = 0.5; mmr.color_ramp.elements[0].color = (0, 0, 0, 1)
    mmr.color_ramp.elements[1].position = 0.66; mmr.color_ramp.elements[1].color = (1, 1, 1, 1)
    mixm = snt.nodes.new('ShaderNodeMix'); mixm.data_type = 'RGBA'
    mixm.inputs['B'].default_value = (0.11, 0.15, 0.05, 1)
    snt.links.new(vz.outputs['Fac'], mr.inputs['Fac'])
    snt.links.new(moss.outputs['Fac'], mmr.inputs['Fac'])
    snt.links.new(mmr.outputs['Color'], mixm.inputs['Factor'])
    snt.links.new(mr.outputs['Color'], mixm.inputs['A'])
    snt.links.new(mixm.outputs['Result'], sb.inputs['Base Color'])
    bump = snt.nodes.new('ShaderNodeBump'); bump.inputs['Strength'].default_value = 0.35
    snt.links.new(vz.outputs['Fac'], bump.inputs['Height'])
    snt.links.new(bump.outputs['Normal'], sb.inputs['Normal'])
    me.materials.append(sm)
link(bpy.data.objects.new('Platten', me))

fc = bpy.data.cameras.new('Draufsicht')
fc.type = 'ORTHO'
fc.ortho_scale = 10.0
fco = link(bpy.data.objects.new('Draufsicht', fc))
fco.location = (0, 0, 20)
fco.rotation_euler = (0, 0, 0)               # looks down; image up = +y
scene.camera = fco
scene.view_settings.view_transform = 'Standard'
scene.render.resolution_x = scene.render.resolution_y = 256
scene.render.filepath = os.path.join(OUT, 'floor_raw.png')
bpy.ops.render.render(write_still=True)
print('geschrieben', scene.render.filepath)
