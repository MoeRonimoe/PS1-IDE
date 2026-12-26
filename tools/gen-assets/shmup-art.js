// Generates the pixel art of the "Shoot'em-up (2D)" template NORDWIND (all original, drawn in code):
//   tiles1.png tiles2.png tiles3.png  128x128 8 bpp: ground of the three stages. Dual grid: the map
//                        stores a terrain level (0, 1, 2) per corner, every tile shows the four
//                        corners around it, so each upper terrain needs 16 edge tiles (index = corner
//                        mask: 1 top left, 2 top right, 4 bottom left, 8 bottom right; index 0 holds a
//                        second full tile). Then four base tiles and the decorations.
//   sprites.png          256x256 8 bpp: the player ship, enemies, bullets, items, explosions, HUD
//   boss1.png boss2.png boss3.png 128x128 8 bpp
//   clouds.png 128x64 4 bpp, panel.png 96x240 4 bpp, logo.png 256x64 4 bpp, icon.png 16x16 4 bpp
//   src/atlas.h          texture coordinates for main.c (written from the same layout)
//   node tools/gen-assets/shmup-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { hex, mix, Canvas, hash, region } = require('./pixel');

const grey = (v) => [v, v, v, 255];
const OUT = hex('#10121c');
const lines = [];          // atlas.h
const def = (name, value) => lines.push(`#define ${name.padEnd(18)} ${value}`);
const note = (text) => lines.push('', `/* ${text} */`);

/** draw n frames of w x h side by side at (u, v) and write NAME_U/_V/_W/_H (and _N) */
function put(cv, name, u, v, w, h, n, draw) {
  for (let i = 0; i < n; i++) draw(region(cv, u + i * w, v, w, h), i);
  def(`${name}_U`, u);
  def(`${name}_V`, v);
  def(`${name}_W`, w);
  def(`${name}_H`, h);
  if (n > 1) def(`${name}_N`, n);
}

// ---- small pixel font (5x7) for the logo, the panels and the HUD digits -------------------------
const FONT = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  B: ['####.', '#...#', '#...#', '####.', '#...#', '#...#', '####.'],
  C: ['.####', '#....', '#....', '#....', '#....', '#....', '.####'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  F: ['#####', '#....', '#....', '####.', '#....', '#....', '#....'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  M: ['#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'],
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  O: ['.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  P: ['####.', '#...#', '#...#', '####.', '#....', '#....', '#....'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  S: ['.####', '#....', '#....', '.###.', '....#', '....#', '####.'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  0: ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
  1: ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '.###.'],
  2: ['.###.', '#...#', '....#', '..##.', '.#...', '#....', '#####'],
  3: ['####.', '....#', '....#', '.###.', '....#', '....#', '####.'],
  4: ['...#.', '..##.', '.#.#.', '#..#.', '#####', '...#.', '...#.'],
  5: ['#####', '#....', '####.', '....#', '....#', '#...#', '.###.'],
  6: ['.###.', '#....', '#....', '####.', '#...#', '#...#', '.###.'],
  7: ['#####', '....#', '...#.', '..#..', '.#...', '.#...', '.#...'],
  8: ['.###.', '#...#', '#...#', '.###.', '#...#', '#...#', '.###.'],
  9: ['.###.', '#...#', '#...#', '.####', '....#', '....#', '.###.'],
};
const MINI = {   // 3x5 for the 1UP capsule
  1: ['.#.', '##.', '.#.', '.#.', '###'],
  U: ['#.#', '#.#', '#.#', '#.#', '###'],
  P: ['##.', '#.#', '##.', '#..', '#..'],
};
function text(t, str, x, y, c, shadow, font = FONT) {
  for (const ch of str) {
    const g = font[ch];
    if (!g) { x += 4; continue; }
    g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      if (shadow) t.set(x + gx + 1, y + gy + 1, shadow);
    }));
    g.forEach((row, gy) => [...row].forEach((p, gx) => p === '#' && t.set(x + gx, y + gy, typeof c === 'function' ? c(gx, gy) : c)));
    x += g[0].length + 1;
  }
  return x;
}
const textWidth = (str, font = FONT) => [...str].reduce((w, ch) => w + (font[ch] ? font[ch][0].length + 1 : 4), 0) - 1;

// smooth value noise (coarse grid, bilinear)
function vnoise(x, y, scale, seed) {
  const gx = x / scale, gy = y / scale;
  const x0 = Math.floor(gx), y0 = Math.floor(gy);
  const fx = gx - x0, fy = gy - y0;
  const sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
  const h = (i, j) => hash(i, j, seed);
  const a = h(x0, y0) + (h(x0 + 1, y0) - h(x0, y0)) * sx;
  const b = h(x0, y0 + 1) + (h(x0 + 1, y0 + 1) - h(x0, y0 + 1)) * sx;
  return a + (b - a) * sy;
}
// the same, repeating every 16 pixels (for tiles that sit next to each other)
function tnoise(x, y, scale, seed) {
  const n = 16 / scale;
  const gx = x / scale, gy = y / scale;
  const x0 = Math.floor(gx), y0 = Math.floor(gy);
  const fx = gx - x0, fy = gy - y0;
  const sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
  const h = (i, j) => hash(((i % n) + n) % n, ((j % n) + n) % n, seed);
  const a = h(x0, y0) + (h(x0 + 1, y0) - h(x0, y0)) * sx;
  const b = h(x0, y0 + 1) + (h(x0 + 1, y0 + 1) - h(x0, y0 + 1)) * sx;
  return a + (b - a) * sy;
}

// ================================================================== ground tiles

// One terrain over the one below: for each corner mask a pixel is inside where the bilinear mix of
// the corners (plus a wobble that vanishes at the tile edges, so neighbours always fit) passes 0.5.
// paint(x, y, d, alt) colours the inside (d = depth into the terrain), edge(x, y) a rim just inside,
// below(x, y, d) a shadow or foam band just outside (null = leave the terrain below visible).
// wobble 0 gives straight edges (built things), about 1 natural coast lines.
function terrainSet(cv, first, seed, wobble, paint, edge, below) {
  for (let m = 0; m < 16; m++) {
    const t = tileAt(cv, first + m);
    const c = [m & 1, (m >> 1) & 1, (m >> 2) & 1, (m >> 3) & 1];
    for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
      if (m === 0 || m === 15) {
        t.set(x, y, paint(x, y, 1, m === 0 ? 1 : 0));
        continue;
      }
      const u = (x + 0.5) / 16, v = (y + 0.5) / 16;
      const val = (c[0] * (1 - u) + c[1] * u) * (1 - v) + (c[2] * (1 - u) + c[3] * u) * v;
      const w = (vnoise(x, y, 4, seed + m) - 0.5) * wobble * Math.sin(Math.PI * u) * Math.sin(Math.PI * v);
      const d = val + w - 0.5;
      if (d >= 0.11) t.set(x, y, paint(x, y, d, 0));
      else if (d >= 0) t.set(x, y, edge(x, y, d));
      else if (below && d > -0.1) t.set(x, y, below(x, y, d));
    }
  }
}
const tileAt = (cv, idx) => region(cv, (idx % 8) * 16, Math.floor(idx / 8) * 16, 16, 16);
// sparse speckles in two tones on a flat colour: repeats far less visibly than blobs
const speckle = (x, y, seed, base, light, dark, amount = 0.08) => {
  const s = hash(x, y, seed);
  return s > 1 - amount ? light : s < amount ? dark : base;
};

