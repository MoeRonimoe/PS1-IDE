// The three special stages (Wertungspruefungen) of the rally template HOEHENRAUSCH (Rallye
// Wolfsgrat, October 1985), written to src/stages.h and checked on the way:
//   WP 1 HOLLERBACH  gravel through meadows and woods below the Wolfsgrat: crests, jumps, a ford
//   WP 2 WOLFSGRAT   tarmac up the pass: hairpins between rock wall and drop, over the top
//   WP 3 HOCHKAR     snow and ice across the high cirque at dusk, then down into the valley
//
// A stage is written like a co-driver's pace notes (Aufschrieb), as tokens:
//   80            straight, 80 m
//   L3 R5:40      curve left grade 3 / right grade 5 (6 = almost straight ... 1 = very tight,
//                 K = hairpin), optional angle in degrees; L3+ tightens, L3- opens towards its end
//   h420          the road starts 420 m above sea level
//   +8%  -5%  0%  grade from here on (changes blend in over 24 m)
//   kuppe  sprung  sprung:2.4  senke  wellen  furt     crest, jump (lip height in m), dip,
//                 waves, ford - centred where they stand (furt and wellen start there)
//   kies  asphalt  schnee  eis  eis:40               road surface from here on (eis:40 = 40 m of ice)
//   L:wald  R:abgrund  B:wiese                       beside the road from here on (B = both sides)
//   planke:L  planke:R  planke:B  planke:-           guard rail from here on (- = none)
//   zuschauer:L  heu:R  scheune:L:18  huette:R:14  kapelle:L:20  mast:R:12  fels:L:6
//                 objects (side, distance from the road edge in m)
//   start  split  ziel                               start line, split time, finish line
// Side types: wiese meadow, wald forest, hang slope up, wand rock wall, abgrund drop, damm
//   embankment, wall snow bank, feld snow field, bach stream bed (at fords).
//
// The script builds sections every 4 m (centre line, heading, banking, a cross profile of four
// terrain points per side), keeps the terrain of two legs of a hairpin apart (each road owns the
// ground up to the middle, both meet at the same height there), places trees, posts, rocks and
// spectators, writes the co-driver's calls and a reference time from a simple speed model.
// Checks: the road never comes near itself, grades, banking, jump landings, objects off the road.
//   node tools/gen-assets/rally-stages.js <src-dir> [--check] [--png <file>] [--print]
'use strict';
const fs = require('fs');
const path = require('path');

const SEC = 4;                 // metres per section
const U = 100;                 // units per metre (1 unit = 1 cm)
const RADIUS = { K: 11, 1: 19, 2: 28, 3: 42, 4: 62, 5: 92, 6: 140 };
const ANGLE = { K: 180, 1: 100, 2: 90, 3: 75, 4: 60, 5: 45, 6: 30 };
const SURFACES = ['asphalt', 'kies', 'schnee', 'eis'];
const HALF = { asphalt: 3.4, kies: 3.2, schnee: 3.1, eis: 3.1 };
const MU = { asphalt: 0.98, kies: 0.74, schnee: 0.55, eis: 0.34 };   // for the reference time
const ROUGH = { asphalt: 0, kies: 0.03, schnee: 0.02, eis: 0 };      // small bumps (m)

// texture atlas (rally-art.js): 4 x 4 tiles of 64 x 64
const TILES = ['asphalt', 'kiesweg', 'schneeweg', 'eisweg', 'bankett', 'gras', 'gras2', 'waldboden',
  'fels', 'geroell', 'schnee', 'schnee2', 'wasser', 'schlamm', 'schneerand', 'planke'];
const T = Object.fromEntries(TILES.map((t, i) => [t, i]));
const ROADTILE = { asphalt: T.asphalt, kies: T.kiesweg, schnee: T.schneeweg, eis: T.eisweg };
const NOTILE = 255;

// cross profile beside the road: four points [distance from the road edge, height above it] (m),
// noise amplitude per point, tiles of the strips from the road edge outwards
const SIDES = {
  wiese: { pts: [[0.8, -0.22], [3, -0.05], [11, 0.2], [30, 0.6]], noise: [0, 0.05, 1.4, 4], tiles: ['bankett', 'gras', 'gras', 'gras2'] },
  wald: { pts: [[0.8, -0.22], [3, -0.05], [11, 0.3], [30, 1.0]], noise: [0, 0.05, 1.2, 3], tiles: ['bankett', 'gras', 'waldboden', 'waldboden'] },
  hang: { pts: [[0.8, 0.0], [3, 1.0], [10, 4.5], [28, 11]], noise: [0, 0.15, 1.4, 3], tiles: ['bankett', 'gras', 'gras2', 'geroell'] },
  wand: { pts: [[0.6, 0.12], [1.8, 3.0], [4.5, 9.5], [12, 16]], noise: [0, 0.4, 1.4, 3], tiles: ['bankett', 'fels', 'fels', 'geroell'] },
  abgrund: { pts: [[0.9, -0.1], [2.6, -2.2], [9, -13], [30, -42]], noise: [0, 0.2, 2, 6], tiles: ['bankett', 'geroell', 'fels', 'gras2'] },
  damm: { pts: [[0.8, -0.1], [4.5, -2.6], [11, -3.0], [30, -3.5]], noise: [0, 0, 0.6, 2.5], tiles: ['bankett', 'gras', 'gras', 'gras2'] },
  wall: { pts: [[0.5, 0.25], [1.3, 1.3], [4, 1.6], [26, 2.5]], noise: [0, 0.12, 0.4, 2], tiles: ['schneerand', 'schnee', 'schnee', 'schnee2'] },
  feld: { pts: [[0.8, -0.18], [3, 0.0], [11, 0.3], [30, 0.6]], noise: [0, 0.05, 1.2, 4], tiles: ['schneerand', 'schnee', 'schnee2', 'schnee'] },
  bach: { pts: [[0.8, -0.35], [3, -0.75], [11, -0.75], [30, 0.6]], noise: [0, 0, 0, 1], tiles: ['schlamm', 'schlamm', 'schlamm', 'gras'] },
};
const SNOWY = { wall: 1, feld: 1 };

// objects: collision radius (m) in main.c; here only what the checks need
const OBJS = ['fichte', 'schneefichte', 'birke', 'buche', 'fels', 'leitpfosten', 'schneestange', 'heu',
  'scheune', 'huette', 'kapelle', 'mast', 'zuschauer', 'startbogen', 'zielbogen', 'splittafel', 'stopptafel', 'zaun'];
const OBJR = { fichte: 0.5, schneefichte: 0.5, birke: 0.35, buche: 0.5, fels: 1.2, heu: 0.7, scheune: 5, huette: 3.5, kapelle: 3, mast: 0.3 };
const SOLIDOBJ = new Set(['fichte', 'schneefichte', 'birke', 'buche', 'fels', 'scheune', 'huette', 'kapelle', 'mast']);

// calls of the co-driver
const NOTES = ['links', 'rechts', 'kuppe', 'sprung', 'senke', 'wellen', 'furt', 'eis', 'ziel'];
const NX = { eng: 1, oeffnet: 2, lang: 4, kuppe: 8, sprung: 16, achtung: 32, kurz: 64 };

