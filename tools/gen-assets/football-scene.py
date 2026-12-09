# football-scene.py - renders the 360 degree panorama of the cage football template with Blender
# (Cycles): a mining town at dusk around the floodlit cage. Rows of miners' houses and blocks of
# flats with lit windows, a colliery headframe against the afterglow, two chimneys with red
# lights, a gasholder, a church spire, trees and street lamps.
#
#   blender -b --factory-startup --python tools/gen-assets/football-scene.py -- <outdir> [samples]
#
# Writes <outdir>/pano_raw.png: 1536 x 128, equirectangular, horizon in row 100, seen from where the
# game camera usually is (6.5 m high, 22 m in front of the middle of the cage). Blender x = game x,
# Blender y = game z, up = up. tools/gen-assets/football-art.js turns it into pano.png.
import bpy
import bmesh
import math
import os
import random
import sys
from mathutils import Vector

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = os.path.abspath(argv[0] if argv else '.')
SAMPLES = int(argv[1]) if len(argv) > 1 else 64
os.makedirs(OUT, exist_ok=True)

PANO_W, PANO_H, HORIZON = 1536, 128, 100
EYE = (0.0, -22.0, 6.5)
HX, HY = -16.0, 112.0            # colliery headframe, in front of the afterglow of the sunset
GLOW_AZ = math.atan2(HY - EYE[1], HX - EYE[0])
CX, CY = 58.0, 105.0             # church

random.seed(11)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.view_settings.view_transform = 'AgX'
scene.view_settings.exposure = 0.4


def new_material(name):
    m = bpy.data.materials.new(name)
    if bpy.app.version < (5, 0, 0):
        m.use_nodes = True
    return m


def material(name, color, rough=0.9, emission=None, strength=1.0):
    m = new_material(name)
    bsdf = m.node_tree.nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value = (*color, 1)
    bsdf.inputs['Roughness'].default_value = rough
    if emission:
        bsdf.inputs['Emission Color'].default_value = (*emission, 1)
        bsdf.inputs['Emission Strength'].default_value = strength
    return m


def math_node(nt, op, a=None, b=None, value=None):
    n = nt.nodes.new('ShaderNodeMath')
    n.operation = op
    for i, x in enumerate((a, b)):
        if x is None:
            continue
        if isinstance(x, (int, float)):
            n.inputs[i].default_value = x
        else:
            nt.links.new(x, n.inputs[i])
    if value is not None:
        n.inputs[1].default_value = value
    return n.outputs[0]


