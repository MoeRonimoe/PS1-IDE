// The three parks of the skateboard template BRETTSPIEL, written to src/parks.h.
//   node tools/gen-assets/skate-parks.js <template-dir> [--check] [--png <dir>]
// Every park is a list of building pieces in metres (x to the east, z to the north, heights up):
//   ground    floor at height 0 in one material (later pieces cover earlier ones; pools cut holes)
//   box       a block with a flat top and walls (ledges, platforms, buildings, benches)
//   bank      a block whose top rises in one direction (banks, stairs, ramps onto roofs)
//   qp        a quarter pipe: a curve of radius R that rises to height H (above R it goes on straight
//             up = "vert"); lower than R it is a kicker that throws the skater up and forward
//   pool      an empty swimming pool: floor, four quarter pipes and four round corners, coping around
//   rail      something to grind (pipe, edge, coping, bench), straight from one point to another
//   prop      a model from models.js with its collision boxes and rails (bench, tree, shower ...)
//   item      letter B R E T T, the hidden sticker, or one of the things a goal wants collected
//   gap       a named jump or grind that earns bonus points ("Lücken"); some belong to a goal
//   goal      the eight goals of a park: points, letters, combo, gaps, collecting, sticker
// The generator checks the pieces (inside the park, footprints, quarter pipes backed by a deck),
// that items float in free space and that every goal points to something that exists.
// --png draws a top view of every park (heights in colour, rails red, items as dots).
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas } = require('./pixel');

// materials = cells of the texture atlas (skate-art.js paints them in this order)
const MATS = ['beton', 'rampe', 'fliese', 'bahn', 'weiss', 'asphalt', 'rasen', 'holz', 'schotter', 'pflaster',
  'ziegel', 'putz', 'blech', 'graffiti', 'fachwerk', 'platte'];
const DIRS = { n: 0, e: 1, s: 2, w: 3 };
const PK = { box: 0, bank: 1, qp: 2, corner: 3 };
const PF = { hideN: 1, hideE: 2, hideS: 4, hideW: 8, ground: 16, coping: 32, edge: 64, grass: 128, notop: 256, steps: 512, tall: 1024 };
const RAIL = { rohr: 0, kante: 1, coping: 2, holz: 3 };
const ITEM = { letter: 0, sticker: 1, collect: 2 };
const GAP = { air: 0, over: 1, grind: 2, spin: 3, rails: 4 };
const GOAL = { score: 0, combo: 1, letters: 2, sticker: 3, gap: 4, collect: 5, gaps: 6 };
const cm = (m) => Math.round(m * 100);

// props: model id for models.js, collision boxes [dx0, dz0, dx1, dz1, y0, y1] around the
// origin (before the quarter turns), rails [x0, y0, z0, x1, y1, z1], an item spot (collect goals)
const PROPS = {
  bank: { boxes: [[-0.9, -0.22, 0.9, 0.22, 0, 0.45]], rails: [[-0.9, 0.45, -0.2, 0.9, 0.45, -0.2], [-0.9, 0.45, 0.2, 0.9, 0.45, 0.2]], kind: 'holz' },
  dusche: { boxes: [[-0.08, -0.08, 0.08, 0.08, 0, 2.2]], spot: [0, 1.0, 0] },
  schirm: { boxes: [[-0.06, -0.06, 0.06, 0.06, 0, 2.1]] },
  baum: { boxes: [[-0.25, -0.25, 0.25, 0.25, 0, 3]] },
  tanne: { boxes: [[-0.3, -0.3, 0.3, 0.3, 0, 3]] },
  laterne: { boxes: [[-0.1, -0.1, 0.1, 0.1, 0, 3.6]] },
  tonne: { boxes: [[-0.3, -0.3, 0.3, 0.3, 0, 0.95]] },
  liege: { boxes: [[-0.32, -0.9, 0.32, 0.9, 0, 0.35]] },
  rettung: { boxes: [[-0.1, -0.1, 0.1, 0.1, 0, 1.4]] },
  prellbock: { boxes: [[-1.0, -0.3, 1.0, 0.52, 0, 1.1]] },
  signal: { boxes: [[-0.2, -0.2, 0.2, 0.2, 0, 4.7]] },
  brunnen: { boxes: [[-0.85, -0.85, 0.85, 0.85, 0, 0.44], [-0.2, -0.2, 0.2, 0.2, 0.44, 2.9]] },
  stand: { boxes: [[-1.0, -0.45, 1.0, 0.45, 0, 0.9], [-1.08, 0.59, -1.02, 0.65, 0, 3.0], [1.02, 0.59, 1.08, 0.65, 0, 3.0]], rails: [[-1.0, 0.9, -0.45, 1.0, 0.9, -0.45]], kind: 'holz' },
  haltestelle: { boxes: [[-2.0, 0.64, 2.0, 0.76, 0, 2.6], [-1.95, -0.75, -1.85, -0.65, 0, 2.6], [1.85, -0.75, 1.95, -0.65, 0, 2.6], [-1.5, 0.18, 1.5, 0.58, 0, 0.46], [2.25, -0.05, 2.35, 0.05, 0, 2.8]],
    rails: [[-1.5, 0.46, 0.18, 1.5, 0.46, 0.18]], kind: 'holz' },
  litfass: { boxes: [[-0.55, -0.55, 0.55, 0.55, 0, 3.1]] },
};