// ---- stage 1: the coast (open water, ice floes, snowy land) --------------------------------------
const S1 = {
  deep: hex('#123058'), water: hex('#163862'), wave: hex('#22507e'), crest: hex('#3a6c9c'), foam: hex('#86b6dc'),
  shadow: hex('#0c2442'),
  ice: hex('#c4d8ea'), iceL: hex('#dceaf6'), iceD: hex('#a6bfd8'), crack: hex('#86a2c2'), rim: hex('#f6fbff'),
  snow: hex('#e2e9f1'), snowL: hex('#f2f6fa'), snowD: hex('#c8d2de'), rock: hex('#6c7484'), beach: hex('#98a6b8'),
};
function water(t, seed, P) {
  t.fill((x, y) => {
    let c = hash(x >> 1, y >> 1, seed) > 0.85 ? P.deep : P.water;
    const s = hash((x + 16 - (y >> 1)) >> 2, y >> 1, seed + 7);   // short slanted wave strokes
    if ((y & 1) === 0 && s > 0.9) c = P.wave;
    if ((y & 1) === 0 && s > 0.985) c = P.crest;
    return c;
  });
}
function stage1(cv) {
  terrainSet(cv, 0, 100, 1.1,                         // A: ice floes
    (x, y, d, alt) => {
      let c = speckle(x, y, 110 + alt, S1.ice, S1.iceL, S1.iceD, 0.07);
      if (hash(x >> 1, y, 120 + alt) > 0.97) c = S1.crack;
      if (d < 0.2) c = S1.iceD;
      return c;
    },
    () => S1.rim,
    (x, y, d) => (d > -0.05 ? S1.shadow : hash(x, y, 130) > 0.6 ? S1.foam : null));
  terrainSet(cv, 16, 200, 0.9,                        // B: snowy land
    (x, y, d, alt) => {
      let c = speckle(x, y, 210 + alt, S1.snow, S1.snowL, S1.snowD, 0.08);
      if (hash(x, y, 220 + alt) > 0.992) c = S1.rock;
      if (d < 0.2) c = S1.snowD;
      return c;
    },
    () => S1.beach,
    (x, y, d) => (d > -0.06 ? S1.iceD : null));
  for (let i = 0; i < 4; i++) water(tileAt(cv, 32 + i), 300 + i, S1);
}

// ---- stage 2: the fjord (dark river, rock, snow on the heights) ---------------------------------
const S2 = {
  deep: hex('#0e2a36'), water: hex('#113440'), wave: hex('#1c4a58'), crest: hex('#2e6676'), foam: hex('#8cbcc8'),
  shadow: hex('#081c24'),
  rock: hex('#57555f'), rockL: hex('#6a6874'), rockD: hex('#44424c'), rockDD: hex('#302e38'), wet: hex('#26242d'),
  snow: hex('#d8e0ea'), snowL: hex('#e8eef4'), snowD: hex('#bcc6d4'), snowDD: hex('#9aa4b6'),
};
function stage2(cv) {
  terrainSet(cv, 0, 400, 1.1,                         // A: rock
    (x, y, d, alt) => {
      let c = speckle(x, y, 410 + alt, S2.rock, S2.rockL, S2.rockD, 0.12);
      if (hash((x + y) >> 2, (x - y) >> 1, 420 + alt) > 0.93) c = S2.rockDD;   // short cracks
      if (d < 0.2) c = S2.rockD;
      return c;
    },
    () => S2.wet,
    (x, y, d) => (d > -0.05 ? S2.shadow : hash(x, y, 440) > 0.55 ? S2.foam : null));
  terrainSet(cv, 16, 500, 0.9,                        // B: snow on the heights
    (x, y, d, alt) => {
      let c = speckle(x, y, 510 + alt, S2.snow, S2.snowL, S2.snowD, 0.08);
      if (hash(x, y, 520 + alt) > 0.99) c = S2.rockD;
      if (d < 0.22) c = S2.snowDD;
      return c;
    },
    () => S2.rockL,
    (x, y, d) => (d > -0.06 ? S2.rockDD : null));
  for (let i = 0; i < 4; i++) water(tileAt(cv, 32 + i), 600 + i, S2);
}

// ---- stage 3: the fortress (snow field, steel plates, armoured walls) ---------------------------
const S3 = {
  snow: hex('#cdd6e0'), snowL: hex('#dde4ec'), snowD: hex('#b8c3d0'),
  plate: hex('#5c6676'), plateL: hex('#6c7788'), plateD: hex('#4c5464'), seam: hex('#353b47'), rivet: hex('#a0acbc'),
  hazard: hex('#d8a830'), hazardD: hex('#2a2a30'), shadow: hex('#97a2b2'), rim: hex('#8c98aa'),
  wall: hex('#2f3540'), wallL: hex('#3b434f'), wallD: hex('#242930'), light: hex('#ffb040'), edge: hex('#5a6472'),
};
const hazard = (x, y) => (((x + y) >> 1) & 1 ? S3.hazard : S3.hazardD);
function stage3(cv) {
  terrainSet(cv, 0, 700, 0,                           // A: steel plates
    (x, y, d, alt) => {
      const px = x & 7, py = y & 7;
      let c = S3.plate;
      if (px === 7 || py === 7) c = S3.seam;
      else if (px === 0 || py === 0) c = S3.plateL;
      else if (px === 6 || py === 6) c = S3.plateD;
      if (px === 2 && py === 2) c = S3.rivet;
      if (alt && ((x >> 3) + (y >> 3)) % 2 === 0 && px > 1 && px < 6 && py > 1 && py < 6) c = S3.plateD;
      if (d < 0.18) c = S3.plateD;
      return c;
    },
    () => S3.rim,
    (x, y, d) => (d > -0.06 ? S3.shadow : null));
  terrainSet(cv, 16, 800, 0,                          // B: armoured walls
    (x, y, d, alt) => {
      let c = S3.wall;
      if ((y & 7) === 0) c = S3.wallD;
      if (((x + (y >> 3) * 4) & 15) === 0) c = S3.wallD;
      if ((y & 7) === 1) c = S3.wallL;
      if (alt && (x & 7) === 3 && (y & 7) === 4) c = S3.light;
      if (d < 0.2) c = hazard(x, y);
      return c;
    },
    () => S3.edge,
    (x, y, d) => (d > -0.07 ? S3.seam : null));
  for (let i = 0; i < 4; i++) tileAt(cv, 32 + i).fill((x, y) => speckle(x, y, 900 + i, S3.snow, S3.snowL, S3.snowD, 0.07));
}

