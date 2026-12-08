# ps1_export.py - Blender-Szene -> PS1-Kulisse mit festen Kameras (PS1 IDE, Lizenz: MIT)
#
# Aufruf aus der IDE: Menue "Build > Blender-Szene > Exportieren". Von Hand:
#   blender -b blender/level.blend --python blender/ps1_export.py -- [--project DIR] [--no-render] [--camera Name]
#   --no-render   nur Daten (Boden, Zonen, Marken ...), Kamerabilder und Masken bleiben, wie sie sind
#   --camera Name nur dieses Kamerabild neu rendern
# oder in Blender: Text-Editor, ps1_export.py oeffnen, "Skript ausfuehren".
#
# So wird die Szene gelesen (Namen ohne Gross-/Kleinschreibung, ".001" am Ende zaehlt nicht):
#   Raum              Sammlung direkt unter der Szenen-Sammlung, die mindestens eine Kamera enthaelt.
#                     Beim Betreten laedt das Spiel alle Kamerabilder des Raums in den Speicher.
#   Kamera            jede Kamera in einem Raum -> ein Hintergrundbild 320x240
#   Boden             Mesh "Boden" oder "Boden_...": begehbare Flaeche (Schraegen gehen, Stufen bis 40 cm)
#   Zone_<Kamera>     Mesh: wer hier steht, wird von <Kamera> gezeigt (Zonen duerfen sich ueberlappen)
#   Ausloeser_<Name>  Mesh: Bereich, den das Spiel abfragt (LEVEL_TRIG_<NAME>)
#   Tuer_<Marke>      Mesh: fuehrt zur Marke <Marke>, auch in einen anderen Raum
#   Empty             Marke LEVEL_MARK_<NAME>: Startpunkt, Gegenstand, Gegner ... Blickrichtung =
#                     gruene Y-Achse des Empty (Anzeige "Pfeile")
#   Sammlung "Verdecker..."  Objekte darin werden vor Figuren gezeichnet, die dahinter stehen.
#                     Lange Objekte (Wand, Tresen) besser in Stuecke teilen: jedes Stueck bekommt
#                     eine eigene Tiefe.
# Boden, Zonen, Ausloeser und Tueren sind Hilfsobjekte und werden nicht mitgerendert.
#
# Ergebnis: assets/level/*.png (Kamerabilder, landen als TIM auf der CD), src/level.c, src/level.h
# und die passenden Eintraege in ps1project.json. Einstellungen (Szenen-Eigenschaften, optional):
#   ps1_samples (64), ps1_mask_samples (4), ps1_denoise (1), ps1_bpp (8 oder 16)
import bpy
import math
import os
import re
import struct
import sys
import tempfile
import time
import zlib
import json

import numpy as np
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view

W, H = 320, 240            # Bildgroesse
ATLAS_Y = 256              # Verdecker-Ausschnitte ab dieser Bildzeile (zweite Texture-Page-Reihe)
ATLAS_H = 256
VRAM_X, VRAM_Y = 320, 0    # Platz der Kamerabilder im VRAM (rechts neben dem Bildspeicher)
CLUT_X, CLUT_Y = 0, 511
SECTOR = 2048
RENDERABLE = {'MESH', 'CURVE', 'SURFACE', 'META', 'FONT', 'CURVES', 'POINTCLOUD', 'VOLUME', 'GREASEPENCIL'}

BAYER = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], dtype=np.float32) + 0.5) / 16


class ExportError(Exception):
    pass


def log(msg):
    print(msg, flush=True)


# ------------------------------------------------------------------------------- Namen

def base_name(name):
    return re.sub(r'\.\d{3}$', '', name)


def ident(s):
    s = base_name(s).upper()
    for a, b in (('Ä', 'AE'), ('Ö', 'OE'), ('Ü', 'UE'), ('ß', 'SS')):
        s = s.replace(a, b)
    s = re.sub(r'[^A-Z0-9]+', '_', s).strip('_')
    if not s or s[0].isdigit():
        s = 'N' + s
    return s