class Park {
  constructor(id, name, w, d) {
    Object.assign(this, { id, name, w: cm(w), d: cm(d) });
    this.zones = [];      // ground: [x0, z0, x1, z1, mat, flags]
    this.holes = [];      // cut out of the ground
    this.pieces = [];
    this.rails = [];
    this.props = [];
    this.items = [];
    this.gaps = [];
    this.goals = [];
    this.railNames = {};
    this.gapNames = {};
    this.spawnAt = [0, 0, 0];
    this.look = {};
  }
  ground(x0, z0, x1, z1, mat, grass = false) { this.zones.push([cm(x0), cm(z0), cm(x1), cm(z1), mat, grass ? PF.grass : 0]); return this; }
  piece(kind, o) {
    const p = Object.assign({ kind: PK[kind], dir: 0, top: 'beton', side: 'beton', flags: 0, y0: 0, y1: 0, r: 0, cx: 0, cz: 0 }, o);
    this.pieces.push(p);
    return p;
  }
  hideFlags(hide = '') { let f = 0; for (const c of hide) f |= { n: PF.hideN, e: PF.hideE, s: PF.hideS, w: PF.hideW }[c]; return f; }
  /** block x0..x1, z0..z1, top at h (bottom y0); grind: sides whose top edge is a rail ('nesw') */
  box(x0, z0, x1, z1, h, { top = 'beton', side = 'beton', y0 = 0, grind = '', hide = '', edge = false, tall = false, notop = false, name, same = false } = {}) {
    const f = this.hideFlags(hide) | (edge ? PF.edge : 0) | (tall ? PF.tall : 0) | (notop ? PF.notop : 0);
    this.piece('box', { x0: cm(x0), z0: cm(z0), x1: cm(x1), z1: cm(z1), y0: cm(y0), y1: cm(h), top, side, flags: f });
    for (const c of grind) {
      const e = { n: [x0, z1, x1, z1], s: [x0, z0, x1, z0], w: [x0, z0, x0, z1], e: [x1, z0, x1, z1] }[c];
      this.rail(e[0], h, e[1], e[2], h, e[3], { kind: edge ? 'rohr' : 'kante', name: name ? (same ? name : name + c) : undefined, draw: false });
    }
    return this;
  }
  /** top rising towards dir from h0 (low edge) to h1 (high edge) */
  bank(x0, z0, x1, z1, dir, h0, h1, { top = 'beton', side = 'beton', hide = '', steps = 0, grind = '' } = {}) {
    const f = this.hideFlags(hide) | (steps ? PF.steps : 0);
    this.piece('bank', { x0: cm(x0), z0: cm(z0), x1: cm(x1), z1: cm(z1), dir: DIRS[dir], y0: cm(h0), y1: cm(h1), top, side, flags: f, r: steps });
    // grind: the two sloped top edges ('l' = left/right of the rising direction) as rails
    for (const c of grind) {
      const lo = { n: z0, s: z1, e: x0, w: x1 }[dir], hi = { n: z1, s: z0, e: x1, w: x0 }[dir];
      const across = dir === 'n' || dir === 's' ? [x0, x1] : [z0, z1];
      const a = c === 'l' ? across[0] : across[1];
      if (dir === 'n' || dir === 's') this.rail(a, h0, lo, a, h1, hi, { kind: 'kante', draw: false });
      else this.rail(lo, h0, a, hi, h1, a, { kind: 'kante', draw: false });
    }
    return this;
  }
  /** quarter pipe rising towards dir; a0..a1 along the coping, base = the line where it starts */
  qp(dir, a0, a1, base, { R = 2, H = 2, y0 = 0, mat = 'rampe', side = 'beton', coping = true, deck = 1.2, deckTop = 'beton', hide = '', name } = {}) {
    const dmax = H >= R ? R : Math.sqrt(R * R - (R - H) * (R - H));
    const D = DIRS[dir];
    let x0, z0, x1, z1;
    if (D === 0) [x0, z0, x1, z1] = [a0, base, a1, base + dmax];
    else if (D === 2) [x0, z0, x1, z1] = [a0, base - dmax, a1, base];
    else if (D === 1) [x0, z0, x1, z1] = [base, a0, base + dmax, a1];
    else [x0, z0, x1, z1] = [base - dmax, a0, base, a1];
    const f = this.hideFlags(hide) | (coping ? PF.coping : 0);
    this.piece('qp', { x0: cm(x0), z0: cm(z0), x1: cm(x1), z1: cm(z1), dir: D, y0: cm(y0), y1: cm(y0 + H), r: cm(R), top: mat, side, flags: f });
    const lip = [[a0, base + dmax, a1, base + dmax], [base + dmax, a0, base + dmax, a1], [a0, base - dmax, a1, base - dmax], [base - dmax, a0, base - dmax, a1]][D];
    if (coping) {
      if (D === 0 || D === 2) this.rail(lip[0], y0 + H, lip[1], lip[2], y0 + H, lip[3], { kind: 'coping', name, draw: false });
      else this.rail(lip[0], y0 + H, lip[1], lip[2], y0 + H, lip[3], { kind: 'coping', name, draw: false });
    }
    if (deck > 0) {
      const t = y0 + H;
      if (D === 0) this.box(a0, base + dmax, a1, base + dmax + deck, t, { top: deckTop, side, hide: 's' + hide.replace(/[ns]/g, '') });
      if (D === 2) this.box(a0, base - dmax - deck, a1, base - dmax, t, { top: deckTop, side, hide: 'n' + hide.replace(/[ns]/g, '') });
      if (D === 1) this.box(base + dmax, a0, base + dmax + deck, a1, t, { top: deckTop, side, hide: 'w' + hide.replace(/[ew]/g, '') });
      if (D === 3) this.box(base - dmax - deck, a0, base - dmax, a1, t, { top: deckTop, side, hide: 'e' + hide.replace(/[ew]/g, '') });
    }
    return this;
  }
  /** round concave corner between two quarter pipes: centre (cx, cz), quadrant 'ne' 'se' 'sw' 'nw' */
  corner(cx, cz, quad, { R = 2, H = 2, y0 = 0, mat = 'rampe', deckTop = 'beton', coping = true, name } = {}) {
    const dmax = H >= R ? R : Math.sqrt(R * R - (R - H) * (R - H));
    const q = { ne: 0, se: 1, sw: 2, nw: 3 }[quad];
    const sx = q === 0 || q === 1 ? 1 : -1, sz = q === 0 || q === 3 ? 1 : -1;
    const xa = cx, xb = cx + sx * dmax, za = cz, zb = cz + sz * dmax;
    this.piece('corner', { x0: cm(Math.min(xa, xb)), z0: cm(Math.min(za, zb)), x1: cm(Math.max(xa, xb)), z1: cm(Math.max(za, zb)),
      dir: q, y0: cm(y0), y1: cm(y0 + H), r: cm(R), cx: cm(cx), cz: cm(cz), top: mat, side: deckTop, flags: coping ? PF.coping : 0 });
    if (coping) {
      // the coping as a quarter circle of four straight pieces, from the x side to the z side
      const n = 4;
      let prev = null;
      for (let i = 0; i <= n; i++) {
        const a = (i / n) * Math.PI / 2;
        const p = [cx + sx * dmax * Math.cos(a), cz + sz * dmax * Math.sin(a)];
        if (prev) this.rail(prev[0], y0 + H, prev[1], p[0], y0 + H, p[1], { kind: 'coping', draw: false, name });
        prev = p;
      }
    }
    return this;
  }
  /** empty pool: outer edge x0..x1, z0..z1, depth D, transition radius R */
  pool(x0, z0, x1, z1, D, R, { wall = 'fliese', floor = 'bahn', deckTop = 'platte', name = 'becken' } = {}) {
    const H = D;
    const dm = H >= R ? R : Math.sqrt(R * R - (R - H) * (R - H));
    this.holes.push([cm(x0), cm(z0), cm(x1), cm(z1)]);
    this.piece('box', { x0: cm(x0 + dm), z0: cm(z0 + dm), x1: cm(x1 - dm), z1: cm(z1 - dm), y0: cm(-D - 0.1), y1: cm(-D), top: floor, side: wall, flags: PF.ground });
    const o = { R, H, y0: -D, mat: wall, deck: 0, coping: true, name };
    this.qp('s', x0 + dm, x1 - dm, z0 + dm, Object.assign({}, o, { hide: 'ew' }));
    this.qp('n', x0 + dm, x1 - dm, z1 - dm, Object.assign({}, o, { hide: 'ew' }));
    this.qp('w', z0 + dm, z1 - dm, x0 + dm, Object.assign({}, o, { hide: 'ns' }));
    this.qp('e', z0 + dm, z1 - dm, x1 - dm, Object.assign({}, o, { hide: 'ns' }));
    const c = { R, H, y0: -D, mat: wall, deckTop, name };
    this.corner(x1 - dm, z1 - dm, 'ne', c);
    this.corner(x1 - dm, z0 + dm, 'se', c);
    this.corner(x0 + dm, z0 + dm, 'sw', c);
    this.corner(x0 + dm, z1 - dm, 'nw', c);
    return this;
  }
  rail(x0, y0, z0, x1, y1, z1, { kind = 'rohr', name, draw = true } = {}) {
    // rails with the same name form a group (a goal or gap counts the whole pool coping)
    let group = 0;
    if (name) { if (!(name in this.railNames)) this.railNames[name] = Object.keys(this.railNames).length + 1; group = this.railNames[name]; }
    this.rails.push({ p: [cm(x0), cm(y0), cm(z0), cm(x1), cm(y1), cm(z1)], kind: RAIL[kind], draw, group });
    return this;
  }
  /** track along x from x0 to x1 at zc: two low steel rails (5 cm, one rolls over them), grindable except
      where cars stand on the track (breaks [[x0, x1], ...]) */
  track(x0, x1, zc, name, breaks = []) {
    for (const dz of [-0.7, 0.7]) {
      this.box(x0, zc + dz - 0.04, x1, zc + dz + 0.04, 0.05, { top: 'blech', side: 'blech', hide: 'nesw' });
      let a = x0;
      for (const [b0, b1] of [...breaks, [x1, x1]]) { if (b0 - a > 0.5) this.rail(a, 0.05, zc + dz, b0, 0.05, zc + dz, { kind: 'kante', name, draw: false }); a = b1; }
    }
    return this;
  }
  /** handrail on posts: a pipe from (x0, y0, z0) to (x1, y1, z1), top at the given heights */
  handrail(x0, y0, z0, x1, y1, z1, name) { return this.rail(x0, y0, z0, x1, y1, z1, { kind: 'rohr', name, draw: true }); }
  prop(model, x, z, rot = 0, { y = 0, name, noCollide = false } = {}) {
    const P = PROPS[model];
    if (!P) throw new Error(`${this.id}: unbekanntes Modell ${model}`);
    const turn = (dx, dz) => [[dx, dz], [dz, -dx], [-dx, -dz], [-dz, dx]][rot & 3];
    this.props.push({ model, x: cm(x), y: cm(y), z: cm(z), rot: rot & 3 });
    if (!noCollide) for (const b of P.boxes) {
      const a = turn(b[0], b[1]), c = turn(b[2], b[3]);
      this.box(x + Math.min(a[0], c[0]), z + Math.min(a[1], c[1]), x + Math.max(a[0], c[0]), z + Math.max(a[1], c[1]), y + b[5], { y0: y + b[4], notop: true, hide: '', tall: b[5] > 1.5 });
      this.pieces[this.pieces.length - 1].prop = true;
    }
    for (const r of P.rails || []) {
      const a = turn(r[0], r[2]), c = turn(r[3], r[5]);
      this.rail(x + a[0], y + r[1], z + a[1], x + c[0], y + r[4], z + c[1], { kind: P.kind || 'kante', draw: false, name: name ? name : undefined });
    }
    return this;
  }
  item(kind, x, y, z, group = 0) { this.items.push({ kind: ITEM[kind], x: cm(x), y: cm(y), z: cm(z), group }); return this; }
  /** gap: type air (take off in A, land in B), over (fly over A higher than h), grind (grind rail for len m),
      spin (spin deg in the air over A), rails (from rail a to rail b in one combo) */
  gap(name, pts, type, o = {}) {
    const g = { name, pts, type: GAP[type], a: 0, b: 0, A: [0, 0, 0, 0], B: [0, 0, 0, 0], hidden: !!o.hidden };
    const rect = (r) => r.map(cm);
    if (o.A) g.A = rect(o.A);
    if (o.B) g.B = rect(o.B);
    if (type === 'over') g.a = Math.round((o.h || 0) * 10);
    if (type === 'grind') { g.a = o.rail; g.b = Math.round(o.len * 10); }
    if (type === 'spin') g.a = Math.round(o.deg / 90);
    if (type === 'rails') { g.a = o.rail; g.b = o.rail2; }
    if (o.key) this.gapNames[o.key] = this.gaps.length;
    this.gaps.push(g);
    return this;
  }
  goal(type, text, { value = 0, arg = 0 } = {}) { this.goals.push({ type: GOAL[type], text, value, arg }); return this; }
  spawn(x, z, yawDeg) { this.spawnAt = [cm(x), cm(z), Math.round((yawDeg * 4096) / 360) & 4095]; return this; }
}