// ---- decorations (16x16, drawn centred on a corner of the map) ----------------------------------
function pine(t, cx, cy, dark, light, snow) {
  t.disc(cx, cy, 6, dark);
  t.disc(cx - 0.5, cy - 0.5, 4, light);
  t.disc(cx - 1, cy - 1, 2, snow);
  t.set(cx - 4, cy + 1, snow);
  t.set(cx + 2, cy - 4, snow);
  t.set(cx + 3, cy + 2, snow);
  t.outline(OUT);
}
function house(t, roof, roofD, wall) {
  t.rect(3, 3, 10, 11, OUT);
  t.rect(4, 4, 8, 9, wall);
  t.rect(4, 4, 4, 9, roof);                         // roof seen from above: two halves
  t.rect(8, 4, 4, 9, roofD);
  t.rect(4, 4, 8, 1, mix(roof, hex('#ffffff'), 0.3));
  t.rect(9, 6, 2, 2, hex('#e8ecf0'));               // snow patch
  t.rect(5, 10, 2, 2, hex('#30343c'));              // chimney
}
function boulder(t, c, l, d) {
  t.ell(8, 9, 5, 4, d);
  t.ell(7.5, 8.5, 4, 3, c);
  t.ell(6.5, 7.5, 2, 1.5, l);
  t.outline(OUT);
}
function decorations(cv, stage) {
  const d = (i) => tileAt(cv, 36 + i);
  if (stage === 1) {
    pine(d(0), 8, 8, hex('#1c3a30'), hex('#2e5846'), hex('#e6eef4'));
    house(d(1), hex('#b0442e'), hex('#842e20'), hex('#c8b090'));
    house(d(2), hex('#c89a38'), hex('#9a7024'), hex('#c8b090'));
    boulder(d(3), S1.rock, hex('#808898'), hex('#454c5a'));
    d(4).ell(8, 9, 6, 4, S1.wave); d(4).ell(8, 9, 5, 3, S1.water);                                              // mooring posts
    for (const [px, py] of [[5, 7], [9, 6], [7, 10]]) { d(4).rect(px - 1, py - 1, 4, 4, OUT); d(4).rect(px, py, 2, 2, hex('#6a4c30')); d(4).set(px, py, hex('#8a6a48')); }
    d(5).ell(8, 8, 3, 6, OUT); d(5).ell(8, 8, 2, 5, hex('#8a6040')); d(5).rect(7, 6, 2, 3, hex('#e0e0e0')); // boat
    d(6).fill((x, y) => (x >= 4 && x <= 11 ? ((y & 3) === 0 ? hex('#4a3420') : x === 4 || x === 11 ? hex('#5a4028') : hex('#7a5a38')) : null)); // jetty
    d(7).disc(8, 8, 6, OUT); d(7).disc(8, 8, 5, hex('#8a909c')); d(7).disc(7, 7, 3, hex('#a8aeb8')); d(7).disc(8, 8, 1, hex('#5a606c')); // tank
    d(8).poly([[3, 9], [7, 3], [13, 6], [12, 12], [6, 13]], S1.iceL); d(8).poly([[7, 9], [12, 7], [12, 12], [6, 13]], S1.iceD); d(8).outline(S1.shadow);
    d(9).rect(6, 6, 4, 4, hex('#d0a030')); d(9).line(8, 8, 8, 1, hex('#e0b840'), 2); d(9).outline(OUT); // crane
  } else if (stage === 2) {
    pine(d(0), 8, 8, hex('#183428'), hex('#27503e'), hex('#d8e2ec'));
    pine(d(1), 7, 9, hex('#183428'), hex('#22483a'), hex('#c8d2de'));
    boulder(d(2), S2.rock, S2.rockL, S2.rockDD);
    house(d(3), hex('#5a4a3a'), hex('#40342a'), hex('#9a8a70'));
    d(4).fill((x, y) => {                                                                                                // foam
      const r = Math.hypot(x + 0.5 - 8, (y + 0.5 - 8) * 1.3) / 7.5;
      return r < 1 && hash(x, y, 4401) > 0.3 + r * 0.6 ? (hash(x, y, 4402) > 0.5 ? S2.foam : hex('#d8f0f8')) : null;
    });
    d(5).disc(8, 8, 2, OUT); d(5).line(8, 8, 3, 3, hex('#8a8f9a')); d(5).line(8, 8, 13, 3, hex('#8a8f9a')); d(5).line(8, 8, 8, 14, hex('#8a8f9a')); d(5).set(8, 8, hex('#ff4030')); // mast
    for (let i = 0; i < 3; i++) {                                                                                       // log pile
      const y = 4 + i * 3;
      d(6).rect(3, y, 10, 3, OUT); d(6).rect(4, y + 1, 8, 1, hex('#6a4a30')); d(6).set(4, y + 1, hex('#a08060')); d(6).set(11, y + 1, hex('#a08060'));
    }
    boulder(d(7), S2.snowD, S2.snow, S2.rockD);
    d(8).fill((x, y) => ((x - y + 32) % 6 < 2 && Math.abs(x - 8) < 6 && Math.abs(y - 8) < 6 ? S2.rockDD : null));         // scree
    d(9).ell(8, 8, 6, 4, S2.deep); d(9).ell(8, 8, 4, 2, S2.water);                                                       // hole in the ice
  } else {
    d(0).rect(3, 3, 10, 10, OUT); d(0).rect(4, 4, 8, 8, S3.plateD); for (let y = 5; y < 12; y += 2) d(0).rect(5, y, 6, 1, S3.seam); // vent
    d(1).rect(4, 5, 8, 6, OUT); d(1).rect(5, 6, 6, 4, S3.plateL); d(1).rect(6, 7, 4, 1, hex('#e8d8a0')); d(1).rect(6, 8, 4, 1, hex('#b8a878')); // floodlight
    d(2).rect(2, 3, 7, 7, OUT); d(2).rect(3, 4, 5, 5, hex('#8a6a3a')); d(2).rect(7, 7, 7, 7, OUT); d(2).rect(8, 8, 5, 5, hex('#9a7a48')); // crates
    d(3).rect(0, 6, 16, 5, OUT); d(3).rect(0, 7, 16, 3, hex('#7a8494')); d(3).rect(0, 7, 16, 1, hex('#a0aab8'));          // pipe
    d(4).disc(8, 8, 6, OUT); d(4).disc(8, 8, 5, hex('#c8d0dc')); d(4).disc(9, 9, 3, hex('#9aa4b4')); d(4).set(8, 8, OUT); // dish
    d(5).disc(8, 8, 7, OUT); d(5).disc(8, 8, 6, S3.wallL); d(5).disc(7, 7, 3, hex('#56606e')); d(5).rect(5, 8, 6, 1, OUT); // dome
    d(6).fill((x, y) => (y >= 5 && y <= 10 ? hazard(x, y) : null));                                                    // stripes
    d(7).ell(8, 9, 6, 3, S3.snowL); d(7).ell(9, 10, 4, 2, S3.snow);                                                    // drift
    d(8).rect(0, 7, 16, 2, hex('#7a8494')); d(8).rect(7, 0, 2, 16, hex('#7a8494')); d(8).rect(6, 6, 4, 4, S3.seam);      // pipe cross
    d(9).rect(4, 4, 8, 8, OUT); d(9).rect(5, 5, 6, 6, hex('#6a4a2a')); d(9).line(5, 5, 10, 10, hex('#8a6a3a')); d(9).line(10, 5, 5, 10, hex('#8a6a3a')); // hatch
  }
}

function tilesheet(stage) {
  const cv = new Canvas(128, 128);
  [stage1, stage2, stage3][stage - 1](cv);
  decorations(cv, stage);
  return cv;
}

// ================================================================== sprites.png

