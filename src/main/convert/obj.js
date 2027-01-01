'use strict';
// Wavefront OBJ (+ MTL) -> PSM1, the mesh format read by ps1lib/r3d.
//
// PSM1 layout (little endian, all offsets from the start of the file, 4-byte aligned):
//   header  48 bytes   magic "PSM1", version, flags, counts, radius, texture size, bbox, offsets
//   verts   nframes * nverts * SVECTOR {short x, y, z, pad}      (PS1 axes: x right, y down, z forward)
//   faces   nfaces * 36 bytes:
//             u_short v[4]        vertex indices (v[3] unused for triangles)
//             CVECTOR col[4]      corner colours (lighting baked in); col[0].cd = face flags
//             u_char  uv[4][2]    texture coordinates relative to the texture's top left corner
//             CVECTOR lod         average texture colour, used when the face is drawn untextured (LOD)
//   bones   nbones * {u_short firstVertex, u_short count}   vertices are sorted by bone
//
// Faces are stored so that front faces have a positive GTE NCLIP value, quads in PS1 vertex order
// (0 1 / 2 3, i.e. the second triangle is 1 2 3).
const { tr } = require('../i18n');

const FACE_QUAD = 1;
const FACE_TEX = 2;
const FACE_GOURAUD = 4;
const FACE_DOUBLE = 8;
const FACE_SEMI = 16;

const HEADER_SIZE = 48;
const FACE_SIZE = 36;
const MAX_VERTS = 0xffff;
/** Vertex buffer size of ps1lib/r3d (R3D_MAX_VERTS). */
const RUNTIME_MAX_VERTS = 1536;

const DEFAULT_MESH_OPTIONS = {
  scale: 100,
  axis: 'y-up', // 'y-up' (Blender, Maya, …): y and z are flipped for the PS1; 'none': taken over unchanged
  origin: 'keep', // 'keep' | 'center' | 'bottom' (centred, standing on y = 0)
  texture: '', // id of a TIM asset
  lighting: 'baked', // 'baked' | 'none'
  shading: 'smooth', // 'smooth' | 'flat'
  ambient: 45, // percent
  doubleSided: false,
  bones: false, // OBJ objects/groups become bones (vertices sorted by bone)
  frames: 'none', // 'none' | 'sequence' | [list of OBJ files]
  subdivide: 0, // split faces into pieces with edges of at most this length (PS1 units), 0 = off
};

// light from above, slightly from the front right (OBJ space: y up, z towards the viewer)
const LIGHT = normalize([0.35, 0.85, 0.4]);

function normalize(v) {
  const l = Math.hypot(v[0], v[1], v[2]) || 1;
  return [v[0] / l, v[1] / l, v[2] / l];
}
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);

/**
 * Parse OBJ text. Returns positions, uvs, normals, vertex colours (if present) and faces
 * [{ corners: [{p, t, n}], material, group }].
 */
function parseObj(text) {
  const positions = [];
  const colors = [];
  const uvs = [];
  const normals = [];
  const faces = [];
  const mtllibs = [];
  const groups = [];
  let material = null;
  let group = 'default';
  let hasColors = false;
  const lines = text.split(/\r?\n/);
  for (let ln = 0; ln < lines.length; ln++) {
    let line = lines[ln];
    while (line.endsWith('\\') && ln + 1 < lines.length) line = line.slice(0, -1) + ' ' + lines[++ln];
    const hash = line.indexOf('#');
    if (hash >= 0) line = line.slice(0, hash);
    const parts = line.trim().split(/\s+/);
    const kw = parts[0];
    if (!kw) continue;
    const num = (i) => Number(parts[i]);
    switch (kw) {
      case 'v':
        positions.push([num(1), num(2), num(3)]);
        if (parts.length >= 7) {
          colors[positions.length - 1] = [num(4), num(5), num(6)];
          hasColors = true;
        }
        break;
      case 'vt':
        uvs.push([num(1), parts.length > 2 ? num(2) : 0]);
        break;
      case 'vn':
        normals.push(normalize([num(1), num(2), num(3)]));
        break;
      case 'f': {
        const corners = [];
        for (let i = 1; i < parts.length; i++) {
          const [p, t, n] = parts[i].split('/');
          const idx = (s, len) => {
            if (s === undefined || s === '') return -1;
            const k = parseInt(s, 10);
            return k < 0 ? len + k : k - 1;
          };
          corners.push({ p: idx(p, positions.length), t: idx(t, uvs.length), n: idx(n, normals.length) });
        }
        if (corners.length >= 3) {
          for (const c of corners) {
            if (c.p < 0 || c.p >= positions.length) throw new Error(tr('Zeile {line}: Vertex-Index außerhalb des Bereichs', { line: ln + 1 }));
          }
          faces.push({ corners, material, group, line: ln + 1 });
        }
        break;
      }
      case 'o':
      case 'g':
        group = parts.slice(1).join(' ') || 'default';
        if (!groups.includes(group)) groups.push(group);
        break;
      case 'usemtl':
        material = parts.slice(1).join(' ');
        break;
      case 'mtllib':
        mtllibs.push(line.trim().slice(7).trim());
        break;
      default:
        break;
    }
  }
  return { positions, colors: hasColors ? colors : null, uvs, normals, faces, mtllibs, groups };
}