// ------------------------------------------------------------------ park 1: FREIBAD

function freibad() {
  const P = new Park('freibad', 'FREIBAD', 52, 46);
  P.look = { sky: [86, 150, 232], fog: [196, 222, 246], sun: [255, 244, 222], shade: [150, 160, 190], fogNear: 1800, fogFar: 3400, music: 1 };
  // ground: paving around the pools, lawn in the north-east, concrete walkways
  P.ground(0, 0, 52, 46, 'beton');
  P.ground(8, 9, 42, 30, 'platte');
  P.ground(24, 31, 50, 44, 'rasen', true);
  P.ground(1.5, 28, 11, 39, 'platte');
  // the entrance building along the south side (roof reachable over the bank in the east)
  P.box(0, 0, 52, 5, 3.0, { top: 'asphalt', side: 'weiss', grind: 'n', edge: false, hide: 'sew' });
  P.bank(40, 5, 46, 10, 's', 0, 3.0, { top: 'beton', side: 'beton', hide: 's', grind: 'lr' });
  // boundary walls (too high to get onto)
  P.box(0, 45.6, 52, 46, 4.2, { top: 'beton', side: 'ziegel', tall: true });
  P.box(0, 5, 0.4, 45.6, 3.4, { top: 'beton', side: 'ziegel', tall: true });
  P.box(51.6, 5, 52, 45.6, 3.4, { top: 'beton', side: 'ziegel', tall: true });
  // the big pool: 25 x 12.5 m, 2.4 m deep, transitions of 2 m, then 40 cm vert
  P.pool(12, 14, 37, 26.5, 2.4, 2.0, { name: 'becken' });
  // diving board over the deep end: steps up behind it, the board sticks out 2.6 m
  P.box(37.4, 19.6, 39.2, 21.0, 1.0, { top: 'holz', side: 'weiss' });
  P.bank(39.2, 19.6, 41.6, 21.0, 'w', 0, 1.0, { top: 'weiss', side: 'weiss', steps: 5 });
  P.box(34.4, 19.95, 37.4, 20.65, 1.0, { y0: 0.88, top: 'holz', side: 'holz', grind: 'ns', name: 'brett' });
  // slide tower with the slide as a long rail down over the pool
  P.box(40, 27, 43, 30, 3.2, { top: 'holz', side: 'weiss', grind: 'w' });
  P.bank(43, 27, 48.5, 30, 'w', 0, 3.2, { top: 'beton', side: 'beton', hide: 'w' });
  P.handrail(40.0, 3.15, 28.5, 35.6, 0.9, 24.2, 'rutsche');
  // kiddie pool (shallow bowl)
  P.pool(2.5, 29.5, 9.5, 37.5, 0.8, 1.2, { name: 'planschbecken', wall: 'weiss', floor: 'fliese' });
  // kiosk with a flat roof, a wooden kicker in front of it
  P.box(16, 33, 22, 37, 2.6, { top: 'asphalt', side: 'putz', grind: 'nesw', name: 'kiosk' });
  P.qp('e', 34.2, 36, 11.6, { R: 2.6, H: 1.0, mat: 'holz', side: 'holz', coping: false, deck: 0 });
  // wooden quarter pipe along the north wall with a deck, funbox on the lawn
  P.qp('n', 25, 39, 41.2, { R: 2.2, H: 2.4, mat: 'holz', side: 'holz', deck: 2.2, deckTop: 'holz', name: 'holzqp' });
  P.box(30, 35.5, 36, 38, 0.6, { top: 'holz', side: 'holz', hide: 'ew' });
  P.bank(27.6, 35.5, 30, 38, 'e', 0, 0.6, { top: 'holz', side: 'holz', hide: 'e' });
  P.bank(36, 35.5, 38.4, 38, 'w', 0, 0.6, { top: 'holz', side: 'holz', hide: 'w' });
  P.handrail(30.2, 0.95, 36.75, 35.8, 0.95, 36.75, 'funrail');
  // grass bank in the north-west corner up to a ledge
  P.bank(1, 40, 14, 43, 'n', 0, 1.2, { top: 'rasen', side: 'beton', hide: 'n' });
  P.box(0.4, 43, 14, 45.6, 1.2, { top: 'beton', side: 'beton', grind: 's', hide: 'nw' });
  // benches south of the pool, showers on the north rim, parasols and loungers on the lawn
  for (const x of [15, 24.5, 34]) P.prop('bank', x, 11.2, 0);
  for (const [i, x] of [15, 19.5, 24.5, 29.5, 34].entries()) { P.prop('dusche', x, 27.5, 0); P.item('collect', x, 1.0, 27.0, 0); }
  for (const [x, z] of [[27, 33.5], [43, 34], [46, 40]]) P.prop('schirm', x, z, 0);
  for (const [x, z] of [[41.5, 32.5], [44.5, 32.5]]) P.prop('liege', x, z, 0);
  P.prop('rettung', 11.2, 20, 0);
  for (const [x, z] of [[6, 12], [46, 14], [3, 24], [49, 24]]) P.prop('baum', x, z, 0);
  // letters and the sticker
  P.item('letter', 24.5, -0.9, 20.2, 0);      // B: über dem Beckenboden
  P.item('letter', 19, 3.5, 35, 1);           // R: über dem Kiosk
  P.item('letter', 32, 3.6, 42.4, 2);         // E: über der Kante der Holz-Quarterpipe
  P.item('letter', 36.4, 1.9, 24.9, 3);       // T: am Ende der Rutsche
  P.item('letter', 33, 1.9, 36.75, 4);        // T: über dem Geländer der Funbox
  P.item('sticker', 41.5, 3.7, 28.5);         // auf dem Rutschenturm
  // gaps
  P.gap('VOM SPRUNGBRETT', 250, 'air', { A: [34.4, 19.9, 37.4, 20.7], B: [12, 14, 37, 26.5], key: 'brett' });
  P.gap('RUTSCHE', 400, 'grind', { rail: P.railNames.rutsche, len: 4, key: 'rutsche' });
  P.gap('ÜBER DAS PLANSCHBECKEN', 300, 'over', { A: [4.2, 31.2, 7.8, 35.8], h: 0.3 });
  P.gap('AUF DEN KIOSK', 250, 'air', { A: [11.6, 34.2, 14.2, 36], B: [16, 33, 22, 37] });
  P.gap('KIOSKDACH-SPRUNG', 350, 'over', { A: [16.5, 33.2, 21.5, 36.8], h: 2.9 });
  P.gap('BECKENKANTE', 200, 'grind', { rail: P.railNames.becken, len: 6 });
  P.gap('VOM DACH', 300, 'air', { A: [0, 0, 40, 5], B: [0, 5, 52, 14] });
  P.gap('BECKEN-TRANSFER', 500, 'air', { A: [12, 14, 37, 15.5], B: [12, 25, 37, 26.5] });
  P.gap('540 IM BECKEN', 0, 'spin', { A: [12, 14, 37, 26.5], deg: 540, hidden: true, key: 'spin' });
  // goals
  P.goal('score', 'SEEPFERDCHEN: 5.000 PUNKTE', { value: 5000 });
  P.goal('score', 'FREISCHWIMMER: 15.000 PUNKTE', { value: 15000 });
  P.goal('score', 'RETTUNGSSCHWIMMER: 40.000 PUNKTE', { value: 40000 });
  P.goal('letters', 'SAMMLE B-R-E-T-T');
  P.goal('collect', 'DREH ALLE 5 DUSCHEN AUF', { arg: 0, value: 5 });
  P.goal('gap', 'SPRING VOM SPRUNGBRETT INS BECKEN', { arg: P.gapNames.brett });
  P.goal('gap', 'GRINDE DIE RUTSCHE HINUNTER', { arg: P.gapNames.rutsche });
  P.goal('combo', 'COMBO MIT 2.500 PUNKTEN', { value: 2500 });
  P.goal('sticker', 'FINDE DEN AUFKLEBER');
  P.spawn(26, 8, 90);
  return P;
}