// the player's ship "Moewe": white, orange wing tips, blue canopy
const PL = {
  white: hex('#f2f5f9'), light: hex('#c8d0dc'), mid: hex('#909cb0'), dark: hex('#566074'),
  glass: hex('#2e6cc8'), glassL: hex('#9ad8ff'), orange: hex('#f07c2c'),
};
// bank -2 .. 2 (negative = rolling left: that wing looks shorter and darker)
function ship(t, bank) {
  const cx = 12;
  const wing = (side) => {
    const k = 1 - Math.max(0, -side * bank) * 0.2;
    const dark = side * bank < 0;
    const tip = cx + side * 11 * k;
    t.poly([[cx + side * 1.5, 8], [tip, 14], [tip, 16.5], [cx + side * 7 * k, 16], [cx + side * 2, 15]], (x, y) => {
      if (Math.abs(x + 0.5 - tip) < 2.2 && y >= 13) return PL.orange;
      const front = y < 11 + Math.abs(x + 0.5 - cx) * 0.35;
      return dark ? (front ? PL.mid : PL.dark) : front ? PL.white : PL.light;
    });
  };
  wing(-1);
  wing(1);
  t.poly([[cx - 1, 18], [cx - 5.5, 22.5], [cx - 1, 21.5]], bank < 0 ? PL.dark : PL.light);   // tail
  t.poly([[cx + 1, 18], [cx + 5.5, 22.5], [cx + 1, 21.5]], bank > 0 ? PL.dark : PL.light);
  const fx = cx + bank * 0.35;
  t.ell(fx, 12.5, 2.6, 10.5, (x, y, dx) => (dx < -0.3 ? PL.white : dx > 0.4 ? PL.mid : PL.light));
  t.ell(fx, 8.5, 1.5, 3, (x, y, dx, dy) => (dy < -0.2 && dx < 0.3 ? PL.glassL : PL.glass));
  t.rect(Math.round(fx - 1), 2, 2, 1, PL.orange);
  t.outline(OUT);
}
function flame(t, f) {      // engine flame (additive), two frames
  const len = f ? 11 : 8;
  t.ell(4, len / 2, 2.3, len / 2, (x, y, dx, dy) => (dy < -0.3 && Math.abs(dx) < 0.6 ? hex('#fff8d0') : dy < 0.3 ? hex('#ffa830') : hex('#a03010')));
}
function needle(t) {        // player shot (additive)
  t.ell(3, 8, 2.6, 7.8, (x, y, dx, dy) => (Math.abs(dx) < 0.45 ? (dy < 0.4 ? hex('#ffffff') : hex('#a8f0ff')) : hex('#2a80c8')));
}
function orb(t, f) {        // homing missile (additive)
  t.disc(4, 4, 3.8, hex('#2a7030'));
  t.disc(4, 4, 2.8, hex('#60e060'));
  t.disc(f ? 3.5 : 4.5, f ? 3.5 : 4, 1.4, hex('#f0ffc0'));
}
function hitbox(t) {
  t.disc(3, 3, 3, hex('#ff3040'));
  t.disc(3, 3, 1.6, hex('#ffffff'));
}
function muzzle(t) {        // additive flash
  for (let y = 0; y < 12; y++) for (let x = 0; x < 12; x++) {
    const dx = Math.abs(x + 0.5 - 6), dy = Math.abs(y + 0.5 - 6);
    const s = Math.min(dx * 3 + dy, dx + dy * 3, (dx + dy) * 1.4);
    if (s < 3) t.set(x, y, hex('#ffffff'));
    else if (s < 6) t.set(x, y, hex('#90e0ff'));
    else if (s < 8) t.set(x, y, hex('#2a6aa0'));
  }
}
function capsule(t, base, light, dark, label, font) {
  t.ell(8, 8, 7, 6, (x, y, dx, dy) => (dy < -0.45 ? light : dy > 0.5 ? dark : base));
  t.rect(4, 4, 3, 1, hex('#ffffff'));
  t.outline(OUT);
  const w = textWidth(label, font);
  text(t, label, Math.round(8 - w / 2), font === MINI ? 6 : 5, hex('#ffffff'), dark, font);
}
function sparkItem(t, f) {  // score medal, spinning (3 frames)
  const rx = [3.6, 2.3, 0.9][f];
  t.poly([[4 - rx, 4], [4, 0.4], [4 + rx, 4], [4, 7.6]], (x) => (x + 0.5 < 4 ? hex('#fff4a0') : hex('#e0a020')));
  t.set(4, 2, hex('#ffffff'));
  t.outline(hex('#5a3008'));
}