def helper(name, *prefixes):
    """Rest des Namens nach einem Praefix ("Zone_Flur" -> "Flur"), '' fuer den blossen Praefix, sonst None."""
    n = base_name(name)
    low = n.lower()
    for p in prefixes:
        p = p.lower()
        if low == p:
            return ''
        if low.startswith(p) and low[len(p)] in '_ -':
            return n[len(p) + 1:].strip()
    return None


# ------------------------------------------------------------------------------- Koordinaten

def gvec(v):
    """Blender-Welt (Meter, z oben) -> Spiel (Zentimeter, y unten): (x, -z, y) * 100"""
    return Vector((v.x * 100.0, -v.z * 100.0, v.y * 100.0))


def gint(v, what):
    p = gvec(v)
    out = [int(round(c)) for c in p]
    if any(abs(c) > 32767 for c in out):
        raise ExportError(f'{what} liegt zu weit draussen ({v.x:.1f}, {v.y:.1f}, {v.z:.1f} m): erlaubt sind +-327 m.')
    return out


def world_tris(obj, depsgraph):
    ev = obj.evaluated_get(depsgraph)
    me = ev.to_mesh()
    me.calc_loop_triangles()
    mw = obj.matrix_world
    tris = [[mw @ me.vertices[i].co for i in t.vertices] for t in me.loop_triangles]
    ev.to_mesh_clear()
    return tris


def flat_area(p):
    return (p[1][0] - p[0][0]) * (p[2][2] - p[0][2]) - (p[1][2] - p[0][2]) * (p[2][0] - p[0][0])


# ------------------------------------------------------------------------------- Szene lesen