const STAGES = [
  {
    name: 'HOLLERBACH', info: 'WP 1  SCHOTTER', place: 'WIESEN UND WAELDER AM WOLFSGRAT', seed: 11,
    sky: [86, 132, 196], haze: [186, 196, 204], ground: [96, 112, 70], sun: [255, 236, 200], amb: [112, 112, 118], sunYaw: 2600, sunPitch: 700,
    fogNear: 9000, fogFar: 22000, trees: ['fichte', 'buche', 'birke'], posts: '', bank: 7, weather: 0, par: 1.17,
    route: `
      kies B:wiese h486 0% 30 start 40 R5 30 kuppe 40 L4 20 -6% R4 L:wald 40 sprung 30 R3 L3 30 kuppe
      -10% 40 R2 zuschauer:L L5 30 R:wald -5% sprung:1.9 40 L4- R6 senke 50 B:wiese -9% L2 R3+ 30 kuppe
      -2% 30 R:bach L:bach furt 30 B:wiese zaun:R +9% 30 L5 kuppe 30 R4 split 20 L4 30 sprung zuschauer:R
      40 R5 +11% L:hang 30 L3 R3 30 scheune:R:16 kuppe +5% 30 R:wald L:wald R4 L6 40 wellen 60
      L3 R2 20 L4 -7% 30 sprung:2.2 zuschauer:L 50 R5 L:wiese kuppe 30 L3+ split 30 R4 -9% 40
      R6 sprung 40 R3 -2% L4 30 kuppe 30 ziel 160
    `,
  },
  {
    name: 'WOLFSGRAT', info: 'WP 2  ASPHALT', place: 'DIE PASSSTRASSE HINAUF', seed: 23,
    sky: [70, 96, 170], haze: [214, 168, 140], ground: [92, 96, 78], sun: [255, 206, 150], amb: [104, 96, 112], sunYaw: 900, sunPitch: 380,
    fogNear: 10000, fogFar: 24000, trees: ['fichte', 'fichte', 'buche'], posts: 'leitpfosten', bank: 14, weather: 0, par: 1.15,
    route: `
      asphalt B:wiese h610 +2% 30 start 50 R6 40 L5 L:wald R:wald +5% 30 R4 kuppe 30 L3 R5 30
      L:hang R:abgrund planke:R +9% 40 L4 R6 L:wand 70
      +3% LK heu:R +11% L:abgrund R:wand planke:L R6:10 90
      +3% RK heu:L +11% L:wand R:abgrund planke:R L6:10 90
      +3% LK heu:R +11% L:abgrund R:wand planke:L R6:10 80 split
      +3% RK heu:L zuschauer:R +11% L:wand R:abgrund planke:R L6:10 90
      +3% LK heu:R +10% L:abgrund R:wand planke:L R6:10 60 R5 L4 split 30
      +5% R3 L6 planke:- B:hang 0% kuppe 40 L4 R5 R:wiese L:wiese -5% 20 sprung:1.6 zuschauer:L 50 L3 R4 senke 40 ziel 160
    `,
  },
  {
    name: 'HOCHKAR', info: 'WP 3  SCHNEE UND EIS', place: 'UEBER DAS KAR UND HINAB INS TAL', seed: 37,
    sky: [38, 44, 86], haze: [150, 146, 170], ground: [176, 180, 196], sun: [236, 196, 210], amb: [120, 124, 146], sunYaw: 3300, sunPitch: 240,
    fogNear: 6500, fogFar: 17000, trees: ['schneefichte', 'schneefichte', 'birke'], posts: 'schneestange', bank: 7, weather: 1, par: 1.10,
    route: `
      schnee B:wall h1312 0% 30 start 50 L5 kuppe 40 R4 L4 30 eis:40 R5 40 -2% sprung 40 L3 R3 40
      B:feld kuppe 30 L5 R6 huette:L:16 30 R4 eis:30 L3+ split 40 -6% B:wall 30 L4 kuppe 30
      R:abgrund L:hang planke:R -9% 40 R4 -4% LK heu:R -10% R:wand L:abgrund planke:L 60 -4% RK heu:L
      -10% L:wand R:abgrund planke:R 40 sprung:2.0 zuschauer:L 40 L5 -8% R4 planke:- B:feld 30 L3
      eis:40 R5 40 L:wald R:wald sprung:2.4 zuschauer:R 60 L4 split -5% R3 30 L5 kuppe
      30 R4- -3% L2 30 R5 kapelle:R:18 sprung 50 0% L4 R6 30 B:feld ziel 160
    `,
  },
];

// ---- helpers --------------------------------------------------------------------------------

function rng(seed) {
  let s = seed >>> 0;
  return () => {
    s = (s * 1103515245 + 12345) >>> 0;
    return ((s >>> 8) & 0xffff) / 65536;
  };
}
const clamp = (v, a, b) => (v < a ? a : v > b ? b : v);
const lerp = (a, b, t) => a + (b - a) * t;
const smooth = (t) => t * t * (3 - 2 * t);

/** smooth noise along the road (sum of sines with random phases), about -1..1 */
function noise1(rand) {
  const w = [0, 1, 2].map((k) => ({ f: (0.6 + rand()) / (60 * (k + 1) * 0.7), p: rand() * 6.283, a: 1 / (k + 1) }));
  const norm = w.reduce((s, x) => s + x.a, 0);
  return (s) => w.reduce((v, x) => v + x.a * Math.sin(s * x.f * 6.283 + x.p), 0) / norm;
}

// ---- building a stage -----------------------------------------------------------------------

