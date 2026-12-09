'use strict';
// Level converter (OBJ with sectors -> LVL1): sectors, collision, PVS
const test = require('node:test');
const assert = require('node:assert');
const obj = require('../src/main/convert/obj');
const level = require('../src/main/convert/level');

// Tile map, 1 m per character: letter = floor tile of that sector, '.' = solid rock.
// A -> corridor B -> room C; corridor D leaves C to the south (out of sight from A) into E.
const MAP = [
  'AAAA.....CCCC',
  'AAAABBBBBCCCC',
  'AAAABBBBBCCCC',
  'AAAA.....CCCC',
  '..........DD.',
  '..........DD.',
  '..........DD.',
  '..........DD.',
  '..........DD.',
  '..........DD.',
  '..........DD.',
  '........EEEEE',
  '........EEEEE',
  '........EEEEE',
];

function tileLevel(map, height = 3) {
  const verts = [];
  const index = new Map();
  const v = (x, y, z) => {
    const k = `${x},${y},${z}`;
    if (!index.has(k)) {
      verts.push(k);
      index.set(k, verts.length);
    }
    return index.get(k);
  };
  const groups = new Map();
  // quad with the given outward normal (OBJ: counter-clockwise seen from the front)
  const quad = (g, p, n) => {
    const a = p[0];
    const e1 = p[1].map((x, k) => x - a[k]);
    const e2 = p[2].map((x, k) => x - a[k]);
    const c = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]];
    const q = c[0] * n[0] + c[1] * n[1] + c[2] * n[2] < 0 ? p.slice().reverse() : p;
    if (!groups.has(g)) groups.set(g, []);
    groups.get(g).push('f ' + q.map((x) => v(...x)).join(' '));
  };
  const at = (x, z) => (z >= 0 && z < map.length && x >= 0 && x < map[z].length ? map[z][x] : '.');
  const H = height;
  for (let z = 0; z < map.length; z++) {
    for (let x = 0; x < map[z].length; x++) {
      const s = at(x, z);
      if (s === '.') continue;
      quad(s, [[x, 0, z], [x, 0, z + 1], [x + 1, 0, z + 1], [x + 1, 0, z]], [0, 1, 0]);
      quad(s, [[x, H, z], [x, H, z + 1], [x + 1, H, z + 1], [x + 1, H, z]], [0, -1, 0]);
      if (at(x - 1, z) === '.') quad(s, [[x, 0, z], [x, 0, z + 1], [x, H, z + 1], [x, H, z]], [1, 0, 0]);
      if (at(x + 1, z) === '.') quad(s, [[x + 1, 0, z], [x + 1, 0, z + 1], [x + 1, H, z + 1], [x + 1, H, z]], [-1, 0, 0]);
      if (at(x, z - 1) === '.') quad(s, [[x, 0, z], [x + 1, 0, z], [x + 1, H, z], [x, H, z]], [0, 0, 1]);
      if (at(x, z + 1) === '.') quad(s, [[x, 0, z + 1], [x + 1, 0, z + 1], [x + 1, H, z + 1], [x, H, z + 1]], [0, 0, -1]);
    }
  }
  const lines = verts.map((k) => 'v ' + k.split(',').join(' '));
  for (const [g, faces] of groups) lines.push(`o ${g}`, ...faces);
  return lines.join('\n');
}

// JS reference of level_floor() in ps1lib/level.c (same integer math)
function floorAt(lv, x, z, y, step) {
  const g = lv.grid;
  const cx = (x - g.x0) >> g.shift;
  const cz = (z - g.z0) >> g.shift;
  if (cx < 0 || cz < 0 || cx >= g.w || cz >= g.h) return null;
  let best = null;
  for (const i of lv.cells[cz * g.w + cx].floors) {
    const f = lv.floors[i];
    if (f.flags & 1) continue;
    const [a, b, c] = f.v;
    const e = (p, q) => (q[0] - p[0]) * (z - p[1]) - (q[1] - p[1]) * (x - p[0]);
    if (e(a, b) < 0 || e(b, c) < 0 || e(c, a) < 0) continue;
    const fy = f.y0 + (((x - a[0]) * f.dydx + (z - a[1]) * f.dydz) >> 12);
    if (fy < y - step) continue;
    if (!best || fy < best.y) best = { y: fy, sector: f.sector };
  }
  return best;
}

let built;
async function build() {
  if (!built) {
    const o = obj.parseObj(tileLevel(MAP));
    built = await level.buildLevel(o, { scale: 128, subdivide: 0, quality: 'normal' }, {});
    built.lv = level.readLevel(built.buffer);
  }
  return built;
}