def collect(scene):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    rooms = [c for c in scene.collection.children if any(o.type == 'CAMERA' for o in c.all_objects)]
    if not rooms:
        raise ExportError('Keine Raeume gefunden: lege Kameras in eine Sammlung (Collection) direkt unter der Szenen-Sammlung.')

    def room_of(obj):
        for i, c in enumerate(rooms):
            if obj.name in c.all_objects:
                return i
        return -1

    occluders = set()
    for c in bpy.data.collections:
        if base_name(c.name).lower().startswith('verdecker'):
            occluders.update(o.name for o in c.all_objects if o.type in RENDERABLE)

    lvl = {'rooms': [], 'cams': [], 'floor': [], 'zones': [], 'trigs': [], 'doors': [], 'marks': [],
           'helpers': [], 'occluders': [], 'warnings': []}
    for i, c in enumerate(rooms):
        lvl['rooms'].append({'name': base_name(c.name), 'ident': ident(c.name)})

    objs = [o for o in scene.objects]
    cams, floors, zones, trigs, doors, marks = [], [], [], [], [], []
    for o in objs:
        r = room_of(o)
        if o.type == 'CAMERA':
            if r >= 0:
                cams.append((r, o))
            continue
        if o.type == 'EMPTY':
            if r >= 0:
                marks.append((r, o))
            continue
        if o.type != 'MESH':
            continue
        kind = None
        if helper(o.name, 'Boden') is not None:
            kind = floors
        elif helper(o.name, 'Zone') is not None:
            kind = zones
        elif helper(o.name, 'Ausloeser', 'Auslöser') is not None:
            kind = trigs
        elif helper(o.name, 'Tuer', 'Tür') is not None:
            kind = doors
        if kind is None:
            continue
        lvl['helpers'].append(o)
        if r < 0:
            raise ExportError(f'"{o.name}" liegt in keinem Raum (Sammlung mit Kamera).')
        kind.append((r, o))

    # Kameras: nach Raum, dann Name
    cams.sort(key=lambda t: (t[0], base_name(t[1].name).lower()))
    names = {}
    for r, o in cams:
        key = (r, base_name(o.name).lower())
        if key in names:
            raise ExportError(f'Zwei Kameras heissen "{base_name(o.name)}" im Raum {lvl["rooms"][r]["name"]}.')
        names[key] = len(lvl['cams'])
        lvl['cams'].append({'obj': o, 'name': base_name(o.name), 'room': r, 'ident': ident(o.name)})

    # Marken (Empties): Namen muessen eindeutig sein
    mark_ids = {}
    marks.sort(key=lambda t: (t[0], base_name(t[1].name).lower()))
    for r, o in marks:
        nid = ident(o.name)
        if nid in mark_ids:
            raise ExportError(f'Zwei Marken heissen "{base_name(o.name)}" (Empties brauchen eindeutige Namen).')
        mw = o.matrix_world
        ax = mw.to_3x3() @ Vector((0, 1, 0))
        yaw = int(round(math.atan2(ax.x, ax.y) / (2 * math.pi) * 4096)) & 4095
        x, y, z = gint(mw.translation, f'Marke {o.name}')
        mark_ids[nid] = len(lvl['marks'])
        lvl['marks'].append({'name': base_name(o.name), 'ident': nid, 'pos': (x, y, z), 'yaw': yaw, 'room': r})

    for r, o in floors:
        n = 0
        for t in world_tris(o, depsgraph):
            p = [gint(v, f'Boden {o.name}') for v in t]
            if abs(flat_area(p)) < 4:
                continue   # senkrechte Flaechen tragen nicht
            lvl['floor'].append({'room': r, 'p': p})
            n += 1
        if not n:
            lvl['warnings'].append(f'Boden "{o.name}" hat keine waagrechten Flaechen.')

    def areas(items, kind, resolve):
        out = lvl[kind]
        for r, o in items:
            target = resolve(r, o)
            for t in world_tris(o, depsgraph):
                p = [gint(v, o.name) for v in t]
                if abs(flat_area(p)) < 4:
                    continue
                y = int(round(sum(q[1] for q in p) / 3))
                out.append({'room': r, 'p': p, 'y': y, 'id': target, 'obj': o.name})

    def zone_cam(r, o):
        name = helper(o.name, 'Zone').lower()
        if (r, name) not in names:
            raise ExportError(f'"{o.name}": im Raum {lvl["rooms"][r]["name"]} gibt es keine Kamera "{helper(o.name, "Zone")}".')
        return names[(r, name)]

    trig_ids = {}

    def trig_id(r, o):
        nid = ident(helper(o.name, 'Ausloeser', 'Auslöser') or 'AUSLOESER')
        if nid not in trig_ids:
            trig_ids[nid] = len(trig_ids)
        return trig_ids[nid]

    def door_target(r, o):
        nid = ident(helper(o.name, 'Tuer', 'Tür') or '')
        if nid not in mark_ids:
            raise ExportError(f'"{o.name}": es gibt keine Marke (Empty) "{helper(o.name, "Tuer", "Tür")}" als Ziel.')
        return mark_ids[nid]

    areas(zones, 'zones', zone_cam)
    areas(trigs, 'trigs', trig_id)
    areas(doors, 'doors', door_target)
    lvl['trig_ids'] = trig_ids

    for name in sorted(occluders):
        o = bpy.data.objects.get(name)
        if o and not o.hide_render and o.name in scene.objects:
            lvl['occluders'].append((room_of(o), o))

    # Bodenstuecke ohne Kamerazone fallen sonst erst im Spiel auf
    missing = 0
    for f in lvl['floor']:
        cx = sum(q[0] for q in f['p']) / 3
        cz = sum(q[2] for q in f['p']) / 3
        if not any(z['room'] == f['room'] and inside(z['p'], cx, cz) for z in lvl['zones']):
            missing += 1
            if missing <= 3:
                lvl['warnings'].append(f'Boden bei ({cx / 100:.1f}, {cz / 100:.1f} m) im Raum {lvl["rooms"][f["room"]]["name"]} liegt in keiner Kamerazone.')
    for i, room in enumerate(lvl['rooms']):
        if not any(f['room'] == i for f in lvl['floor']):
            lvl['warnings'].append(f'Raum {room["name"]} hat keinen Boden ("Boden"-Mesh): dort kann niemand laufen.')
    return lvl


def inside(p, x, z):
    def e(a, b):
        return (b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0])
    e0, e1, e2 = e(p[0], p[1]), e(p[1], p[2]), e(p[2], p[0])
    return (e0 >= 0 and e1 >= 0 and e2 >= 0) or (e0 <= 0 and e1 <= 0 and e2 <= 0)