def facade(name, wall, pitch_x=3.0, pitch_z=3.0, lit=0.3, strength=4.0):
    """Wall with a grid of windows; about `lit` of them glow warm (some cold, like a TV)."""
    m = new_material(name)
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    bsdf.inputs['Roughness'].default_value = 0.85
    tc = nt.nodes.new('ShaderNodeTexCoord')
    sep = nt.nodes.new('ShaderNodeSeparateXYZ')
    nt.links.new(tc.outputs['Object'], sep.inputs[0])
    u = math_node(nt, 'ADD', sep.outputs['X'], sep.outputs['Y'])
    cu = math_node(nt, 'DIVIDE', u, pitch_x)
    cz = math_node(nt, 'DIVIDE', sep.outputs['Z'], pitch_z)
    fu = math_node(nt, 'FRACT', cu)
    fz = math_node(nt, 'FRACT', cz)
    mask = math_node(nt, 'MULTIPLY',
                     math_node(nt, 'MULTIPLY', math_node(nt, 'GREATER_THAN', fu, 0.3), math_node(nt, 'LESS_THAN', fu, 0.7)),
                     math_node(nt, 'MULTIPLY', math_node(nt, 'GREATER_THAN', fz, 0.32), math_node(nt, 'LESS_THAN', fz, 0.78)))
    cell = nt.nodes.new('ShaderNodeCombineXYZ')
    nt.links.new(math_node(nt, 'FLOOR', cu), cell.inputs[0])
    nt.links.new(math_node(nt, 'FLOOR', cz), cell.inputs[1])
    cell.inputs[2].default_value = random.uniform(0, 100)
    wn = nt.nodes.new('ShaderNodeTexWhiteNoise')
    wn.noise_dimensions = '3D'
    nt.links.new(cell.outputs[0], wn.inputs['Vector'])
    on = math_node(nt, 'GREATER_THAN', wn.outputs['Value'], 1.0 - lit)
    glow = math_node(nt, 'MULTIPLY', mask, on)
    # warm or cold light
    sepc = nt.nodes.new('ShaderNodeSeparateColor')
    nt.links.new(wn.outputs['Color'], sepc.inputs[0])
    cold = math_node(nt, 'GREATER_THAN', sepc.outputs[0], 0.85)
    mixc = nt.nodes.new('ShaderNodeMix')
    mixc.data_type = 'RGBA'
    nt.links.new(cold, mixc.inputs['Factor'])
    mixc.inputs['A'].default_value = (1.0, 0.62, 0.3, 1)
    mixc.inputs['B'].default_value = (0.55, 0.7, 1.0, 1)
    nt.links.new(mixc.outputs['Result'], bsdf.inputs['Emission Color'])
    nt.links.new(math_node(nt, 'MULTIPLY', glow, strength), bsdf.inputs['Emission Strength'])
    mixb = nt.nodes.new('ShaderNodeMix')
    mixb.data_type = 'RGBA'
    nt.links.new(mask, mixb.inputs['Factor'])
    mixb.inputs['A'].default_value = (*wall, 1)
    mixb.inputs['B'].default_value = (0.02, 0.022, 0.03, 1)
    nt.links.new(mixb.outputs['Result'], bsdf.inputs['Base Color'])
    return m


def link(obj):
    scene.collection.objects.link(obj)
    return obj


def mesh_object(name, verts, faces, mats, face_mats=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    for m in mats:
        me.materials.append(m)
    if face_mats:
        for p, i in zip(me.polygons, face_mats):
            p.material_index = i
    return link(bpy.data.objects.new(name, me))


class Builder:
    """Collects boxes and prisms into one mesh; every face gets a material index."""

    def __init__(self):
        self.v, self.f, self.m = [], [], []

    def quad(self, pts, mat):
        i = len(self.v)
        self.v += pts
        self.f.append(tuple(range(i, i + len(pts))))
        self.m.append(mat)

    def box(self, x0, y0, z0, x1, y1, z1, wall, top=None, rot=0.0, c=None):
        cx, cy = c if c else ((x0 + x1) / 2, (y0 + y1) / 2)
        ca, sa = math.cos(rot), math.sin(rot)

        def P(x, y, z):
            dx, dy = x - cx, y - cy
            return (cx + dx * ca - dy * sa, cy + dx * sa + dy * ca, z)
        b = [P(x0, y0, z0), P(x1, y0, z0), P(x1, y1, z0), P(x0, y1, z0)]
        t = [P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)]
        for i in range(4):
            j = (i + 1) % 4
            self.quad([b[i], b[j], t[j], t[i]], wall)
        if top is not None:
            self.quad(t, top)

    def gable(self, x0, y0, x1, y1, z0, h, wall, roof):
        """house with walls up to z0 and a roof of height h, ridge along x"""
        self.box(x0, y0, 0, x1, y1, z0, wall)
        ym = (y0 + y1) / 2
        o = 0.4
        self.quad([(x0 - o, y0 - o, z0 - 0.3), (x1 + o, y0 - o, z0 - 0.3), (x1 + o, ym, z0 + h), (x0 - o, ym, z0 + h)], roof)
        self.quad([(x1 + o, y1 + o, z0 - 0.3), (x0 - o, y1 + o, z0 - 0.3), (x0 - o, ym, z0 + h), (x1 + o, ym, z0 + h)], roof)
        self.quad([(x0, y0, z0), (x0, ym, z0 + h), (x0, y1, z0)], wall)
        self.quad([(x1, y1, z0), (x1, ym, z0 + h), (x1, y0, z0)], wall)

    def cylinder(self, x, y, z0, z1, r0, r1, n, mat, top=None):
        ring0 = [(x + math.cos(2 * math.pi * k / n) * r0, y + math.sin(2 * math.pi * k / n) * r0, z0) for k in range(n)]
        ring1 = [(x + math.cos(2 * math.pi * k / n) * r1, y + math.sin(2 * math.pi * k / n) * r1, z1) for k in range(n)]
        for k in range(n):
            j = (k + 1) % n
            self.quad([ring0[k], ring0[j], ring1[j], ring1[k]], mat)
        if top is not None:
            self.quad(ring1, top)

    def build(self, name, mats):
        return mesh_object(name, self.v, self.f, mats, self.m)


