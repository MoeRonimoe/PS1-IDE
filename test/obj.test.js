// OBJ -> PSM1 converter.
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const obj = require('../src/main/convert/obj');
const assets = require('../src/main/assets');

const QUAD = `
mtllib q.mtl
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
usemtl red
f 1/1 2/2 3/3 4/4
`;

/** NCLIP of the first three corners after the PS1 transform (camera at -z looking +z, y down). */
function nclip(psm, face) {
  const p = face.v.map((i) => psm.frames[0][i]);
  // orthographic view from -z: screen x = x, screen y = y (PS1 y points down)
  return (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]);
}

test('parst Vertices, UVs, Normalen, Gruppen und negative Indizes', () => {
  const o = obj.parseObj('v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 1\ng arm\nf -3//1 -2//1 -1//1\n');
  assert.strictEqual(o.positions.length, 3);
  assert.deepStrictEqual(o.faces[0].corners.map((c) => c.p), [0, 1, 2]);
  assert.strictEqual(o.faces[0].group, 'arm');
  assert.strictEqual(o.faces[0].corners[0].n, 0);
});

test('Vorderseiten haben nach der Umwandlung ein positives NCLIP', () => {
  // the quad faces +z (towards the OBJ viewer); after the y-up conversion it faces -z = towards a PS1 camera at -z
  const r = obj.buildPsm([obj.parseObj(QUAD)], { scale: 100 });
  const psm = obj.readPsm(r.buffer);
  assert.strictEqual(psm.faces.length, 1);
  assert.ok(psm.faces[0].flags & obj.FACE_QUAD);
  assert.ok(nclip(psm, psm.faces[0]) > 0);
  // triangle as well
  const t = obj.readPsm(obj.buildPsm([obj.parseObj('v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n')], {}).buffer);
  assert.ok(nclip(t, t.faces[0]) > 0);
});

test('rechnet Achsen, Skalierung und Ursprung um', () => {
  const r = obj.buildPsm([obj.parseObj(QUAD)], { scale: 100, origin: 'bottom' });
  const psm = obj.readPsm(r.buffer);
  const ys = psm.frames[0].map((v) => v[1]);
  // y up in OBJ -> y down on the PS1: the top edge (OBJ y = 1) is now 100 units above (negative y)
  assert.strictEqual(Math.max(...ys), 0);
  assert.strictEqual(Math.min(...ys), -100);
  const xs = psm.frames[0].map((v) => v[0]);
  assert.deepStrictEqual([Math.min(...xs), Math.max(...xs)], [-50, 50]);
});

test('Materialfarben und eingebackenes Licht', () => {
  const mats = obj.parseMtl('newmtl red\nKd 1 0 0\n');
  const lit = obj.readPsm(obj.buildPsm([obj.parseObj(QUAD)], { lighting: 'none' }, { materials: mats }).buffer);
  assert.deepStrictEqual(lit.faces[0].col[0], [255, 0, 0]);
  const shaded = obj.readPsm(obj.buildPsm([obj.parseObj(QUAD)], { lighting: 'baked', ambient: 20 }, { materials: mats }).buffer);
  assert.ok(shaded.faces[0].col[0][0] < 255 && shaded.faces[0].col[0][0] > 50);
  assert.strictEqual(shaded.faces[0].col[0][1], 0);
});

test('Texturkoordinaten in Texeln und mittlere Texturfarbe für LOD', () => {
  const rgba = new Uint8Array(16 * 16 * 4);
  for (let i = 0; i < 256; i++) rgba.set([0, 0, 200, 255], i * 4);
  const r = obj.buildPsm([obj.parseObj(QUAD)], { lighting: 'none' }, { texture: { width: 16, height: 16, rgba } });
  const psm = obj.readPsm(r.buffer);
  const f = psm.faces[0];
  assert.ok(f.flags & obj.FACE_TEX);
  const us = f.uv.map((t) => t[0]);
  const vs = f.uv.map((t) => t[1]);
  assert.deepStrictEqual([Math.min(...us), Math.max(...us), Math.min(...vs), Math.max(...vs)], [0, 15, 0, 15]);
  assert.deepStrictEqual(f.lod, [0, 0, 200]);
  assert.strictEqual(f.col[0][0], 128); // neutral modulation
});

test('Vertex-Animation braucht gleiche Topologie', () => {
  const a = obj.parseObj(QUAD);
  const b = obj.parseObj(QUAD.replace('v 1 1 0', 'v 1 2 0'));
  const psm = obj.readPsm(obj.buildPsm([a, b], {}).buffer);
  assert.strictEqual(psm.frames.length, 2);
  assert.notDeepStrictEqual(psm.frames[0], psm.frames[1]);
  const c = obj.parseObj('v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n');
  assert.throws(() => obj.buildPsm([a, c], {}), /Topologie/);
});

test('Bones: Vertices nach Gruppe sortiert, Tabelle mit Bereichen', () => {
  const text = 'v 0 0 0\nv 1 0 0\nv 0 1 0\nv 5 5 5\nv 6 5 5\nv 5 6 5\ng arm\nf 4 5 6\ng body\nf 1 2 3\n';
  const r = obj.buildPsm([obj.parseObj(text)], { bones: true });
  assert.deepStrictEqual(r.info.bones.map((b) => [b.name, b.first, b.count]), [['arm', 0, 3], ['body', 3, 3]]);
  const psm = obj.readPsm(r.buffer);
  assert.deepStrictEqual(psm.bones, [{ first: 0, count: 3 }, { first: 3, count: 3 }]);
  // arm vertices come first
  assert.ok(psm.frames[0].slice(0, 3).every((v) => v[0] >= 500));
});