function parse(st, err) {
  const toks = st.route.trim().split(/\s+/);
  const pieces = [];           // { len, k0, k1, ramp, kind, tok }
  const ev = [];               // events at a distance: { d, type, ... }
  let d = 0;
  for (const tok of toks) {
    let m;
    if (/^\d+$/.test(tok)) {
      pieces.push({ len: +tok, k: [0, 0], ramp: 0, kind: 'gerade', d });
      d += +tok;
    } else if ((m = /^([LR])([1-6K])([+-]?)(?::(\d+))?$/.exec(tok))) {
      const dir = m[1] === 'R' ? 1 : -1, g = m[2], ang = (m[4] ? +m[4] : ANGLE[g]) * Math.PI / 180;
      const r0 = RADIUS[g];
      let r1 = r0;
      if (m[3] === '+') r1 = g === 'K' ? r0 : g === '1' ? RADIUS.K : RADIUS[+g - 1];
      if (m[3] === '-') r1 = g === 'K' ? RADIUS[1] : g === '6' ? 220 : RADIUS[+g + 1];
      // arc: first half on r0, second half on r1 (same angle each), clothoid ramps in and out
      const arc = (ang / 2) * r0 + (ang / 2) * r1;
      const ramp = Math.min(10, arc / 3);
      pieces.push({ len: arc + ramp, dir, r0, r1, ang, ramp, kind: 'kurve', d, grade: g, mod: m[3], tok });
      ev.push({ d, type: 'kurve', dir, grade: g, mod: m[3], ang, len: arc + ramp });
      d += arc + ramp;
    } else if ((m = /^h(\d+(?:\.\d+)?)$/.exec(tok))) {
      ev.push({ d, type: 'h', h: +m[1] });
    } else if ((m = /^([+-]?\d+(?:\.\d+)?)%$/.exec(tok))) {
      ev.push({ d, type: 'grade', g: +m[1] / 100 });
    } else if ((m = /^(kuppe|sprung|senke|wellen|furt)(?::(\d+(?:\.\d+)?))?$/.exec(tok))) {
      ev.push({ d, type: 'feature', what: m[1], size: m[2] ? +m[2] : 0 });
    } else if ((m = /^(asphalt|kies|schnee)$/.exec(tok))) {
      ev.push({ d, type: 'surface', surface: m[1] });
    } else if ((m = /^eis(?::(\d+))?$/.exec(tok))) {
      ev.push({ d, type: 'ice', len: m[1] ? +m[1] : 1e9 });
    } else if ((m = /^([LRB]):(\w+)$/.exec(tok)) && SIDES[m[2]]) {
      if (m[1] !== 'R') ev.push({ d, type: 'side', side: 0, kind: m[2] });
      if (m[1] !== 'L') ev.push({ d, type: 'side', side: 1, kind: m[2] });
    } else if ((m = /^planke:([LRB-])$/.exec(tok))) {
      ev.push({ d, type: 'rail', l: m[1] === 'L' || m[1] === 'B', r: m[1] === 'R' || m[1] === 'B' });
    } else if ((m = /^(zuschauer|heu|scheune|huette|kapelle|mast|fels|zaun):([LR])(?::(\d+(?:\.\d+)?))?$/.exec(tok))) {
      ev.push({ d, type: 'obj', what: m[1], side: m[2] === 'L' ? 0 : 1, dist: m[3] ? +m[3] : 0 });
    } else if (tok === 'start' || tok === 'ziel' || tok === 'split') {
      ev.push({ d, type: tok });
    } else {
      err(`unbekanntes Wort "${tok}"`);
    }
  }
  return { pieces, ev, length: d };
}

function curvature(p, s) {
  // signed curvature (1/m, right = +) at distance s into piece p
  if (p.kind !== 'kurve') return 0;
  const k0 = p.dir / p.r0, k1 = p.dir / p.r1, arc = p.len - p.ramp;
  const half = (p.ang / 2) * p.r0;                  // end of the r0 part (without ramp)
  let k = s - p.ramp / 2 < half ? k0 : k1;
  // ramps: in over [0, ramp], out over [len - ramp, len]; each takes half the ramp length of arc
  if (s < p.ramp) k *= s / p.ramp;
  else if (s > p.len - p.ramp) k *= (p.len - s) / p.ramp;
  // area check: ramps lose ramp/2 of arc each side, gained back by the extra ramp length
  void arc;
  return k;
}

