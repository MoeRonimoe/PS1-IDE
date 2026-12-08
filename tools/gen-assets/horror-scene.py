# Builds blender/level.blend for the survival horror template (psyq-horror):
#   "D:/Blender 5.2/blender.exe" -b --factory-startup --python tools/gen-assets/horror-scene.py -- <out.blend>
# The scene follows the naming rules of resources/templates/psyq-horror/blender/ps1_export.py:
# room collections with cameras, "Boden" floors, "Zone_<Kamera>", "Ausloeser_<Name>", "Tuer_<Marke>",
# empties as marks and "Verdecker" collections. Units: metres, z up.
import bpy
import bmesh
import math
import sys
from mathutils import Vector

WALL_H = 2.8
T = 0.2  # wall thickness


def reset():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    for c in list(bpy.data.collections):
        bpy.data.collections.remove(c)
    for m in list(bpy.data.meshes):
        bpy.data.meshes.remove(m)


# ------------------------------------------------------------------------------------ materials

def node_mat(name):
    m = bpy.data.materials.new(name)
    if bpy.app.version < (5, 0, 0):
        m.use_nodes = True
    return m, m.node_tree.nodes, m.node_tree.links, m.node_tree.nodes['Principled BSDF']


def flat(name, color, rough=0.8, metal=0.0, emit=None, strength=0.0):
    m, nodes, links, bsdf = node_mat(name)
    bsdf.inputs['Base Color'].default_value = (*color, 1)
    bsdf.inputs['Roughness'].default_value = rough
    bsdf.inputs['Metallic'].default_value = metal
    if emit:
        bsdf.inputs['Emission Color'].default_value = (*emit, 1)
        bsdf.inputs['Emission Strength'].default_value = strength
    return m


def coords(nodes, links, mode):
    """Texture coordinates from world-space object coords: 'floor' = (x, y), 'wall' = (x + y, z)."""
    tc = nodes.new('ShaderNodeTexCoord')
    sep = nodes.new('ShaderNodeSeparateXYZ')
    links.new(tc.outputs['Object'], sep.inputs[0])
    comb = nodes.new('ShaderNodeCombineXYZ')
    if mode == 'floor':
        links.new(sep.outputs['X'], comb.inputs['X'])
        links.new(sep.outputs['Y'], comb.inputs['Y'])
    else:
        add = nodes.new('ShaderNodeMath')
        add.operation = 'ADD'
        links.new(sep.outputs['X'], add.inputs[0])
        links.new(sep.outputs['Y'], add.inputs[1])
        links.new(add.outputs[0], comb.inputs['X'])
        links.new(sep.outputs['Z'], comb.inputs['Y'])
    return comb.outputs[0]


def ramp(nodes, links, fac, c1, c2):
    r = nodes.new('ShaderNodeValToRGB')
    r.color_ramp.elements[0].color = (*c1, 1)
    r.color_ramp.elements[1].color = (*c2, 1)
    links.new(fac, r.inputs['Fac'])
    return r.outputs['Color']


