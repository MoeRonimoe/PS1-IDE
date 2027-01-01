'use strict';
/**
 * Level converter: an OBJ whose objects/groups are sectors (rooms, corridors, courtyards …)
 * becomes an LVL1 file for ps1lib/level:
 *   - one PSM mesh per sector (vertices relative to the sector centre, culled as a whole),
 *   - collision data: floor triangles and wall segments, listed in a uniform grid,
 *   - a PVS (potentially visible set) per sector, computed here at build time by rendering
 *     small ID cube maps from many eye points on the sector's floor.
 *
 * Material names control how faces are used (prefix, case ignored):
 *   collision… / kollision… / clip…   invisible, but solid (blocks movement, not sight)
 *   deko… / nocollide… / decal…       visible, not solid, does not hide anything
 *   material with transparency (d < 1) visible and solid, does not hide anything
 */
const objconv = require('./obj');
const { tr } = require('../i18n');

const DEFAULT_LEVEL_OPTIONS = {
  scale: 128, // OBJ unit -> PS1 units (1 m = 128)
  axis: 'y-up',
  texture: '',
  lighting: 'baked',
  shading: 'smooth',
  ambient: 45,
  doubleSided: false,
  subdivide: 256, // max. edge length of the drawn faces (PS1 units), 0 = off
  eyeHeight: 200, // eye height above the floor for the visibility samples
  pvs: true,
  quality: 'normal', // 'fast' | 'normal' | 'fine'
  viewDistance: 0, // 0 = unlimited; sectors farther away never count as visible
  chunk: 1024, // sectors are cut into pieces of about this size (culled one by one), 0 = whole sectors
};

const QUALITY = {
  fast: { spacing: 256, res: 48 },
  normal: { spacing: 160, res: 72 },
  fine: { spacing: 96, res: 112 },
};

const WALL_MARGIN = 128; // walls are listed in every cell closer than this (largest body radius)
const MAX_WALL = 1024; // longer wall segments are split (fixed-point range on the PS1)
const FLOOR_EDGE = 768; // collision floors are split to this edge length (fixed-point range)
const HEADER_SIZE = 64;
const SECTOR_SIZE = 32;
const CHUNK_SIZE = 16;
const FLOOR_SIZE = 24;
const WALL_SIZE = 16;
const FLOOR_CEILING = 1;

const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const len3 = (v) => Math.hypot(v[0], v[1], v[2]);

function kindOf(material, materials) {
  const m = (material || '').toLowerCase();
  if (/^(collision|kollision|clip)/.test(m)) return 'collide';
  if (/^(deko|nocollide|decal)/.test(m)) return 'decor';
  const mat = material ? materials[material] : null;
  if (mat && mat.alpha < 0.99) return 'glass';
  return 'solid';
}

/** n-gons -> triangle fans, quads stay (the OBJ corner order runs around the face). */
function splitPolys(faces) {
  const out = [];
  for (const f of faces) {
    const c = f.corners;
    if (c.length <= 4) out.push(f);
    else for (let i = 1; i + 1 < c.length; i++) out.push({ ...f, corners: [c[0], c[i], c[i + 1]] });
  }
  return out;
}

function triangles(poly) {
  const c = poly.corners;
  return c.length === 4 ? [[c[0], c[1], c[2]], [c[0], c[2], c[3]]] : [[c[0], c[1], c[2]]];
}