# ------------------------------------------------------------------ sky
world = bpy.data.worlds.new('Daemmerung')
scene.world = world
if bpy.app.version < (5, 0, 0):
    world.use_nodes = True
wn = world.node_tree
bg = wn.nodes['Background']
tc = wn.nodes.new('ShaderNodeTexCoord')
sep = wn.nodes.new('ShaderNodeSeparateXYZ')
wn.links.new(tc.outputs['Generated'], sep.inputs[0])
ramp = wn.nodes.new('ShaderNodeValToRGB')
el = ramp.color_ramp.elements
el[0].position = 0.0
el[0].color = (0.32, 0.17, 0.2, 1)
e = el.new(0.08); e.color = (0.12, 0.08, 0.2, 1)
e = el.new(0.3); e.color = (0.03, 0.035, 0.1, 1)
el[-1].position = 1.0
el[-1].color = (0.006, 0.008, 0.025, 1)
wn.links.new(sep.outputs['Z'], ramp.inputs['Fac'])
# afterglow: brighter and warmer towards GLOW_AZ, only near the horizon
gdir = wn.nodes.new('ShaderNodeVectorMath')
gdir.operation = 'DOT_PRODUCT'
gdir.inputs[1].default_value = (math.cos(GLOW_AZ), math.sin(GLOW_AZ), 0)
wn.links.new(tc.outputs['Generated'], gdir.inputs[0])
g1 = wn.nodes.new('ShaderNodeMath'); g1.operation = 'MAXIMUM'; g1.inputs[1].default_value = 0
wn.links.new(gdir.outputs['Value'], g1.inputs[0])
g2 = wn.nodes.new('ShaderNodeMath'); g2.operation = 'POWER'; g2.inputs[1].default_value = 2.0
wn.links.new(g1.outputs[0], g2.inputs[0])
h1 = wn.nodes.new('ShaderNodeMath'); h1.operation = 'MULTIPLY'; h1.inputs[1].default_value = -6.0
wn.links.new(sep.outputs['Z'], h1.inputs[0])
h2 = wn.nodes.new('ShaderNodeMath'); h2.operation = 'EXPONENT'
wn.links.new(h1.outputs[0], h2.inputs[0])
gm = wn.nodes.new('ShaderNodeMath'); gm.operation = 'MULTIPLY'
wn.links.new(g2.outputs[0], gm.inputs[0])
wn.links.new(h2.outputs[0], gm.inputs[1])
mix = wn.nodes.new('ShaderNodeMix'); mix.data_type = 'RGBA'
wn.links.new(gm.outputs[0], mix.inputs['Factor'])
wn.links.new(ramp.outputs['Color'], mix.inputs['A'])
mix.inputs['B'].default_value = (1.6, 0.6, 0.2, 1)
wn.links.new(mix.outputs['Result'], bg.inputs[0])
bg.inputs[1].default_value = 1.0

# a little cold light from the sky, so that the silhouettes stay readable
moon = bpy.data.lights.new('Himmel', 'SUN')
moon.energy = 0.08
moon.color = (0.55, 0.62, 1.0)
mo = link(bpy.data.objects.new('Himmel', moon))
mo.rotation_euler = (math.radians(50), 0, math.radians(200))