// ------------------------------------------------------------------ park 2: GÜTERBAHNHOF

function bahnhof() {
  const P = new Park('bahnhof', 'GÜTERBAHNHOF', 60, 44);
  P.look = { sky: [108, 132, 170], fog: [178, 182, 190], sun: [246, 232, 206], shade: [126, 130, 156], fogNear: 1900, fogFar: 3600, music: 2, collect: 1 };
  // asphalt yard, two tracks on gravel in the south, the floor of the pallet halfpipe
  P.ground(0, 0, 60, 44, 'asphalt');
  P.ground(0.6, 6, 59.4, 10, 'schotter');
  P.ground(0.6, 13, 59.4, 17, 'schotter');
  P.ground(2, 26, 16, 31, 'holz');
  // boundary walls, the south one sprayed over
  P.box(0, 0, 60, 0.6, 3.4, { top: 'beton', side: 'graffiti', tall: true });
  P.box(0, 43.4, 60, 44, 4.5, { top: 'beton', side: 'ziegel', tall: true });
  P.box(0, 0.6, 0.6, 43.4, 3.4, { top: 'beton', side: 'graffiti', tall: true });
  P.box(59.4, 0.6, 60, 43.4, 3.4, { top: 'beton', side: 'ziegel', tall: true });
  // track 1 with a flat car (kicker from the south), track 2 with a closed wagon, buffer stops in the west
  P.track(0.6, 59.4, 8, 'gleis', [[0.6, 2.2], [21.8, 34.2]]);
  P.track(0.6, 59.4, 15, 'gleis', [[0.6, 2.2], [35.8, 48.2]]);
  P.box(22, 6.7, 34, 9.3, 1.2, { top: 'holz', side: 'blech' });
  P.rail(22, 1.2, 6.7, 34, 1.2, 6.7, { kind: 'kante', name: 'wagen', draw: false });
  P.rail(22, 1.2, 9.3, 34, 1.2, 9.3, { kind: 'kante', name: 'wagen', draw: false });
  P.qp('n', 26, 29, 3.9, { R: 2.6, H: 0.8, mat: 'holz', side: 'holz', coping: false, deck: 0 });
  P.box(36, 13.7, 48, 16.3, 3.2, { top: 'blech', side: 'blech', tall: true });
  P.prop('prellbock', 1.4, 8, 1);
  P.prop('prellbock', 1.4, 15, 1);
  // the platform between the tracks: a long ledge with a steel edge, ramps at both ends
  P.box(8, 10.6, 50, 12.4, 0.5, { top: 'pflaster', side: 'beton', edge: true });
  P.rail(8, 0.5, 10.6, 50, 0.5, 10.6, { kind: 'rohr', name: 'bahnsteig', draw: false });
  P.rail(8, 0.5, 12.4, 50, 0.5, 12.4, { kind: 'rohr', name: 'bahnsteig', draw: false });
  P.bank(5, 10.6, 8, 12.4, 'e', 0, 0.5, { top: 'pflaster', side: 'beton', hide: 'e' });
  P.bank(50, 10.6, 53, 12.4, 'w', 0, 0.5, { top: 'pflaster', side: 'beton', hide: 'w' });
  for (const x of [14, 26, 38]) P.prop('laterne', x, 11.5, 0, { y: 0.5 });
  for (const x of [20, 32, 44]) P.prop('bank', x, 11.5, 0, { y: 0.5 });
  // signal box in the south-east corner, stairs up to its door with a handrail
  P.box(52, 0.6, 59.4, 5.5, 5.2, { top: 'blech', side: 'ziegel', tall: true, hide: 'se' });
  P.bank(44, 0.6, 49.5, 3.0, 'e', 0, 2.2, { top: 'beton', side: 'beton', steps: 11, hide: 'se' });
  P.box(49.5, 0.6, 52, 5.5, 2.2, { top: 'beton', side: 'beton', grind: 'nw', hide: 'se', name: 'podest' });
  P.handrail(44.0, 0.9, 2.85, 49.5, 3.1, 2.85, 'gelaender');
  P.prop('signal', 54.5, 11.5, 2);
  P.prop('signal', 3.5, 11.5, 2);
  // a sprayed wall as a ledge in the middle of the yard
  P.box(22, 19.2, 32, 19.6, 0.7, { top: 'beton', side: 'graffiti', grind: 'ns', name: 'mauer', same: true });
  // pallet halfpipe in the north-west (40 cm vert), a pallet ramp up to its north deck
  P.qp('s', 2, 16, 26, { R: 2.4, H: 2.8, mat: 'holz', side: 'holz', deck: 1.6, deckTop: 'holz', name: 'halfpipe' });
  P.qp('n', 2, 16, 31, { R: 2.4, H: 2.8, mat: 'holz', side: 'holz', deck: 1.6, deckTop: 'holz', name: 'halfpipe' });
  P.bank(16, 33.4, 21, 35, 'w', 0, 2.8, { top: 'holz', side: 'holz', hide: 'w' });
  // container yard: a long steel ramp onto the first container, a gap, the second one; a stack beside
  P.bank(34, 24, 46, 26.4, 'e', 0, 2.6, { top: 'blech', side: 'blech', hide: 'e', grind: 'lr' });
  P.box(46, 24, 52, 26.4, 2.6, { top: 'blech', side: 'blech', grind: 'ns', name: 'container', same: true });
  P.box(54.8, 24, 59.4, 26.4, 2.6, { top: 'blech', side: 'blech', grind: 'ns', hide: 'e', name: 'container', same: true });
  P.box(46, 26.6, 52, 29, 5.2, { top: 'blech', side: 'blech', tall: true });
  for (const [x, z] of [[43.6, 32.6], [44.4, 33.5], [55, 31]]) P.prop('tonne', x, z, 0);
  // warehouse with a loading dock, an alley behind it (closed in the east by crates)
  P.box(20, 38.5, 46, 41.4, 5.5, { top: 'blech', side: 'ziegel', tall: true });
  P.box(20, 35.5, 46, 38.5, 1.1, { top: 'beton', side: 'beton', grind: 's', edge: true, hide: 'n', name: 'rampe' });
  P.bank(16.5, 35.5, 20, 38.5, 'e', 0, 1.1, { top: 'beton', side: 'beton', hide: 'e' });
  P.bank(46, 35.5, 49.5, 38.5, 'w', 0, 1.1, { top: 'beton', side: 'beton', hide: 'w' });
  P.box(46, 41.4, 47.4, 43.4, 2.4, { top: 'holz', side: 'holz', hide: 'n' });
  for (const [x, z] of [[30, 21.5], [56, 21.5], [24, 32]]) P.prop('laterne', x, z, 0);
  for (const [x, z] of [[3.5, 4], [8, 3], [54.5, 35]]) P.prop('baum', x, z, 0);
  // parcels that fell off a train (the collect goal)
  P.item('collect', 1.4, 2.2, 15, 0);        // auf dem Prellbock von Gleis 2
  P.item('collect', 42, 2.1, 37, 0);         // auf der Laderampe
  P.item('collect', 57.5, 3.6, 25.2, 0);     // auf dem zweiten Container
  P.item('collect', 50.8, 3.2, 3.5, 0);      // oben an der Stellwerkstreppe
  P.item('collect', 9, 3.8, 34.2, 0);        // auf dem Deck der Halfpipe
  // letters and the sticker
  P.item('letter', 9, 4.0, 23.8, 0);         // B: über der Kante der Halfpipe
  P.item('letter', 28, 2.5, 8, 1);           // R: über dem Flachwagen
  P.item('letter', 53.4, 3.5, 25.2, 2);      // E: in der Lücke zwischen den Containern
  P.item('letter', 43.6, 1.7, 2.85, 3);      // T: am Fuß des Treppengeländers
  P.item('letter', 30, 1.6, 15, 4);          // T: über Gleis 2
  P.item('sticker', 45.3, 1.0, 42.4);        // hinter der Lagerhalle
  // gaps
  P.gap('CONTAINER-SPRUNG', 400, 'air', { A: [46, 24, 52, 26.4], B: [54.8, 24, 59.4, 26.4], key: 'container' });
  P.gap('STELLWERK-GELÄNDER', 350, 'grind', { rail: P.railNames.gelaender, len: 3, key: 'gelaender' });
  P.gap('540 IN DER HALFPIPE', 500, 'spin', { A: [2, 22, 16, 35], deg: 540, key: 'spin' });
  P.gap('BAHNSTEIGKANTE', 250, 'grind', { rail: P.railNames.bahnsteig, len: 10 });
  P.gap('GLEIS-GRIND', 300, 'grind', { rail: P.railNames.gleis, len: 6 });
  P.gap('WAGEN-GRIND', 250, 'grind', { rail: P.railNames.wagen, len: 6 });
  P.gap('AUF DEN WAGEN', 200, 'air', { A: [26, 3.9, 29, 5.8], B: [22, 6.7, 34, 9.3] });
  P.gap('ÜBER DIE GLEISE', 200, 'over', { A: [8, 13, 34, 17], h: 0.6 });
  P.gap('VON DER LADERAMPE', 150, 'air', { A: [20, 35.5, 46, 38.5], B: [20, 27, 46, 35.4] });
  // goals
  P.goal('score', 'RANGIERER: 8.000 PUNKTE', { value: 8000 });
  P.goal('score', 'LOKFÜHRER: 20.000 PUNKTE', { value: 20000 });
  P.goal('score', 'FAHRDIENSTLEITER: 50.000 PUNKTE', { value: 50000 });
  P.goal('letters', 'SAMMLE B-R-E-T-T');
  P.goal('collect', 'FINDE 5 VERLORENE PAKETE', { arg: 0, value: 5 });
  P.goal('gap', 'SPRING ÜBER DIE CONTAINERLÜCKE', { arg: P.gapNames.container });
  P.goal('gap', 'GRINDE DAS STELLWERK-GELÄNDER', { arg: P.gapNames.gelaender });
  P.goal('gap', 'EIN 540 IN DER HALFPIPE', { arg: P.gapNames.spin });
  P.goal('sticker', 'FINDE DEN AUFKLEBER');
  P.spawn(28, 25.2, 90);
  return P;
}