/** Floors and walls (PS1 coordinates, y down) from polygons. */
function collisionGeometry(cpolys, W, wpolys, W0, sectorOf, warnings) {
  const floors = [];
  for (const p of cpolys) {
    for (const t of triangles(p)) {
      let v = t.map((c) => W[c.p]);
      const n = cross(sub(v[1], v[0]), sub(v[2], v[0]));
      const l = len3(n);
      if (l < 1e-6) continue;
      const ny = n[1] / l;
      if (Math.abs(ny) <= 0.6) continue;
      // keep the XZ winding so that the PS1 edge test is >= 0 inside
      const area = (v[1][0] - v[0][0]) * (v[2][2] - v[0][2]) - (v[1][2] - v[0][2]) * (v[2][0] - v[0][0]);
      if (area === 0) continue;
      if (area < 0) v = [v[0], v[2], v[1]];
      floors.push({
        v,
        sector: sectorOf(p),
        ceiling: ny > 0, // PS1 y points down: a normal with +y faces downwards
        dydx: Math.round((-n[0] / n[1]) * 4096),
        dydz: Math.round((-n[2] / n[1]) * 4096),
      });
    }
  }

  const walls = [];
  const seen = new Set();
  for (const p of wpolys) {
    const v = p.corners.map((c) => W0[c.p]);
    let n = [0, 0, 0];
    for (let i = 1; i + 1 < v.length; i++) {
      const m = cross(sub(v[i], v[0]), sub(v[i + 1], v[0]));
      n = [n[0] + m[0], n[1] + m[1], n[2] + m[2]];
    }
    const l = len3(n);
    if (l < 1e-6 || Math.abs(n[1] / l) > 0.6) continue;
    const hl = Math.hypot(n[0], n[2]);
    const nx = n[0] / hl;
    const nz = n[2] / hl;
    const dir = [-nz, nx];
    const cx = v.reduce((s, q) => s + q[0], 0) / v.length;
    const cz = v.reduce((s, q) => s + q[2], 0) / v.length;
    let lo = Infinity;
    let hi = -Infinity;
    let ytop = Infinity;
    let ybot = -Infinity;
    for (const q of v) {
      const s = (q[0] - cx) * dir[0] + (q[2] - cz) * dir[1];
      lo = Math.min(lo, s);
      hi = Math.max(hi, s);
      ytop = Math.min(ytop, q[1]);
      ybot = Math.max(ybot, q[1]);
    }
    const length = hi - lo;
    if (length < 4) continue;
    const pieces = Math.ceil(length / MAX_WALL);
    for (let k = 0; k < pieces; k++) {
      const s0 = lo + (length * k) / pieces;
      const s1 = lo + (length * (k + 1)) / pieces;
      const w = {
        x0: Math.round(cx + dir[0] * s0),
        z0: Math.round(cz + dir[1] * s0),
        x1: Math.round(cx + dir[0] * s1),
        z1: Math.round(cz + dir[1] * s1),
        ytop: Math.round(ytop),
        ybot: Math.round(ybot),
        nx: Math.round(nx * 4096),
        nz: Math.round(nz * 4096),
      };
      const key = [w.x0, w.z0, w.x1, w.z1, w.ytop, w.ybot].join(',');
      const rkey = [w.x1, w.z1, w.x0, w.z0, w.ytop, w.ybot].join(',');
      if (seen.has(key) || seen.has(rkey)) continue;
      seen.add(key);
      walls.push(w);
    }
  }
  if (!floors.some((f) => !f.ceiling)) warnings.push(tr('Keine Bodenflächen gefunden (Flächen, deren Normale nach oben zeigt) – man kann nirgends stehen.'));
  return { floors, walls };
}

/** Uniform grid: per cell the floors under it and the walls closer than WALL_MARGIN. */
function buildGrid(floors, walls) {
  let minX = Infinity;
  let minZ = Infinity;
  let maxX = -Infinity;
  let maxZ = -Infinity;
  const grow = (x, z) => {
    minX = Math.min(minX, x);
    minZ = Math.min(minZ, z);
    maxX = Math.max(maxX, x);
    maxZ = Math.max(maxZ, z);
  };
  for (const f of floors) for (const v of f.v) grow(v[0], v[2]);
  for (const w of walls) {
    grow(w.x0, w.z0);
    grow(w.x1, w.z1);
  }
  if (!Number.isFinite(minX)) return { x0: 0, z0: 0, w: 1, h: 1, shift: 10, cells: [{ floors: [], walls: [] }] };
  minX -= WALL_MARGIN;
  minZ -= WALL_MARGIN;
  maxX += WALL_MARGIN;
  maxZ += WALL_MARGIN;
  let shift = 9;
  while (shift < 13 && Math.ceil((maxX - minX + 1) / (1 << shift)) * Math.ceil((maxZ - minZ + 1) / (1 << shift)) > 4096) shift++;
  const x0 = Math.floor(minX);
  const z0 = Math.floor(minZ);
  const w = Math.floor((maxX - x0) / (1 << shift)) + 1;
  const h = Math.floor((maxZ - z0) / (1 << shift)) + 1;
  const cells = Array.from({ length: w * h }, () => ({ floors: [], walls: [] }));
  const span = (lo, hi, o, n) => [clamp(Math.floor((lo - o) / (1 << shift)), 0, n - 1), clamp(Math.floor((hi - o) / (1 << shift)), 0, n - 1)];
  floors.forEach((f, i) => {
    const xs = f.v.map((v) => v[0]);
    const zs = f.v.map((v) => v[2]);
    const [cx0, cx1] = span(Math.min(...xs), Math.max(...xs), x0, w);
    const [cz0, cz1] = span(Math.min(...zs), Math.max(...zs), z0, h);
    for (let z = cz0; z <= cz1; z++) for (let x = cx0; x <= cx1; x++) cells[z * w + x].floors.push(i);
  });
  const size = 1 << shift;
  walls.forEach((wl, i) => {
    const [cx0, cx1] = span(Math.min(wl.x0, wl.x1) - WALL_MARGIN, Math.max(wl.x0, wl.x1) + WALL_MARGIN, x0, w);
    const [cz0, cz1] = span(Math.min(wl.z0, wl.z1) - WALL_MARGIN, Math.max(wl.z0, wl.z1) + WALL_MARGIN, z0, h);
    for (let z = cz0; z <= cz1; z++) {
      for (let x = cx0; x <= cx1; x++) {
        // distance from the cell rectangle to the segment, roughly: skip cells far from a diagonal wall
        const rx0 = x0 + x * size - WALL_MARGIN;
        const rz0 = z0 + z * size - WALL_MARGIN;
        const rx1 = rx0 + size + 2 * WALL_MARGIN;
        const rz1 = rz0 + size + 2 * WALL_MARGIN;
        if (segmentHitsRect(wl.x0, wl.z0, wl.x1, wl.z1, rx0, rz0, rx1, rz1)) cells[z * w + x].walls.push(i);
      }
    }
  });
  return { x0, z0, w, h, shift, cells };
}