# ------------------------------------------------------------------ ground, street
ground = material('Boden', (0.035, 0.04, 0.035), rough=1.0)
asphalt = material('Asphalt', (0.03, 0.03, 0.032), rough=0.6)
grass = material('Wiese', (0.03, 0.07, 0.025), rough=1.0)
mesh_object('Boden', [(-900, -900, -0.02), (900, -900, -0.02), (900, 900, -0.02), (-900, 900, -0.02)], [(0, 1, 2, 3)], [ground])
mesh_object('Wiese', [(-24, -16, 0), (24, -16, 0), (24, 16, 0), (-24, 16, 0)], [(0, 1, 2, 3)], [grass])
mesh_object('Strasse', [(-400, 19, 0.01), (400, 19, 0.01), (400, 26, 0.01), (-400, 26, 0.01)], [(0, 1, 2, 3)], [asphalt])
mesh_object('Strasse2', [(30, -400, 0.01), (37, -400, 0.01), (37, 19, 0.01), (30, 19, 0.01)], [(0, 1, 2, 3)], [asphalt])

# ------------------------------------------------------------------ houses
brick = facade('Klinker', (0.16, 0.06, 0.035), pitch_x=2.6, pitch_z=2.8, lit=0.38)
brick2 = facade('Klinker2', (0.11, 0.07, 0.05), pitch_x=2.6, pitch_z=2.8, lit=0.3)
concrete = facade('Beton', (0.15, 0.15, 0.16), pitch_x=3.2, pitch_z=2.9, lit=0.33, strength=3.5)
concrete2 = facade('Beton2', (0.2, 0.18, 0.15), pitch_x=3.0, pitch_z=3.0, lit=0.25, strength=3.5)
roof = material('Dach', (0.05, 0.035, 0.03), rough=0.8)
flat = material('Flachdach', (0.04, 0.04, 0.045))
B = Builder()
MAT = {'brick': 0, 'brick2': 1, 'concrete': 2, 'concrete2': 3, 'roof': 4, 'flat': 5}

# rows of miners' houses along the street (north) and on the east and west side
x = -150.0
while x < 150:
    w = random.uniform(8, 13)
    if abs(x + w / 2 - 33.5) > 8:                       # gap for the side street
        B.gable(x, 30, x + w, 39, random.uniform(6.5, 8), random.uniform(3, 4.2), MAT[random.choice(['brick', 'brick2'])], MAT['roof'])
    x += w + random.uniform(0.5, 3)
for side in (-1, 1):
    y = -120.0
    while y < 15:
        d = random.uniform(9, 12)
        x0 = side * 48.0
        B.gable(min(x0, x0 + side * 9), y, max(x0, x0 + side * 9), y + d, random.uniform(6.5, 8), 3.5,
                MAT[random.choice(['brick', 'brick2'])], MAT['roof'])
        y += d + random.uniform(1, 4)
# blocks of flats further away, all around
for k in range(46):
    a = random.uniform(0, 2 * math.pi)
    r = random.uniform(75, 190)
    cx, cy = math.cos(a) * r, math.sin(a) * r
    if math.hypot(cx - EYE[0], cy - EYE[1]) < 60:
        continue
    az = math.atan2(cy - EYE[1], cx - EYE[0])
    if any(abs((az - math.atan2(py - EYE[1], px - EYE[0]) + math.pi) % (2 * math.pi) - math.pi) < math.radians(w2)
           for px, py, w2 in ((HX, HY, 13), (CX, CY, 6))):
        continue                                        # keep the headframe and the church free
    w, d = random.uniform(14, 34), random.uniform(10, 14)
    # at most about 12 degrees above the horizon: the game camera looks down on the pitch
    h = min(random.choice([12, 15, 18, 21, 27, 33, 39]), 6 + math.hypot(cx - EYE[0], cy - EYE[1]) * 0.21)
    B.box(cx - w / 2, cy - d / 2, 0, cx + w / 2, cy + d / 2, h, MAT[random.choice(['concrete', 'concrete2', 'brick2'])], MAT['flat'], rot=a + math.pi / 2)
B.build('Haeuser', [brick, brick2, concrete, concrete2, roof, flat])

# ------------------------------------------------------------------ landmarks
steel = material('Stahl', (0.05, 0.05, 0.055), rough=0.6)
redlight = material('Warnlicht', (0.1, 0, 0), emission=(1.0, 0.08, 0.04), strength=40)
L = Builder()
# colliery headframe (north-west): two slanted struts, a tower of four posts and the two sheaves