// ------------------------------------------------------------------ park 3: MARKTPLATZ

function markt() {
  const P = new Park('markt', 'MARKTPLATZ', 54, 50);
  P.look = { sky: [92, 86, 152], fog: [224, 152, 114], sun: [255, 186, 130], shade: [104, 98, 152], fogNear: 1700, fogFar: 3300, music: 3, collect: 2, evening: 1 };
  // cobbles, the street with the tram in the south, stone slabs around the fountain
  P.ground(0, 0, 54, 50, 'pflaster');
  P.ground(0, 2, 54, 9, 'asphalt');
  P.ground(17, 15, 37, 31, 'platte');
  // houses all around; in the west a gate leads into a small courtyard
  P.box(0, 0, 54, 2, 7.0, { top: 'ziegel', side: 'fachwerk', tall: true });
  P.box(0, 2, 0.4, 9, 3.0, { top: 'beton', side: 'putz', tall: true, hide: 's' });
  P.box(53.6, 2, 54, 9, 3.0, { top: 'beton', side: 'putz', tall: true, hide: 's' });
  P.box(0, 9, 5, 19, 8.0, { top: 'ziegel', side: 'fachwerk', tall: true });
  P.box(0, 25, 5, 43, 8.5, { top: 'ziegel', side: 'fachwerk', tall: true });
  P.box(0, 19, 0.4, 25, 4.0, { top: 'beton', side: 'putz', tall: true, hide: 'ns' });
  P.box(3.6, 19, 5, 21, 3.2, { top: 'ziegel', side: 'putz', tall: true, hide: 's' });
  P.box(3.6, 23, 5, 25, 3.2, { top: 'ziegel', side: 'putz', tall: true, hide: 'n' });
  P.box(49, 9, 54, 43, 7.5, { top: 'ziegel', side: 'fachwerk', tall: true });
  P.box(0, 43, 12, 50, 7.0, { top: 'ziegel', side: 'fachwerk', tall: true });
  P.box(12, 43, 42, 50, 9.0, { top: 'ziegel', side: 'putz', tall: true });
  P.box(42, 43, 54, 50, 7.5, { top: 'ziegel', side: 'fachwerk', tall: true });
  // the town hall terrace with its wide stairs, two handrails, ramps at the ends
  P.box(12, 39.5, 42, 43, 1.6, { top: 'platte', side: 'putz', grind: 's', hide: 'n', name: 'terrasse', same: true });
  P.bank(20, 35.5, 34, 39.5, 'n', 0, 1.6, { top: 'platte', side: 'putz', steps: 8, hide: 'n', grind: 'lr' });
  P.handrail(25, 0.9, 35.6, 25, 2.5, 39.4, 'gelaender');
  P.handrail(29, 0.9, 35.6, 29, 2.5, 39.4, 'gelaender');
  P.bank(7, 39.5, 12, 43, 'e', 0, 1.6, { top: 'pflaster', side: 'putz', hide: 'en' });
  P.bank(42, 39.5, 47, 43, 'w', 0, 1.6, { top: 'pflaster', side: 'putz', hide: 'wn' });
  // the dry fountain: a shallow bowl with the column in the middle, benches around it
  P.pool(22, 19, 32, 27, 1.0, 1.4, { name: 'brunnen', wall: 'fliese', floor: 'fliese', deckTop: 'platte' });
  P.prop('brunnen', 27, 23, 0, { y: -1.0 });
  P.prop('bank', 27, 16.5, 0);
  P.prop('bank', 27, 29.5, 0);
  P.prop('bank', 19.5, 23, 1);
  P.prop('bank', 34.5, 23, 1);
  // stage for the evening concert, a ramp and a kicker towards it
  P.box(8, 26, 16, 32, 1.0, { top: 'holz', side: 'holz', grind: 'nesw', name: 'buehne', same: true });
  P.bank(5.4, 27, 8, 31, 'e', 0, 1.0, { top: 'holz', side: 'holz', hide: 'e' });
  P.qp('n', 11, 13, 22.5, { R: 2.2, H: 0.7, mat: 'holz', side: 'holz', coping: false, deck: 0 });
  // market stalls, a kicker over the south bench, planters with trees
  for (const x of [9, 13, 17]) P.prop('stand', x, 36.5, 0);
  P.qp('n', 26, 28, 12.5, { R: 2.4, H: 0.7, mat: 'holz', side: 'holz', coping: false, deck: 0 });
  for (const [i, z] of [18, 24, 30].entries()) {
    P.box(40, z, 41.6, z + 1.6, 0.6, { top: 'rasen', side: 'beton', grind: 'nesw', name: 'kuebel' + i, same: true });
    P.prop('baum', 40.8, z + 0.8, 0, { y: 0.6 });
  }
  // the tram: tracks in the street, a shelter, an advertising column
  P.track(0.4, 53.6, 5.5, 'tram');
  P.prop('haltestelle', 38, 10.4, 0);
  P.prop('litfass', 45.5, 12.5, 0);
  for (const [x, z] of [[20, 14.2], [34, 14.2], [20, 31.8], [34, 31.8], [46, 35], [8, 13.5], [46, 20]]) P.prop('laterne', x, z, 0);
  // pigeons to scare up (the collect goal)
  P.item('collect', 27, -0.4, 24.4, 0);      // im Brunnenbecken
  P.item('collect', 12, 1.6, 29, 0);         // auf der Bühne
  P.item('collect', 36, 2.2, 41.5, 0);       // auf der Terrasse
  P.item('collect', 30, 0.6, 5.5, 0);        // auf den Schienen
  P.item('collect', 27, 1.0, 29.5, 0);       // auf der Bank am Brunnen
  // letters and the sticker
  P.item('letter', 27, 1.0, 26.7, 0);        // B: über dem Rand des Brunnens
  P.item('letter', 25, 1.6, 34.8, 1);        // R: am Fuß des Rathausgeländers
  P.item('letter', 12, 2.0, 25.2, 2);        // E: zwischen Schanze und Bühne
  P.item('letter', 27, 1.9, 16.5, 3);        // T: über der Bank hinter der Schanze
  P.item('letter', 14, 2.4, 39.5, 4);        // T: über der Kante der Terrasse
  P.item('sticker', 1.8, 1.0, 22);           // im Hinterhof
  // gaps
  P.gap('RATHAUS-GELÄNDER', 350, 'grind', { rail: P.railNames.gelaender, len: 3, key: 'gelaender' });
  P.gap('TREPPENSPRUNG', 300, 'air', { A: [20, 39.5, 34, 43], B: [17, 28, 37, 35.4], key: 'treppe' });
  P.gap('AUF DIE BÜHNE', 200, 'air', { A: [11, 22.5, 13, 24.2], B: [8, 26, 16, 32] });
  P.gap('BÜHNENKANTE', 150, 'grind', { rail: P.railNames.buehne, len: 4 });
  P.gap('BRUNNENRAND', 250, 'grind', { rail: P.railNames.brunnen, len: 5 });
  P.gap('ÜBER DIE BANK', 150, 'over', { A: [26.1, 16.2, 27.9, 16.8], h: 0.8 });
  P.gap('KÜBEL ZU KÜBEL', 300, 'rails', { rail: P.railNames.kuebel0, rail2: P.railNames.kuebel1 });
  P.gap('SCHIENENSTRANG', 250, 'grind', { rail: P.railNames.tram, len: 8 });
  P.gap('DURCH DAS HOFTOR', 150, 'over', { A: [3.6, 21, 5, 23], h: 0.2 });
  // goals
  P.goal('score', 'STRASSENKIND: 10.000 PUNKTE', { value: 10000 });
  P.goal('score', 'STADTGESPRÄCH: 25.000 PUNKTE', { value: 25000 });
  P.goal('score', 'BÜRGERMEISTER: 60.000 PUNKTE', { value: 60000 });
  P.goal('letters', 'SAMMLE B-R-E-T-T');
  P.goal('collect', 'SCHEUCH 5 TAUBENSCHWÄRME AUF', { arg: 0, value: 5 });
  P.goal('gap', 'SPRING DIE RATHAUSTREPPE', { arg: P.gapNames.treppe });
  P.goal('gap', 'GRINDE DAS RATHAUS-GELÄNDER', { arg: P.gapNames.gelaender });
  P.goal('combo', 'COMBO MIT 8.000 PUNKTEN', { value: 8000 });
  P.goal('sticker', 'FINDE DEN AUFKLEBER');
  P.spawn(16, 12, 60);
  return P;
}