test('n-Ecke werden zu Dreiecken, Vierecke bleiben', () => {
  const r = obj.buildPsm([obj.parseObj('v 0 0 0\nv 2 0 0\nv 3 1 0\nv 1 2 0\nv -1 1 0\nf 1 2 3 4 5\n')], {});
  assert.strictEqual(r.info.faces, 3);
  assert.strictEqual(r.info.quads, 0);
});

test('Asset-Pipeline: OBJ mit MTL, Textur und Bildfolge', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ps1ide-mesh-'));
  fs.mkdirSync(path.join(dir, 'assets'));
  fs.writeFileSync(path.join(dir, 'assets', 'q.mtl'), 'newmtl red\nKd 1 0 0\n');
  fs.writeFileSync(path.join(dir, 'assets', 'flag_01.obj'), QUAD);
  fs.writeFileSync(path.join(dir, 'assets', 'flag_02.obj'), QUAD.replace('v 1 1 0', 'v 1 1.5 0'));
  fs.writeFileSync(path.join(dir, 'assets', 'flag_03.obj'), QUAD.replace('v 1 1 0', 'v 1 2 0'));
  const config = { assets: [] };
  const a = assets.createAsset(config, 'assets/flag_01.obj');
  assert.strictEqual(a.type, 'mesh');
  a.options.frames = 'sequence';
  config.assets.push(a);
  const results = await assets.processAssets({ dir, config }, {});
  const meta = results[0].meta;
  assert.strictEqual(meta.frames, 3);
  assert.strictEqual(meta.faces, 1);
  const header = assets.generateHeader(results);
  assert.match(header, /#define ASSET_FLAG_01_FRAMES 3/);
  assert.match(header, /#define ASSET_FLAG_01_VERTS 4/);
  // changing a frame file triggers a new conversion
  fs.writeFileSync(path.join(dir, 'assets', 'flag_03.obj'), QUAD.replace('v 1 1 0', 'v 1 3 0'));
  const later = Date.now() / 1000 + 5;
  fs.utimesSync(path.join(dir, 'assets', 'flag_03.obj'), later, later);
  const again = await assets.processAssets({ dir, config }, {});
  assert.notStrictEqual(again[0].meta.key, meta.key);
});

test('große Flächen unterteilen: Raster, geteilte Kanten, Texturkoordinaten, Animationsbilder', () => {
  const rgba = new Uint8Array(16 * 16 * 4).fill(255);
  const tex = { width: 16, height: 16, rgba };
  // quad of 2x2 OBJ units at scale 100 = 200 PS1 units; pieces of at most 100 -> 2 x 2 quads, 3 x 3 points
  const r = obj.buildPsm([obj.parseObj(QUAD)], { scale: 200, subdivide: 100, lighting: 'none' }, { texture: tex });
  const psm = obj.readPsm(r.buffer);
  assert.strictEqual(psm.faces.length, 4);
  assert.strictEqual(psm.frames[0].length, 9, 'Punkte auf gemeinsamen Kanten werden geteilt');
  for (const f of psm.faces) {
    assert.ok(f.flags & obj.FACE_QUAD);
    assert.ok(nclip(psm, f) > 0, 'Unterteilte Flächen zeigen in dieselbe Richtung');
  }
  // texture coordinates span the whole texture across the pieces, each piece half of it
  const us = psm.faces.flatMap((f) => f.uv.map((t) => t[0]));
  assert.deepStrictEqual([Math.min(...us), Math.max(...us)], [0, 15]);
  assert.ok(psm.faces.every((f) => Math.max(...f.uv.map((t) => t[0])) - Math.min(...f.uv.map((t) => t[0])) <= 8));

  // triangle with legs of 2 units (hypotenuse 2.83) at scale 100, pieces of 150 -> 2 per edge: 4 triangles, 6 points
  const t = obj.readPsm(obj.buildPsm([obj.parseObj('v 0 0 0\nv 2 0 0\nv 0 2 0\nf 1 2 3\n')], { scale: 100, subdivide: 150 }).buffer);
  assert.strictEqual(t.faces.length, 4);
  assert.strictEqual(t.frames[0].length, 6);
  assert.ok(t.faces.every((f) => nclip(t, f) > 0));

  // vertex animation: new points follow every frame
  const moved = QUAD.replace('v 1 1 0', 'v 1 1 1');
  const a = obj.readPsm(obj.buildPsm([obj.parseObj(QUAD), obj.parseObj(moved)], { scale: 100, subdivide: 50 }).buffer);
  assert.strictEqual(a.frames.length, 2);
  assert.strictEqual(a.frames[1].length, a.frames[0].length);
  const centre = a.frames[0].findIndex((v) => v[0] === 50 && v[1] === -50);
  assert.ok(centre >= 0);
  assert.strictEqual(a.frames[1][centre][2], -25, 'Mittelpunkt bekommt ein Viertel der Bewegung der Ecke');

  // small faces stay as they are
  assert.strictEqual(obj.readPsm(obj.buildPsm([obj.parseObj(QUAD)], { scale: 100, subdivide: 500 }).buffer).faces.length, 1);
});