for (dx, dy) in ((-3, -3), (3, -3), (-3, 3), (3, 3)):
    L.box(HX + dx - 0.5, HY + dy - 0.5, 0, HX + dx + 0.5, HY + dy + 0.5, 32, 0, 0)
for z in range(4, 32, 6):
    L.box(HX - 3.5, HY - 3.5, z, HX + 3.5, HY + 3.5, z + 0.6, 0)
L.box(HX - 4.5, HY - 4.5, 32, HX + 4.5, HY + 4.5, 33.5, 0, 0)
for s in (-1, 1):                                       # struts leaning against the tower
    p0 = (HX + 20 * s, HY - 4, 0)
    p1 = (HX + 3 * s, HY - 1, 27)
    for off in (-0.6, 0.6):
        L.quad([(p0[0], p0[1] + off - 0.5, 0), (p0[0] + 1.2 * s, p0[1] + off - 0.5, 0),
                (p1[0] + 1.2 * s, p1[1] + off - 0.5, p1[2]), (p1[0], p1[1] + off - 0.5, p1[2])], 0)
for s in (-1.6, 1.6):                                   # sheaves (wheels), standing in the x-z plane
    n = 20
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        for rr in (4.0,):
            pts = []
            for a, r in ((a0, rr), (a1, rr), (a1, rr - 0.5), (a0, rr - 0.5)):
                pts.append((HX + math.cos(a) * r, HY + s, 37 + math.sin(a) * r))
            L.quad(pts, 0)
    for k in range(4):                                  # spokes
        a = math.pi * k / 4
        L.quad([(HX - math.cos(a) * 3.6, HY + s, 37 - math.sin(a) * 3.6), (HX + math.cos(a) * 3.6, HY + s, 37 + math.sin(a) * 3.6),
                (HX + math.cos(a) * 3.6, HY + s, 37 + math.sin(a) * 3.6 + 0.35), (HX - math.cos(a) * 3.6, HY + s, 37 - math.sin(a) * 3.6 + 0.35)], 0)
L.box(HX - 9, HY + 6, 0, HX + 9, HY + 22, 16, 0, 0)    # machine house behind it
# two chimneys (west), red lights near the top
for (cx, cy, h) in ((-95.0, 175.0, 72.0), (-82.0, 186.0, 60.0)):
    L.cylinder(cx, cy, 0, h, 3.2, 1.9, 12, 0, 0)
    for k in range(4):
        a = math.pi / 2 * k
        L.box(cx + math.cos(a) * 2.0 - 0.4, cy + math.sin(a) * 2.0 - 0.4, h - 3, cx + math.cos(a) * 2.0 + 0.4, cy + math.sin(a) * 2.0 + 0.4, h - 2.2, 1, 1)
# gasholder (south-west) with ribs
GX, GY = -125.0, -60.0
L.cylinder(GX, GY, 0, 34, 19, 19, 28, 0, 0)
for k in range(14):
    a = 2 * math.pi * k / 14
    L.box(GX + math.cos(a) * 19.3 - 0.4, GY + math.sin(a) * 19.3 - 0.4, 0, GX + math.cos(a) * 19.3 + 0.4, GY + math.sin(a) * 19.3 + 0.4, 36, 0, 0)
# church (north-east)
L.box(CX - 5, CY - 5, 0, CX + 5, CY + 5, 30, 0, 0)
for (a, b) in (((-5, -5), (5, -5)), ((5, -5), (5, 5)), ((5, 5), (-5, 5)), ((-5, 5), (-5, -5))):
    L.quad([(CX + a[0], CY + a[1], 30), (CX + b[0], CY + b[1], 30), (CX, CY, 52)], 0)
L.box(CX - 7, CY + 5, 0, CX + 7, CY + 40, 18, 0, 0)
L.build('Wahrzeichen', [steel, redlight])
churchclock = material('Uhr', (0.1, 0.1, 0.1), emission=(1.0, 0.85, 0.5), strength=6)
mesh_object('Uhr', [(CX - 2, CY - 5.05, 23), (CX + 2, CY - 5.05, 23), (CX + 2, CY - 5.05, 27), (CX - 2, CY - 5.05, 27)], [(0, 1, 2, 3)], [churchclock])