// ------------------------------------------------------------------ output

function groundRects(P) {
  // all x and z borders of zones and holes -> grid cells -> top zone (or hole) -> merged rectangles
  const xs = new Set([0, P.w]), zs = new Set([0, P.d]);
  for (const z of P.zones) { xs.add(z[0]); xs.add(z[2]); zs.add(z[1]); zs.add(z[3]); }
  for (const h of P.holes) { xs.add(h[0]); xs.add(h[2]); zs.add(h[1]); zs.add(h[3]); }
  const X = [...xs].sort((a, b) => a - b), Z = [...zs].sort((a, b) => a - b);
  const cell = [];
  for (let j = 0; j < Z.length - 1; j++) {
    cell.push([]);
    for (let i = 0; i < X.length - 1; i++) {
      const cx = (X[i] + X[i + 1]) / 2, cz = (Z[j] + Z[j + 1]) / 2;
      let v = null;
      for (let k = 0; k < P.zones.length; k++) { const q = P.zones[k]; if (cx > q[0] && cx < q[2] && cz > q[1] && cz < q[3]) v = k; }
      for (const h of P.holes) if (cx > h[0] && cx < h[2] && cz > h[1] && cz < h[3]) v = null;
      cell[j].push(v);
    }
  }
  const used = cell.map((r) => r.map(() => false));
  const out = [];
  for (let j = 0; j < cell.length; j++)
    for (let i = 0; i < cell[j].length; i++) {
      if (used[j][i] || cell[j][i] === null) continue;
      const v = cell[j][i];
      let i1 = i;
      while (i1 + 1 < cell[j].length && !used[j][i1 + 1] && cell[j][i1 + 1] === v) i1++;
      let j1 = j;
      for (;;) {
        if (j1 + 1 >= cell.length) break;
        let ok = true;
        for (let k = i; k <= i1; k++) if (used[j1 + 1][k] || cell[j1 + 1][k] !== v) ok = false;
        if (!ok) break;
        j1++;
      }
      for (let jj = j; jj <= j1; jj++) for (let k = i; k <= i1; k++) used[jj][k] = true;
      const z = P.zones[v];
      out.push({ kind: PK.box, dir: 0, x0: X[i], z0: Z[j], x1: X[i1 + 1], z1: Z[j1 + 1], y0: -10, y1: 0, r: 0, cx: 0, cz: 0, top: z[4], side: 'beton', flags: PF.ground | z[5] });
    }
  return out;
}