# ------------------------------------------------------------------------------- Kamera

def camera_view(cam):
    mw = cam.matrix_world
    R = mw.to_3x3().normalized()
    right, up, back = R.col[0], R.col[1], R.col[2]
    rows = [gvec(right) / 100.0, gvec(-up) / 100.0, gvec(-back) / 100.0]
    eye = gvec(mw.translation)
    m = [[int(round(c * 4096)) for c in row] for row in rows]
    t = [-int(round(row.dot(eye))) for row in rows]
    cd = cam.data
    warn = []
    if cd.type != 'PERSP':
        warn.append(f'Kamera {cam.name}: nur perspektivische Kameras werden unterstuetzt.')
    if cd.sensor_fit == 'VERTICAL':
        h = cd.lens / cd.sensor_height * H
    else:
        h = cd.lens / cd.sensor_width * W
    if abs(cd.shift_x) > 1e-4 or abs(cd.shift_y) > 1e-4:
        warn.append(f'Kamera {cam.name}: Shift X/Y wird nicht unterstuetzt (Bild und 3D passen sonst nicht zusammen).')
    return {'m': m, 't': t, 'h': int(round(h)), 'rows': rows, 'eye': eye, 'warnings': warn}


def depth_of(view, world_point):
    p = gvec(world_point)
    return view['rows'][2].dot(p - view['eye'])


# ------------------------------------------------------------------------------- Rendern

class Saved:
    """Merkt sich Einstellungen und stellt sie nach dem Export wieder her (wichtig in der Oberflaeche)."""

    def __init__(self):
        self.items = []

    def set(self, owner, attr, value):
        self.items.append((owner, attr, getattr(owner, attr)))
        setattr(owner, attr, value)

    def restore(self):
        for owner, attr, value in reversed(self.items):
            try:
                setattr(owner, attr, value)
            except Exception:
                pass


def load_png(path):
    img = bpy.data.images.load(path, check_existing=False)
    try:
        img.colorspace_settings.name = 'Non-Color'
        w, h = img.size
        px = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(px)
    finally:
        bpy.data.images.remove(img)
    return np.clip(np.round(px.reshape(h, w, 4)[::-1] * 255.0), 0, 255).astype(np.uint8)


def write_png(path, rgba):
    h, w = rgba.shape[:2]
    raw = b''.join(b'\x00' + rgba[y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)

    png = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
           chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
    if os.path.exists(path):
        with open(path, 'rb') as f:
            if f.read() == png:
                return False
    with open(path, 'wb') as f:
        f.write(png)
    return True


def dither15(rgb):
    """Geordnetes Dithering auf 5 Bit pro Kanal (wie der PS1-Bildspeicher). Jedes Pixel haengt nur
    von seiner Bildschirmposition ab: Verdecker-Ausschnitte passen deshalb exakt zum Hintergrund."""
    h, w = rgb.shape[:2]
    th = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w, None]
    q = np.clip(np.floor(rgb.astype(np.float32) * (31.0 / 255.0) + th), 0, 31)
    return np.round(q * (255.0 / 31.0)).astype(np.uint8)


def render(scene, path):
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    return load_png(path)


def pack_masks(rects):
    """Regal-Packen der Ausschnitte in 320 x 256 Pixel. rects: [(w, h)] -> Positionen (oder None), Hoehe"""
    order = sorted(range(len(rects)), key=lambda i: -rects[i][1])
    pos = [None] * len(rects)
    x = y = shelf = 0
    for i in order:
        w, h = rects[i]
        if x + w > W:
            y += shelf
            x = shelf = 0
        if y + h > ATLAS_H:
            continue
        pos[i] = (x, y)
        x += w
        shelf = max(shelf, h)
    return pos, y + shelf


def visible_in(cam, scene, obj):
    pts = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    cs = [world_to_camera_view(scene, cam, p) for p in pts]
    if all(c.z <= 0 for c in cs):
        return False
    xs = [c.x for c in cs if c.z > 0]
    ys = [c.y for c in cs if c.z > 0]
    return max(xs) >= 0 and min(xs) <= 1 and max(ys) >= 0 and min(ys) <= 1