# ------------------------------------------------------------------ trees and street lamps
leaves = material('Laub', (0.012, 0.03, 0.012), rough=1.0)
bark = material('Rinde', (0.04, 0.03, 0.02))
lampm = material('Lampe', (0.1, 0.08, 0.05), emission=(1.0, 0.55, 0.2), strength=60)
T = Builder()


def tree(x, y, s):
    T.cylinder(x, y, 0, 3 * s, 0.25 * s, 0.18 * s, 5, 1)
    for k in range(3):
        cx, cy, cz = x + random.uniform(-1, 1) * s, y + random.uniform(-1, 1) * s, (4 + k * 1.3) * s
        r = random.uniform(1.8, 2.6) * s
        # rough ball: an octahedron with a jittered middle ring
        ring = [(cx + math.cos(a) * r * random.uniform(0.85, 1.1), cy + math.sin(a) * r * random.uniform(0.85, 1.1), cz + random.uniform(-0.3, 0.3) * s)
                for a in [2 * math.pi * i / 7 for i in range(7)]]
        top, bot = (cx, cy, cz + r * 0.9), (cx, cy, cz - r * 0.8)
        for i in range(7):
            j = (i + 1) % 7
            T.quad([ring[i], ring[j], top], 0)
            T.quad([ring[j], ring[i], bot], 0)


for k in range(70):
    # trees beside and behind the camera, not in front of the street
    x, y = random.uniform(-46, 46), random.uniform(-45, 17)
    if abs(x) < 26 and y > -30 or math.hypot(x - EYE[0], y - EYE[1]) < 16 or (29 < x < 38):
        continue
    tree(x, y, random.uniform(1.0, 1.5))
T.build('Baeume', [leaves, bark])
Lp = Builder()
for x in range(-140, 150, 18):
    Lp.box(x - 0.12, 18.6, 0, x + 0.12, 18.85, 6.5, 0)
    Lp.box(x - 0.3, 18.5, 6.3, x + 0.3, 19.6, 6.6, 1, 1)
    pl = bpy.data.lights.new('Laterne', 'POINT')
    pl.energy = 700
    pl.color = (1.0, 0.6, 0.3)
    pl.shadow_soft_size = 0.3
    po = link(bpy.data.objects.new('Laterne', pl))
    po.location = (x, 19.1, 6.1)
Lp.build('Laternen', [steel, lampm])

# the floodlights of the cage light up the lawn around it
for sx in (-1, 1):
    for sy in (-1, 1):
        fl = bpy.data.lights.new('Flutlicht', 'SPOT')
        fl.energy = 25000
        fl.spot_size = math.radians(110)
        fl.color = (1.0, 0.97, 0.9)
        fo = link(bpy.data.objects.new('Flutlicht', fl))
        fo.location = (sx * 19.5, sy * 11.5, 12)
        d = Vector((-sx * 19.5, -sy * 11.5, -12))
        fo.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()

# ------------------------------------------------------------------ panorama camera
cd = bpy.data.cameras.new('Panorama')
cd.type = 'PANO'
cd.panorama_type = 'EQUIRECTANGULAR'
cd.latitude_max = math.radians(HORIZON * 360 / PANO_W)
cd.latitude_min = math.radians(-(PANO_H - HORIZON) * 360 / PANO_W)
cd.clip_end = 5000
cam = link(bpy.data.objects.new('Panorama', cd))
cam.location = EYE
cam.rotation_euler = (math.radians(90), 0, 0)        # image centre looks along +y
scene.camera = cam
scene.render.resolution_x, scene.render.resolution_y = PANO_W, PANO_H
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = 'PNG'
scene.render.image_settings.color_mode = 'RGB'
scene.render.filepath = os.path.join(OUT, 'pano_raw.png')
bpy.ops.render.render(write_still=True)
print('geschrieben', scene.render.filepath)