/** surface height at (x, z) in cm (highest piece top there; curves sampled), null = hole */
function heightAt(P, all, x, z) {
  let h = null;
  for (const p of all) {
    if (x < p.x0 || x > p.x1 || z < p.z0 || z > p.z1) continue;
    let t = null;
    if (p.kind === PK.box) t = p.y1;
    else if (p.kind === PK.bank) {
      const f = [(z - p.z0) / (p.z1 - p.z0), (x - p.x0) / (p.x1 - p.x0), (p.z1 - z) / (p.z1 - p.z0), (p.x1 - x) / (p.x1 - p.x0)][p.dir];
      t = p.y0 + (p.y1 - p.y0) * f;
    } else if (p.kind === PK.qp) {
      const d = [z - p.z0, x - p.x0, p.z1 - z, p.x1 - x][p.dir];
      const H = p.y1 - p.y0, R = p.r;
      t = p.y0 + (d >= R - 0.5 ? H : Math.min(H, R - Math.sqrt(Math.max(0, R * R - d * d))));
    } else if (p.kind === PK.corner) {
      const d = Math.hypot(x - p.cx, z - p.cz), H = p.y1 - p.y0, R = p.r;
      const dmax = H >= R ? R : Math.sqrt(R * R - (R - H) * (R - H));
      t = p.y0 + (d >= dmax ? H : Math.min(H, R - Math.sqrt(Math.max(0, R * R - d * d))));
    }
    if (t !== null && p.prop) continue;
    if (t !== null && (h === null || t > h)) h = t;
  }
  return h;
}

function check(P, all) {
  const err = [];
  for (const [i, p] of all.entries()) {
    if (p.x0 >= p.x1 || p.z0 >= p.z1) err.push(`Teil ${i}: leere Grundfläche`);
    if (p.x0 < 0 || p.z0 < 0 || p.x1 > P.w || p.z1 > P.d) err.push(`Teil ${i}: außerhalb des Parks (${p.x0},${p.z0})-(${p.x1},${p.z1})`);
    if ((p.kind === PK.qp || p.kind === PK.corner) && p.r <= 0) err.push(`Teil ${i}: Radius fehlt`);
    for (const v of [p.x0, p.z0, p.x1, p.z1, p.y0, p.y1, p.r, p.cx, p.cz]) if (v < -32768 || v > 32767) err.push(`Teil ${i}: Wert ${v} passt nicht in short`);
  }
  // quarter pipes with H >= R need something behind the coping (deck, wall or a pool edge)
  for (const [i, p] of all.entries()) {
    if (p.kind !== PK.qp || p.y1 - p.y0 < p.r) continue;
    const back = [[ (p.x0 + p.x1) / 2, p.z1 + 20], [p.x1 + 20, (p.z0 + p.z1) / 2], [(p.x0 + p.x1) / 2, p.z0 - 20], [p.x0 - 20, (p.z0 + p.z1) / 2]][p.dir];
    const h = heightAt(P, all, back[0], back[1]);
    if (h === null || h < p.y1 - 5) err.push(`Quarterpipe ${i}: hinter der Kante fehlt ein Deck (Höhe ${h})`);
  }
  for (const [i, it] of P.items.entries()) {
    const h = heightAt(P, all, it.x, it.z);
    if (h === null) err.push(`Gegenstand ${i}: über einem Loch`);
    else if (it.y < h + 40) err.push(`Gegenstand ${i} (${it.x},${it.y},${it.z}) steckt im Boden (Boden ${Math.round(h)})`);
  }
  for (const [i, r] of P.rails.entries()) {
    const len = Math.hypot(r.p[3] - r.p[0], r.p[4] - r.p[1], r.p[5] - r.p[2]);
    if (len < 30) err.push(`Schiene ${i}: zu kurz (${Math.round(len)} cm)`);
  }
  for (const [i, g] of P.gaps.entries()) {
    if ((g.type === GAP.grind || g.type === GAP.rails) && !P.rails.some((r) => r.group === g.a && g.a > 0)) err.push(`Lücke ${g.name}: Schienen-Gruppe ${g.a} fehlt`);
    if (g.name.length > 24) err.push(`Lücke ${g.name}: Name zu lang (höchstens 24 Zeichen)`);
  }
  if (P.goals.length !== 9) err.push(`${P.goals.length} Ziele, erwartet 9`);
  for (const g of P.goals) {
    if (g.text.length > 34) err.push(`Ziel „${g.text}“ zu lang (${g.text.length} > 34 Zeichen)`);
    if (g.type === GOAL.gap && !(g.arg >= 0 && g.arg < P.gaps.length)) err.push(`Ziel „${g.text}“: Lücke fehlt`);
    if (g.type === GOAL.collect && P.items.filter((it) => it.kind === ITEM.collect && it.group === g.arg).length !== g.value) err.push(`Ziel „${g.text}“: Anzahl der Dinge passt nicht`);
  }
  const letters = P.items.filter((it) => it.kind === ITEM.letter).map((it) => it.group).sort().join('');
  if (letters !== '01234') err.push(`Buchstaben ${letters}, erwartet 0..4`);
  if (P.items.filter((it) => it.kind === ITEM.sticker).length !== 1) err.push('genau ein Aufkleber erwartet');
  const hs = heightAt(P, all, P.spawnAt[0], P.spawnAt[1]);
  if (hs === null || hs !== 0) err.push(`Start steht nicht auf dem Boden (${hs})`);
  return err;
}

const DIN = { 'ä': '{', 'ö': '|', 'ü': '}', 'Ä': '[', 'Ö': '\\\\', 'Ü': ']', 'ß': '~' };
const cstr = (s) => '"' + [...s].map((c) => DIN[c] || (c === '"' ? '\\"' : c)).join('') + '"';