function segmentHitsRect(ax, az, bx, bz, x0, z0, x1, z1) {
  // Liang-Barsky
  let t0 = 0;
  let t1 = 1;
  const dx = bx - ax;
  const dz = bz - az;
  const clip = (p, q) => {
    if (p === 0) return q >= 0;
    const r = q / p;
    if (p < 0) {
      if (r > t1) return false;
      if (r > t0) t0 = r;
    } else {
      if (r < t0) return false;
      if (r < t1) t1 = r;
    }
    return true;
  };
  return clip(-dx, ax - x0) && clip(dx, x1 - ax) && clip(-dz, az - z0) && clip(dz, z1 - az);
}

// ---------------------------------------------------------------------------
// PVS: ID cube maps

const FACES = [
  [0, 2, 1, 1], // forward axis, right axis, up axis, sign
  [0, 2, 1, -1],
  [1, 0, 2, 1],
  [1, 0, 2, -1],
  [2, 0, 1, 1],
  [2, 0, 1, -1],
];
const NEAR = 2;

class CubeRaster {
  constructor(res) {
    this.res = res;
    this.depth = new Float32Array(res * res);
    this.ids = new Int32Array(res * res);
  }

  clear() {
    this.depth.fill(0);
    this.ids.fill(-1);
  }

  /**
   * Draw (write) or test one triangle in view space (z forward, |x|,|y| <= z visible).
   * Returns true if a pixel passed the depth test.
   */
  triangle(a, b, c, id, write) {
    // trivial reject against the frustum
    const out = (v) => (v[0] > v[2] ? 1 : 0) | (-v[0] > v[2] ? 2 : 0) | (v[1] > v[2] ? 4 : 0) | (-v[1] > v[2] ? 8 : 0) | (v[2] < NEAR ? 16 : 0);
    const oa = out(a);
    const ob = out(b);
    const oc = out(c);
    if (oa & ob & oc) return false;
    let poly = [a, b, c];
    if ((oa | ob | oc) & 16) {
      const res = [];
      for (let i = 0; i < 3; i++) {
        const p = poly[i];
        const q = poly[(i + 1) % 3];
        const pin = p[2] >= NEAR;
        const qin = q[2] >= NEAR;
        if (pin) res.push(p);
        if (pin !== qin) {
          const t = (NEAR - p[2]) / (q[2] - p[2]);
          res.push([p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, NEAR]);
        }
      }
      if (res.length < 3) return false;
      poly = res;
    }
    const R = this.res;
    const h = R / 2;
    const s = poly.map((v) => [h + (v[0] / v[2]) * h, h + (v[1] / v[2]) * h, 1 / v[2]]);
    let hit = false;
    for (let i = 1; i + 1 < s.length; i++) {
      if (this.raster(s[0], s[i], s[i + 1], id, write)) {
        hit = true;
        if (!write) return true;
      }
    }
    return hit;
  }

  raster(p0, p1, p2, id, write) {
    let a = p0;
    let b = p1;
    let c = p2;
    let area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    if (area === 0) return false;
    if (area < 0) {
      const t = b;
      b = c;
      c = t;
      area = -area;
    }
    const R = this.res;
    const x0 = Math.max(0, Math.floor(Math.min(a[0], b[0], c[0])));
    const x1 = Math.min(R - 1, Math.ceil(Math.max(a[0], b[0], c[0])));
    const y0 = Math.max(0, Math.floor(Math.min(a[1], b[1], c[1])));
    const y1 = Math.min(R - 1, Math.ceil(Math.max(a[1], b[1], c[1])));
    if (x0 > x1 || y0 > y1) return false;
    const inv = 1 / area;
    // edge functions e_k(x, y) = A_k x + B_k y + C_k, >= 0 inside
    const A0 = b[1] - c[1];
    const B0 = c[0] - b[0];
    const C0 = b[0] * c[1] - b[1] * c[0];
    const A1 = c[1] - a[1];
    const B1 = a[0] - c[0];
    const C1 = c[0] * a[1] - c[1] * a[0];
    const A2 = a[1] - b[1];
    const B2 = b[0] - a[0];
    const C2 = a[0] * b[1] - a[1] * b[0];
    const depth = this.depth;
    const ids = this.ids;
    let hit = false;
    for (let y = y0; y <= y1; y++) {
      const py = y + 0.5;
      const row = y * R;
      for (let x = x0; x <= x1; x++) {
        const px = x + 0.5;
        const e0 = A0 * px + B0 * py + C0;
        if (e0 < 0) continue;
        const e1 = A1 * px + B1 * py + C1;
        if (e1 < 0) continue;
        const e2 = A2 * px + B2 * py + C2;
        if (e2 < 0) continue;
        const w = (e0 * a[2] + e1 * b[2] + e2 * c[2]) * inv;
        const i = row + x;
        if (w > depth[i]) {
          if (!write) return true;
          depth[i] = w;
          ids[i] = id;
          hit = true;
        }
      }
    }
    return hit;
  }
}