/** Parse MTL text: { name: { kd: [r,g,b], alpha, map } } */
function parseMtl(text) {
  const out = {};
  let cur = null;
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.replace(/#.*/, '').trim();
    if (!line) continue;
    const parts = line.split(/\s+/);
    const kw = parts[0];
    if (kw === 'newmtl') {
      cur = { kd: [0.8, 0.8, 0.8], alpha: 1, map: null };
      out[parts.slice(1).join(' ')] = cur;
    } else if (!cur) {
      continue;
    } else if (kw === 'Kd') {
      cur.kd = [Number(parts[1]), Number(parts[2]), Number(parts[3])];
    } else if (kw === 'd') {
      cur.alpha = Number(parts[1]);
    } else if (kw === 'Tr') {
      cur.alpha = 1 - Number(parts[1]);
    } else if (kw === 'map_Kd') {
      cur.map = parts[parts.length - 1];
    }
  }
  return out;
}

/** Average colour of a texture around the given UV points (0..1, OBJ orientation). */
function sampleAverage(tex, points) {
  if (!tex || !tex.rgba) return null;
  let r = 0;
  let g = 0;
  let b = 0;
  let n = 0;
  for (const [u, v] of points) {
    const x = clamp(Math.floor(u * tex.width), 0, tex.width - 1);
    const y = clamp(Math.floor((1 - v) * tex.height), 0, tex.height - 1);
    // 3x3 neighbourhood for a slightly smoother average
    for (let dy = -1; dy <= 1; dy++) {
      for (let dx = -1; dx <= 1; dx++) {
        const px = clamp(x + dx, 0, tex.width - 1);
        const py = clamp(y + dy, 0, tex.height - 1);
        const o = (py * tex.width + px) * 4;
        if (tex.rgba[o + 3] < 128) continue;
        r += tex.rgba[o];
        g += tex.rgba[o + 1];
        b += tex.rgba[o + 2];
        n++;
      }
    }
  }
  return n ? [r / n, g / n, b / n] : null;
}

/**
 * Split large faces into a grid of smaller ones (quads -> nu x nv quads, triangles -> n*n triangles).
 * r3d drops a face as soon as one corner is behind the camera and sorts every face by a single
 * depth: one huge floor polygon vanishes near the camera or covers whoever stands on it.
 * New points are weighted mixes of the original vertices; points on a shared edge get the same
 * index in both faces (no cracks if both split that edge alike). All animation frames, UVs,
 * normals and vertex colours are interpolated with the same weights.
 * @returns {{frames, polys}} new frame objects and polygons (inputs stay untouched)
 */