function emit(parks) {
  const L = [];
  L.push('/* Die Parks von BRETTSPIEL - erzeugt von tools/gen-assets/skate-parks.js, bitte dort aendern.');
  L.push('   Masse in cm, y = Hoehe nach OBEN (die Physik rechnet so, gezeichnet wird mit y nach unten).');
  L.push('   Umlaute in Texten als DIN 66003: { = ae, | = oe, } = ue, [ = Ae, \\\\ = Oe, ] = Ue, ~ = ss */');
  L.push('#ifndef PARKS_H', '#define PARKS_H', '');
  L.push('enum { ' + MATS.map((m) => 'MAT_' + m.toUpperCase()).join(', ') + ', MAT_COUNT };');
  L.push('enum { PK_BOX, PK_BANK, PK_QP, PK_CORNER };          /* Bauteile */');
  L.push('/* Seiten ohne Wand (dort schliesst ein Nachbar an), Boden, Metallkante oben, Rasen, ohne Deckel, Stufen, zu hoch */');
  L.push('#define PF_HIDE_N 1\n#define PF_HIDE_E 2\n#define PF_HIDE_S 4\n#define PF_HIDE_W 8\n#define PF_GROUND 16\n#define PF_COPING 32\n#define PF_EDGE 64\n#define PF_GRASS 128\n#define PF_NOTOP 256\n#define PF_STEPS 512\n#define PF_TALL 1024');
  L.push('enum { RL_ROHR, RL_KANTE, RL_COPING, RL_HOLZ };      /* Schienen: Rohr (gezeichnet), Kante, Beckenrand, Holz */');
  L.push('enum { IT_LETTER, IT_STICKER, IT_COLLECT };');
  L.push('enum { GAP_AIR, GAP_OVER, GAP_GRIND, GAP_SPIN, GAP_RAILS };');
  L.push('enum { G_SCORE, G_COMBO, G_LETTERS, G_STICKER, G_GAP, G_COLLECT, G_GAPS };');
  // every model of PROPS, in that order; models.js makes them as p_<name> (asset id p_<name>)
  const models = Object.keys(PROPS);
  L.push('enum { ' + models.map((m) => 'PR_' + m.toUpperCase()).join(', ') + ', PR_COUNT };');
  L.push('#define PROP_ASSETS ' + models.map((m) => '(u_long *)ASSET_P_' + m.toUpperCase()).join(', '));
  L.push('');
  L.push('typedef struct {');
  L.push('    u_char kind, dir;       /* dir: Bank/QP steigt nach 0 N (+z), 1 O (+x), 2 S (-z), 3 W (-x); Ecke: Viertel NO SO SW NW */');
  L.push('    u_char top, side;       /* Materialien (Zellen im Texturatlas) */');
  L.push('    u_short flags;');
  L.push('    short  x0, z0, x1, z1;  /* Grundflaeche */');
  L.push('    short  y0, y1;          /* Kasten: unten/oben; Bank: niedrige/hohe Kante; QP, Ecke: Fuss, Oberkante */');
  L.push('    short  r, cx, cz;       /* QP, Ecke: Radius der Rundung; Ecke: Mittelpunkt */');
  L.push('} SkPiece;');
  L.push('typedef struct { short x0, y0, z0, x1, y1, z1; u_char kind, draw, group, pad; } SkRail;   /* group: Schienen mit gleichem Namen */');
  L.push('typedef struct { u_char model, rot; short x, y, z; } SkProp;');
  L.push('typedef struct { u_char kind, group; short x, y, z; } SkItem;');
  L.push('typedef struct { const char *name; short pts; u_char type, hidden; short a, b; short A[4], B[4]; } SkGap;');
  L.push('typedef struct { u_char type, arg; long value; const char *text; } SkGoal;');
  L.push('typedef struct {');
  L.push('    const char *name;');
  L.push('    const SkPiece *pieces; const SkRail *rails; const SkProp *props; const SkItem *items;');
  L.push('    const SkGap *gaps; const SkGoal *goals;');
  L.push('    short npieces, nrails, nprops, nitems, ngaps, ngoals;');
  L.push('    short w, d, spawnX, spawnZ, spawnYaw;');
  L.push('    u_char sky[3], fog[3], sun[3], shade[3];');
  L.push('    short fogNear, fogFar, music;');
  L.push('    u_char collect, evening;  /* Sammeldinge: 0 Duschhaehne, 1 Pakete, 2 Tauben; Abend: Laternen leuchten */');
  L.push('} SkPark;');
  L.push('');
  const mat = (m) => { const i = MATS.indexOf(m); if (i < 0) throw new Error('Material ' + m); return 'MAT_' + m.toUpperCase(); };
  const stats = [];
  for (const P of parks) {
    const all = P.all;
    const N = P.id;
    L.push(`static const SkPiece ${N}Pieces[${all.length}] = {`);
    for (const p of all) L.push(`    {${p.kind}, ${p.dir}, ${mat(p.top)}, ${mat(p.side)}, ${p.flags}, ${p.x0}, ${p.z0}, ${p.x1}, ${p.z1}, ${p.y0}, ${p.y1}, ${p.r}, ${p.cx}, ${p.cz}},`);
    L.push('};');
    L.push(`static const SkRail ${N}Rails[${P.rails.length}] = {`);
    for (const r of P.rails) L.push(`    {${r.p.join(', ')}, ${r.kind}, ${r.draw ? 1 : 0}, ${r.group}, 0},`);
    L.push('};');
    L.push(`static const SkProp ${N}Props[${Math.max(1, P.props.length)}] = {`);
    for (const p of P.props) L.push(`    {PR_${p.model.toUpperCase()}, ${p.rot}, ${p.x}, ${p.y}, ${p.z}},`);
    if (!P.props.length) L.push('    {0, 0, 0, 0, 0},');
    L.push('};');
    L.push(`static const SkItem ${N}Items[${P.items.length}] = {`);
    for (const it of P.items) L.push(`    {${it.kind}, ${it.group}, ${it.x}, ${it.y}, ${it.z}},`);
    L.push('};');
    L.push(`static const SkGap ${N}Gaps[${P.gaps.length}] = {`);
    for (const g of P.gaps) L.push(`    {${cstr(g.name)}, ${g.pts}, ${g.type}, ${g.hidden ? 1 : 0}, ${g.a}, ${g.b}, {${g.A.join(', ')}}, {${g.B.join(', ')}}},`);
    L.push('};');
    L.push(`static const SkGoal ${N}Goals[${P.goals.length}] = {`);
    for (const g of P.goals) L.push(`    {${g.type}, ${g.arg}, ${g.value}, ${cstr(g.text)}},`);
    L.push('};');
    L.push('');
    stats.push(`${P.name}: ${all.length} Teile, ${P.rails.length} Schienen, ${P.props.length} Modelle, ${P.items.length} Dinge, ${P.gaps.length} Lücken`);
  }
  L.push(`#define PARK_COUNT ${parks.length}`);
  L.push('static const SkPark parks[PARK_COUNT] = {');
  for (const P of parks) {
    const N = P.id, k = P.look;
    L.push(`    {${cstr(P.name)}, ${N}Pieces, ${N}Rails, ${N}Props, ${N}Items, ${N}Gaps, ${N}Goals,`);
    L.push(`     ${P.all.length}, ${P.rails.length}, ${P.props.length}, ${P.items.length}, ${P.gaps.length}, ${P.goals.length},`);
    L.push(`     ${P.w}, ${P.d}, ${P.spawnAt.join(', ')},`);
    L.push(`     {${k.sky.join(', ')}}, {${k.fog.join(', ')}}, {${k.sun.join(', ')}}, {${k.shade.join(', ')}}, ${k.fogNear}, ${k.fogFar}, ${k.music}, ${k.collect || 0}, ${k.evening || 0}},`);
  }
  L.push('};', '', '#endif', '');
  return { text: L.join('\n'), stats };
}

function topView(P, file) {
  const s = 4; // px per metre * 100 / 25
  const W = Math.ceil(P.w / 25), D = Math.ceil(P.d / 25);
  const cv = new Canvas(W, D);
  for (let j = 0; j < D; j++)
    for (let i = 0; i < W; i++) {
      const h = heightAt(P, P.all, i * 25 + 12, j * 25 + 12);
      let c;
      if (h === null) c = [255, 0, 255, 255];
      else if (h < 0) { const t = Math.min(1, -h / 250); c = [40, 80 + 100 * (1 - t), 200, 255]; }
      else { const t = Math.min(1, h / 350); c = [90 + 160 * t, 110 + 140 * t, 90 + 40 * t, 255]; }
      cv.set(i, D - 1 - j, c);
    }
  for (const r of P.rails) {
    const n = Math.ceil(Math.hypot(r.p[3] - r.p[0], r.p[5] - r.p[2]) / 10);
    for (let k = 0; k <= n; k++) {
      const x = r.p[0] + ((r.p[3] - r.p[0]) * k) / n, z = r.p[2] + ((r.p[5] - r.p[2]) * k) / n;
      cv.set(Math.floor(x / 25), D - 1 - Math.floor(z / 25), [230, 30, 30, 255]);
    }
  }
  for (const it of P.items) {
    const c = it.kind === ITEM.letter ? [255, 220, 0, 255] : it.kind === ITEM.sticker ? [255, 0, 200, 255] : [0, 255, 255, 255];
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) cv.set(Math.floor(it.x / 25) + dx, D - 1 - Math.floor(it.z / 25) + dy, c);
  }
  for (let dy = -2; dy <= 2; dy++) cv.set(Math.floor(P.spawnAt[0] / 25), D - 1 - Math.floor(P.spawnAt[1] / 25) + dy, [0, 0, 0, 255]);
  fs.writeFileSync(file, cv.png());
  void s;
}

function build() {
  const parks = [freibad(), bahnhof(), markt()];
  let bad = 0;
  for (const P of parks) {
    P.all = groundRects(P).concat(P.pieces);
    const err = check(P, P.all);
    for (const e of err) { console.error(`${P.name}: ${e}`); bad++; }
  }
  return { parks, bad };
}

if (require.main === module) {
  const args = process.argv.slice(2);
  const { parks, bad } = build();
  const out = emit(parks);
  const pi = args.indexOf('--png');
  if (pi >= 0) for (const P of parks) topView(P, path.join(args[pi + 1], `park-${P.id}.png`));
  console.log(out.stats.join('\n'));
  if (bad) { console.error(`${bad} Fehler`); process.exit(1); }
  if (!args.includes('--check') && args[0] && !args[0].startsWith('--')) {
    fs.mkdirSync(path.join(args[0], 'src'), { recursive: true });
    fs.writeFileSync(path.join(args[0], 'src', 'parks.h'), out.text);
  }
}

module.exports = { build, MATS, PROPS };