/** Eye points on the floors of one sector, pushed away from walls. */
function eyeSamples(floors, sector, walls, grid, spacing, eye, radius) {
  const pts = [];
  const seen = new Set();
  const add = (x, y, z) => {
    // push out of nearby walls (as the player would be)
    for (let it = 0; it < 3; it++) {
      const cx = clamp(Math.floor((x - grid.x0) / (1 << grid.shift)), 0, grid.w - 1);
      const cz = clamp(Math.floor((z - grid.z0) / (1 << grid.shift)), 0, grid.h - 1);
      let moved = false;
      for (const wi of grid.cells[cz * grid.w + cx].walls) {
        const w = walls[wi];
        if (w.ytop >= y || w.ybot <= y - eye) continue;
        const dx = w.x1 - w.x0;
        const dz = w.z1 - w.z0;
        const t = clamp(((x - w.x0) * dx + (z - w.z0) * dz) / (dx * dx + dz * dz), 0, 1);
        const ex = x - (w.x0 + dx * t);
        const ez = z - (w.z0 + dz * t);
        const d = Math.hypot(ex, ez);
        if (d >= radius) continue;
        if (d > 1e-6) {
          x += (ex / d) * (radius - d);
          z += (ez / d) * (radius - d);
        } else {
          x += (w.nx / 4096) * radius;
          z += (w.nz / 4096) * radius;
        }
        moved = true;
      }
      if (!moved) break;
    }
    const key = `${Math.round(x / 8)},${Math.round(y / 8)},${Math.round(z / 8)}`;
    if (seen.has(key)) return;
    seen.add(key);
    pts.push([x, y - eye, z]);
  };
  for (const f of floors) {
    if (f.sector !== sector || f.ceiling) continue;
    const [a, b, c] = f.v;
    const yAt = (x, z) => a[1] + ((x - a[0]) * f.dydx + (z - a[2]) * f.dydz) / 4096;
    const inside = (x, z) => {
      const e = (p, q) => (q[0] - p[0]) * (z - p[2]) - (q[2] - p[2]) * (x - p[0]);
      return e(a, b) >= 0 && e(b, c) >= 0 && e(c, a) >= 0;
    };
    const xs = f.v.map((v) => v[0]);
    const zs = f.v.map((v) => v[2]);
    let any = false;
    for (let z = Math.ceil(Math.min(...zs) / spacing) * spacing; z <= Math.max(...zs); z += spacing) {
      for (let x = Math.ceil(Math.min(...xs) / spacing) * spacing; x <= Math.max(...xs); x += spacing) {
        if (!inside(x, z)) continue;
        add(x, yAt(x, z), z);
        any = true;
      }
    }
    if (!any) {
      const x = (a[0] + b[0] + c[0]) / 3;
      const z = (a[2] + b[2] + c[2]) / 3;
      add(x, yAt(x, z), z);
    }
  }
  return pts;
}

async function computePvs(nsec, occluders, targets, floors, walls, grid, sectorBox, adjacency, o, ctx) {
  const q = QUALITY[o.quality] || QUALITY.normal;
  const eye = Number(o.eyeHeight) || 200;
  const viewDist = Number(o.viewDistance) || 0;
  const raster = new CubeRaster(q.res);
  const vis = Array.from({ length: nsec }, (_, i) => {
    const s = new Set([i]);
    for (const j of adjacency[i]) s.add(j);
    return s;
  });
  // flat vertex arrays for speed
  const pack = (list) => {
    const pos = new Float64Array(list.length * 9);
    const id = new Int32Array(list.length);
    list.forEach((t, i) => {
      for (let k = 0; k < 3; k++) for (let j = 0; j < 3; j++) pos[i * 9 + k * 3 + j] = t.v[k][j];
      id[i] = t.sector;
    });
    return { pos, id, n: list.length };
  };
  const occ = pack(occluders);
  const tgt = pack(targets);
  let samples = 0;
  let last = Date.now();
  const tick = ctx.yieldFn || (() => new Promise((r) => setImmediate(r)));
  const a = [0, 0, 0];
  const b = [0, 0, 0];
  const c = [0, 0, 0];
  const near = (P, s) => {
    if (!viewDist) return true;
    const bx = sectorBox[s];
    const dx = Math.max(bx.min[0] - P[0], 0, P[0] - bx.max[0]);
    const dy = Math.max(bx.min[1] - P[1], 0, P[1] - bx.max[1]);
    const dz = Math.max(bx.min[2] - P[2], 0, P[2] - bx.max[2]);
    return Math.hypot(dx, dy, dz) <= viewDist;
  };

  for (let s = 0; s < nsec; s++) {
    const pts = eyeSamples(floors, s, walls, grid, q.spacing, eye, 24);
    for (const P of pts) {
      const inRange = new Uint8Array(nsec);
      for (let j = 0; j < nsec; j++) inRange[j] = near(P, j) ? 1 : 0;
      for (const [fa, ra, ua, sg] of FACES) {
        raster.clear();
        const view = (src, i, k, out) => {
          const o3 = i * 9 + k * 3;
          const v = [src[o3] - P[0], src[o3 + 1] - P[1], src[o3 + 2] - P[2]];
          out[0] = v[ra];
          out[1] = v[ua];
          out[2] = v[fa] * sg;
        };
        for (let i = 0; i < occ.n; i++) {
          if (!inRange[occ.id[i]]) continue;
          view(occ.pos, i, 0, a);
          view(occ.pos, i, 1, b);
          view(occ.pos, i, 2, c);
          raster.triangle(a, b, c, occ.id[i], true);
        }
        const seen = vis[s];
        const ids = raster.ids;
        for (let i = 0; i < ids.length; i++) if (ids[i] >= 0) seen.add(ids[i]);
        for (let i = 0; i < tgt.n; i++) {
          const id = tgt.id[i];
          if (seen.has(id) || !inRange[id]) continue;
          view(tgt.pos, i, 0, a);
          view(tgt.pos, i, 1, b);
          view(tgt.pos, i, 2, c);
          if (raster.triangle(a, b, c, id, false)) seen.add(id);
        }
      }
      samples++;
      if (Date.now() - last > 40) {
        if (ctx.signal && ctx.signal.aborted) throw new Error(tr('Abgebrochen'));
        await tick();
        last = Date.now();
      }
    }
  }
  // what A sees, sees A
  for (let i = 0; i < nsec; i++) for (const j of vis[i]) vis[j].add(i);
  return { vis, samples };
}