test('jede OBJ-Gruppe wird ein Sektor mit eigenem Mesh um seinen Mittelpunkt', async () => {
  const { info, lv } = await build();
  assert.deepStrictEqual(info.sectors.map((s) => s.name), ['A', 'C', 'B', 'D', 'E']);
  const a = lv.sectors[0];
  // A covers x 0..4 m, z 0..4 m, height 3 m: centre in PS1 units (y and z flipped)
  assert.deepStrictEqual(a.centre, [256, -192, -256]);
  assert.ok(a.faces > 0 && a.chunks.length >= 1);
  // every chunk lies inside the sector's sphere
  for (const s of lv.sectors) {
    for (const c of s.chunks) {
      for (const v of c.mesh.frames[0]) {
        const w = [v[0] + c.centre[0] - s.centre[0], v[1] + c.centre[1] - s.centre[1], v[2] + c.centre[2] - s.centre[2]];
        assert.ok(Math.hypot(...w) <= s.radius + 1);
      }
    }
  }
});

test('Boden und Wände für die Kollision', async () => {
  const { lv } = await build();
  const tiles = MAP.join('').replace(/\./g, '').length;
  assert.strictEqual(lv.floors.filter((f) => !(f.flags & 1)).length, tiles * 2);
  assert.strictEqual(lv.floors.filter((f) => f.flags & 1).length, tiles * 2);
  assert.ok(lv.walls.length > 20);
  for (const w of lv.walls) assert.ok(w.ytop === -384 && w.ybot === 0);
  // tile centres: the floor below belongs to the right sector
  const names = ['A', 'C', 'B', 'D', 'E'];
  MAP.forEach((row, z) => {
    [...row].forEach((ch, x) => {
      const f = floorAt(lv, x * 128 + 64, -(z * 128 + 64), 0, 40);
      if (ch === '.') assert.strictEqual(f, null, `Fels bei ${x},${z}`);
      else assert.strictEqual(names[f.sector], ch, `Tile ${x},${z}`);
      if (ch !== '.') assert.strictEqual(f.y, 0);
    });
  });
});

test('PVS: um die Ecke liegende Sektoren sind unsichtbar', async () => {
  const { lv, info } = await build();
  const names = ['A', 'C', 'B', 'D', 'E'];
  const sees = (a, b) => lv.sectors[names.indexOf(a)].visible.includes(names.indexOf(b));
  assert.ok(sees('A', 'B') && sees('A', 'C'));
  assert.ok(!sees('A', 'E'), 'A darf E nicht sehen');
  assert.ok(!sees('B', 'E'), 'B darf E nicht sehen');
  assert.ok(sees('E', 'D') && sees('E', 'C'));
  // symmetric
  for (const a of names) for (const b of names) assert.strictEqual(sees(a, b), sees(b, a), `${a}/${b}`);
  assert.ok(info.pvs.samples > 10);
});

test('Materialien: Kollision unsichtbar, Deko nicht fest', async () => {
  const text = [
    'v 0 0 0', 'v 0 0 4', 'v 4 0 4', 'v 4 0 0',
    'v 1 0 1', 'v 1 0 2', 'v 1 2 2', 'v 1 2 1',
    'o raum',
    'usemtl boden', 'f 1 2 3 4',
    'usemtl collision_kiste', 'f 5 6 7 8',
    'usemtl deko_bild', 'f 8 7 6 5',
  ].join('\n');
  const { buffer } = await level.buildLevel(obj.parseObj(text), { scale: 128, pvs: false, subdivide: 0 }, {});
  const lv = level.readLevel(buffer);
  assert.strictEqual(lv.sectors[0].faces, 2, 'Boden + Deko gezeichnet');
  assert.strictEqual(lv.walls.length, 1, 'nur die Kollisionsfläche ist eine Wand');
});

test('große Sektoren werden in Teilstücke zerlegt', async () => {
  const o = obj.parseObj(tileLevel(MAP));
  const whole = level.readLevel((await level.buildLevel(o, { scale: 128, subdivide: 0, pvs: false, chunk: 0 }, {})).buffer);
  const cut = level.readLevel((await level.buildLevel(o, { scale: 128, subdivide: 0, pvs: false, chunk: 512 }, {})).buffer);
  assert.ok(whole.sectors.every((s) => s.chunks.length === 1));
  assert.ok(cut.sectors.some((s) => s.chunks.length > 1));
  assert.deepStrictEqual(cut.sectors.map((s) => s.faces), whole.sectors.map((s) => s.faces));
});