function build(st, si) {
  const errors = [];
  const err = (msg) => errors.push(`WP ${si + 1} ${st.name}: ${msg}`);
  const { pieces, ev, length } = parse(st, err);
  const N = Math.floor(length / SEC) + 1;
  const rand = rng(st.seed * 7919 + 17);

  // centre line: heading integrated with the curvature, midpoint rule
  const secs = [];
  let x = 0, z = 0, th = 0, pi = 0;
  const kappaAt = (s) => {
    while (pi < pieces.length - 1 && s >= pieces[pi].d + pieces[pi].len) pi++;
    while (pi > 0 && s < pieces[pi].d) pi--;
    return curvature(pieces[pi], s - pieces[pi].d);
  };
  for (let i = 0; i < N; i++) {
    const s = i * SEC;
    const k = kappaAt(s + SEC / 2);
    secs.push({ i, s, x, z, th, k: kappaAt(s) });
    const th1 = th + k * SEC, tm = (th + th1) / 2;
    x += Math.sin(tm) * SEC;
    z += Math.cos(tm) * SEC;
    th = th1;
  }
  // smoothed curvature for banking and clamps
  for (const c of secs) c.kk = Math.max(...[-2, -1, 0, 1, 2].map((o) => Math.abs((secs[clamp(c.i + o, 0, N - 1)] || c).k)));

  // heights: the grade integrated metre by metre (grade changes blended over 24 m), plus crests,
  // jumps and dips
  const h0 = ev.find((e) => e.type === 'h');
  if (!h0) err('keine Hoehe (h...) angegeben');
  const M = Math.ceil(length) + 40, G = new Float64Array(M), HM = new Float64Array(M + 1);
  {
    let g = 0, k = 0;
    const gr = ev.filter((e) => e.type === 'grade').sort((a, b) => a.d - b.d);
    for (let m2 = 0; m2 < M; m2++) { while (k < gr.length && gr[k].d <= m2) g = gr[k++].g; G[m2] = g; }
    HM[0] = h0 ? h0.h : 0;
    for (let m2 = 0; m2 < M; m2++) {
      let sum = 0, n = 0;
      for (let o = -12; o < 12; o++) { sum += G[clamp(m2 + o, 0, M - 1)]; n++; }
      HM[m2 + 1] = HM[m2] + sum / n;
    }
  }
  const base = (s) => { const a = clamp(s, 0, M - 1), i = Math.floor(a); return lerp(HM[i], HM[i + 1], a - i); };
  const feats = ev.filter((e) => e.type === 'feature');
  const bump = (s) => {
    let h = 0;
    for (const f of feats) {
      const x2 = s - f.d;
      if (f.what === 'kuppe') { const w = 20; if (Math.abs(x2) < w) h += 1.9 * Math.cos((x2 / w) * Math.PI / 2) ** 2; }
      if (f.what === 'senke') { const w = 14; if (Math.abs(x2) < w) h -= 1.3 * Math.cos((x2 / w) * Math.PI / 2) ** 2; }
      if (f.what === 'sprung') {
        const hh = f.size || 1.5, up = 14 + hh * 5, dn = 7 + hh * 2;
        if (x2 > -up && x2 <= 0) h += hh * Math.sin(((x2 + up) / up) * Math.PI / 2) ** 2;
        if (x2 > 0 && x2 < dn) h += hh * Math.cos((x2 / dn) * Math.PI / 2) ** 2;
      }
      if (f.what === 'wellen') { if (x2 >= 0 && x2 < 60) h += 0.32 * Math.sin((x2 / 10) * Math.PI) ** 2; }
      if (f.what === 'furt') { if (x2 >= 0 && x2 < 22) h -= 0.55 * Math.sin((x2 / 22) * Math.PI) ** 2; }
    }
    return h;
  };
  const rough = noise1(rng(st.seed + 5));
  // state along the road: surface, ice, sides, rails, fords
  const stateAt = (s) => {
    const o = { surface: 'kies', ice: false, side: ['wiese', 'wiese'], prev: ['wiese', 'wiese'], sideD: [-1e9, -1e9], rail: [false, false], ford: false };
    for (const e of ev) {
      if (e.d > s + 1e-6) break;
      if (e.type === 'surface') o.surface = e.surface;
      if (e.type === 'side') { o.prev[e.side] = o.side[e.side]; o.side[e.side] = e.kind; o.sideD[e.side] = e.d; }
      if (e.type === 'rail') o.rail = [e.l, e.r];
    }
    for (const e of ev) if (e.type === 'ice' && s >= e.d && s < e.d + e.len) o.ice = true;
    for (const f of feats) if (f.what === 'furt' && s >= f.d + 2 && s < f.d + 20) o.ford = true;
    return o;
  };
  ev.sort((a, b) => a.d - b.d);
  for (const c of secs) {
    c.st = stateAt(c.s);
    const surf = c.st.ice ? 'eis' : c.st.surface;
    c.surf = surf;
    c.hw = HALF[c.st.surface];
    c.hb = base(c.s);
    c.h = c.hb + bump(c.s) + ROUGH[surf] * rough(c.s * 7.3);
    // banking on tarmac into the curve, a little on the others (right edge height, m)
    const bk = st.bank;
    c.bank = clamp(-c.k * bk, -0.28, 0.28);
  }
  // grades (without crests and jumps)
  for (let i = 1; i < N; i++) {
    const g = (secs[i].hb - secs[i - 1].hb) / SEC;
    if (Math.abs(g) > 0.145) { err(`Steigung ${(g * 100).toFixed(0)} % bei ${secs[i].s} m`); break; }
  }

  // cross profiles: 4 points per side [offset from the road edge, height above it]
  const nz = [0, 1].map(() => [0, 1, 2, 3].map(() => noise1(rand)));
  for (const c of secs) {
    c.prof = [0, 1].map((side) => {
      const cur = SIDES[c.st.side[side]], prev = SIDES[c.st.prev[side]];
      const w = smooth(clamp((c.s - c.st.sideD[side]) / 12, 0, 1));
      const pts = cur.pts.map((p, k) => {
        const q = prev.pts[k];
        const amp = lerp(prev.noise[k], cur.noise[k], w);
        return [lerp(q[0], p[0], w), lerp(q[1], p[1], w) + amp * nz[side][k](c.s)];
      });
      const tiles = (w >= 0.5 ? cur : prev).tiles.map((t) => T[t]);
      return { pts, tiles, kind: w >= 0.5 ? c.st.side[side] : c.st.prev[side] };
    });
    // inner side of tight curves: keep the points before the centre of the curve
    const inner = c.k > 0 ? 1 : 0;
    if (c.kk > 1e-4) {
      const lim = 0.82 / c.kk - c.hw;
      const p = c.prof[inner].pts;
      for (let k = 0; k < 4; k++) if (p[k][0] > lim) p[k][0] = Math.max(lim, k ? p[k - 1][0] : 0.3);
    }
  }

  // world position of a profile point (side 0 = left, 1 = right), lateral t from the centre (m)
  const rightOf = (c) => [Math.cos(c.th), -Math.sin(c.th)];
  const edgeH = (c, side) => c.h + (side ? c.bank : -c.bank);
  const pointXZ = (c, t) => { const r = rightOf(c); return [c.x + r[0] * t, c.z + r[1] * t]; };
  // height of the (unclamped) profile of c at lateral t
  const profH = (c, t) => {
    const side = t >= 0 ? 1 : 0, a = Math.abs(t);
    if (a <= c.hw) return c.h + (t / c.hw) * c.bank;
    const e = edgeH(c, side), p = c.orig ? c.orig[side] : c.prof[side].pts;
    let q0 = [0, 0];
    for (const q of p) {
      if (a - c.hw <= q[0]) { const f = (a - c.hw - q0[0]) / Math.max(1e-3, q[0] - q0[0]); return e + lerp(q0[1], q[1], f); }
      q0 = q;
    }
    return e + p[3][1];
  };
  for (const c of secs) c.orig = c.prof.map((p) => p.pts.map((q) => q.slice()));

  // other legs of the road nearby (hairpins, switchbacks): spatial hash of the sections
  const cell = 24, hash = new Map();
  const key = (x2, z2) => `${Math.floor(x2 / cell)},${Math.floor(z2 / cell)}`;
  for (const c of secs) { const k = key(c.x, c.z); if (!hash.has(k)) hash.set(k, []); hash.get(k).push(c); }
  const near = (x2, z2, r) => {
    const out = [];
    const n = Math.ceil(r / cell);
    const cx = Math.floor(x2 / cell), cz = Math.floor(z2 / cell);
    for (let a = -n; a <= n; a++) for (let b = -n; b <= n; b++) for (const c of hash.get(`${cx + a},${cz + b}`) || []) out.push(c);
    return out;
  };
  const otherLeg = (a, b) => Math.abs(a.i - b.i) * SEC > 1.5 * Math.hypot(a.x - b.x, a.z - b.z) + 8;
  // the road must not come near itself
  for (const c of secs) {
    for (const o of near(c.x, c.z, 20)) {
      if (o.i <= c.i || !otherLeg(c, o)) continue;
      const dd = Math.hypot(c.x - o.x, c.z - o.z);
      if (dd < c.hw + o.hw + 3) { err(`die Strecke kommt sich bei ${c.s} m und ${o.s} m zu nah (${dd.toFixed(1)} m)`); break; }
    }
  }
  // each road owns the ground up to the middle between it and another leg; both meet at one height
  let clamped = 0;
  for (const c of secs) {
    for (let side = 0; side < 2; side++) {
      const sg = side ? 1 : -1, p = c.prof[side].pts;
      for (let k = 0; k < 4; k++) {
        const t = c.hw + p[k][0];
        const [px, pz] = pointXZ(c, sg * t);
        let best = null, bd = 1e9;
        for (const o of near(px, pz, 60)) {
          if (!otherLeg(c, o)) continue;
          const dd = Math.hypot(px - o.x, pz - o.z);
          if (dd < bd) { bd = dd; best = o; }
        }
        if (!best || bd >= t) continue;
        // binary search the lateral offset where both roads are equally far
        let lo = 0.3, hi = p[k][0];
        for (let it = 0; it < 14; it++) {
          const mid = (lo + hi) / 2, [qx, qz] = pointXZ(c, sg * (c.hw + mid));
          let od = 1e9, oo = null;
          for (const o of near(qx, qz, 60)) if (otherLeg(c, o)) { const e2 = Math.hypot(qx - o.x, qz - o.z); if (e2 < od) { od = e2; oo = o; } }
          if (od < c.hw + mid) hi = mid; else lo = mid;
          best = oo || best;
        }
        const off = Math.max(lo, k ? p[k - 1][0] : 0.3);
        const [qx, qz] = pointXZ(c, sg * (c.hw + off));
        // the other road's wish at this point: its own profile at the lateral distance
        const r = rightOf(best), lt = (qx - best.x) * r[0] + (qz - best.z) * r[1];
        const hOther = profH(best, lt), hOwn = profH(c, sg * (c.hw + off));
        p[k][0] = off;
        p[k][1] = (hOwn + hOther) / 2 - edgeH(c, side);
        for (let k2 = k + 1; k2 < 4; k2++) { p[k2][0] = off; p[k2][1] = p[k][1]; }
        clamped++;
        break;
      }
    }
  }
  // strip tiles, collapsed strips are not drawn
  for (const c of secs) {
    c.tiles = [];
    for (let side = 0; side < 2; side++) {
      const p = c.prof[side].pts, tl = [];
      for (let k = 0; k < 4; k++) tl.push(p[k][0] - (k ? p[k - 1][0] : 0) < 0.05 ? NOTILE : c.prof[side].tiles[k]);
      c.tiles[side] = tl;
    }
    if (c.st.ford) { c.tiles[0][0] = c.tiles[1][0] = T.schlamm; }
  }

  // ---- markers ----
  const secAt = (d) => clamp(Math.round(d / SEC), 0, N - 1);
  const startE = ev.find((e) => e.type === 'start'), zielE = ev.find((e) => e.type === 'ziel');
  if (!startE || !zielE) err('start und ziel fehlen');
  const startSec = secAt(startE ? startE.d : 20), finishSec = secAt(zielE ? zielE.d : length - 100);
  let splits = ev.filter((e) => e.type === 'split').map((e) => secAt(e.d));
  if (splits.length !== 2) err(`zwei Zwischenzeiten noetig (${splits.length})`);
  splits = splits.concat([0, 0]).slice(0, 2);
  if (startSec < 6) err('vor dem Start fehlen mindestens 24 m Strecke');
  if (N - 1 - finishSec < 30) err('nach dem Ziel fehlen mindestens 120 m Auslauf');

  // ---- objects ----
  const objs = [];
  const place = (kind, c, t, yawOff = 0, scale = 100) => {
    const [ox, oz] = pointXZ(c, t);
    const y = profAt(c, t);
    objs.push({ kind, x: ox, z: oz, y, yaw: c.th + yawOff, sec: c.i, scale, t });
  };
  // height of the final (clamped) terrain at lateral t
  function profAt(c, t) {
    const side = t >= 0 ? 1 : 0, a = Math.abs(t);
    if (a <= c.hw) return c.h + (t / c.hw) * c.bank;
    const e = edgeH(c, side), p = c.prof[side].pts;
    let q0 = [0, 0];
    for (const q of p) {
      if (a - c.hw <= q[0]) { const f = (a - c.hw - q0[0]) / Math.max(1e-3, q[0] - q0[0]); return e + lerp(q0[1], q[1], f); }
      q0 = q;
    }
    return e + p[3][1];
  }
  const maxT = (c, side) => c.hw + c.prof[side].pts[3][0];
  const ro = rng(st.seed * 31 + 3);
  for (const c of secs) {
    for (let side = 0; side < 2; side++) {
      const sg = side ? 1 : -1, kind = c.prof[side].kind, lim = maxT(c, side) - 1;
      if ((kind === 'wald' && ro() < 0.75) || (kind === 'wiese' && ro() < 0.05) || (kind === 'hang' && ro() < 0.12)) {
        const t = c.hw + (kind === 'wald' ? 4.5 + ro() * 9 : 7 + ro() * 14);
        if (t < lim) place(st.trees[Math.floor(ro() * st.trees.length)], c, sg * t, ro() * 6.28, 80 + Math.floor(ro() * 45));
      }
      if (kind === 'wald' && ro() < 0.35) {
        const t = c.hw + 14 + ro() * 12;
        if (t < lim) place(st.trees[Math.floor(ro() * st.trees.length)], c, sg * t, ro() * 6.28, 90 + Math.floor(ro() * 40));
      }
      if ((kind === 'feld' || kind === 'wall') && ro() < 0.16) {
        const t = c.hw + 6 + ro() * 16;
        if (t < lim) place(st.trees[0], c, sg * t, ro() * 6.28, 70 + Math.floor(ro() * 50));
      }
      if ((kind === 'wand' || kind === 'hang') && ro() < 0.05) {
        const t = c.hw + 2.4 + ro() * 2;
        if (t < lim) place('fels', c, sg * t, ro() * 6.28, 60 + Math.floor(ro() * 60));
      }
      // posts along the road edge where there is no rail
      if (!c.st.rail[side] && c.i % 6 === (side ? 3 : 0) && c.i > startSec + 2 && c.i < finishSec - 2) {
        if (c.surf === 'schnee' || c.surf === 'eis') place('schneestange', c, sg * (c.hw + 0.7), 0, 100);
        else if (st.posts && c.i % 12 === (side ? 3 : 0)) place(st.posts, c, sg * (c.hw + 0.7), 0, 100);
      }
    }
  }
  for (const e of ev.filter((x2) => x2.type === 'obj')) {
    const c = secs[secAt(e.d)], sg = e.side ? 1 : -1;
    if (e.what === 'zuschauer') {
      for (let k = 0; k < 3; k++) place('zuschauer', secs[clamp(c.i - 1 + k, 0, N - 1)], sg * (c.hw + 5.5 + k * 0.8), (e.side ? -1 : 1) * Math.PI / 2, 100);
    } else if (e.what === 'heu') {
      for (let k = -2; k <= 2; k++) place('heu', secs[clamp(c.i + k, 0, N - 1)], sg * (c.hw + 1.6), Math.PI / 2, 100);
    } else if (e.what === 'zaun') {
      for (let k = 0; k < 30; k += 2) place('zaun', secs[clamp(c.i + k, 0, N - 1)], sg * (c.hw + 6), 0, 100);
    } else {
      place(e.what, c, sg * (c.hw + (e.dist || 8)), e.side ? -Math.PI / 2 : Math.PI / 2, 100);
    }
  }
  place('startbogen', secs[startSec], 0, 0, 100);
  place('zielbogen', secs[finishSec], 0, 0, 100);
  for (const sp of splits) place('splittafel', secs[sp], secs[sp].hw + 2.2, 0, 100);
  const stopSec = clamp(finishSec + 30, 0, N - 4);
  place('stopptafel', secs[stopSec], secs[stopSec].hw + 1.8, 0, 100);

  // objects must not stand on the road or on each other (solid ones), and not beside another leg
  const kept = [];
  for (const o of objs) {
    const onRoadOwn = Math.abs(o.t) < secs[o.sec].hw + 0.4;
    if (onRoadOwn && !['startbogen', 'zielbogen'].includes(o.kind)) { err(`${o.kind} steht auf der Strasse bei ${secs[o.sec].s} m`); continue; }
    let bad = false;
    for (const c of near(o.x, o.z, 30)) {
      if (Math.abs(c.i - o.sec) < 3) continue;
      const dd = Math.hypot(o.x - c.x, o.z - c.z);
      if (dd < c.hw + (OBJR[o.kind] || 0.3) + 1.2) { bad = true; break; }
    }
    if (bad) { if (['zuschauer', 'heu', 'scheune', 'huette', 'kapelle', 'splittafel', 'stopptafel'].includes(o.kind)) err(`${o.kind} bei ${secs[o.sec].s} m steht an einem anderen Stueck Strasse`); continue; }
    if (SOLIDOBJ.has(o.kind)) {
      if (kept.some((q) => SOLIDOBJ.has(q.kind) && Math.hypot(q.x - o.x, q.z - o.z) < (OBJR[q.kind] || 0.3) + (OBJR[o.kind] || 0.3) + 0.6)) continue;
    }
    kept.push(o);
  }
  kept.sort((a, b) => a.sec - b.sec);

  // ---- jumps: speed to take off and a straight landing ----
  for (const f of feats.filter((x2) => x2.what === 'sprung')) {
    const i0 = secAt(f.d);
    for (let i = i0; i < Math.min(N, i0 + 8); i++) if (secs[i].kk > 1 / 60) { err(`Landung nach dem Sprung bei ${f.d.toFixed(0)} m liegt in einer engen Kurve`); break; }
  }

  // ---- co-driver's calls ----
  const notes = [];
  const curves = ev.filter((e) => e.type === 'kurve');
  const calls = [];
  for (const cv of curves) {
    let x2 = 0;
    if (cv.mod === '+') x2 |= NX.eng;
    if (cv.mod === '-') x2 |= NX.oeffnet;
    if (cv.grade !== 'K' && cv.ang * 180 / Math.PI >= 95) x2 |= NX.lang;
    for (const f of feats) if (f.d >= cv.d - 6 && f.d <= cv.d + cv.len * 0.6) { if (f.what === 'kuppe') x2 |= NX.kuppe; if (f.what === 'sprung') x2 |= NX.sprung; }
    const c = secs[secAt(cv.d + cv.len / 2)];
    const out = cv.dir > 0 ? 0 : 1;
    if (c.prof[out].kind === 'abgrund' && !c.st.rail[out]) x2 |= NX.achtung;
    calls.push({ d: cv.d, kind: cv.dir > 0 ? 'rechts' : 'links', grade: cv.grade === 'K' ? 0 : +cv.grade, x: x2, len: cv.len });
  }
  for (const f of feats) {
    if (calls.some((c2) => c2.kind !== f.what && f.d >= c2.d - 6 && f.d <= c2.d + c2.len * 0.6 && (f.what === 'kuppe' || f.what === 'sprung'))) continue;
    const d0 = f.what === 'sprung' ? f.d - 10 : f.what === 'kuppe' || f.what === 'senke' ? f.d - 8 : f.d;
    calls.push({ d: d0, kind: f.what, grade: f.what === 'sprung' ? Math.round((f.size || 1.5) * 10) : 0, x: 0, len: 10 });
  }
  for (const e of ev.filter((x2) => x2.type === 'ice')) calls.push({ d: e.d, kind: 'eis', grade: 0, x: 0, len: 5 });
  if (zielE) calls.push({ d: zielE.d, kind: 'ziel', grade: 0, x: 0, len: 5 });
  calls.sort((a, b) => a.d - b.d);
  for (let i = 0; i < calls.length; i++) {
    const c2 = calls[i], next = calls[i + 1];
    const gap = next ? next.d - (c2.d + c2.len) : 0;
    const dist = gap >= 45 ? [50, 80, 100, 150, 200, 250, 300].reduce((b, v) => (Math.abs(v - gap) < Math.abs(b - gap) ? v : b), 50) : 0;
    if (next && gap < 12 && c2.kind !== 'ziel') c2.x |= NX.kurz;               // "in": directly into the next one
    notes.push({ sec: secAt(c2.d), kind: NOTES.indexOf(c2.kind), grade: c2.grade, x: c2.x, dist: dist / 10 });
  }

  // ---- reference time: point mass with the grip of the surface, accelerating and braking ----
  const vmax = secs.map((c) => {
    const mu = MU[c.surf];
    return c.kk > 1e-4 ? Math.min(55, Math.sqrt(mu * 9.81 / c.kk) * 1.05) : 55;
  });
  const v = vmax.slice();
  v[startSec] = 0;
  for (let i = startSec + 1; i < N; i++) {
    const mu = MU[secs[i].surf], vp = v[i - 1];
    const a = Math.min(mu * 9.81 * 0.75, 11000 / Math.max(vp, 8) / 1.2 - 0.0004 * vp * vp);
    v[i] = Math.min(v[i], Math.sqrt(vp * vp + 2 * Math.max(0.3, a) * SEC));
  }
  for (let i = N - 2; i > startSec; i--) v[i] = Math.min(v[i], Math.sqrt(v[i + 1] * v[i + 1] + 2 * MU[secs[i].surf] * 9.81 * 0.8 * SEC));
  let tRef = 0;
  for (let i = startSec; i < finishSec; i++) tRef += SEC / Math.max(2, (v[i] + v[i + 1]) / 2);
  tRef *= st.par || 1;        // Kuppen, Spruenge und Kehren kosten mehr, als der Massepunkt ahnt (mit dem Testfahrer abgeglichen)

  const hs = secs.map((c) => c.h);
  return {
    st, si, secs, objs: kept, notes, startSec, finishSec, splits, stopSec, length, tRef, errors, clamped,
    minH: Math.min(...hs), maxH: Math.max(...hs),
  };
}