// the iron swarm: gunmetal with red eyes and orange lights
const M = {
  dark: hex('#2a2e3a'), mid: hex('#464c5e'), light: hex('#6a7290'), hi: hex('#9ca6c0'),
  red: hex('#ff3a24'), redL: hex('#ffb0a0'), redD: hex('#901810'), glow: hex('#ffd060'), orange: hex('#ff8a2a'),
  olive: hex('#5a6248'), oliveL: hex('#7a8460'), oliveD: hex('#3c4230'), yellow: hex('#e8c040'),
};
const shade = (dx, dy) => (dx + dy < -0.5 ? M.hi : dx + dy > 0.6 ? M.dark : M.mid);
function drone(t, f) {
  for (let k = 0; k < 3; k++) {
    const a = ((k * 120 + f * 60 - 90) * Math.PI) / 180;
    t.line(8, 8, 8 + Math.cos(a) * 6.5, 8 + Math.sin(a) * 6.5, M.light, 2);
  }
  t.disc(8, 8, 4.5, (x, y, dx, dy) => shade(dx, dy));
  t.disc(8, 8.5, 1.8, M.red);
  t.set(7, 7, M.redL);
  t.outline(OUT);
}
function diver(t, f) {      // dart that dives at the player (nose down)
  t.poly([[8, 15.5], [14.5, 3], [10, 6], [8, 1], [6, 6], [1.5, 3]], (x, y) => (x < 7 ? (y < 8 ? M.hi : M.light) : x > 8 ? M.mid : M.light));
  t.line(8, 4, 8, 11, M.dark);
  t.disc(8, 10.5, 1.4, M.red);
  t.rect(7, 0, 2, f ? 2 : 1, M.glow);
  t.outline(OUT);
}
function spinner(t, f) {    // cog with eight teeth, four frames cover 45 degrees
  const rot = (f * Math.PI) / 16;
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = x + 0.5 - 8, dy = y + 0.5 - 8;
    const r = Math.hypot(dx, dy);
    const tooth = Math.cos((Math.atan2(dy, dx) - rot) * 8) > 0.1;
    if (r > (tooth ? 7.4 : 5.6)) continue;
    let c = dx + dy < -2.5 ? M.hi : dx + dy > 3 ? M.dark : M.light;
    if (r < 3.4) c = M.dark;
    if (r < 2.3) c = M.red;
    t.set(x, y, c);
  }
  t.set(7, 7, M.redL);
  t.outline(OUT);
}
function turretHead(t, k) { // frame k: barrel at k * 45 degrees (0 = right, 2 = down)
  const a = (k * Math.PI) / 4, ca = Math.cos(a), sa = Math.sin(a);
  t.line(8 + ca * 2, 8 + sa * 2, 8 + ca * 6.5, 8 + sa * 6.5, M.dark, 3);
  t.line(8 + ca * 3, 8 + sa * 3, 8 + ca * 6.5, 8 + sa * 6.5, M.hi);
  t.disc(8, 8, 4, (x, y, dx, dy) => (dx + dy < -0.5 ? M.oliveL : dx + dy > 0.5 ? M.oliveD : M.olive));
  t.disc(8, 8, 1.3, M.orange);
  t.outline(OUT);
}
function gunship(t, f) {
  t.poly([[16, 9], [31.5, 16], [31.5, 20], [16, 17], [0.5, 20], [0.5, 16]], (x, y) => (y < 15 ? M.light : M.mid));
  [8, 24].forEach((ex) => {
    t.ell(ex, 16, 2.6, 8, (x, y, dx) => (dx < 0 ? M.mid : M.dark));
    if (f) t.line(ex - 4, 25, ex + 4, 25, M.hi);
    else t.line(ex - 3, 23, ex + 3, 27, M.hi);
    t.rect(ex - 1, 7, 2, f ? 2 : 1, M.glow);
  });
  t.ell(16, 16, 4, 14, (x, y, dx) => (dx < -0.3 ? M.hi : dx > 0.4 ? M.mid : M.light));
  t.poly([[16, 3], [22, 0.5], [22, 4], [16, 6.5], [10, 4], [10, 0.5]], M.mid);
  t.ell(16, 23, 2, 3, M.red);
  t.set(15, 22, M.redL);
  t.rect(12, 27, 1, 4, M.dark);
  t.rect(19, 27, 1, 4, M.dark);
  t.outline(OUT);
}
function carrier(t, f) {    // armoured supply pod, lights blink
  const pts = [];
  for (let i = 0; i < 6; i++) {
    const a = (i * Math.PI) / 3 + Math.PI / 6;
    pts.push([12 + Math.cos(a) * 11, 12 + Math.sin(a) * 11]);
  }
  t.poly(pts, (x, y) => shade((x - 12) / 8, (y - 12) / 8));
  t.rect(7, 7, 10, 10, M.dark);
  t.fill((x, y) => (x >= 8 && x <= 15 && y >= 8 && y <= 15 ? ((x + y) & 2 ? M.yellow : M.dark) : null));
  t.rect(10, 10, 4, 4, f ? M.glow : M.orange);
  [[12, 2], [3, 17], [21, 17]].forEach(([x, y]) => t.rect(x - 1, y - 1, 2, 2, f ? M.red : M.redD));
  t.outline(OUT);
}
function cruiser(t) {       // warship in the water, bow down; turrets are drawn on top by the game
  const hull = [[8, 2], [24, 2], [28, 8], [28, 44], [22, 58], [16, 63], [10, 58], [4, 44], [4, 8]];
  t.poly(hull, (x) => (x < 9 ? M.hi : x > 23 ? M.dark : M.light));
  t.poly([[9, 6], [23, 6], [24, 44], [16, 57], [8, 44]], M.mid);
  t.rect(11, 22, 10, 14, M.light);                     // bridge
  t.rect(11, 22, 10, 2, M.hi);
  t.rect(12, 33, 8, 2, hex('#a8d8ff'));               // windows towards the bow
  t.rect(14, 26, 4, 4, M.dark);                       // funnel
  t.rect(15, 27, 2, 2, hex('#1a1a20'));
  [[16, 14], [16, 46]].forEach(([x, y]) => t.disc(x, y, 4.5, M.dark));   // turret rings
  t.line(16, 56, 16, 61, M.hi);
  t.outline(OUT);
}
function pad(t) {           // base plate of a ground turret
  const pts = [];
  for (let i = 0; i < 8; i++) {
    const a = (i * Math.PI) / 4 + Math.PI / 8;
    pts.push([8 + Math.cos(a) * 7.8, 8 + Math.sin(a) * 7.8]);
  }
  t.poly(pts, (x, y) => (x + y < 11 ? M.light : x + y > 19 ? M.dark : M.mid));
  [[3, 3], [12, 3], [3, 12], [12, 12]].forEach(([x, y]) => t.set(x, y, M.hi));
  t.disc(8, 8, 4.5, M.dark);
}
function tank(t, horiz) {   // body only (the head is a turret head on top)
  const body = (x, y) => {
    const a = horiz ? y : x, b = horiz ? x : y;      // a across, b along the driving direction
    if (a < 2 || a > 13 || b < 1 || b > 14) return null;
    if (a < 4 || a > 11) return b % 3 === 0 ? M.oliveD : OUT;   // tracks
    if (b < 2 || b > 13) return M.oliveD;
    return a < 6 ? M.oliveL : a > 9 ? M.oliveD : M.olive;
  };
  t.fill(body);
}
function crate(t) {
  t.rect(2, 2, 12, 12, OUT);
  t.rect(3, 3, 10, 10, hex('#8a6a3a'));
  t.rect(3, 3, 10, 1, hex('#b08a50'));
  t.rect(3, 7, 10, 2, M.orange);
  t.rect(7, 3, 2, 10, M.orange);
  t.rect(7, 7, 2, 2, hex('#ffe0a0'));
}
function crater(t) {
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const d = Math.hypot(x + 0.5 - 8, y + 0.5 - 8) / 7 + (vnoise(x, y, 3, 77) - 0.5) * 0.5;
    if (d > 1) continue;
    t.set(x, y, d < 0.45 ? hex('#1c1814') : d < 0.75 ? hex('#302820') : hex('#4a4038'));
  }
}
function wreck(t) {
  crater(t);
  t.line(4, 5, 10, 9, M.dark, 2);
  t.line(11, 4, 7, 12, M.mid, 2);
  t.set(9, 8, M.orange);
  t.set(5, 11, M.redD);
}
// fireball: frame f of n, drawn additively (dark colours add little)
function explosion(t, f, size, seed) {
  const R = size / 2;
  const radius = R * [0.5, 0.78, 0.95, 1][f];
  const heatK = [1.5, 1.15, 0.8, 0.45][f];
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const d = Math.hypot(x + 0.5 - R, y + 0.5 - R) / radius;
    const n = vnoise(x, y, size / 6, seed + f);
    if (d + (n - 0.5) * 0.6 > 1) continue;
    if (f === 3 && n < 0.45) continue;
    const heat = (1 - d) * heatK + (n - 0.5) * 0.4;
    const c = heat > 0.85 ? hex('#fff8d0') : heat > 0.6 ? hex('#ffd040') : heat > 0.38 ? hex('#ff8a20') : heat > 0.18 ? hex('#c03810') : hex('#581408');
    t.set(x, y, c);
  }
}
function smoke(t, f) {      // grey puff (drawn half transparent)
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const d = Math.hypot(x + 0.5 - 8, y + 0.5 - 8) / (f ? 7.5 : 5.5) + (vnoise(x, y, 4, 88 + f) - 0.5) * 0.6;
    if (d > 1) continue;
    t.set(x, y, d < 0.4 ? hex('#9a9faa') : d < 0.75 ? hex('#7a7f89') : hex('#5c606a'));
  }
}
function bullet(t, ring, core) {
  t.disc(4, 4, 3, ring);
  t.disc(3.6, 3.6, 1.5, core);
  t.outline(hex('#280c14'));
}
function rice(t) {          // long bullet, turned along its direction by the game
  t.ell(4, 4, 2.4, 3.6, (x, y, dx, dy) => (Math.abs(dx) < 0.45 && Math.abs(dy) < 0.6 ? hex('#ffffff') : hex('#ff3868')));
  t.outline(hex('#300818'));
}
function bigBullet(t, ring, core) {
  t.disc(8, 8, 6.5, ring);
  t.disc(8, 8, 4.5, mix(ring, core, 0.5));
  t.disc(7, 7, 2.6, core);
  t.outline(hex('#280c14'));
}
function radial(t, size, f) {   // grey radial gradient (additive light), f(d) -> 0..1
  const r = size / 2;
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const d = Math.hypot(x + 0.5 - r, y + 0.5 - r) / r;
    if (d >= 1) continue;
    const v = Math.round(f(d) * 31) * 8;
    if (v > 0) t.set(x, y, grey(Math.min(255, v)));
  }
}
function lifeIcon(t) {
  t.poly([[5, 0.5], [9.5, 6], [9.5, 8], [5, 6.5], [0.5, 8], [0.5, 6]], (x) => (x < 5 ? PL.white : PL.light));
  t.rect(5, 7, 1, 2, PL.orange);
  t.set(5, 2, PL.glass);
}
function bombIcon(t) {
  t.disc(5, 6, 3.5, (x, y, dx, dy) => (dx + dy < -0.4 ? hex('#ffc080') : hex('#e06020')));
  t.rect(4, 0, 3, 2, M.light);
  t.set(3, 4, hex('#ffffff'));
}
function digitCell(t, ch) {
  text(t, ch, 0, 1, (gx, gy) => (gy < 3 ? hex('#ffffff') : hex('#c8dcff')), hex('#0a0c18'));
}