def render_camera(scene, cam, view, lvl, renderables, opts, tmp):
    saved = Saved()
    try:
        saved.set(scene, 'camera', cam)
        saved.set(scene.render, 'film_transparent', False)
        for o in renderables:
            saved.set(o, 'is_holdout', False)
        rgba = render(scene, os.path.join(tmp, 'bild.png'))
        bg = dither15(rgba[:, :, :3])

        masks = []
        # Verdecker aus dem eigenen Raum (oder aus keinem Raum), die ins Bild ragen
        room = next(c['room'] for c in lvl['cams'] if c['obj'] == cam)
        cands = [o for r, o in lvl['occluders'] if r in (room, -1) and visible_in(cam, scene, o)]
        if cands:
            saved.set(scene.render, 'film_transparent', True)
            saved.set(scene.cycles, 'samples', opts['mask_samples'])
            saved.set(scene.cycles, 'use_denoising', False)
            saved.set(scene.cycles, 'max_bounces', 0)
        for occ in cands:
            for o in renderables:
                o.is_holdout = (o != occ)
            a = render(scene, os.path.join(tmp, 'maske.png'))[:, :, 3] >= 128
            ys, xs = np.nonzero(a)
            if not len(xs):
                continue
            x0, x1, y0, y1 = int(xs.min()), int(xs.max()) + 1, int(ys.min()), int(ys.max()) + 1
            center = occ.matrix_world @ (sum((Vector(c) for c in occ.bound_box), Vector()) / 8)
            depth = depth_of(view, center)
            if depth <= 0:
                continue
            masks.append({'obj': occ.name, 'sx': x0, 'sy': y0, 'w': x1 - x0, 'h': y1 - y0,
                          'depth': int(round(depth)), 'alpha': a[y0:y1, x0:x1]})
    finally:
        saved.restore()

    pos, used = pack_masks([(m['w'], m['h']) for m in masks])
    height = ATLAS_Y + used if masks else H
    img = np.zeros((height, W, 4), dtype=np.uint8)
    img[:H, :, :3] = bg
    img[:H, :, 3] = 255
    out = []
    for m, p in zip(masks, pos):
        if p is None:
            lvl['warnings'].append(f'Kamera {cam.name}: kein Platz mehr fuer den Verdecker {m["obj"]} (Bild zu voll).')
            continue
        u, v = p[0], ATLAS_Y + p[1]
        part = img[v:v + m['h'], u:u + m['w']]
        part[:, :, :3] = bg[m['sy']:m['sy'] + m['h'], m['sx']:m['sx'] + m['w']]
        part[:, :, 3] = np.where(m['alpha'], 255, 0)
        out.append({'obj': m['obj'], 'sx': m['sx'], 'sy': m['sy'], 'u': u, 'v': v, 'w': m['w'], 'h': m['h'], 'depth': m['depth']})
    return img, out


def tim_bytes(height, bpp):
    size = 8 + 12 + W * height * 2 if bpp == 16 else 8 + 12 + 512 + 12 + W * height
    return (size + SECTOR - 1) // SECTOR * SECTOR


# ------------------------------------------------------------------------------- C-Dateien

def write_if_changed(path, text):
    if os.path.exists(path):
        with open(path, 'r', encoding='utf-8') as f:
            if f.read() == text:
                return False
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    return True


def c_area(a):
    p = a['p']
    return f'{{ {{{p[0][0]}, {p[1][0]}, {p[2][0]}}}, {{{p[0][2]}, {p[1][2]}, {p[2][2]}}}, {a["y"]}, {a["id"]} }}'