// ---------------------------------------------------------------------------

/**
 * Build an LVL1 file.
 * @param {object} obj     parsed OBJ (objconv.parseObj)
 * @param {object} options DEFAULT_LEVEL_OPTIONS
 * @param {object} ctx     { materials, texture: {width, height, rgba?}, signal, yieldFn }
 * @returns {Promise<{buffer: Buffer, info: object}>}
 */
async function buildLevel(obj, options = {}, ctx = {}) {
  const o = { ...DEFAULT_LEVEL_OPTIONS, ...options };
  const warnings = [];
  const materials = ctx.materials || {};
  const scale = Number(o.scale) || 1;
  const flip = o.axis !== 'none';
  if (!obj.faces.length) throw new Error(tr('Die OBJ-Datei enthält keine Flächen.'));
  const t0 = Date.now();

  const polys = splitPolys(obj.faces);
  const names = [];
  const sectorIndex = new Map();
  for (const p of polys) {
    if (!sectorIndex.has(p.group)) {
      sectorIndex.set(p.group, names.length);
      names.push(p.group);
    }
  }
  const nsec = names.length;
  if (nsec > 255) throw new Error(tr('Zu viele Sektoren ({nsec}, höchstens 255).', { nsec }));
  if (nsec > 64) warnings.push(tr('{nsec} Sektoren – ps1lib/level lädt standardmäßig höchstens 64 (LEVEL_MAX_SECTORS erhöhen).', { nsec }));
  const sectorOf = (p) => sectorIndex.get(p.group);
  const kind = (p) => kindOf(p.material, materials);

  const conv = (v) => (flip ? [v[0] * scale, -v[1] * scale, -v[2] * scale] : [v[0] * scale, v[1] * scale, v[2] * scale]);
  const toInt = (v) => conv(v).map((x) => Math.round(x));
  const W0 = obj.positions.map(toInt);
  if (W0.some((v) => v.some((x) => x > 32767 || x < -32768))) {
    throw new Error(tr('Der Level ist zu groß: Koordinaten außerhalb von ±32767 – „Skalierung“ verkleinern.'));
  }

  // ---- drawn faces (subdivided) ----
  const drawn = polys.filter((p) => kind(p) !== 'collide');
  let robj = obj;
  let rpolys = drawn;
  const maxEdge = Number(o.subdivide) || 0;
  if (maxEdge > 0 && drawn.length) {
    const s = objconv.subdivideFaces([obj], drawn, maxEdge / Math.abs(scale));
    robj = s.frames[0];
    rpolys = s.polys;
  }
  const WR = robj.positions.map(toInt);

  // ---- collision (floors split to a size the PS1 can compute with) ----
  const solid = polys.filter((p) => kind(p) !== 'decor');
  let cobj = obj;
  let cpolys = solid;
  if (solid.length) {
    const s = objconv.subdivideFaces([obj], solid, FLOOR_EDGE / Math.abs(scale));
    cobj = s.frames[0];
    cpolys = s.polys;
  }
  const WC = cobj.positions.map(toInt);
  const { floors, walls } = collisionGeometry(cpolys, WC, solid, W0, sectorOf, warnings);
  if (floors.length > 0xffff || walls.length > 0xffff) throw new Error(tr('Zu viele Boden- oder Wandflächen für die Kollision.'));
  const grid = buildGrid(floors, walls);

  // ---- sectors: centre, box, mesh ----
  const sectorBox = names.map(() => ({ min: [Infinity, Infinity, Infinity], max: [-Infinity, -Infinity, -Infinity] }));
  for (const p of polys) {
    const b = sectorBox[sectorOf(p)];
    for (const c of p.corners) {
      const v = W0[c.p];
      for (let k = 0; k < 3; k++) {
        b.min[k] = Math.min(b.min[k], v[k]);
        b.max[k] = Math.max(b.max[k], v[k]);
      }
    }
  }
  const unconv = (v) => (flip ? [v[0] / scale, -v[1] / scale, -v[2] / scale] : [v[0] / scale, v[1] / scale, v[2] / scale]);
  const meshOpts = {
    scale,
    axis: o.axis,
    origin: 'keep',
    texture: o.texture,
    lighting: o.lighting,
    shading: o.shading,
    ambient: o.ambient,
    doubleSided: o.doubleSided,
    bones: false,
    frames: 'none',
    subdivide: 0,
  };
  // every sector is cut into chunks (by face centre on a grid): r3d culls each chunk on its own,
  // so the part of a big courtyard behind the camera costs nothing
  const chunkSize = Number(o.chunk) || 0;
  const sectors = [];
  const chunks = [];
  const bySector = names.map(() => []);
  for (const p of rpolys) bySector[sectorOf(p)].push(p);
  for (let s = 0; s < nsec; s++) {
    const b = sectorBox[s];
    const centre = [0, 1, 2].map((k) => Math.round((b.min[k] + b.max[k]) / 2));
    const sec = { name: names[s], centre, box: b, firstChunk: chunks.length, nchunks: 0, faces: 0, vertices: 0, radius: 0 };
    const groups = new Map();
    for (const p of bySector[s]) {
      let key = 0;
      if (chunkSize > 0) {
        const c = [0, 1, 2].map((k) => p.corners.reduce((sum, q) => sum + WR[q.p][k], 0) / p.corners.length);
        key = c.map((x) => Math.floor(x / chunkSize)).join(',');
      }
      if (!groups.has(key)) groups.set(key, []);
      groups.get(key).push(p);
    }
    for (const list of groups.values()) {
      const lo = [Infinity, Infinity, Infinity];
      const hi = [-Infinity, -Infinity, -Infinity];
      for (const p of list) {
        for (const q of p.corners) {
          for (let k = 0; k < 3; k++) {
            lo[k] = Math.min(lo[k], WR[q.p][k]);
            hi[k] = Math.max(hi[k], WR[q.p][k]);
          }
        }
      }
      const cc = [0, 1, 2].map((k) => Math.round((lo[k] + hi[k]) / 2));
      const local = WR.map((v) => unconv([v[0] - cc[0], v[1] - cc[1], v[2] - cc[2]]));
      const frame = { ...robj, positions: local, faces: list };
      const { buffer, info } = objconv.buildPsm([frame], meshOpts, { materials, texture: ctx.texture });
      chunks.push({ centre: cc, psm: buffer, faces: info.faces });
      sec.nchunks++;
      sec.faces += info.faces;
      sec.vertices = Math.max(sec.vertices, info.vertices);
      sec.radius = Math.max(sec.radius, Math.ceil(Math.hypot(cc[0] - centre[0], cc[1] - centre[1], cc[2] - centre[2]) + info.radius));
      for (const w of info.warnings) {
        const msg = tr('Sektor {name}: {warning}', { name: names[s], warning: w });
        if (!warnings.includes(msg) && w !== info.sizeWarning) warnings.push(msg);
      }
    }
    sectors.push(sec);
  }
  if (chunks.length > 0xffff) throw new Error(tr('Zu viele Teilstücke ({n}) – „Teilstücke“ größer wählen.', { n: chunks.length }));
  if (chunks.length > 256) warnings.push(tr('{n} Teilstücke – ps1lib/level lädt standardmäßig höchstens 256 (LEVEL_MAX_CHUNKS erhöhen oder „Teilstücke“ größer wählen).', { n: chunks.length }));
  // the same texture warnings for every sector are noise: keep one
  const dedup = [];
  for (const w of warnings) {
    const plain = w.replace(/^Sektor [^:]*: /, '');
    if (!dedup.some((d) => d.replace(/^Sektor [^:]*: /, '') === plain && /Textur/.test(plain))) dedup.push(w);
  }
  warnings.length = 0;
  warnings.push(...dedup);

  // ---- neighbours: sectors that share a vertex position ----
  const adjacency = names.map(() => new Set());
  const at = new Map();
  for (const p of polys) {
    const s = sectorOf(p);
    for (const c of p.corners) {
      const key = W0[c.p].join(',');
      let set = at.get(key);
      if (!set) at.set(key, (set = new Set()));
      set.add(s);
    }
  }
  for (const set of at.values()) for (const a of set) for (const b of set) if (a !== b) adjacency[a].add(b);

  // ---- PVS ----
  let vis;
  let samples = 0;
  if (o.pvs && nsec > 1) {
    const tri = (list, filter) => {
      const out = [];
      for (const p of list) {
        if (!filter(p)) continue;
        for (const t of triangles(p)) out.push({ v: t.map((c) => W0[c.p]), sector: sectorOf(p) });
      }
      return out;
    };
    const occluders = tri(polys, (p) => kind(p) === 'solid');
    const targets = tri(polys, (p) => kind(p) === 'decor' || kind(p) === 'glass');
    const r = await computePvs(nsec, occluders, targets, floors, walls, grid, sectorBox, adjacency, o, ctx);
    vis = r.vis;
    samples = r.samples;
  } else {
    vis = names.map(() => new Set(names.map((_, i) => i)));
  }

  // ---- write LVL1 ----
  const pvsBytes = Math.ceil(nsec / 32) * 4;
  const list = [];
  const cellOfs = [];
  for (const cell of grid.cells) {
    cellOfs.push(list.length);
    list.push(cell.floors.length, ...cell.floors, cell.walls.length, ...cell.walls);
  }
  const ofsSectors = HEADER_SIZE;
  const ofsFloors = ofsSectors + nsec * SECTOR_SIZE;
  const ofsWalls = ofsFloors + floors.length * FLOOR_SIZE;
  const ofsCells = ofsWalls + walls.length * WALL_SIZE;
  const ofsList = ofsCells + grid.cells.length * 4;
  const ofsPvs = ofsList + Math.ceil((list.length * 2) / 4) * 4;
  const ofsChunks = ofsPvs + nsec * pvsBytes;
  let ofsPsm = ofsChunks + chunks.length * CHUNK_SIZE;
  const psmOfs = chunks.map((c) => {
    const at0 = ofsPsm;
    ofsPsm += Math.ceil(c.psm.length / 4) * 4;
    return at0;
  });
  const out = Buffer.alloc(ofsPsm);
  out.write('LVL1', 0, 'latin1');
  out.writeUInt16LE(1, 4);
  out.writeUInt16LE(chunks.length, 6);
  out.writeUInt16LE(nsec, 8);
  out.writeUInt16LE(pvsBytes, 10);
  out.writeUInt16LE(floors.length, 12);
  out.writeUInt16LE(walls.length, 14);
  out.writeInt32LE(grid.x0, 16);
  out.writeInt32LE(grid.z0, 20);
  out.writeUInt16LE(grid.w, 24);
  out.writeUInt16LE(grid.h, 26);
  out.writeUInt16LE(grid.shift, 28);
  out.writeUInt16LE(clamp(Math.round(Number(o.eyeHeight) || 200), 0, 65535), 30);
  out.writeUInt32LE(ofsSectors, 32);
  out.writeUInt32LE(ofsFloors, 36);
  out.writeUInt32LE(ofsWalls, 40);
  out.writeUInt32LE(ofsCells, 44);
  out.writeUInt32LE(ofsList, 48);
  out.writeUInt32LE(ofsPvs, 52);
  out.writeUInt32LE(ofsChunks, 56);
  const s16 = (v) => clamp(Math.round(v), -32768, 32767);
  sectors.forEach((s, i) => {
    const o0 = ofsSectors + i * SECTOR_SIZE;
    out.writeInt32LE(s.centre[0], o0);
    out.writeInt32LE(s.centre[1], o0 + 4);
    out.writeInt32LE(s.centre[2], o0 + 8);
    out.writeInt32LE(s.radius, o0 + 12);
    out.writeUInt16LE(s.firstChunk, o0 + 16);
    out.writeUInt16LE(s.nchunks, o0 + 18);
    const bx = s.box;
    const ok = Number.isFinite(bx.min[0]);
    out.writeInt16LE(ok ? s16(bx.min[0]) : 0, o0 + 20);
    out.writeInt16LE(ok ? s16(bx.min[2]) : 0, o0 + 22);
    out.writeInt16LE(ok ? s16(bx.max[0]) : 0, o0 + 24);
    out.writeInt16LE(ok ? s16(bx.max[2]) : 0, o0 + 26);
    out.writeInt16LE(ok ? s16(bx.min[1]) : 0, o0 + 28);
    out.writeInt16LE(ok ? s16(bx.max[1]) : 0, o0 + 30);
  });
  floors.forEach((f, i) => {
    const o0 = ofsFloors + i * FLOOR_SIZE;
    for (let k = 0; k < 3; k++) {
      out.writeInt16LE(s16(f.v[k][0]), o0 + k * 4);
      out.writeInt16LE(s16(f.v[k][2]), o0 + k * 4 + 2);
    }
    out.writeInt16LE(s16(f.v[0][1]), o0 + 12);
    out[o0 + 14] = f.sector;
    out[o0 + 15] = f.ceiling ? FLOOR_CEILING : 0;
    out.writeInt32LE(f.dydx, o0 + 16);
    out.writeInt32LE(f.dydz, o0 + 20);
  });
  walls.forEach((w, i) => {
    const o0 = ofsWalls + i * WALL_SIZE;
    [w.x0, w.z0, w.x1, w.z1, w.ytop, w.ybot, w.nx, w.nz].forEach((v, k) => out.writeInt16LE(s16(v), o0 + k * 2));
  });
  cellOfs.forEach((v, i) => out.writeUInt32LE(v, ofsCells + i * 4));
  list.forEach((v, i) => out.writeUInt16LE(v, ofsList + i * 2));
  vis.forEach((set, i) => {
    for (const j of set) out[ofsPvs + i * pvsBytes + (j >> 3)] |= 1 << (j & 7);
  });
  chunks.forEach((c, i) => {
    const o0 = ofsChunks + i * CHUNK_SIZE;
    out.writeInt32LE(c.centre[0], o0);
    out.writeInt32LE(c.centre[1], o0 + 4);
    out.writeInt32LE(c.centre[2], o0 + 8);
    out.writeUInt32LE(psmOfs[i], o0 + 12);
    c.psm.copy(out, psmOfs[i]);
  });

  const visCounts = vis.map((s) => s.size);
  return {
    buffer: out,
    info: {
      sectors: sectors.map((s, i) => ({ name: s.name, faces: s.faces, vertices: s.vertices, chunks: s.nchunks, radius: s.radius, visible: visCounts[i] })),
      faces: sectors.reduce((n, s) => n + s.faces, 0),
      chunks: chunks.length,
      floors: floors.length,
      walls: walls.length,
      grid: { w: grid.w, h: grid.h, cell: 1 << grid.shift },
      pvs: o.pvs && nsec > 1 ? { samples, avg: +(visCounts.reduce((a, b) => a + b, 0) / nsec).toFixed(1), max: Math.max(...visCounts) } : null,
      ms: Date.now() - t0,
      texture: ctx.texture ? { width: ctx.texture.width, height: ctx.texture.height } : null,
      warnings,
    },
  };
}