function spritesheet() {
  const cv = new Canvas(256, 256);
  note('sprites.png (256x256): Spieler, Gegner, Geschosse, Gegenstaende, Explosionen, Anzeige. Mehrere Bilder liegen nebeneinander (_N Stueck, je _W breit).');
  put(cv, 'S_PLAYER', 0, 0, 24, 24, 5, (t, i) => ship(t, i - 2));
  put(cv, 'S_FLAME', 120, 0, 8, 12, 2, flame);
  put(cv, 'S_NEEDLE', 136, 0, 6, 16, 1, needle);
  put(cv, 'S_ORB', 144, 0, 8, 8, 2, orb);
  put(cv, 'S_HITBOX', 160, 0, 6, 6, 1, hitbox);
  put(cv, 'S_MUZZLE', 168, 0, 12, 12, 1, muzzle);
  put(cv, 'S_ITEM_P', 184, 0, 16, 16, 1, (t) => capsule(t, hex('#d83a2a'), hex('#ff9a80'), hex('#801810'), 'P', FONT));
  put(cv, 'S_ITEM_B', 200, 0, 16, 16, 1, (t) => capsule(t, hex('#2a6ad8'), hex('#90c0ff'), hex('#102a80'), 'B', FONT));
  put(cv, 'S_ITEM_1UP', 216, 0, 16, 16, 1, (t) => capsule(t, hex('#2aa84a'), hex('#a0f0a8'), hex('#0e5020'), '1UP', MINI));
  put(cv, 'S_SPARK', 232, 0, 8, 8, 3, sparkItem);
  put(cv, 'S_DRONE', 0, 24, 16, 16, 2, drone);
  put(cv, 'S_DIVER', 32, 24, 16, 16, 2, diver);
  put(cv, 'S_SPINNER', 64, 24, 16, 16, 4, spinner);
  put(cv, 'S_HEAD', 128, 24, 16, 16, 8, turretHead);
  put(cv, 'S_PAD', 0, 40, 16, 16, 1, pad);
  put(cv, 'S_TANK', 16, 40, 16, 16, 2, (t, i) => tank(t, i));
  put(cv, 'S_CRATE', 48, 40, 16, 16, 1, crate);
  put(cv, 'S_CRATER', 64, 40, 16, 16, 1, crater);
  put(cv, 'S_WRECK', 80, 40, 16, 16, 1, wreck);
  put(cv, 'S_BOOM', 96, 40, 16, 16, 4, (t, i) => explosion(t, i, 16, 40));
  put(cv, 'S_SMOKE', 160, 40, 16, 16, 2, smoke);
  put(cv, 'S_BULLET', 192, 40, 8, 8, 3, (t, i) => bullet(t, [hex('#ff8030'), hex('#ff4aa8'), hex('#40d0ff')][i], [hex('#fff4d0'), hex('#ffe0f0'), hex('#eaffff')][i]));
  put(cv, 'S_RICE', 216, 40, 8, 8, 1, rice);
  put(cv, 'S_BIG', 224, 40, 16, 16, 2, (t, i) => bigBullet(t, [hex('#ff7020'), hex('#a050ff')][i], [hex('#fff0c0'), hex('#f0e0ff')][i]));
  put(cv, 'S_CARRIER', 0, 56, 24, 24, 2, carrier);
  put(cv, 'S_GUNSHIP', 48, 56, 32, 32, 2, gunship);
  put(cv, 'S_BLAST', 112, 56, 32, 32, 4, (t, i) => explosion(t, i, 32, 60));
  put(cv, 'S_CRUISER', 0, 88, 32, 64, 1, cruiser);
  put(cv, 'S_GLOW', 32, 88, 32, 32, 1, (t) => radial(t, 32, (d) => Math.pow(1 - d, 2)));
  put(cv, 'S_RING', 64, 88, 32, 32, 1, (t) => radial(t, 32, (d) => Math.max(0, 1 - Math.abs(d - 0.82) * 7)));
  put(cv, 'S_DIGIT', 96, 88, 6, 9, 10, (t, i) => digitCell(t, String(i)));
  put(cv, 'S_LIFE', 160, 88, 10, 10, 1, lifeIcon);
  put(cv, 'S_BOMB', 170, 88, 10, 10, 1, bombIcon);
  put(cv, 'S_PIP', 180, 88, 8, 6, 2, (t, i) => {
    t.rect(0, 0, 8, 6, OUT);
    t.rect(1, 1, 6, 4, i ? hex('#2a3448') : hex('#40d8ff'));
    if (!i) t.rect(1, 1, 6, 1, hex('#d0f8ff'));
  });
  return cv;
}

// ================================================================== bosses

const BS = {
  red: hex('#a82a22'), redL: hex('#d04a3a'), redD: hex('#6e1a16'), deck: hex('#3a3e48'), deckL: hex('#4a4f5a'),
  white: hex('#e4e8ee'), whiteD: hex('#a8b0bc'), window: hex('#203040'), glass: hex('#80c8f0'),
  core: hex('#ff5020'), coreL: hex('#ffd080'), coreD: hex('#801808'),
};
function barrels(t, cx, cy, len, n, gap, th, c) {
  for (let i = 0; i < n; i++) {
    const x = cx + (i - (n - 1) / 2) * gap;
    t.line(x, cy, x, cy + len, OUT, th + 2);
  }
  for (let i = 0; i < n; i++) {
    const x = cx + (i - (n - 1) / 2) * gap;
    t.line(x, cy, x, cy + len, c, th);
  }
}
function hatch(t, open, size, ring, plate, plateD) {
  const r = size / 2;
  t.disc(r, r, r - 0.5, ring);
  t.disc(r, r, r - 3, OUT);
  if (open) {
    radialColour(t, r, r - 4, [BS.coreL, BS.core, BS.coreD]);
    t.disc(r - 2, r - 2, 1.5, hex('#ffffff'));
  } else {
    t.disc(r, r, r - 4, (x, y, dx, dy) => (dx + dy < -0.3 ? plate : plateD));
    t.line(4, r, size - 4, r, OUT);
    t.line(r, 4, r, size - 4, OUT);
  }
}
function radialColour(t, c, rad, cols) {
  t.disc(c, c, rad, (x, y, dx, dy) => {
    const d = Math.hypot(dx, dy);
    return cols[Math.min(cols.length - 1, Math.floor(d * cols.length))];
  });
}