def write_c(proj, lvl, cams, blend_name):
    L = ['/* level.c - erzeugt von blender/ps1_export.py aus blender/%s. Nicht von Hand aendern:' % blend_name,
         ' * in Blender aendern und neu exportieren (Build > Blender-Szene > Exportieren). */',
         '#include "level.h"', '#include "assets.h"', '']
    for i, c in enumerate(cams):
        if c['masks']:
            L.append(f'static const StageMask masks{i}[] = {{   /* {c["name"]} */')
            for m in c['masks']:
                L.append(f'    {{ {m["sx"]}, {m["sy"]}, {m["u"]}, {m["v"]}, {m["w"]}, {m["h"]}, {m["depth"]} }},   /* {m["obj"]} */')
            L.append('};')
    L.append('')
    L.append('static const StageCamera cams[] = {')
    for i, c in enumerate(cams):
        m, t = c['view']['m'], c['view']['t']
        mat = '{ {' + ', '.join('{%d, %d, %d}' % tuple(r) for r in m) + '}, {%d, %d, %d} }' % tuple(t)
        masks = f'masks{i}' if c['masks'] else '0'
        L.append(f'    {{ {mat}, {c["view"]["h"]}, {c["room"]}, DISC_{c["macro"]}, {c["bytes"]}, {len(c["masks"])}, {masks} }},   /* {c["name"]} */')
    L.append('};')

    def by_room(items):
        return sorted(items, key=lambda a: a['room'])

    floor = by_room(lvl['floor'])
    L.append('')
    L.append('static const StageTri floor[] = {')
    for f in floor:
        p = f['p']
        L.append(f'    {{ {{{p[0][0]}, {p[1][0]}, {p[2][0]}}}, {{{p[0][1]}, {p[1][1]}, {p[2][1]}}}, {{{p[0][2]}, {p[1][2]}, {p[2][2]}}} }},')
    if not floor:
        L.append('    { {0, 0, 0}, {0, 0, 0}, {0, 0, 0} }')
    L.append('};')
    lists = {}
    for kind in ('zones', 'trigs', 'doors'):
        items = by_room(lvl[kind])
        lists[kind] = items
        L.append('')
        L.append(f'static const StageArea {kind}[] = {{')
        for a in items:
            L.append(f'    {c_area(a)},   /* {base_name(a["obj"])} */')
        if not items:
            L.append('    { {0, 0, 0}, {0, 0, 0}, 0, -1 }')
        L.append('};')
    L.append('')
    L.append('static const StageMark marks[] = {')
    for mk in lvl['marks']:
        x, y, z = mk['pos']
        L.append(f'    {{ {x}, {y}, {z}, {mk["yaw"]}, {mk["room"]} }},   /* {mk["name"]} */')
    if not lvl['marks']:
        L.append('    { 0, 0, 0, 0, 0 }')
    L.append('};')
    L.append('')
    L.append('static const StageRoom rooms[] = {')

    def span(items, r):
        idx = [i for i, a in enumerate(items) if a['room'] == r]
        return (idx[0], len(idx)) if idx else (0, 0)

    for r, room in enumerate(lvl['rooms']):
        c0 = [i for i, c in enumerate(cams) if c['room'] == r]
        parts = [(c0[0] if c0 else 0, len(c0)), span(floor, r), span(lists['zones'], r), span(lists['trigs'], r), span(lists['doors'], r)]
        L.append('    { ' + ', '.join(f'{a}, {b}' for a, b in parts) + f' }},   /* {room["name"]} */')
    L.append('};')
    L.append('')
    L.append(f'const Stage level = {{ {len(lvl["rooms"])}, rooms, cams, floor, zones, trigs, doors, {len(lvl["marks"])}, marks }};')
    L.append('')

    pool = 0
    for r in range(len(lvl['rooms'])):
        pool = max(pool, sum(c['bytes'] for c in cams if c['room'] == r))
    Hh = ['/* level.h - erzeugt von blender/ps1_export.py aus blender/%s. Nicht von Hand aendern. */' % blend_name,
          '#ifndef LEVEL_H', '#define LEVEL_H', '', '#include "ps1lib/stage.h"', '',
          'extern const Stage level;', '',
          '/* Speicher fuer die Kamerabilder des groessten Raums: static u_long pool[LEVEL_POOL_WORDS]; */',
          f'#define LEVEL_POOL_BYTES {pool}', '#define LEVEL_POOL_WORDS (LEVEL_POOL_BYTES / 4)', '',
          f'#define LEVEL_ROOMS {len(lvl["rooms"])}']
    Hh += [f'#define LEVEL_ROOM_{r["ident"]} {i}' for i, r in enumerate(lvl['rooms'])]
    Hh += ['', f'#define LEVEL_CAMS {len(cams)}']
    Hh += [f'#define LEVEL_CAM_{c["ident"]} {i}' for i, c in enumerate(cams)]
    Hh += ['', f'#define LEVEL_TRIGS {len(lvl["trig_ids"])}']
    Hh += [f'#define LEVEL_TRIG_{n} {i}' for n, i in sorted(lvl['trig_ids'].items(), key=lambda t: t[1])]
    Hh += ['', f'#define LEVEL_MARKS {len(lvl["marks"])}']
    Hh += [f'#define LEVEL_MARK_{m["ident"]} {i}' for i, m in enumerate(lvl['marks'])]
    Hh += ['', '#endif', '']
    a = write_if_changed(os.path.join(proj, 'src', 'level.c'), '\n'.join(L))
    b = write_if_changed(os.path.join(proj, 'src', 'level.h'), '\n'.join(Hh))
    return a or b