/** Read an LVL1 buffer back (tests and preview). */
function readLevel(buf) {
  if (buf.toString('latin1', 0, 4) !== 'LVL1') throw new Error(tr('Keine LVL1-Datei'));
  const nsec = buf.readUInt16LE(8);
  const pvsBytes = buf.readUInt16LE(10);
  const nfloors = buf.readUInt16LE(12);
  const nwalls = buf.readUInt16LE(14);
  const grid = { x0: buf.readInt32LE(16), z0: buf.readInt32LE(20), w: buf.readUInt16LE(24), h: buf.readUInt16LE(26), shift: buf.readUInt16LE(28) };
  const eyeHeight = buf.readUInt16LE(30);
  const ofs = { sectors: buf.readUInt32LE(32), floors: buf.readUInt32LE(36), walls: buf.readUInt32LE(40), cells: buf.readUInt32LE(44), list: buf.readUInt32LE(48), pvs: buf.readUInt32LE(52), chunks: buf.readUInt32LE(56) };
  const sectors = [];
  for (let i = 0; i < nsec; i++) {
    const o = ofs.sectors + i * SECTOR_SIZE;
    const first = buf.readUInt16LE(o + 16);
    const count = buf.readUInt16LE(o + 18);
    const visible = [];
    for (let j = 0; j < nsec; j++) if (buf[ofs.pvs + i * pvsBytes + (j >> 3)] & (1 << (j & 7))) visible.push(j);
    const chunks = [];
    for (let c = first; c < first + count; c++) {
      const co = ofs.chunks + c * CHUNK_SIZE;
      chunks.push({ centre: [buf.readInt32LE(co), buf.readInt32LE(co + 4), buf.readInt32LE(co + 8)], mesh: objconv.readPsm(buf.subarray(buf.readUInt32LE(co + 12))) });
    }
    sectors.push({
      centre: [buf.readInt32LE(o), buf.readInt32LE(o + 4), buf.readInt32LE(o + 8)],
      radius: buf.readInt32LE(o + 12),
      chunks,
      faces: chunks.reduce((n, c) => n + c.mesh.faces.length, 0),
      box: { minx: buf.readInt16LE(o + 20), minz: buf.readInt16LE(o + 22), maxx: buf.readInt16LE(o + 24), maxz: buf.readInt16LE(o + 26), miny: buf.readInt16LE(o + 28), maxy: buf.readInt16LE(o + 30) },
      visible,
    });
  }
  const floors = [];
  for (let i = 0; i < nfloors; i++) {
    const o = ofs.floors + i * FLOOR_SIZE;
    const v = [0, 1, 2].map((k) => [buf.readInt16LE(o + k * 4), buf.readInt16LE(o + k * 4 + 2)]);
    floors.push({ v, y0: buf.readInt16LE(o + 12), sector: buf[o + 14], flags: buf[o + 15], dydx: buf.readInt32LE(o + 16), dydz: buf.readInt32LE(o + 20) });
  }
  const walls = [];
  for (let i = 0; i < nwalls; i++) {
    const o = ofs.walls + i * WALL_SIZE;
    const r = (k) => buf.readInt16LE(o + k * 2);
    walls.push({ x0: r(0), z0: r(1), x1: r(2), z1: r(3), ytop: r(4), ybot: r(5), nx: r(6), nz: r(7) });
  }
  const cells = [];
  for (let i = 0; i < grid.w * grid.h; i++) {
    let p = buf.readUInt32LE(ofs.cells + i * 4);
    const u16 = () => buf.readUInt16LE(ofs.list + 2 * p++);
    const nf = u16();
    const fl = Array.from({ length: nf }, u16);
    const nw = u16();
    const wl = Array.from({ length: nw }, u16);
    cells.push({ floors: fl, walls: wl });
  }
  return { sectors, floors, walls, grid, cells, eyeHeight };
}

module.exports = { buildLevel, readLevel, DEFAULT_LEVEL_OPTIONS, kindOf };