function boss1() {          // EISBRECHER: armoured icebreaker
  const cv = new Canvas(128, 128);
  note('boss1.png (128x128): EISBRECHER. Rumpf, Geschuetzturm (Rohre zeigen nach unten), Ringkanone, Luke zu/offen');
  put(cv, 'B1_HULL', 0, 0, 64, 120, 1, (t) => {
    const hull = [[10, 2], [54, 2], [61, 10], [61, 82], [53, 104], [32, 119], [11, 104], [3, 82], [3, 10]];
    t.poly(hull, (x, y) => (y > 96 ? (x < 32 ? hex('#c8ccd4') : hex('#8a909c')) : x < 9 ? BS.redL : x > 54 ? BS.redD : BS.red));
    const deck = [[10, 8], [54, 8], [56, 80], [49, 99], [32, 110], [15, 99], [8, 80]];
    t.poly(deck, (x, y) => ((y & 7) === 0 ? BS.deck : BS.deckL));
    t.rect(14, 38, 36, 18, BS.whiteD);                 // bridge
    t.rect(14, 38, 36, 15, BS.white);
    for (let x = 16; x < 48; x += 4) t.rect(x, 51, 2, 3, BS.glass);
    t.rect(27, 41, 10, 6, BS.whiteD);                  // funnel
    t.rect(29, 42, 6, 4, hex('#202228'));
    [[32, 22, 15], [32, 70, 15], [20, 90, 10], [44, 90, 10]].forEach(([x, y, r]) => t.disc(x, y, r, BS.deck));
    t.line(32, 104, 32, 114, hex('#e0e4ea'));
    for (let y = 12; y < 80; y += 10) { t.set(5, y, hex('#ffffff')); t.set(58, y, hex('#ffffff')); }
    t.outline(OUT);
  });
  put(cv, 'B1_TURRET', 64, 0, 24, 24, 1, (t) => {
    barrels(t, 12, 12, 11, 2, 5, 2, BS.whiteD);
    t.disc(12, 11, 8, (x, y, dx, dy) => (dx + dy < -0.4 ? BS.white : dx + dy > 0.6 ? hex('#6a707c') : BS.whiteD));
    t.disc(12, 11, 3, BS.red);
    t.outline(OUT);
  });
  put(cv, 'B1_TURRET_DEAD', 88, 0, 24, 24, 1, (t) => {
    t.disc(12, 12, 9, hex('#2a2420'));
    t.disc(12, 12, 5, hex('#151210'));
    t.line(6, 8, 16, 14, hex('#5a5a62'), 2);
    t.set(14, 9, M.orange);
  });
  put(cv, 'B1_RING', 64, 24, 32, 32, 1, (t) => {
    t.disc(16, 16, 15, (x, y, dx, dy) => (dx + dy < -0.4 ? BS.white : dx + dy > 0.6 ? hex('#6a707c') : BS.whiteD));
    for (let i = 0; i < 8; i++) {
      const a = (i * Math.PI) / 4;
      t.disc(16 + Math.cos(a) * 10, 16 + Math.sin(a) * 10, 2.2, OUT);
    }
    t.disc(16, 16, 5, BS.red);
    t.disc(15, 15, 2, BS.redL);
    t.outline(OUT);
  });
  put(cv, 'B1_HATCH', 64, 56, 32, 32, 2, (t, i) => hatch(t, i, 32, BS.whiteD, hex('#7a808c'), hex('#5a606c')));
  return cv;
}

function boss2() {          // STURMVOGEL: huge flying wing
  const cv = new Canvas(128, 128);
  note('boss2.png (128x128): STURMVOGEL. Nurfluegler (Spitze unten), Waffengondel heil/zerstoert, Auge zu/offen');
  put(cv, 'B2_BODY', 0, 0, 128, 64, 1, (t) => {
    const wing = [[64, 63], [127, 24], [125, 16], [98, 12], [64, 3], [30, 12], [3, 16], [1, 24]];
    t.poly(wing, (x, y) => {
      const front = y > 30 - Math.abs(x - 64) * 0.18;
      const lines = (x + y * 2) % 18 === 0;
      if (lines) return M.dark;
      return x < 64 ? (front ? M.hi : M.light) : front ? M.light : M.mid;
    });
    [[40, 14], [88, 14]].forEach(([x, y]) => {           // engines at the trailing edge
      t.ell(x, y, 6, 4, M.dark);
      t.ell(x, y - 1, 4, 2, M.glow);
    });
    t.poly([[64, 52], [76, 34], [64, 22], [52, 34]], M.mid);   // central spine
    t.disc(64, 34, 13, M.dark);                         // eye socket
    [[30, 30], [98, 30]].forEach(([x, y]) => t.ell(x, y, 9, 11, M.dark));   // pod mounts
    [[8, 22], [120, 22]].forEach(([x, y]) => t.rect(x - 1, y - 1, 3, 3, M.red));
    t.outline(OUT);
  });
  put(cv, 'B2_POD', 0, 64, 24, 32, 2, (t, i) => {
    if (i) {
      t.ell(12, 14, 8, 10, hex('#2a2420'));
      t.ell(12, 14, 4, 6, hex('#151210'));
      t.line(6, 8, 18, 18, M.mid, 2);
      t.set(9, 18, M.orange);
      return;
    }
    barrels(t, 12, 16, 14, 3, 5, 1, M.hi);
    t.ell(12, 13, 9, 12, (x, y, dx, dy) => shade(dx, dy));
    t.ell(12, 17, 4, 3, M.red);
    t.set(10, 16, M.redL);
    t.outline(OUT);
  });
  put(cv, 'B2_EYE', 48, 64, 32, 32, 2, (t, i) => hatch(t, i, 32, M.light, M.mid, M.dark));
  return cv;
}

function boss3() {          // KERNTURM: fortress core on the ground
  const cv = new Canvas(128, 128);
  note('boss3.png (128x128): KERNTURM. Festung, Kanone heil/zerstoert, Kern zu/offen');
  put(cv, 'B3_BASE', 0, 0, 96, 96, 1, (t) => {
    const oct = (r) => {
      const pts = [];
      for (let i = 0; i < 8; i++) {
        const a = (i * Math.PI) / 4 + Math.PI / 8;
        pts.push([48 + Math.cos(a) * r, 48 + Math.sin(a) * r]);
      }
      return pts;
    };
    t.poly(oct(47.5), (x, y) => (x + y < 70 ? S3.wallL : x + y > 120 ? S3.wallD : S3.wall));
    t.poly(oct(40), (x, y) => hazard(x, y));
    t.poly(oct(37), (x, y) => ((x & 7) === 7 || (y & 7) === 7 ? S3.seam : x + y < 80 ? S3.plateL : S3.plate));
    [[22, 22], [74, 22], [22, 74], [74, 74]].forEach(([x, y]) => {
      t.disc(x, y, 12, S3.wallD);
      t.disc(x, y, 10, OUT);
    });
    t.disc(48, 48, 18, S3.wallD);
    t.disc(48, 48, 16, OUT);
    for (let i = 0; i < 16; i++) {                       // lights on the rim
      const a = (i * Math.PI) / 8;
      t.set(48 + Math.cos(a) * 44, 48 + Math.sin(a) * 44, i & 1 ? S3.light : hex('#ff4020'));
    }
    t.outline(OUT);
  });
  put(cv, 'B3_CANNON', 96, 0, 24, 24, 2, (t, i) => {
    if (i) {
      t.disc(12, 12, 9, hex('#2a2420'));
      t.disc(12, 12, 5, hex('#151210'));
      t.line(5, 14, 17, 8, S3.edge, 2);
      t.set(10, 9, M.orange);
      return;
    }
    barrels(t, 12, 12, 11, 1, 0, 4, S3.plateL);
    t.disc(12, 11, 8.5, (x, y, dx, dy) => (dx + dy < -0.4 ? S3.plateL : dx + dy > 0.6 ? S3.wall : S3.plate));
    t.disc(12, 11, 3, S3.light);
    t.outline(OUT);
  });
  put(cv, 'B3_CORE', 96, 48, 32, 32, 2, (t, i) => hatch(t, i, 32, S3.edge, S3.plate, S3.plateD));
  return cv;
}

// ================================================================== clouds, panels, logo, icon