def bricks(name, mode, c1, c2, mortar, scale, bw, rh, rough=0.85):
    m, nodes, links, bsdf = node_mat(name)
    uv = coords(nodes, links, mode)
    noise = nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 6.0
    links.new(uv, noise.inputs['Vector'])
    br = nodes.new('ShaderNodeTexBrick')
    br.inputs['Scale'].default_value = scale
    br.inputs['Brick Width'].default_value = bw
    br.inputs['Row Height'].default_value = rh
    br.inputs['Mortar Size'].default_value = 0.012
    links.new(uv, br.inputs['Vector'])
    col = ramp(nodes, links, noise.outputs['Fac'], c1, c2)
    links.new(col, br.inputs['Color1'])
    mix = nodes.new('ShaderNodeMix')
    mix.data_type = 'RGBA'
    mix.inputs['Factor'].default_value = 0.6
    links.new(col, mix.inputs['A'])
    links.new(noise.outputs['Color'], mix.inputs['B'])
    links.new(mix.outputs['Result'], br.inputs['Color2'])
    br.inputs['Mortar'].default_value = (*mortar, 1)
    links.new(br.outputs['Color'], bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = rough
    bump = nodes.new('ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.4
    links.new(br.outputs['Fac'], bump.inputs['Height'])
    links.new(bump.outputs['Normal'], bsdf.inputs['Normal'])
    return m


def mottled(name, mode, c1, c2, scale=3.0, rough=0.9, bump=0.15):
    m, nodes, links, bsdf = node_mat(name)
    uv = coords(nodes, links, mode)
    noise = nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = scale
    noise.inputs['Detail'].default_value = 8.0
    links.new(uv, noise.inputs['Vector'])
    links.new(ramp(nodes, links, noise.outputs['Fac'], c1, c2), bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = rough
    if bump:
        b = nodes.new('ShaderNodeBump')
        b.inputs['Strength'].default_value = bump
        links.new(noise.outputs['Fac'], b.inputs['Height'])
        links.new(b.outputs['Normal'], bsdf.inputs['Normal'])
    return m


def wood(name, c1, c2, scale=2.0, mode='floor'):
    m, nodes, links, bsdf = node_mat(name)
    uv = coords(nodes, links, mode)
    wave = nodes.new('ShaderNodeTexWave')
    wave.inputs['Scale'].default_value = scale
    wave.inputs['Distortion'].default_value = 6.0
    wave.inputs['Detail'].default_value = 3.0
    links.new(uv, wave.inputs['Vector'])
    links.new(ramp(nodes, links, wave.outputs['Fac'], c1, c2), bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.7
    return m


def sky(name):
    m, nodes, links, bsdf = node_mat(name)
    bsdf.inputs['Base Color'].default_value = (0, 0, 0, 1)
    uv = coords(nodes, links, 'wall')
    noise = nodes.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 1.6
    noise.inputs['Detail'].default_value = 6.0
    links.new(uv, noise.inputs['Vector'])
    links.new(ramp(nodes, links, noise.outputs['Fac'], (0.01, 0.02, 0.05), (0.12, 0.16, 0.26)), bsdf.inputs['Emission Color'])
    bsdf.inputs['Emission Strength'].default_value = 1.0
    return m


MAT = {}


def materials():
    MAT['dielen'] = bricks('Dielen', 'floor', (0.11, 0.06, 0.03), (0.2, 0.11, 0.05), (0.03, 0.02, 0.01), 0.9, 2.4, 0.22, 0.7)
    MAT['putz'] = mottled('Putz', 'wall', (0.32, 0.3, 0.25), (0.45, 0.42, 0.36), 2.5)
    MAT['stein'] = bricks('Stein', 'wall', (0.13, 0.13, 0.12), (0.26, 0.25, 0.22), (0.06, 0.06, 0.05), 1.6, 0.6, 0.3)
    MAT['steinboden'] = bricks('Steinboden', 'floor', (0.1, 0.1, 0.09), (0.2, 0.19, 0.17), (0.04, 0.04, 0.035), 1.2, 0.8, 0.8)
    MAT['holz'] = wood('Holz', (0.08, 0.04, 0.02), (0.16, 0.09, 0.04), 3.0, 'wall')
    MAT['holz_hell'] = wood('HolzHell', (0.25, 0.15, 0.07), (0.38, 0.24, 0.11), 4.0, 'wall')
    MAT['balken'] = flat('Balken', (0.05, 0.03, 0.015), 0.8)
    MAT['teppich'] = mottled('Teppich', 'floor', (0.18, 0.02, 0.02), (0.3, 0.06, 0.03), 9.0, 1.0, 0.05)
    MAT['metall'] = flat('Metall', (0.3, 0.32, 0.33), 0.45, 0.8)
    MAT['rost'] = mottled('Rost', 'wall', (0.12, 0.05, 0.02), (0.3, 0.13, 0.05), 6.0, 0.8, 0.2)
    MAT['eisen'] = flat('Eisen', (0.05, 0.05, 0.055), 0.6, 0.7)
    MAT['russ'] = flat('Russ', (0.02, 0.02, 0.02), 1.0)
    MAT['feuer'] = flat('Feuer', (1.0, 0.4, 0.1), 1.0, 0, (1.0, 0.35, 0.05), 25.0)
    MAT['glut'] = flat('Glut', (0.5, 0.1, 0.02), 1.0, 0, (1.0, 0.15, 0.02), 6.0)
    MAT['nacht'] = sky('Nachthimmel')
    MAT['lampe'] = flat('Lampenglas', (1.0, 0.8, 0.5), 0.3, 0, (1.0, 0.65, 0.3), 12.0)
    MAT['rotlicht'] = flat('Rotlicht', (1.0, 0.05, 0.02), 0.3, 0, (1.0, 0.03, 0.01), 18.0)
    MAT['papier'] = flat('Papier', (0.7, 0.66, 0.55), 0.9)
    MAT['stoff'] = flat('Stoff', (0.06, 0.09, 0.12), 1.0)
    MAT['messing'] = flat('Messing', (0.55, 0.38, 0.12), 0.35, 1.0)
    MAT['tau'] = flat('Tau', (0.35, 0.28, 0.16), 1.0)
    MAT['hilfe'] = flat('Hilfsobjekt', (0.2, 0.8, 0.3), 1.0)


# ------------------------------------------------------------------------------------ geometry

COLL = {}


def coll(name, parent=None):
    c = bpy.data.collections.new(name)
    (parent or bpy.context.scene.collection).children.link(c)
    COLL[name] = c
    return c


def mesh_obj(name, verts, faces, mat, c):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    me.update()
    if mat:
        me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    c.objects.link(o)
    return o


def box_geo(x0, y0, z0, x1, y1, z1, off=0):
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return v, [tuple(i + off for i in q) for q in f]


def box(name, a, b, mat, c):
    """Axis-aligned box from corner a to corner b (x, y, z)."""
    v, f = box_geo(min(a[0], b[0]), min(a[1], b[1]), min(a[2], b[2]), max(a[0], b[0]), max(a[1], b[1]), max(a[2], b[2]))
    return mesh_obj(name, v, f, mat, c)


def boxes(name, list_, mat, c):
    verts, faces = [], []
    for a, b in list_:
        v, f = box_geo(min(a[0], b[0]), min(a[1], b[1]), min(a[2], b[2]), max(a[0], b[0]), max(a[1], b[1]), max(a[2], b[2]), len(verts))
        verts += v
        faces += f
    return mesh_obj(name, verts, faces, mat, c)


def rotated_box(name, center, size, angle, mat, c, z0=0.0):
    """Box standing on z0, turned by angle (radians) around z."""
    sx, sy, sz = size[0] / 2, size[1] / 2, size[2]
    ca, sa = math.cos(angle), math.sin(angle)
    pts = []
    for z in (z0, z0 + sz):
        for dx, dy in ((-sx, -sy), (sx, -sy), (sx, sy), (-sx, sy)):
            pts.append((center[0] + dx * ca - dy * sa, center[1] + dx * sa + dy * ca, z))
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return mesh_obj(name, pts, f, mat, c)


def cylinder(name, center, r, z0, z1, mat, c, n=12, r1=None):
    r1 = r if r1 is None else r1
    v = []
    for z, rr in ((z0, r), (z1, r1)):
        for i in range(n):
            a = 2 * math.pi * i / n
            v.append((center[0] + rr * math.cos(a), center[1] + rr * math.sin(a), z))
    f = [tuple(reversed(range(n))), tuple(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        f.append((i, j, n + j, n + i))
    return mesh_obj(name, v, f, mat, c)


def wall(name, x0, y0, x1, y1, holes, mat, c, h=WALL_H):
    """Straight wall from (x0,y0) to (x1,y1), thickness T. holes = [(start, end, z0, z1)] along the wall."""
    length = math.hypot(x1 - x0, y1 - y0)
    ux, uy = (x1 - x0) / length, (y1 - y0) / length
    nx, ny = -uy * T / 2, ux * T / 2
    parts = []
    cuts = sorted(holes)
    pos = 0.0
    for s, e, z0, z1 in cuts:
        if s > pos:
            parts.append((pos, s, 0, h))
        if z0 > 0:
            parts.append((s, e, 0, z0))
        if z1 < h:
            parts.append((s, e, z1, h))
        pos = e
    if pos < length:
        parts.append((pos, length, 0, h))
    verts, faces = [], []
    for s, e, z0, z1 in parts:
        a = (x0 + ux * s, y0 + uy * s)
        b = (x0 + ux * e, y0 + uy * e)
        pts = [(a[0] - nx, a[1] - ny), (b[0] - nx, b[1] - ny), (b[0] + nx, b[1] + ny), (a[0] + nx, a[1] + ny)]
        off = len(verts)
        for z in (z0, z1):
            for p in pts:
                verts.append((p[0], p[1], z))
        faces += [tuple(i + off for i in q) for q in [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]]
    return mesh_obj(name, verts, faces, mat, c)


def quad_floor(name, x0, y0, x1, y1, z, mat, c):
    return mesh_obj(name, [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], [(0, 1, 2, 3)], mat, c)


# ------------------------------------------------------------------------------------ helpers

def rect_minus(rect, blocks):
    """Free area of rect (x0,y0,x1,y1) minus blocked rects, as few rectangles (grid + greedy merge)."""
    xs = sorted({rect[0], rect[2]} | {min(max(v, rect[0]), rect[2]) for b in blocks for v in (b[0], b[2])})
    ys = sorted({rect[1], rect[3]} | {min(max(v, rect[1]), rect[3]) for b in blocks for v in (b[1], b[3])})
    free = [[True] * (len(xs) - 1) for _ in range(len(ys) - 1)]
    for j in range(len(ys) - 1):
        for i in range(len(xs) - 1):
            cx, cy = (xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2
            if any(b[0] < cx < b[2] and b[1] < cy < b[3] for b in blocks):
                free[j][i] = False
    out = []
    used = [[False] * (len(xs) - 1) for _ in range(len(ys) - 1)]
    for j in range(len(ys) - 1):
        for i in range(len(xs) - 1):
            if not free[j][i] or used[j][i]:
                continue
            i2 = i
            while i2 + 1 < len(xs) - 1 and free[j][i2 + 1] and not used[j][i2 + 1]:
                i2 += 1
            j2 = j
            while j2 + 1 < len(ys) - 1 and all(free[j2 + 1][k] and not used[j2 + 1][k] for k in range(i, i2 + 1)):
                j2 += 1
            for jj in range(j, j2 + 1):
                for k in range(i, i2 + 1):
                    used[jj][k] = True
            out.append((xs[i], ys[j], xs[i2 + 1], ys[j2 + 1]))
    return out


def helper_mesh(name, rects, c, z=0.0, polys=()):
    verts, faces = [], []
    for x0, y0, x1, y1 in rects:
        o = len(verts)
        verts += [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]
        faces.append((o, o + 1, o + 2, o + 3))
    for poly in polys:
        o = len(verts)
        verts += [(p[0], p[1], z) for p in poly]
        faces.append(tuple(range(o, o + len(poly))))
    ob = mesh_obj(name, verts, faces, MAT['hilfe'], c)
    ob.display_type = 'WIRE'
    ob.hide_render = True
    return ob


def mark(name, x, y, facing, c, z=0.0):
    e = bpy.data.objects.new(name, None)
    e.empty_display_type = 'ARROWS'
    e.empty_display_size = 0.4
    e.location = (x, y, z)
    e.rotation_euler = (0, 0, math.atan2(-facing[0], facing[1]))
    c.objects.link(e)
    return e


def camera(name, loc, target, lens, c):
    cd = bpy.data.cameras.new(name)
    cd.lens = lens
    cd.sensor_width = 36
    cd.sensor_fit = 'HORIZONTAL'
    cd.clip_start = 0.1
    o = bpy.data.objects.new(name, cd)
    o.location = loc
    d = Vector(target) - Vector(loc)
    o.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    c.objects.link(o)
    return o


def light(name, kind, loc, energy, color, c, size=0.1, rot=None):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy
    ld.color = color
    if kind == 'AREA':
        ld.size = size
    else:
        ld.shadow_soft_size = size
    o = bpy.data.objects.new(name, ld)
    o.location = loc
    if rot is not None:
        d = Vector(rot) - Vector(loc)
        o.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    c.objects.link(o)
    return o


# ------------------------------------------------------------------------------------ furniture

def table(name, x0, y0, x1, y1, h, c):
    legs = []
    for x, y in ((x0 + 0.08, y0 + 0.08), (x1 - 0.08, y0 + 0.08), (x1 - 0.08, y1 - 0.08), (x0 + 0.08, y1 - 0.08)):
        legs.append(((x - 0.05, y - 0.05, 0), (x + 0.05, y + 0.05, h - 0.05)))
    legs.append(((x0, y0, h - 0.05), (x1, y1, h)))
    return boxes(name, legs, MAT['holz'], c)


def chair(name, x, y, facing, c):
    # facing: direction the sitter looks (unit vector along x or y)
    parts = [((x - 0.22, y - 0.22, 0.42), (x + 0.22, y + 0.22, 0.47))]
    for dx, dy in ((-0.18, -0.18), (0.18, -0.18), (0.18, 0.18), (-0.18, 0.18)):
        parts.append(((x + dx - 0.03, y + dy - 0.03, 0), (x + dx + 0.03, y + dy + 0.03, 0.42)))
    bx, by = x - facing[0] * 0.2, y - facing[1] * 0.2
    if facing[0]:
        parts.append(((bx - 0.03, y - 0.22, 0.47), (bx + 0.03, y + 0.22, 0.95)))
    else:
        parts.append(((x - 0.22, by - 0.03, 0.47), (x + 0.22, by + 0.03, 0.95)))
    return boxes(name, parts, MAT['holz'], c)


def shelf(name, x0, y0, x1, y1, h, boards, c):
    parts = [((x0, y0, 0), (x0 + 0.05, y1, h)), ((x1 - 0.05, y0, 0), (x1, y1, h))] if x1 - x0 > y1 - y0 else \
            [((x0, y0, 0), (x1, y0 + 0.05, h)), ((x0, y1 - 0.05, 0), (x1, y1, h))]
    for i in range(boards):
        z = 0.1 + i * (h - 0.15) / (boards - 1)
        parts.append(((x0, y0, z), (x1, y1, z + 0.04)))
    return boxes(name, parts, MAT['holz_hell'], c)


def clutter(name, x0, y0, x1, y1, levels, h, c, seed=1):
    """Boxes, jars and books on shelf boards."""
    import random
    rnd = random.Random(seed)
    parts = []
    for i in range(levels):
        z = 0.14 + i * (h - 0.15) / (levels - 1)
        along_x = x1 - x0 > y1 - y0
        p = 0.05
        length = (x1 - x0) if along_x else (y1 - y0)
        while p < length - 0.15:
            w = rnd.uniform(0.08, 0.3)
            hh = rnd.uniform(0.1, 0.28)
            d = min(x1 - x0, y1 - y0) * rnd.uniform(0.5, 0.85)
            if rnd.random() < 0.75:
                if along_x:
                    parts.append(((x0 + p, y0 + 0.03, z), (x0 + p + w, y0 + 0.03 + d, z + hh)))
                else:
                    parts.append(((x0 + 0.03, y0 + p, z), (x0 + 0.03 + d, y0 + p + w, z + hh)))
            p += w + rnd.uniform(0.02, 0.1)
    mats = ['papier', 'stoff', 'holz_hell', 'rost', 'messing', 'tau']
    groups = {}
    for i, part in enumerate(parts):
        groups.setdefault(mats[rnd.randrange(len(mats))], []).append(part)
    return [boxes(f'{name}_{m}', g, MAT[m], c) for m, g in groups.items()]


def crate(name, x, y, s, c, z=0.0, angle=0.0):
    return rotated_box(name, (x, y), (s, s, s), angle, MAT['holz_hell'], c, z)


# ------------------------------------------------------------------------------------ house

def build_house():
    room = coll('Haus')
    occ = bpy.data.collections.new('Verdecker_Haus')
    room.children.link(occ)
    aux = bpy.data.collections.new('Hilfen_Haus')
    room.children.link(aux)

    # floor + ceiling
    quad_floor('Dielen_Haus', -5, -4, 5, 4, 0.0, MAT['dielen'], room)
    mesh_obj('Decke_Haus', [(-5, -4, WALL_H), (-5, 4, WALL_H), (5, 4, WALL_H), (5, -4, WALL_H)], [(0, 1, 2, 3)], MAT['balken'], room)
    beams = [((x - 0.1, -4, WALL_H - 0.22), (x + 0.1, 4, WALL_H)) for x in (-3.6, -1.4, 2.0, 4.0)]
    boxes('Balken_Haus', beams, MAT['balken'], room)

    # outer walls (north wall with two windows, east wall with the tower door)
    wall('Wand_Nord', -5.1, 4, 5.1, 4, [(1.5, 2.7, 1.0, 2.1), (4.0, 5.2, 1.0, 2.1), (8.3, 9.1, 1.1, 2.0)], MAT['putz'], room)
    wall('Wand_Sued', -5.1, -4, 5.1, -4, [], MAT['putz'], room)
    wall('Wand_West', -5, -4, -5, 4, [], MAT['stein'], room)
    wall('Wand_Ost', 5, -4, 5, 4, [(6.0, 7.2, 0, 2.15)], MAT['putz'], room)
    # inner walls: Stube | Flur/Kammer with doorways
    wall('Wand_Innen', 1, -4, 1, 4, [(6.0, 7.2, 0, 2.15)], MAT['putz'], room)
    wall('Wand_Kammer', 1, 1, 5, 1, [(1.4, 2.6, 0, 2.15)], MAT['putz'], room)
    # door frames and the heavy tower door (closed)
    boxes('Tuerrahmen', [((0.85, 1.95, 0), (1.15, 2.05, 2.25)), ((0.85, 3.15, 0), (1.15, 3.25, 2.25)), ((0.85, 1.95, 2.15), (1.15, 3.25, 2.25)),
                         ((2.35, 0.85, 0), (2.45, 1.15, 2.25)), ((3.55, 0.85, 0), (3.65, 1.15, 2.25)), ((2.35, 0.85, 2.15), (3.65, 1.15, 2.25))],
          MAT['balken'], room)
    boxes('Turmtuer', [((4.93, 2.0, 0), (5.0, 3.2, 2.15))], MAT['holz'], room)
    boxes('Tuerbeschlag', [((4.9, 2.15, 0.95), (4.93, 2.3, 1.05)), ((4.9, 2.1, 0.4), (4.93, 3.1, 0.47)), ((4.9, 2.1, 1.7), (4.93, 3.1, 1.77))],
          MAT['eisen'], room)

    # windows: dark blue night behind glass, frames
    for i, (x0, x1) in enumerate(((-3.6, -2.4), (-1.1, 0.1))):
        boxes(f'Fenster{i}', [((x0 - 0.4, 5.2, 0.6), (x1 + 0.4, 5.25, 2.6))], MAT['nacht'], room)
        boxes(f'Fensterkreuz{i}', [((x0, 3.92, 1.0), (x1, 4.0, 1.06)), ((x0, 3.92, 2.04), (x1, 4.0, 2.1)), ((x0, 3.92, 1.0), (x0 + 0.06, 4.0, 2.1)),
                                    ((x1 - 0.06, 3.92, 1.0), (x1, 4.0, 2.1)), (((x0 + x1) / 2 - 0.03, 3.92, 1.0), ((x0 + x1) / 2 + 0.03, 4.0, 2.1)),
                                    ((x0, 3.92, 1.52), (x1, 4.0, 1.58))], MAT['balken'], room)
        light(f'Mond{i}', 'AREA', ((x0 + x1) / 2, 4.6, 2.4), 70, (0.45, 0.6, 1.0), room, 1.0, ((x0 + x1) / 2 - 0.6, 2.0, 0.0))
    boxes('Fenster_Flur', [((2.8, 5.2, 0.7), (4.4, 5.25, 2.5))], MAT['nacht'], room)
    light('Mond_Flur', 'AREA', (3.6, 4.6, 2.3), 30, (0.45, 0.6, 1.0), room, 0.7, (3.4, 2.5, 0.0))

    # --- Stube: fireplace (west), table with chairs, shelf (south), clock and post
    boxes('Kamin', [((-5.0, -1.0, 0), (-4.4, -0.7, 1.4)), ((-5.0, 0.7, 0), (-4.4, 1.0, 1.4)), ((-5.0, -1.0, 1.1), (-4.4, 1.0, 1.4)),
                    ((-5.05, -1.1, 1.4), (-4.3, 1.1, 1.5)), ((-5.0, -0.6, 1.5), (-4.6, 0.6, WALL_H))], MAT['stein'], room)
    boxes('Kamin_Russ', [((-5.0, -0.7, 0), (-4.9, 0.7, 1.1)), ((-5.0, -0.7, 1.05), (-4.45, 0.7, 1.1))], MAT['russ'], room)
    boxes('Glut', [((-4.85, -0.45, 0.02), (-4.55, 0.45, 0.12))], MAT['glut'], room)
    flames = []
    for i, (y, hh) in enumerate(((-0.25, 0.45), (0.0, 0.6), (0.22, 0.4))):
        flames.append(((-4.8, y - 0.08, 0.1), (-4.65, y + 0.08, 0.1 + hh)))
    boxes('Feuer', flames, MAT['feuer'], room)
    light('Feuerschein', 'POINT', (-4.4, 0.0, 0.55), 140, (1.0, 0.45, 0.15), room, 0.25)
    quad_floor('Teppich', -3.6, -1.3, -0.6, 1.3, 0.005, MAT['teppich'], room)
    table('Tisch', -3.0, -0.5, -1.2, 0.5, 0.78, occ)
    for i, (x, y, f) in enumerate(((-2.6, -0.75, (0, 1)), (-1.6, -0.75, (0, 1)), (-2.6, 0.75, (0, -1)), (-1.6, 0.75, (0, -1)))):
        chair(f'Stuhl{i}', x, y, f, occ)
    boxes('Laterne_Tisch', [((-2.0, -0.12, 0.78), (-1.84, 0.04, 0.82)), ((-1.98, -0.1, 0.82), (-1.86, 0.02, 1.0))], MAT['lampe'], occ)
    light('Tischlampe', 'POINT', (-1.92, -0.04, 1.1), 25, (1.0, 0.6, 0.3), room, 0.1)
    boxes('Notizbuch', [((-2.6, 0.05, 0.78), (-2.3, 0.28, 0.81))], MAT['papier'], room)
    shelf('Regal_Stube', -4.6, -3.9, -2.6, -3.5, 2.0, 4, room)
    clutter('Regalkram_Stube', -4.6, -3.9, -2.6, -3.5, 4, 2.0, room, 3)
    boxes('Standuhr', [((0.3, 3.45, 0), (0.85, 3.9, 2.1)), ((0.25, 3.4, 2.1), (0.9, 3.95, 2.25))], MAT['holz'], occ)
    boxes('Pfosten', [((-0.42, -1.62, 0), (-0.18, -1.38, WALL_H))], MAT['balken'], occ)
    boxes('Sessel', [((-4.3, 1.6, 0), (-3.5, 2.4, 0.45)), ((-4.3, 2.25, 0.45), (-3.5, 2.4, 1.05)), ((-4.3, 1.6, 0.45), (-4.15, 2.4, 0.7)),
                     ((-3.65, 1.6, 0.45), (-3.5, 2.4, 0.7))], MAT['teppich'], room)
    boxes('Ruder', [((-4.95, 2.6, 1.2), (-4.9, 3.6, 1.3)), ((-4.95, 3.05, 0.8), (-4.9, 3.15, 1.8))], MAT['holz_hell'], room)

    # --- Flur: coat rack, bench, lamp
    boxes('Garderobe', [((1.35, 3.55, 0), (1.45, 3.65, 1.8)), ((1.2, 3.5, 1.65), (1.6, 3.7, 1.7))], MAT['balken'], occ)
    boxes('Regenmantel', [((1.25, 3.45, 0.9), (1.55, 3.65, 1.62))], MAT['stoff'], occ)
    boxes('Bank', [((2.2, 3.5, 0.4), (3.8, 3.9, 0.46)), ((2.25, 3.55, 0), (2.35, 3.85, 0.4)), ((3.65, 3.55, 0), (3.75, 3.85, 0.4))], MAT['holz'], room)
    boxes('Wandlampe', [((4.85, 1.6, 1.9), (4.95, 1.75, 2.1))], MAT['lampe'], room)
    light('Flurlampe', 'POINT', (4.7, 1.67, 2.0), 30, (1.0, 0.6, 0.3), room, 0.1)
    boxes('Seil', [((1.15, 1.3, 1.4), (1.2, 1.9, 1.5))], MAT['tau'], room)

    # --- Kammer: shelves, crates, workbench, bare bulb
    shelf('Regal_Kammer', 4.5, -3.5, 4.9, 0.5, 2.2, 5, room)
    clutter('Regalkram_Kammer', 4.5, -3.5, 4.9, 0.5, 5, 2.2, room, 2)
    crate('Kiste1', 1.75, -3.4, 0.7, occ)
    crate('Kiste2', 1.75, -3.4, 0.5, occ, 0.7, 0.4)
    crate('Kiste3', 2.55, -3.5, 0.55, room, 0.0, 0.2)
    table('Werkbank', 2.9, -3.9, 4.3, -3.3, 0.9, room)
    boxes('Werkzeug', [((3.1, -3.8, 0.9), (3.5, -3.6, 0.98)), ((3.8, -3.75, 0.9), (3.95, -3.4, 0.95))], MAT['metall'], room)
    boxes('Gluehbirne', [((2.95, -1.55, 2.2), (3.05, -1.45, 2.32))], MAT['lampe'], room)
    boxes('Kabel', [((2.99, -1.51, 2.32), (3.01, -1.49, WALL_H))], MAT['russ'], room)
    light('Kammerlicht', 'POINT', (3.0, -1.5, 2.1), 45, (1.0, 0.75, 0.4), room, 0.08)

    # --- helpers: floor (minus furniture), zones, triggers, doors, marks
    stube = rect_minus((-4.9, -3.9, 0.9, 3.9), [(-5, -1.05, -4.3, 1.05), (-3.15, -1.05, -1.05, 1.05), (-4.7, -4, -2.5, -3.4),
                                                  (0.2, 3.3, 1, 4), (-0.5, -1.7, -0.1, -1.3), (-4.4, 1.5, -3.4, 2.5)])
    flur = rect_minus((1.1, 1.1, 4.9, 3.9), [(1.15, 3.4, 1.65, 4), (2.1, 3.4, 3.9, 4)])
    kammer = rect_minus((1.1, -3.9, 4.9, 0.9), [(4.4, -3.6, 5, 0.6), (1.3, -4, 2.9, -2.95), (2.85, -4, 4.4, -3.2)])
    doors = [(0.9, 2.0, 1.1, 3.2), (2.4, 0.9, 3.6, 1.1)]
    helper_mesh('Boden_Haus', stube + flur + kammer + doors, aux)
    helper_mesh('Zone_Stube_Sued', [(-5, -4, 1.0, 0.3)], aux, 0.01)
    helper_mesh('Zone_Stube_Nord', [(-5, -0.3, 1.0, 4)], aux, 0.01)
    helper_mesh('Zone_Flur', [(0.95, 0.85, 5, 4)], aux, 0.01)
    helper_mesh('Zone_Kammer', [(1.05, -4, 5, 1.15)], aux, 0.01)
    helper_mesh('Ausloeser_Notiz', [(-3.4, -1.7, -0.8, 1.7)], aux, 0.02)
    helper_mesh('Ausloeser_Kamin', [(-4.3, -1.2, -3.6, 1.2)], aux, 0.02)
    helper_mesh('Tuer_Turm_Eingang', [(4.45, 2.1, 4.9, 3.1)], aux, 0.02)

    mark('Start', -3.4, -2.8, (0.3, 1), room)
    mark('Haus_Tuer', 4.2, 2.6, (-1, 0), room)
    mark('Schluessel', -4.2, 0.85, (1, 0), room)
    mark('Sicherung', 3.6, -3.5, (1, 0), room, 0.9)
    mark('Munition', 3.1, 3.7, (1, 0), room, 0.46)
    mark('Gegner_Kammer', 3.4, -1.2, (-1, 0), room)

    # cameras: high in the corners, looking at their zone
    camera('Stube_Sued', (0.7, 3.15, 2.5), (-3.2, -2.2, 0.4), 18, room)
    camera('Stube_Nord', (0.55, -3.55, 2.4), (-3.4, 1.8, 0.6), 18, room)
    camera('Flur', (1.3, 1.3, 2.5), (4.4, 3.2, 0.7), 16, room)
    camera('Kammer', (1.6, 0.6, 2.5), (4.0, -3.2, 0.3), 16, room)
    return room


# ------------------------------------------------------------------------------------ tower

TX, TY = 14.0, 2.6   # tower centre
TR = 3.4             # inner radius


def build_tower():
    room = coll('Turm')
    occ = bpy.data.collections.new('Verdecker_Turm')
    room.children.link(occ)
    aux = bpy.data.collections.new('Hilfen_Turm')
    room.children.link(aux)
    n = 24
    floor_v = [(TX + (TR + 0.3) * math.cos(2 * math.pi * i / n), TY + (TR + 0.3) * math.sin(2 * math.pi * i / n), 0) for i in range(n)]
    mesh_obj('Turmboden', floor_v, [tuple(range(n))], MAT['steinboden'], room)
    mesh_obj('Turmdecke', [(x, y, 4.2) for x, y, _ in floor_v], [tuple(reversed(range(n)))], MAT['balken'], room)
    # round wall from segments; door at the west (180 deg), windows north-east and south
    seg = 2 * math.pi / n
    for i in range(n):
        a = (i + 0.5) * seg
        deg = math.degrees(a)
        cx, cy = TX + (TR + 0.12) * math.cos(a), TY + (TR + 0.12) * math.sin(a)
        width = 2 * (TR + 0.25) * math.tan(seg / 2) + 0.02
        if 165 < deg < 195:
            rotated_box(f'Turmwand_Tuer{i}', (cx, cy), (0.25, width, 4.2 - 2.2), a, MAT['stein'], room, 2.2)
            continue
        if 50 < deg < 66 or 280 < deg < 296:
            rotated_box(f'Turmwand_FU{i}', (cx, cy), (0.25, width, 1.3), a, MAT['stein'], room, 0)
            rotated_box(f'Turmwand_FO{i}', (cx, cy), (0.25, width, 4.2 - 2.3), a, MAT['stein'], room, 2.3)
            gx, gy = TX + (TR + 1.8) * math.cos(a), TY + (TR + 1.8) * math.sin(a)
            rotated_box(f'Turmfenster{i}', (gx, gy), (0.05, width + 1.0, 2.0), a, MAT['nacht'], room, 0.9)
            lx, ly = TX + (TR + 1.2) * math.cos(a), TY + (TR + 1.2) * math.sin(a)
            light(f'Turmmond{i}', 'AREA', (lx, ly, 2.6), 90, (0.45, 0.6, 1.0), room, 0.8, (TX, TY, 0))
            continue
        rotated_box(f'Turmwand{i}', (cx, cy), (0.25, width, 4.2), a, MAT['stein'], room, 0)
    boxes('Turm_Ausgangstuer', [((TX - TR - 0.2, TY - 0.95, 0), (TX - TR - 0.1, TY + 0.95, 2.2))], MAT['holz'], room)

    # spiral stairs along the north wall, in three pieces (each sorts with its own depth)
    steps = [[], [], []]
    for k in range(16):
        a = math.radians(160 - k * 9.5)
        z = 0.22 * (k + 1)
        r0, r1 = TR - 0.95, TR - 0.02
        part = min(2, k // 6)
        steps[part].append((a, z, r0, r1))
    for p, lst in enumerate(steps):
        verts, faces = [], []
        for a, z, r0, r1 in lst:
            da = math.radians(4.9)
            pts = [(r0, a - da), (r1, a - da * 1.2), (r1, a + da * 1.2), (r0, a + da)]
            o = len(verts)
            # stone step anchored in the wall
            for zz in (z - 0.16, z):
                for r, aa in pts:
                    verts.append((TX + r * math.cos(aa), TY + r * math.sin(aa), zz))
            faces += [tuple(i + o for i in q) for q in [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]]
            # wooden tread on top
            o = len(verts)
            for zz in (z, z + 0.05):
                for r, aa in ((r0 - 0.04, a - da * 1.05), (r1, a - da * 1.25), (r1, a + da * 1.25), (r0 - 0.04, a + da * 1.05)):
                    verts.append((TX + r * math.cos(aa), TY + r * math.sin(aa), zz))
            faces += [tuple(i + o for i in q) for q in [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]]
        ob = mesh_obj(f'Treppe{p + 1}', verts, faces, MAT['stein'], occ)
        ob.data.materials.append(MAT['holz'])
        for poly in ob.data.polygons:
            if poly.index % 12 >= 6:
                poly.material_index = 1
    # iron railing: a short post on every step and a hand rail along the post tops
    rail = []
    tops = []
    for k in range(16):
        a = math.radians(160 - k * 9.5)
        z = 0.22 * (k + 1) + 0.05
        r = TR - 0.95
        px, py = TX + r * math.cos(a), TY + r * math.sin(a)
        rail.append(((px - 0.018, py - 0.018, z), (px + 0.018, py + 0.018, z + 0.85)))
        tops.append((px, py, z + 0.85))
    verts, faces = [], []
    for i in range(len(tops) - 1):
        (x0, y0, z0), (x1, y1, z1) = tops[i], tops[i + 1]
        o = len(verts)
        for dz in (-0.025, 0.025):
            verts += [(x0, y0, z0 + dz), (x1, y1, z1 + dz)]
        verts += [(x0 + 0.02, y0, z0), (x1 + 0.02, y1, z1)]
        faces += [(o, o + 1, o + 3, o + 2), (o + 2, o + 3, o + 5, o + 4)]
    v2, f2 = [], []
    for a_, b_ in rail:
        vv, ff = box_geo(a_[0], a_[1], a_[2], b_[0], b_[1], b_[2], len(verts) + len(v2))
        v2 += vv
        f2 += ff
    mesh_obj('Gelaender', verts + v2, faces + f2, MAT['eisen'], occ)

    # generator (south-east), fuse box (east wall), crates and barrels, lantern
    def ring(deg, r=2.9):
        return TX + r * math.cos(math.radians(deg)), TY + r * math.sin(math.radians(deg))

    gx, gy = ring(262)
    cylinder('Generator', (gx, gy), 0.42, 0.2, 1.0, MAT['rost'], occ, 14)
    boxes('Generator_Sockel', [((gx - 0.65, gy - 0.4, 0), (gx + 0.75, gy + 0.45, 0.2)), ((gx + 0.42, gy - 0.3, 0.2), (gx + 0.75, gy + 0.3, 0.9))],
          MAT['eisen'], occ)
    ex = TX + TR - 0.05
    boxes('Sicherungskasten', [((ex - 0.18, TY - 0.35, 1.0), (ex, TY + 0.35, 1.8))], MAT['metall'], room)
    boxes('Kastenhebel', [((ex - 0.28, TY + 0.15, 1.3), (ex - 0.18, TY + 0.22, 1.55))], MAT['eisen'], room)
    boxes('Kastenlampe', [((ex - 0.2, TY - 0.2, 1.62), (ex - 0.18, TY - 0.1, 1.7))], MAT['rotlicht'], room)
    light('Notlicht', 'POINT', (ex - 0.35, TY - 0.15, 1.66), 12, (1.0, 0.05, 0.02), room, 0.05)
    boxes('Kabelstrang', [((ex - 0.04, TY - 0.05, 1.8), (ex, TY + 0.05, 4.2)), ((ex - 0.04, TY - 1.8, 0.05), (ex, TY - 0.05, 0.12))], MAT['russ'], room)
    kx, ky = ring(217)
    crate('Turmkiste1', kx, ky, 0.75, occ, 0.0, 0.3)
    crate('Turmkiste2', *ring(238), 0.55, room, 0.0, -0.2)
    cylinder('Fass_Turm', ring(200, 2.95), 0.3, 0.0, 0.85, MAT['holz'], room, 12)
    boxes('Laterne_Turm', [((kx - 0.08, ky - 0.08, 0.75), (kx + 0.08, ky + 0.08, 0.95))], MAT['lampe'], room)
    light('Turmlaterne', 'POINT', (kx + 0.15, ky + 0.15, 1.1), 35, (1.0, 0.55, 0.25), room, 0.1)
    cylinder('Seilrolle', ring(300), 0.3, 0.0, 0.3, MAT['tau'], room, 12, 0.24)

    # helpers: walkable disc (r = 2.35) plus the way to the door, zones, fuse box trigger, door
    wr = 2.35
    disc = [(TX + wr * math.cos(2 * math.pi * i / 16), TY + wr * math.sin(2 * math.pi * i / 16)) for i in range(16)]
    tris = [[(TX, TY), disc[i], disc[(i + 1) % 16]] for i in range(16)]
    helper_mesh('Boden_Turm', [(TX - TR + 0.05, TY - 0.55, TX - wr + 0.3, TY + 0.55)], aux, 0.0, tris)
    helper_mesh('Zone_Turm_Tuer', [(TX - TR - 0.3, TY - TR, TX + 0.4, TY + TR)], aux, 0.01)
    helper_mesh('Zone_Turm_Kasten', [(TX - 0.4, TY - TR, TX + TR + 0.3, TY + TR)], aux, 0.01)
    helper_mesh('Ausloeser_Kasten', [(TX + 1.7, TY - 0.6, TX + 2.5, TY + 0.6)], aux, 0.02)
    helper_mesh('Tuer_Haus_Tuer', [(TX - TR + 0.05, TY - 0.5, TX - TR + 0.7, TY + 0.5)], aux, 0.02)
    mark('Turm_Eingang', TX - 2.6, TY, (1, 0), room)
    mark('Gegner_Turm', TX + 1.0, TY + 1.2, (-1, 0), room)

    camera('Turm_Tuer', (TX + 2.3, TY - 2.3, 3.2), (TX - 2.2, TY + 0.6, 0.4), 16, room)
    camera('Turm_Kasten', (TX - 1.6, TY + 1.9, 1.55), (TX + 2.6, TY - 0.6, 1.0), 17, room)
    return room


# ------------------------------------------------------------------------------------ main

def readme():
    t = bpy.data.texts.new('LIESMICH')
    t.write("""PS1 IDE - Kulisse mit festen Kameras
====================================
Diese Datei wird mit blender/ps1_export.py exportiert (in der IDE: Build > Blender-Szene > Exportieren).
Danach neu bauen: die Kamerabilder landen als TIM auf der CD, src/level.c/.h enthalten den Rest.

Raum        = Sammlung direkt unter der Szenen-Sammlung, die Kameras enthaelt (hier: Haus, Turm)
Kamera      = jede Kamera im Raum (Brennweite und Lage frei, kein Shift)
Boden       = Mesh "Boden..."      begehbare Flaeche, Moebel als Loecher aussparen
Zone_<Kam>  = Mesh                  wer hier steht, wird von Kamera <Kam> gezeigt
Ausloeser_<Name> = Mesh             Bereich fuer LEVEL_TRIG_<NAME> (Notiz, Schalter ...)
Tuer_<Marke>     = Mesh             fuehrt zur Marke <Marke>
Empty       = Marke LEVEL_MARK_<NAME>, gruene Y-Achse = Blickrichtung
Sammlung "Verdecker..." = Objekte, hinter denen Figuren verschwinden koennen

Tipps
- 1 Blender-Einheit = 1 m = 100 Einheiten im Spiel.
- Kamera-Vorschau: Numpad 0. Die Kamera sieht genau den Bildausschnitt 320x240.
- Nur Boden/Zonen geaendert? Export mit "--no-render" spart das Rendern.
- Szenen-Eigenschaften ps1_samples / ps1_bpp steuern Qualitaet und Farbtiefe (8 oder 16 Bit).
""")


def main():
    out = sys.argv[sys.argv.index('--') + 1] if '--' in sys.argv else '//level.blend'
    reset()
    scene = bpy.context.scene
    scene.name = 'Leuchtturm'
    materials()
    world = bpy.data.worlds.new('Nacht')
    if bpy.app.version < (5, 0, 0):
        world.use_nodes = True
    world.node_tree.nodes['Background'].inputs['Color'].default_value = (0.004, 0.006, 0.012, 1)
    world.node_tree.nodes['Background'].inputs['Strength'].default_value = 1.0
    scene.world = world
    build_house()
    build_tower()
    readme()
    scene.camera = bpy.data.objects['Stube_Sued']
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 64
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 320
    scene.render.resolution_y = 240
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast' if 'AgX - Medium High Contrast' in [i.identifier for i in scene.view_settings.bl_rna.properties['look'].enum_items] else 'None'
    scene['ps1_samples'] = 64
    scene['ps1_mask_samples'] = 4
    scene['ps1_bpp'] = 8
    bpy.context.preferences.filepaths.save_version = 0   # keine level.blend1 als Sicherung daneben
    bpy.ops.wm.save_as_mainfile(filepath=out, compress=True)
    print('saved', out)


main()