// ---- output ---------------------------------------------------------------------------------

const results = STAGES.map((st, si) => build(st, si));
const errors = results.flatMap((r) => r.errors);

const rgb = (c) => `{ ${c.join(', ')} }`;
const ang = (th) => ((Math.round(th * 4096 / (2 * Math.PI)) % 4096) + 4096) % 4096;
const L = [];
L.push('/* HOEHENRAUSCH: die drei Wertungspruefungen der Rallye Wolfsgrat. Erzeugt von');
L.push('   tools/gen-assets/rally-stages.js - dort als Aufschrieb aendern und neu erzeugen; das Skript prueft,');
L.push('   dass sich die Strecke nicht zu nah kommt, Steigungen, Landungen nach Spruengen und Objekte.');
L.push('   Ein Abschnitt (RsSec) liegt alle 4 m: Mitte der Fahrbahn, Richtung, Querneigung und ein Querprofil');
L.push('   mit vier Gelaendepunkten je Seite. 1 Einheit = 1 cm, y zeigt nach unten. */');
L.push('#ifndef STAGES_H');
L.push('#define STAGES_H');
L.push('');
L.push(`#define RS_COUNT  ${STAGES.length}`);
L.push(`#define RS_SEC    ${SEC * U}          /* Abstand der Abschnitte (4 m)                  */`);
L.push('#define RS_NOTILE 255          /* Streifen faellt weg (Gelaende an einer Kehre)  */');
L.push(`#define RS_MAXSEC ${Math.max(...results.map((r) => r.secs.length))}          /* so viele Abschnitte hat die laengste Pruefung   */`);
L.push(`#define RS_MAXOBJ ${Math.max(...results.map((r) => r.objs.length))}          /* so viele Objekte hoechstens                    */`);
L.push('');
L.push('/* Kacheln der Texturatlas (rally-art.js, 4 x 4 Kacheln mit 64 x 64 Texeln) */');
L.push(`enum { ${TILES.map((t) => 'TL_' + t.toUpperCase()).join(', ')}, TL_COUNT };`);
L.push('/* Objekte am Rand */');
L.push(`enum { ${OBJS.map((t) => 'OB_' + t.toUpperCase()).join(', ')}, OB_COUNT };`);
L.push('/* Ansagen des Beifahrers */');
L.push(`enum { ${NOTES.map((t) => 'NT_' + t.toUpperCase()).join(', ')}, NT_COUNT };`);
L.push(`#define NX_ENG     ${NX.eng}    /* wird enger        */`);
L.push(`#define NX_OEFFNET ${NX.oeffnet}    /* oeffnet           */`);
L.push(`#define NX_LANG    ${NX.lang}    /* lang              */`);
L.push(`#define NX_KUPPE   ${NX.kuppe}    /* ueber Kuppe       */`);
L.push(`#define NX_SPRUNG  ${NX.sprung}   /* mit Sprung        */`);
L.push(`#define NX_ACHTUNG ${NX.achtung}   /* Abgrund ohne Planke */`);
L.push(`#define NX_KURZ    ${NX.kurz}   /* direkt in die naechste */`);
L.push('');
L.push('#define RS_RAIL_L  1           /* Leitplanke links            */');
L.push('#define RS_RAIL_R  2           /* Leitplanke rechts           */');
L.push('#define RS_WATER   4           /* Furt: Wasser ueber der Strasse */');
L.push('#define RS_SNOW    8           /* Schnee am Rand (Schneestaub)   */');
L.push('#define RS_DROP_L  16          /* links geht es tief hinunter    */');
L.push('#define RS_DROP_R  32          /* rechts geht es tief hinunter   */');
L.push('');
L.push('/* Untergrund der Fahrbahn */');
L.push(`enum { ${SURFACES.map((t) => 'SF_' + t.toUpperCase()).join(', ')} };`);
L.push('');
L.push('typedef struct {');
L.push('    long   x, y, z;        /* Mitte der Fahrbahn                                           */');
L.push('    short  yaw;            /* Fahrtrichtung (4096 = 360 Grad, 0 = +z, 1024 = +x)          */');
L.push('    short  bank;           /* rechter Rand so viel hoeher als die Mitte, linker so viel tiefer */');
L.push('    u_char hw;             /* halbe Fahrbahnbreite in 10 cm                                */');
L.push('    u_char flags;          /* RS_RAIL_L ...                                                */');
L.push('    u_char surf;           /* SF_...                                                       */');
L.push('    u_char pad;');
L.push('    u_char off[8];         /* Gelaendepunkte: Abstand vom Fahrbahnrand in 25 cm, links 0..3, rechts 4..7 */');
L.push('    short  h[8];           /* ihre Hoehe ueber dem Fahrbahnrand (cm, nach oben positiv)    */');
L.push('    u_char tile[8];        /* Kachel je Streifen vom Rand nach aussen, links 0..3, rechts 4..7 */');
L.push('} RsSec;');
L.push('typedef struct { long x, y, z; short yaw, sec; u_char kind, scale; short pad; } RsObj;');
L.push('typedef struct { short sec; u_char kind, grade, x, dist; short pad; } RsNote;   /* grade 0 = Kehre; dist in 10 m */');
L.push('typedef struct {');
L.push('    const char   *name, *info, *place;');
L.push('    const RsSec  *sec;');
L.push('    const RsObj  *obj;');
L.push('    const RsNote *note;');
L.push('    const u_char *profile;         /* 128 Hoehen fuer die Anzeige, 0..63                    */');
L.push('    short nsec, nobj, nnote, h0;   /* h0: Hoehe am Start (m), y = -(Hoehe - h0) * 100       */');
L.push('    short startSec, finishSec, stopSec, split[2];');
L.push('    short minH, maxH;              /* Hoehe ueber dem Meer in m                             */');
L.push('    long  refTime;                 /* so schnell ist eine sehr gute Fahrt (Bilder, 60 pro s) */');
L.push('    u_char sky[3], haze[3], ground[3], sun[3], amb[3], weather;   /* weather 1 = Schneefall */');
L.push('    short sunYaw, sunPitch;        /* woher die Sonne scheint                               */');
L.push('    short fogNear, fogFar;');
L.push('} Stage;');
L.push('');
for (const r of results) {
  const { secs, si } = r;
  const y0 = r.secs[r.startSec].h;
  L.push(`static const RsSec rsSec${si}[] = {`);
  for (const c of secs) {
    let fl = 0;
    if (c.st.rail[0]) fl |= 1;
    if (c.st.rail[1]) fl |= 2;
    if (c.st.ford) fl |= 4;
    if (SNOWY[c.prof[0].kind] || SNOWY[c.prof[1].kind] || c.surf === 'schnee') fl |= 8;
    if (c.prof[0].pts[3][1] < -8) fl |= 16;
    if (c.prof[1].pts[3][1] < -8) fl |= 32;
    const off = [0, 1].flatMap((s) => c.prof[s].pts.map((p) => clamp(Math.round(p[0] * 4), 1, 255)));
    const hh = [0, 1].flatMap((s) => c.prof[s].pts.map((p) => Math.round(p[1] * U)));
    const tl = [...c.tiles[0], ...c.tiles[1]];
    L.push(`    { ${Math.round(c.x * U)}, ${-Math.round((c.h - y0) * U)}, ${Math.round(c.z * U)}, ${ang(c.th)}, ${Math.round(c.bank * U)}, ${Math.round(c.hw * 10)}, ${fl}, ${SURFACES.indexOf(c.surf)}, 0,`
      + ` { ${off.join(', ')} }, { ${hh.join(', ')} }, { ${tl.join(', ')} } },`);
  }
  L.push('};');
  L.push(`static const RsObj rsObj${si}[] = {`);
  for (let i = 0; i < r.objs.length; i += 3) {
    L.push('    ' + r.objs.slice(i, i + 3).map((o) => `{ ${Math.round(o.x * U)}, ${-Math.round((o.y - y0) * U)}, ${Math.round(o.z * U)}, ${ang(o.yaw)}, ${o.sec}, OB_${o.kind.toUpperCase()}, ${o.scale}, 0 }`).join(', ') + ',');
  }
  L.push('};');
  L.push(`static const RsNote rsNote${si}[] = {`);
  for (let i = 0; i < r.notes.length; i += 4) {
    L.push('    ' + r.notes.slice(i, i + 4).map((n) => `{ ${n.sec}, NT_${NOTES[n.kind].toUpperCase()}, ${n.grade}, ${n.x}, ${n.dist}, 0 }`).join(', ') + ',');
  }
  L.push('};');
  const prof = [];
  for (let k = 0; k < 128; k++) {
    const i = Math.round(r.startSec + (r.finishSec - r.startSec) * k / 127);
    prof.push(Math.round((secs[i].h - r.minH) / Math.max(1, r.maxH - r.minH) * 63));
  }
  L.push(`static const u_char rsProfile${si}[128] = {`);
  for (let i = 0; i < 128; i += 32) L.push('    ' + prof.slice(i, i + 32).join(', ') + ',');
  L.push('};');
  L.push('');
}
L.push('static const Stage stages[RS_COUNT] = {');
for (const r of results) {
  const st = r.st, si = r.si;
  L.push(`    { "${st.name}", "${st.info}", "${st.place}", rsSec${si}, rsObj${si}, rsNote${si}, rsProfile${si},`);
  L.push(`      ${r.secs.length}, ${r.objs.length}, ${r.notes.length}, ${Math.round(r.secs[r.startSec].h)}, ${r.startSec}, ${r.finishSec}, ${r.stopSec}, { ${r.splits.join(', ')} }, ${Math.round(r.minH)}, ${Math.round(r.maxH)}, ${Math.round(r.tRef * 60)},`);
  L.push(`      ${rgb(st.sky)}, ${rgb(st.haze)}, ${rgb(st.ground)}, ${rgb(st.sun)}, ${rgb(st.amb)}, ${st.weather}, ${st.sunYaw}, ${st.sunPitch}, ${st.fogNear}, ${st.fogFar} },`);
}
L.push('};');
L.push('');
L.push('#endif');