function subdivideFaces(frames, polys, maxLen) {
  const base = frames[0];
  const out = frames.map((fr) => ({ ...fr, positions: fr.positions.slice() }));
  const uvs = base.uvs.slice();
  const normals = base.normals.slice();
  const colors = base.colors ? base.colors.slice() : null;
  const shared = new Map(); // weight key -> position index
  const mix = (list, weights) => {
    const r = [0, 0, 0];
    for (const [i, w] of weights) for (let k = 0; k < list[i].length; k++) r[k] += list[i][k] * w;
    return r.slice(0, list[weights[0][0]].length);
  };
  const dist = (a, b) => Math.hypot(...sub(base.positions[a], base.positions[b]));

  // corner weights -> one point: position index (shared), uv and normal index (per face)
  const point = (corners, cw) => {
    const byPos = new Map();
    cw.forEach((w, k) => {
      if (w > 1e-9) byPos.set(corners[k].p, (byPos.get(corners[k].p) || 0) + w);
    });
    const ws = [...byPos].sort((a, b) => a[0] - b[0]);
    let p;
    if (ws.length === 1) {
      p = ws[0][0];
    } else {
      const key = ws.map(([i, w]) => `${i}:${w.toFixed(9)}`).join(' ');
      p = shared.get(key);
      if (p === undefined) {
        p = out[0].positions.length;
        for (const fr of out) fr.positions.push(mix(fr.positions, ws));
        if (colors) colors[p] = ws.every(([i]) => colors[i]) ? mix(colors, ws) : undefined;
        shared.set(key, p);
      }
    }
    const used = cw.map((w, k) => [k, w]).filter(([, w]) => w > 1e-9);
    const attr = (list, field, post = (v) => v) => {
      if (corners.some((c) => c[field] < 0)) return -1;
      if (used.length === 1) return corners[used[0][0]][field];
      list.push(post(mix(list, used.map(([k, w]) => [corners[k][field], w]))));
      return list.length - 1;
    };
    return { p, t: attr(uvs, 't'), n: attr(normals, 'n', normalize) };
  };

  const result = [];
  for (const poly of polys) {
    const c = poly.corners;
    if (c.length === 4) {
      // OBJ order c0 c1 c2 c3 around the face; s runs c0 -> c1, t runs c0 -> c3
      const nu = Math.max(1, Math.ceil(Math.max(dist(c[0].p, c[1].p), dist(c[3].p, c[2].p)) / maxLen - 1e-6));
      const nv = Math.max(1, Math.ceil(Math.max(dist(c[0].p, c[3].p), dist(c[1].p, c[2].p)) / maxLen - 1e-6));
      if (nu === 1 && nv === 1) {
        result.push(poly);
        continue;
      }
      const grid = [];
      for (let j = 0; j <= nv; j++) {
        for (let i = 0; i <= nu; i++) {
          const s = i / nu;
          const t = j / nv;
          grid[j * (nu + 1) + i] = point(c, [(1 - s) * (1 - t), s * (1 - t), s * t, (1 - s) * t]);
        }
      }
      for (let j = 0; j < nv; j++) {
        for (let i = 0; i < nu; i++) {
          const g = (x, y) => grid[y * (nu + 1) + x];
          result.push({ ...poly, corners: [g(i, j), g(i + 1, j), g(i + 1, j + 1), g(i, j + 1)] });
        }
      }
    } else {
      const n = Math.max(1, Math.ceil(Math.max(dist(c[0].p, c[1].p), dist(c[1].p, c[2].p), dist(c[2].p, c[0].p)) / maxLen - 1e-6));
      if (n === 1) {
        result.push(poly);
        continue;
      }
      const pts = new Map();
      const P = (a, b) => {
        const key = a * (n + 1) + b;
        if (!pts.has(key)) pts.set(key, point(c, [(n - a - b) / n, a / n, b / n]));
        return pts.get(key);
      };
      for (let a = 0; a < n; a++) {
        for (let b = 0; a + b < n; b++) {
          result.push({ ...poly, corners: [P(a, b), P(a + 1, b), P(a, b + 1)] });
          if (a + b < n - 1) result.push({ ...poly, corners: [P(a + 1, b), P(a + 1, b + 1), P(a, b + 1)] });
        }
      }
    }
  }
  out[0] = { ...out[0], uvs, normals, colors };
  return { frames: out, polys: result };
}

/**
 * Build a PSM1 file.
 * @param {object} frames  parsed OBJs; frames[0] defines faces/materials, the others only positions
 * @param {object} options DEFAULT_MESH_OPTIONS
 * @param {object} ctx     { materials, texture: {width, height, rgba?} }
 * @returns {{buffer: Buffer, info: object}}
 */