def update_project(proj, cams, bpp):
    path = os.path.join(proj, 'ps1project.json')
    with open(path, 'r', encoding='utf-8') as f:
        text = f.read()
    cfg = json.loads(text)
    assets = cfg.get('assets', [])
    old = [a for a in assets if a.get('blender')]
    first = next((i for i, a in enumerate(assets) if a.get('blender')), len(assets))
    keep = [a for a in assets if not a.get('blender')]
    new = []
    for i, c in enumerate(cams):
        new.append({
            'id': c['asset'], 'type': 'tim', 'source': c['source'], 'embed': False, 'disc': True,
            'discName': f'LV{i:02d}.TIM', 'blender': True,
            'options': {'bpp': bpp, 'placement': 'manual', 'x': VRAM_X, 'y': VRAM_Y, 'clutX': CLUT_X, 'clutY': CLUT_Y,
                        'transparency': 'alpha', 'semiTransparent': False, 'dither': False, 'multiPage': True},
        })
    pos = min(first, len(keep))
    cfg['assets'] = keep[:pos] + new + keep[pos:]
    out = json.dumps(cfg, indent=2, ensure_ascii=False) + '\n'
    if out != text:
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write(out)
    used = {c['source'] for c in cams}
    for a in old:
        if a['source'] not in used:
            p = os.path.join(proj, a['source'])
            if os.path.exists(p):
                os.remove(p)
                log(f'  entfernt: {a["source"]}')


# ------------------------------------------------------------------------------- Ablauf

def parse_args():
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    opts = {'project': None, 'render': True, 'only': None}
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == '--project' and i + 1 < len(argv):
            opts['project'] = argv[i + 1]
            i += 1
        elif a == '--no-render':
            opts['render'] = False
        elif a == '--camera' and i + 1 < len(argv):
            opts['only'] = argv[i + 1].lower()
            i += 1
        i += 1
    return opts