function clouds() {         // two clouds, drawn half transparent between the ground and the aircraft
  const cv = new Canvas(128, 64);
  note('clouds.png (128x64): zwei Wolken je 64x64');
  put(cv, 'C_CLOUD', 0, 0, 64, 64, 2, (t, i) => {
    const blobs = i
      ? [[22, 34, 14], [38, 28, 16], [50, 38, 11], [30, 44, 12], [14, 42, 8]]
      : [[20, 30, 13], [34, 24, 15], [46, 32, 13], [32, 40, 14], [52, 42, 8], [12, 40, 7]];
    for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) {
      let best = 9;
      blobs.forEach(([bx, by, r]) => { best = Math.min(best, Math.hypot(x + 0.5 - bx, y + 0.5 - by) / r); });
      const n = vnoise(x, y, 5, 50 + i) - 0.5;
      const d = best + n * 0.35;
      if (d > 1) continue;
      const lit = (x - 32) * -0.02 + (y - 32) * -0.03 + n;
      const c = d > 0.85 ? hex('#a8b4c4') : lit > 0.25 ? hex('#ffffff') : lit > -0.05 ? hex('#e4eaf2') : lit > -0.35 ? hex('#c8d2de') : hex('#b0bccc');
      t.set(x, y, c);
    }
  });
  return cv;
}

function panels() {         // side panels left (u 0) and right (u 48), 48x240 each
  const cv = new Canvas(96, 240);
  const PN = {
    bg: hex('#1a2132'), bgL: hex('#212a3e'), bgD: hex('#141a28'), bevel: hex('#5a6a88'), bevelD: hex('#0a0d16'),
    box: hex('#0b0f1a'), boxEdge: hex('#33405a'), label: hex('#c8d4ec'), labelD: hex('#06080e'),
    rivet: hex('#8a98b4'), accent: hex('#f07c2c'), accentD: hex('#8a3c14'), gull: hex('#3a4864'),
  };
  note('panel.png (96x240): Seitenleisten links (u 0) und rechts (u 48), je 48x240. Kaesten fuer die Werte:');
  const side = (ox, right, labels) => {
    const t = region(cv, ox, 0, 48, 240);
    t.fill((x, y) => (((y >> 2) + (x >> 3)) % 7 === 0 ? PN.bgL : (y & 31) === 31 ? PN.bgD : PN.bg));
    const inner = right ? 0 : 47;                    // the edge next to the playfield
    for (let y = 0; y < 240; y++) {
      t.set(inner, y, PN.bevel);
      t.set(right ? 1 : 46, y, PN.bevelD);
      t.set(right ? 47 : 0, y, PN.bevelD);
    }
    [[4, 4], [42, 4], [4, 234], [42, 234]].forEach(([x, y]) => {
      t.rect(x, y, 2, 2, PN.rivet);
      t.set(x + 1, y + 1, PN.bevelD);
    });
    labels.forEach(([label, y, h, name]) => {
      const w = textWidth(label);
      text(t, label, Math.round((48 - w) / 2), y, PN.label, PN.labelD);
      t.rect(2, y + 10, 44, h, PN.boxEdge);
      t.rect(3, y + 11, 42, h - 2, PN.box);
      def(`P_${name}_X`, (right ? 272 : 0) + 3);
      def(`P_${name}_Y`, y + 11);
    });
    for (let y = 150; y < 166; y += 4) t.rect(8, y, 32, 2, ((y >> 2) & 1) ? PN.accent : PN.accentD);
    const g = region(cv, ox + 8, 180, 32, 40);       // gull emblem
    g.poly([[16, 4], [31, 16], [31, 19], [16, 14], [1, 19], [1, 16]], PN.gull);
    g.ell(16, 16, 3, 14, PN.gull);
  };
  side(0, false, [['PUNKTE', 10, 13, 'SCORE'], ['REKORD', 44, 13, 'BEST'], ['STUFE', 78, 13, 'STAGE']]);
  side(48, true, [['LEBEN', 10, 14, 'LIVES'], ['BOMBEN', 44, 14, 'BOMBS'], ['KRAFT', 78, 10, 'POWER'], ['MEDAILLE', 112, 13, 'MEDAL']]);
  return cv;
}

function logo() {
  const cv = new Canvas(256, 64);
  const t = region(cv, 0, 0, 256, 64);
  const S = 5;
  const word = 'NORDWIND';
  const shades = [hex('#ffffff'), hex('#dff4ff'), hex('#a8dcf8'), hex('#78b4e8'), hex('#5a84c8'), hex('#4a64a8')];
  const total = textWidth(word) * S;
  let x0 = Math.floor((256 - total) / 2);
  const y0 = 6;
  const cells = [];
  for (const ch of word) {
    FONT[ch].forEach((row, gy) => [...row].forEach((c, gx) => c === '#' && cells.push([x0 + gx * S, y0 + gy * S])));
    x0 += (FONT[ch][0].length + 1) * S;
  }
  cells.forEach(([x, y]) => t.rect(x + 3, y + 3, S, S, hex('#0c1430')));
  cells.forEach(([x, y]) => {
    for (let j = 0; j < S; j++) t.rect(x, y + j, S, 1, shades[Math.min(5, Math.floor(((y - y0 + j) / (7 * S)) * 6))]);
  });
  t.outline(OUT);
  const sub = 'DER EISERNE SCHWARM';
  const sx = Math.round((256 - textWidth(sub)) / 2);
  text(t, sub, sx, 50, hex('#f07c2c'), hex('#0c1430'));
  for (let x = 12; x < sx - 6; x++) t.set(x, 53, x & 1 ? hex('#78b4e8') : hex('#4a64a8'));
  for (let x = sx + textWidth(sub) + 6; x < 244; x++) t.set(x, 53, x & 1 ? hex('#78b4e8') : hex('#4a64a8'));
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  const t = region(cv, 0, 0, 16, 16);
  t.fill((x, y) => (y < 8 ? hex('#16305a') : hex('#0e2040')));
  t.poly([[8, 1], [15, 9], [15, 11], [8, 9], [1, 11], [1, 9]], (x) => (x < 8 ? hex('#f2f5f9') : hex('#c8d0dc')));
  t.ell(8, 8, 1.5, 7, hex('#f2f5f9'));
  t.set(8, 5, hex('#2e6cc8'));
  t.rect(1, 10, 2, 1, hex('#f07c2c'));
  t.rect(13, 10, 2, 1, hex('#f07c2c'));
  return cv;
}

// ================================================================== output

const dir = path.resolve(process.argv[2] || '.');
const out = path.join(dir, 'assets');
fs.mkdirSync(out, { recursive: true });
fs.mkdirSync(path.join(dir, 'src'), { recursive: true });
const save = (name, cv, max) => {
  const n = cv.colours();
  if (n > max) throw new Error(`${name}: ${n} Farben, erlaubt sind ${max}`);
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(`${name}: ${cv.w}x${cv.h}, ${n} Farben`);
};

note('tiles1-3.png (128x128): Boden der drei Stufen, Kachel-Nummer = Position (8 pro Zeile)');
def('T_A', 0);
def('T_B', 16);
def('T_BASE', 32);
def('T_BASE_N', 4);
def('T_DECO', 36);
def('T_DECO_N', 10);
[1, 2, 3].forEach((s) => save(`tiles${s}.png`, tilesheet(s), 255));
save('sprites.png', spritesheet(), 255);
save('boss1.png', boss1(), 255);
save('boss2.png', boss2(), 255);
save('boss3.png', boss3(), 255);
save('clouds.png', clouds(), 15);
save('panel.png', panels(), 15);
save('logo.png', logo(), 15);
save('icon.png', icon(), 15);

const header = [
  '/* atlas.h - Lage der Bilder in den Texturen von NORDWIND.',
  ' * Erzeugt von tools/gen-assets/shmup-art.js zusammen mit den PNGs in assets/. Wer eigene Bilder',
  ' * mit anderer Aufteilung malt, passt die Zahlen hier an. */',
  '#ifndef ATLAS_H',
  '#define ATLAS_H',
  ...lines,
  '',
  '#endif',
  '',
].join('\n');
fs.writeFileSync(path.join(dir, 'src', 'atlas.h'), header);
console.log('src/atlas.h geschrieben');