function buildPsm(frames, options = {}, ctx = {}) {
  const o = { ...DEFAULT_MESH_OPTIONS, ...options };
  let obj = frames[0];
  const warnings = [];
  const materials = ctx.materials || {};
  const tex = ctx.texture || null;
  const scale = Number(o.scale) || 1;
  const flip = o.axis !== 'none';
  const ambient = clamp(Number(o.ambient) / 100, 0, 1);
  const missingMaterials = new Set();

  if (!obj.faces.length) throw new Error(tr('Die OBJ-Datei enthält keine Flächen.'));
  for (let f = 1; f < frames.length; f++) {
    if (frames[f].positions.length !== obj.positions.length) {
      throw new Error(tr('Animationsbild {frame} hat {count} statt {n} Vertices. Alle Bilder brauchen dieselbe Topologie.', { frame: f + 1, count: frames[f].positions.length, n: obj.positions.length }));
    }
  }

  // ---- split polygons: quads stay quads, n-gons become a triangle fan ----
  let polys = [];
  for (const face of obj.faces) {
    const c = face.corners;
    if (c.length === 3 || c.length === 4) polys.push({ ...face, corners: c });
    else for (let i = 1; i + 1 < c.length; i++) polys.push({ ...face, corners: [c[0], c[i], c[i + 1]] });
  }

  // ---- optional: large faces become a grid of smaller ones (max. edge length in PS1 units) ----
  const maxEdge = Number(o.subdivide) || 0;
  if (maxEdge > 0) {
    const split = subdivideFaces(frames, polys, maxEdge / Math.abs(scale));
    frames = split.frames;
    obj = frames[0];
    polys = split.polys;
  }

  // ---- bones: OBJ groups in order of appearance; each vertex belongs to the first group using it ----
  const vertexBone = new Map();
  const boneNames = [];
  if (o.bones) {
    for (const p of polys) {
      let b = boneNames.indexOf(p.group);
      if (b < 0) b = boneNames.push(p.group) - 1;
      for (const c of p.corners) if (!vertexBone.has(c.p)) vertexBone.set(c.p, b);
    }
    if (boneNames.length > 32) warnings.push(tr('{n} Bones – ps1lib unterstützt höchstens 32 (SKEL_MAX_BONES).', { n: boneNames.length }));
  }

  // ---- used vertices, remapped (sorted by bone when bones are on) ----
  const used = [];
  const seen = new Set();
  for (const p of polys) {
    for (const c of p.corners) {
      if (!seen.has(c.p)) {
        seen.add(c.p);
        used.push(c.p);
      }
    }
  }
  if (o.bones) used.sort((a, b) => vertexBone.get(a) - vertexBone.get(b) || a - b);
  if (used.length > MAX_VERTS) throw new Error(tr('Zu viele Vertices ({n}, maximal {MAX_VERTS}).', { n: used.length, MAX_VERTS }));
  if (used.length > RUNTIME_MAX_VERTS) {
    warnings.push(tr('{n} Vertices – r3d puffert standardmäßig höchstens {RUNTIME_MAX_VERTS} pro Mesh (R3D_MAX_VERTS erhöhen oder Modell teilen).', { n: used.length, RUNTIME_MAX_VERTS }));
  }
  const remap = new Map(used.map((p, i) => [p, i]));

  // ---- transform positions of every frame ----
  const conv = (v) => (flip ? [v[0] * scale, -v[1] * scale, -v[2] * scale] : [v[0] * scale, v[1] * scale, v[2] * scale]);
  const framePos = frames.map((fr) => used.map((p) => conv(fr.positions[p])));
  let offset = [0, 0, 0];
  if (o.origin === 'center' || o.origin === 'bottom') {
    const lo = [Infinity, Infinity, Infinity];
    const hi = [-Infinity, -Infinity, -Infinity];
    for (const v of framePos[0]) for (let k = 0; k < 3; k++) {
      lo[k] = Math.min(lo[k], v[k]);
      hi[k] = Math.max(hi[k], v[k]);
    }
    offset = [-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -(lo[2] + hi[2]) / 2];
    if (o.origin === 'bottom') offset[1] = -hi[1]; // PS1 y points down: the lowest point is the largest y
  }
  let overflow = false;
  const bmin = [32767, 32767, 32767];
  const bmax = [-32768, -32768, -32768];
  let radius = 0;
  const ints = framePos.map((list) =>
    list.map((v) => {
      const r = v.map((x, k) => {
        const n = Math.round(x + offset[k]);
        if (n > 32767 || n < -32768) overflow = true;
        return clamp(n, -32768, 32767);
      });
      for (let k = 0; k < 3; k++) {
        bmin[k] = Math.min(bmin[k], r[k]);
        bmax[k] = Math.max(bmax[k], r[k]);
      }
      radius = Math.max(radius, Math.hypot(r[0], r[1], r[2]));
      return r;
    }),
  );
  // a level's chunks are small pieces of a big model: it leaves these two notes out (sizeWarning)
  let sizeWarning = null;
  if (overflow) warnings.push(tr('Koordinaten außerhalb von ±32767 wurden abgeschnitten – „Skalierung“ verkleinern.'));
  else if (radius > 8192) sizeWarning = tr('Das Modell ist sehr groß (Radius {radius}). Über ±8000 Einheiten wird die GTE ungenau.', { radius: Math.round(radius) });
  else if (radius < 16) sizeWarning = tr('Das Modell ist sehr klein (Radius {radius}) – „Skalierung“ erhöhen.', { radius: Math.round(radius) });
  if (sizeWarning) warnings.push(sizeWarning);

  // ---- normals (in OBJ space) for baked lighting ----
  const faceNormal = (corners) => {
    const P = (i) => obj.positions[corners[i].p];
    let n = cross(sub(P(1), P(0)), sub(P(2), P(0)));
    if (corners.length === 4) n = n.map((x, k) => x + cross(sub(P(2), P(0)), sub(P(3), P(0)))[k]);
    return normalize(n);
  };
  const smoothNormals = new Map();
  if (o.shading === 'smooth' && !obj.normals.length) {
    for (const p of polys) {
      const n = faceNormal(p.corners);
      for (const c of p.corners) {
        const acc = smoothNormals.get(c.p) || [0, 0, 0];
        smoothNormals.set(c.p, [acc[0] + n[0], acc[1] + n[1], acc[2] + n[2]]);
      }
    }
  }
  const light = (n) => (o.lighting === 'none' ? 1 : ambient + (1 - ambient) * Math.max(0, dot(n, LIGHT)));

  // ---- faces ----
  const texW = tex ? tex.width : 0;
  const texH = tex ? tex.height : 0;
  let wrapWarned = false;
  let texturedFaces = 0;
  const faceBufs = [];
  for (const p of polys) {
    const mat = p.material ? materials[p.material] : null;
    if (p.material && !mat) missingMaterials.add(p.material);
    const kd = mat ? mat.kd : [0.8, 0.8, 0.8];
    const fn = faceNormal(p.corners);
    const textured = !!tex && p.corners.every((c) => c.t >= 0);
    let flags = (p.corners.length === 4 ? FACE_QUAD : 0) | (textured ? FACE_TEX : 0);
    if (o.doubleSided) flags |= FACE_DOUBLE;
    if (mat && mat.alpha < 0.99) flags |= FACE_SEMI;
    if (textured) texturedFaces++;

    // UVs: shift the face into the 0..1 range (the PS1 cannot repeat a texture inside one polygon)
    let uv = p.corners.map((c) => (c.t >= 0 ? obj.uvs[c.t] : [0, 0]));
    if (textured) {
      const fu = Math.floor(Math.min(...uv.map((t) => t[0])) + 1e-6);
      const fv = Math.floor(Math.min(...uv.map((t) => t[1])) + 1e-6);
      uv = uv.map(([u, v]) => [u - fu, v - fv]);
      if (!wrapWarned && uv.some(([u, v]) => u > 1.001 || v > 1.001)) {
        wrapWarned = true;
        warnings.push(tr('Einige Flächen wiederholen die Textur (UV > 1). Das kann die PS1 nicht – die Koordinaten werden abgeschnitten.'));
      }
    }

    // average texture colour: corners, centre and edge midpoints
    let lodColor = null;
    if (textured) {
      const pts = uv.slice();
      const cu = uv.reduce((s, t) => s + t[0], 0) / uv.length;
      const cv = uv.reduce((s, t) => s + t[1], 0) / uv.length;
      pts.push([cu, cv]);
      for (let i = 0; i < uv.length; i++) {
        const a = uv[i];
        const b = uv[(i + 1) % uv.length];
        pts.push([(a[0] + b[0] + cu) / 3, (a[1] + b[1] + cv) / 3]);
      }
      lodColor = sampleAverage(tex, pts.map(([u, v]) => [clamp(u, 0, 1), clamp(v, 0, 1)]));
    }
    // textured faces ignore Kd (exporters write 0.8 by default, which would only darken the texture)
    const base = textured ? [1, 1, 1] : kd.map((x) => clamp(x, 0, 1));
    if (!lodColor) lodColor = kd.map((x) => clamp(x, 0, 1) * 255);

    const cols = p.corners.map((c) => {
      let n = fn;
      if (o.shading === 'smooth') {
        if (c.n >= 0 && obj.normals[c.n]) n = obj.normals[c.n];
        else if (smoothNormals.has(c.p)) n = normalize(smoothNormals.get(c.p));
      }
      const l = light(n);
      const vc = obj.colors && obj.colors[c.p] ? obj.colors[c.p] : null;
      if (textured) {
        const m = vc || base;
        return m.map((x) => clamp(Math.round(128 * x * l * (o.lighting === 'none' ? 1 : 1.12)), 0, 255));
      }
      const m = vc || base;
      return m.map((x) => clamp(Math.round(255 * x * l), 0, 255));
    });
    const same = cols.every((c) => c[0] === cols[0][0] && c[1] === cols[0][1] && c[2] === cols[0][2]);
    if (!same) flags |= FACE_GOURAUD;

    // corner order: reverse the OBJ (counter-clockwise) winding; quads in PS1 order 0 1 3 2
    let order;
    if (p.corners.length === 3) order = [0, 2, 1];
    else order = [0, 3, 1, 2];
    const buf = Buffer.alloc(FACE_SIZE);
    order.forEach((k, i) => {
      buf.writeUInt16LE(remap.get(p.corners[k].p), i * 2);
      buf[8 + i * 4] = cols[k][0];
      buf[9 + i * 4] = cols[k][1];
      buf[10 + i * 4] = cols[k][2];
      if (textured) {
        buf[24 + i * 2] = clamp(Math.round(uv[k][0] * (texW - 1)), 0, 255);
        buf[25 + i * 2] = clamp(Math.round((1 - uv[k][1]) * (texH - 1)), 0, 255);
      }
    });
    if (order.length === 3) buf.writeUInt16LE(remap.get(p.corners[order[0]].p), 6);
    buf[11] = flags; // col[0].cd
    buf[32] = clamp(Math.round(lodColor[0]), 0, 255);
    buf[33] = clamp(Math.round(lodColor[1]), 0, 255);
    buf[34] = clamp(Math.round(lodColor[2]), 0, 255);
    faceBufs.push(buf);
  }
  if (polys.length > 0xffff) throw new Error(tr('Zu viele Flächen ({n}).', { n: polys.length }));
  if (missingMaterials.size) warnings.push(tr('Material nicht gefunden: {list} (MTL-Datei fehlt?) – grau verwendet.', { list: [...missingMaterials].join(', ') }));
  if (tex && !texturedFaces) warnings.push(tr('Textur gewählt, aber das Modell hat keine Texturkoordinaten (vt).'));
  if (!tex && obj.uvs.length && obj.faces.some((f) => f.corners.some((c) => c.t >= 0))) {
    const maps = Object.values(materials).filter((m) => m.map);
    if (maps.length) warnings.push(tr('Das Modell nutzt die Textur {file}. Füge sie als TIM-Asset hinzu und wähle sie unter „Textur“ aus.', { file: maps[0].map }));
  }
  if (texW > 256 || texH > 256) warnings.push(tr('Texturen für Modelle dürfen höchstens 256×256 Pixel groß sein.'));

  // ---- bone table ----
  const bones = [];
  if (o.bones) {
    for (let b = 0; b < boneNames.length; b++) {
      const first = used.findIndex((p) => vertexBone.get(p) === b);
      const count = used.filter((p) => vertexBone.get(p) === b).length;
      bones.push({ name: boneNames[b], first: first < 0 ? 0 : first, count });
    }
  }

  // ---- write ----
  const nverts = used.length;
  const nframes = frames.length;
  const ofsVerts = HEADER_SIZE;
  const ofsFaces = ofsVerts + nframes * nverts * 8;
  const ofsBones = ofsFaces + faceBufs.length * FACE_SIZE;
  const total = ofsBones + bones.length * 4;
  const out = Buffer.alloc(total);
  out.write('PSM1', 0, 'latin1');
  out.writeUInt16LE(1, 4);
  out.writeUInt16LE((texturedFaces ? 1 : 0) | (bones.length ? 2 : 0) | (nframes > 1 ? 4 : 0), 6);
  out.writeUInt16LE(nverts, 8);
  out.writeUInt16LE(faceBufs.length, 10);
  out.writeUInt16LE(nframes, 12);
  out.writeUInt16LE(bones.length, 14);
  out.writeInt16LE(clamp(Math.ceil(radius), 0, 32767), 16);
  out.writeUInt16LE(texW, 18);
  out.writeUInt16LE(texH, 20);
  for (let k = 0; k < 3; k++) {
    out.writeInt16LE(nverts ? bmin[k] : 0, 24 + k * 2);
    out.writeInt16LE(nverts ? bmax[k] : 0, 30 + k * 2);
  }
  out.writeUInt32LE(ofsVerts, 36);
  out.writeUInt32LE(ofsFaces, 40);
  out.writeUInt32LE(bones.length ? ofsBones : 0, 44);
  let at = ofsVerts;
  for (const list of ints) {
    for (const v of list) {
      out.writeInt16LE(v[0], at);
      out.writeInt16LE(v[1], at + 2);
      out.writeInt16LE(v[2], at + 4);
      at += 8;
    }
  }
  faceBufs.forEach((b, i) => b.copy(out, ofsFaces + i * FACE_SIZE));
  bones.forEach((b, i) => {
    out.writeUInt16LE(b.first, ofsBones + i * 4);
    out.writeUInt16LE(b.count, ofsBones + i * 4 + 2);
  });

  const quads = polys.filter((p) => p.corners.length === 4).length;
  return {
    buffer: out,
    info: {
      vertices: nverts,
      faces: faceBufs.length,
      quads,
      triangles: faceBufs.length - quads,
      textured: texturedFaces,
      frames: nframes,
      bones: bones.map((b) => ({ name: b.name, first: b.first, count: b.count })),
      radius: Math.ceil(radius),
      bbox: [bmin, bmax],
      texture: tex ? { width: texW, height: texH } : null,
      warnings,
      sizeWarning,
    },
  };
}