// ---- preview (top view coloured by height, profile below) ------------------------------------

function preview(file, only) {
  const { encodePng } = require('../../src/main/convert/png');
  const big = only >= 0;
  const W = big ? 900 : 640, H = big ? 1000 : 760, rgba = Buffer.alloc(W * H * 4, 0);
  const px = (x2, y2, c) => {
    x2 = Math.round(x2); y2 = Math.round(y2);
    if (x2 < 0 || y2 < 0 || x2 >= W || y2 >= H) return;
    const o = (y2 * W + x2) * 4;
    rgba[o] = c[0]; rgba[o + 1] = c[1]; rgba[o + 2] = c[2]; rgba[o + 3] = 255;
  };
  for (let i = 0; i < W * H; i++) { rgba[i * 4] = 24; rgba[i * 4 + 1] = 26; rgba[i * 4 + 2] = 30; rgba[i * 4 + 3] = 255; }
  results.forEach((r, n) => {
    if (big && n !== only) return;
    const x0 = big ? 0 : n * (W / 3), w = big ? W - 8 : W / 3 - 8, mh = big ? 780 : 560;
    const xs = r.secs.map((c) => c.x), zs = r.secs.map((c) => c.z);
    const minx = Math.min(...xs) - 40, maxx = Math.max(...xs) + 40, minz = Math.min(...zs) - 40, maxz = Math.max(...zs) + 40;
    const sc = Math.min(w / (maxx - minx), mh / (maxz - minz));
    const col = (h) => { const t = (h - r.minH) / Math.max(1, r.maxH - r.minH); return [Math.round(60 + 195 * t), Math.round(150 - 60 * t), Math.round(220 - 180 * t)]; };
    const map = (x2, z2) => [x0 + 4 + (x2 - minx) * sc, mh - (z2 - minz) * sc];
    for (const c of r.secs) {
      for (let side = 0; side < 2; side++) {
        const sg = side ? 1 : -1, rr = [Math.cos(c.th), -Math.sin(c.th)];
        for (let t = c.hw; t < c.hw + c.prof[side].pts[3][0]; t += 1.5) {
          const [a, b] = map(c.x + rr[0] * sg * t, c.z + rr[1] * sg * t);
          const k = c.prof[side].kind;
          const base2 = k === 'abgrund' ? [40, 60, 90] : k === 'wand' ? [120, 110, 100] : k === 'wald' ? [30, 80, 40] : SNOWY[k] ? [170, 175, 190] : [60, 100, 50];
          px(a, b, base2);
        }
      }
    }
    for (const c of r.secs) { const [a, b] = map(c.x, c.z); px(a, b, col(c.h)); px(a + 1, b, col(c.h)); px(a, b + 1, col(c.h)); }
    for (const o of r.objs) { const [a, b] = map(o.x, o.z); px(a, b, o.kind === 'zuschauer' ? [255, 60, 60] : [20, 40, 20]); }
    for (const s of [r.startSec, r.finishSec, ...r.splits]) { const c = r.secs[s]; const [a, b] = map(c.x, c.z); for (let k = -3; k <= 3; k++) { px(a + k, b, [255, 255, 255]); px(a, b + k, [255, 255, 255]); } }
    // every 100 m a yellow dot, every 500 m a bigger one
    for (const c of r.secs) if (c.i % 25 === 0) { const [a, b] = map(c.x, c.z); const s2 = c.i % 125 === 0 ? 3 : 1; for (let p = -s2; p <= s2; p++) for (let q = -s2; q <= s2; q++) px(a + p, b + q, [255, 230, 40]); }
    // height profile
    for (let k = 0; k < w; k++) {
      const i = Math.floor(k / w * (r.secs.length - 1)), h = r.secs[i].h;
      const y2 = H - 20 - (h - r.minH) / Math.max(1, r.maxH - r.minH) * (H - mh - 40);
      for (let yy = Math.round(y2); yy < H - 20; yy++) px(x0 + 4 + k, yy, col(h));
    }
  });
  fs.writeFileSync(file, encodePng({ width: W, height: H, rgba }));
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/rally-stages.js <src-Ordner> [--check] [--png <datei>] [--print]');
  process.exit(1);
}
if (errors.length) {
  for (const e of errors) console.error(e);
}
if (!process.argv.includes('--check') && !errors.length) {
  fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, 'stages.h'), L.join('\n') + '\n');
}
const pngAt = process.argv.indexOf('--png');
if (pngAt > 0) preview(process.argv[pngAt + 1], process.argv.includes('--wp') ? +process.argv[process.argv.indexOf('--wp') + 1] - 1 : -1);
for (const r of results) {
  const t = r.tRef, len = (r.secs[r.finishSec].s - r.secs[r.startSec].s) / 1000;
  console.log(`WP ${r.si + 1} ${r.st.name}: ${len.toFixed(2)} km, ${r.secs.length} Abschnitte, ${r.objs.length} Objekte, ${r.notes.length} Ansagen, `
    + `Hoehe ${r.minH.toFixed(0)}..${r.maxH.toFixed(0)} m, Referenz ${Math.floor(t / 60)}:${(Math.floor(t * 10) / 10 % 60).toFixed(1).padStart(4, '0')} (${(len * 3600 / t).toFixed(0)} km/h), ${r.clamped} Punkte an anderen Stuecken`);
  if (process.argv.includes('--print')) {
    const names = ['L', 'R', 'KUPPE', 'SPRUNG', 'SENKE', 'WELLEN', 'FURT', 'EIS', 'ZIEL'];
    console.log('  ' + r.notes.map((n) => `${names[n.kind]}${n.kind < 2 ? (n.grade || 'K') : ''}${n.x & NX.eng ? ' eng' : ''}${n.x & NX.oeffnet ? ' oeffnet' : ''}${n.x & NX.kuppe ? ' kuppe' : ''}${n.x & NX.sprung ? ' sprung' : ''}${n.x & NX.achtung ? ' !' : ''}${n.dist ? ' ' + n.dist * 10 : ''}`).join(', '));
  }
}
if (errors.length) process.exit(1);