def export():
    t0 = time.time()
    args = parse_args()
    blend = bpy.data.filepath
    if not blend and not args['project']:
        raise ExportError('Die Blender-Datei ist noch nicht gespeichert (sie gehoert in den Ordner blender/ des Projekts).')
    proj = os.path.abspath(args['project'] or os.path.dirname(os.path.dirname(blend)))
    if not os.path.exists(os.path.join(proj, 'ps1project.json')):
        raise ExportError(f'Kein PS1-IDE-Projekt gefunden in {proj} (die .blend-Datei gehoert nach <Projekt>/blender/).')
    scene = bpy.context.scene
    opts = {
        'samples': int(scene.get('ps1_samples', 64)),
        'mask_samples': int(scene.get('ps1_mask_samples', 4)),
        'denoise': bool(scene.get('ps1_denoise', 1)),
        'bpp': 16 if int(scene.get('ps1_bpp', 8)) == 16 else 8,
    }
    log(f'PS1-Export: {os.path.basename(blend) or "Szene"} -> {proj}')
    lvl = collect(scene)
    log(f'  {len(lvl["rooms"])} Raeume, {len(lvl["cams"])} Kameras, {len(lvl["floor"])} Bodendreiecke, '
        f'{len(lvl["zones"])} Zonendreiecke, {len(lvl["trig_ids"])} Ausloeser, {len(lvl["doors"])} Tuerdreiecke, '
        f'{len(lvl["marks"])} Marken, {len(lvl["occluders"])} Verdecker')

    outdir = os.path.join(proj, 'assets', 'level')
    os.makedirs(outdir, exist_ok=True)
    cache_path = os.path.join(outdir, 'level.json')
    cache = {}
    if os.path.exists(cache_path):
        with open(cache_path, 'r', encoding='utf-8') as f:
            cache = json.load(f)

    saved = Saved()
    tmp = tempfile.mkdtemp(prefix='ps1export_')
    cams = []
    try:
        if args['render']:
            r = scene.render
            saved.set(r, 'engine', 'CYCLES')
            saved.set(scene.cycles, 'device', 'CPU')
            saved.set(scene.cycles, 'samples', opts['samples'])
            saved.set(scene.cycles, 'use_denoising', opts['denoise'])
            saved.set(r, 'resolution_x', W)
            saved.set(r, 'resolution_y', H)
            saved.set(r, 'resolution_percentage', 100)
            saved.set(r, 'pixel_aspect_x', 1)
            saved.set(r, 'pixel_aspect_y', 1)
            saved.set(r, 'use_border', False)
            saved.set(r.image_settings, 'file_format', 'PNG')
            saved.set(r.image_settings, 'color_mode', 'RGBA')
            saved.set(r.image_settings, 'color_depth', '8')
            saved.set(r, 'filepath', r.filepath)
            for o in lvl['helpers']:
                saved.set(o, 'hide_render', True)
        renderables = [o for o in scene.objects if o.type in RENDERABLE and not o.hide_render]

        for i, c in enumerate(lvl['cams']):
            view = camera_view(c['obj'])
            lvl['warnings'] += view['warnings']
            room = lvl['rooms'][c['room']]
            asset = 'lv_' + ident(room['name'] + '_' + c['name']).lower()
            source = f'assets/level/{asset[3:]}.png'
            entry = {'name': c['name'], 'room': c['room'], 'ident': c['ident'], 'view': view, 'asset': asset,
                     'macro': asset.upper(), 'source': source}
            png = os.path.join(proj, source)
            todo = args['render'] and (args['only'] is None or args['only'] == c['name'].lower())
            if todo:
                t1 = time.time()
                img, masks = render_camera(scene, c['obj'], view, lvl, renderables, opts, tmp)
                changed = write_png(png, img)
                cache[asset] = {'height': int(img.shape[0]), 'masks': masks}
                log(f'  Kamera {i + 1}/{len(lvl["cams"])}: {room["name"]} / {c["name"]}  {len(masks)} Verdecker, '
                    f'{time.time() - t1:.1f} s{"" if changed else " (unveraendert)"}')
            elif asset not in cache or not os.path.exists(png):
                raise ExportError(f'Kamera {c["name"]} wurde noch nie gerendert: einmal ohne --no-render exportieren.')
            entry['masks'] = cache[asset]['masks']
            entry['bytes'] = tim_bytes(cache[asset]['height'], opts['bpp'])
            cams.append(entry)
    finally:
        saved.restore()
        for f in os.listdir(tmp):
            os.remove(os.path.join(tmp, f))
        os.rmdir(tmp)

    cache = {k: v for k, v in cache.items() if any(c['asset'] == k for c in cams)}
    write_if_changed(cache_path, json.dumps(cache, indent=1) + '\n')
    write_c(proj, lvl, cams, os.path.basename(blend) or 'level.blend')
    update_project(proj, cams, opts['bpp'])
    for w in lvl['warnings']:
        log('Warnung: ' + w)
    log(f'Fertig in {time.time() - t0:.1f} s: src/level.c, src/level.h, {len(cams)} Kamerabilder in assets/level/')


def main():
    try:
        export()
    except ExportError as e:
        log('FEHLER: ' + str(e))
        if bpy.app.background:
            sys.exit(1)
        raise


if __name__ == '__main__':
    main()