/** Read a PSM1 buffer back (used by the asset preview and the tests). */
function readPsm(buf) {
  if (buf.toString('latin1', 0, 4) !== 'PSM1') throw new Error(tr('Keine PSM1-Datei'));
  const nverts = buf.readUInt16LE(8);
  const nfaces = buf.readUInt16LE(10);
  const nframes = buf.readUInt16LE(12);
  const nbones = buf.readUInt16LE(14);
  const ofsVerts = buf.readUInt32LE(36);
  const ofsFaces = buf.readUInt32LE(40);
  const ofsBones = buf.readUInt32LE(44);
  const frames = [];
  for (let f = 0; f < nframes; f++) {
    const list = [];
    for (let i = 0; i < nverts; i++) {
      const o = ofsVerts + (f * nverts + i) * 8;
      list.push([buf.readInt16LE(o), buf.readInt16LE(o + 2), buf.readInt16LE(o + 4)]);
    }
    frames.push(list);
  }
  const faces = [];
  for (let i = 0; i < nfaces; i++) {
    const o = ofsFaces + i * FACE_SIZE;
    const flags = buf[o + 11];
    const n = flags & FACE_QUAD ? 4 : 3;
    const v = [];
    const col = [];
    const uv = [];
    for (let k = 0; k < n; k++) {
      v.push(buf.readUInt16LE(o + k * 2));
      col.push([buf[o + 8 + k * 4], buf[o + 9 + k * 4], buf[o + 10 + k * 4]]);
      uv.push([buf[o + 24 + k * 2], buf[o + 25 + k * 2]]);
    }
    faces.push({ v, col, uv, flags, lod: [buf[o + 32], buf[o + 33], buf[o + 34]] });
  }
  const bones = [];
  for (let b = 0; b < nbones; b++) bones.push({ first: buf.readUInt16LE(ofsBones + b * 4), count: buf.readUInt16LE(ofsBones + b * 4 + 2) });
  return {
    flags: buf.readUInt16LE(6),
    radius: buf.readInt16LE(16),
    texW: buf.readUInt16LE(18),
    texH: buf.readUInt16LE(20),
    frames,
    faces,
    bones,
  };
}

module.exports = {
  parseObj,
  parseMtl,
  buildPsm,
  subdivideFaces,
  readPsm,
  DEFAULT_MESH_OPTIONS,
  RUNTIME_MAX_VERTS,
  FACE_QUAD,
  FACE_TEX,
  FACE_GOURAUD,
  FACE_DOUBLE,
  FACE_SEMI,
};
