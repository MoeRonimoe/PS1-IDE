// 2D graphics of the dungeon crawler template SCHICHTWECHSEL (a silver mine, 1897):
//   assets/stollen.png  256x256 texture atlas (8 bpp), 16 tiles of 64x64 in rows of four:
//                       walls: rock, timbered gallery (half posts at both edges and the cap beam),
//                       brick (shaft station), brittle rock, silver vein, old workings with tool
//                       marks, crystal cave, wet rock with ochre;
//                       floor and ceiling: gravel, rails with sleepers, mud, planks, rock ceiling,
//                       timbered ceiling (beams on all edges), water, cave floor
//   assets/hud.png      portraits of Jost, Rieke and Anselm (40x40), 16x16 icons (lamp, flame,
//                       gas flame, dynamite, bandage, smelling salts, key, silver, miner, bread)
//                       and 12x12 button symbols (8 bpp, transparent background)
//   assets/fx.png       128x64 (8 bpp, black = transparent, semi-transparent): glow, explosion,
//                       dust, gas, spark, wisp, ghost light, sparkle (greys or colours)
//   assets/logo.png     the title in two lines, cast iron with the warm light of a lamp (4 bpp)
//   assets/icon.png     16x16 Memory Card icon: hammer and pick crossed (4 bpp)
// The figures and props come from models.js, the levels are text in src/levels.h.
//   node tools/gen-assets/crawl-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, hash, mix, region } = require('./pixel');

const clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v));
const scale = (c, k) => [0, 1, 2].map((i) => clamp(Math.round(c[i] * k), 0, 255)).concat(255);
const lerp = (a, b, t) => mix(a, b, clamp(t));

// ---- tiling noise (period 64) ---------------------------------------------------------------

function vnoise(x, y, cell, seed, period = 64) {
  const P = period / cell;
  const gx = Math.floor(x / cell);
  const gy = Math.floor(y / cell);
  const fx = x / cell - gx;
  const fy = y / cell - gy;
  const h = (i, j) => hash(((i % P) + P) % P, ((j % P) + P) % P, seed);
  const sx = fx * fx * (3 - 2 * fx);
  const sy = fy * fy * (3 - 2 * fy);
  const a = h(gx, gy), b = h(gx + 1, gy), c = h(gx, gy + 1), d = h(gx + 1, gy + 1);
  return a + (b - a) * sx + (c - a) * sy + (a - b - c + d) * sx * sy;
}

function fbm(x, y, seed, oct = [[16, 0.5], [8, 0.27], [4, 0.15], [2, 0.08]]) {
  let s = 0;
  oct.forEach(([cell, w], k) => { s += vnoise(x, y, cell, seed + k * 31, 64) * w; });
  return s;
}

/** Voronoi on a wrapping 64x64 tile: distance to the nearest and second nearest point */
function voronoi(x, y, cells, seed) {
  const cs = 64 / cells;
  const gx = Math.floor(x / cs), gy = Math.floor(y / cs);
  let d1 = 1e9, d2 = 1e9, id = 0;
  for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
    const cx = gx + i, cy = gy + j;
    const wx = ((cx % cells) + cells) % cells, wy = ((cy % cells) + cells) % cells;
    const px = (cx + 0.15 + 0.7 * hash(wx, wy, seed)) * cs;
    const py = (cy + 0.15 + 0.7 * hash(wx, wy, seed + 1)) * cs;
    const d = Math.hypot(x + 0.5 - px, y + 0.5 - py);
    if (d < d1) { d2 = d1; d1 = d; id = wx + wy * cells; } else if (d < d2) d2 = d;
  }
  return { d1, d2, id };
}

// ---- the atlas -----------------------------------------------------------------------------

/** rock: layered (Schichten), lit from above, with cracks */
function rockPx(x, y, seed, dark, light, { strata = 0.2, crack = 0.35, bump = 1 } = {}) {
  const h = fbm(x, y, seed);
  const hu = fbm(x, y - 1, seed), hd = fbm(x, y + 1, seed);
  const shade = (hu - hd) * 5 * bump;
  const wave = vnoise(x, 0, 16, seed + 7) * 9;
  const band = Math.sin(((y + wave) * Math.PI * 2 * 3) / 64);
  let t = h * 1.45 - 0.22 + band * strata;
  let c = lerp(dark, light, t);
  c = scale(c, 1 + shade * 0.5);
  // a few long cracks: cell edges of a coarse Voronoi pattern, only where a noise allows it
  const v = voronoi(x + vnoise(x, y, 8, seed + 51) * 6 - 3, y + vnoise(x, y, 8, seed + 52) * 6 - 3, 3, seed + 50);
  if (crack > 0 && v.d2 - v.d1 < 0.9 && vnoise(x, y, 16, seed + 53) < crack) c = scale(c, 0.45);
  else if (crack > 0 && v.d2 - v.d1 < 1.8 && vnoise(x, y, 16, seed + 53) < crack) c = scale(c, 1.12);
  return c;
}

const ROCK_D = [52, 47, 43], ROCK_L = [128, 116, 100];

function woodPx(x, y, along, seed, base = [112, 76, 44]) {
  // grain along the beam: stretched noise, darker rings
  const u = along === 'v' ? x : y;
  const v = along === 'v' ? y : x;
  const g = vnoise(u * 4, v * 0.5, 16, seed) * 0.6 + vnoise(u * 8, v, 8, seed + 3) * 0.4;
  let c = lerp(scale(base, 0.62), scale(base, 1.18), g);
  if (hash(u >> 1, v >> 3, seed + 9) > 0.93) c = scale(c, 0.7);   // knots
  return c;
}

function tileRock(r, seed, dark = ROCK_D, light = ROCK_L, opts) {
  r.fill((x, y) => rockPx(x, y, seed, dark, light, opts));
}

function tileTimber(r) {
  tileRock(r, 11, [40, 36, 33], [104, 94, 82]);
  // lagging boards between the posts below the cap (Verzug)
  for (let y = 9; y < 24; y++) for (let x = 6; x < 58; x++) {
    const board = Math.floor((y - 9) / 5);
    if ((y - 9) % 5 === 4) { r.set(x, y, [28, 20, 14]); continue; }
    if (y > 20 && hash(x >> 3, board, 77) > 0.55) continue;     // some boards are shorter
    r.set(x, y, scale(woodPx(x + board * 17, y, 'h', 21 + board, [92, 64, 38]), 0.85 - board * 0.06));
  }
  // half posts at both edges (two neighbouring faces make one post)
  for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) {
    const left = x < 7, right = x >= 57;
    if (!left && !right) continue;
    let c = woodPx(x, y, 'v', left ? 31 : 32);
    if (x === 6 || x === 57) c = scale(c, 0.55);                  // edge towards the rock
    if (y > 50) c = scale(c, 1 - (y - 50) / 40);                  // dirt at the foot
    r.set(x, y, c);
  }
  // shadow of the posts on the rock
  for (let y = 0; y < 64; y++) { r.set(7, y, scale(r.get(7, y), 0.6)); r.set(56, y, scale(r.get(56, y), 0.6)); }
  // cap beam across the top, a wedge under it at each post
  for (let y = 0; y < 9; y++) for (let x = 0; x < 64; x++) {
    let c = woodPx(x, y, 'h', 41, [120, 82, 46]);
    if (y === 8) c = scale(c, 0.5);
    if (y === 0) c = scale(c, 1.2);
    r.set(x, y, c);
  }
  for (const x0 of [0, 57]) for (let y = 9; y < 12; y++) for (let x = x0; x < x0 + 7; x++) r.set(x, y, scale(woodPx(x, y, 'h', 43), 0.75));
}

function tileBrick(r) {
  r.fill((x, y) => {
    const row = Math.floor(y / 8);
    const off = (row & 1) * 8;
    const bx = Math.floor((x + off) / 16);
    const mx = (x + off) % 16, my = y % 8;
    if (my === 7 || mx === 15) return lerp([46, 42, 38], [70, 64, 56], hash(x, y, 5));
    const k = hash(bx & 3, row, 6);
    let c = lerp([120, 58, 40], [168, 92, 60], k);
    if (hash(bx & 3, row, 9) > 0.85) c = lerp(c, [90, 80, 70], 0.6);            // a grey one
    c = scale(c, 0.85 + vnoise(x, y, 4, 7) * 0.3);
    if (my === 0) c = scale(c, 1.15);
    if (my === 6 || mx === 14) c = scale(c, 0.8);
    return scale(c, 0.7 + (y / 64) * 0.35);                                       // soot at the top
  });
}

function tileBrittle(r) {
  r.fill((x, y) => {
    const v = voronoi(x, y, 6, 61);
    const edge = v.d2 - v.d1;
    let c = lerp([96, 84, 62], [166, 150, 116], 0.35 + hash(v.id, 1, 62) * 0.5 + (fbm(x, y, 63) - 0.5) * 0.6);
    // each lump lit from above
    const lift = clamp(1 - v.d1 / 8);
    c = scale(c, 0.8 + lift * 0.35);
    if (edge < 1.6) c = scale(c, 0.35);
    else if (edge < 2.6) c = scale(c, 0.7);
    if (hash(x >> 1, y >> 1, 64) > 0.97) c = [40, 34, 28, 255];                    // holes
    return c;
  });
}

function tileOre(r) {
  tileRock(r, 71);
  r.fill((x, y) => {
    const base = r.get(x, y);
    // a vein running diagonally (wraps), with bright specks
    const d = Math.abs(((x - y + 14 * vnoise(x, y, 16, 72) + 128) % 64) - 32) - 4 * vnoise(x, y, 8, 75);
    if (d < 2.2) {
      let c = lerp([92, 94, 104], [176, 180, 192], 1 - d / 2.2);
      if (hash(x, y, 73) > 0.75) c = [250, 250, 255, 255];
      return c;
    }
    if (d < 3.2) return scale(base, 0.6);
    if (hash(x, y, 74) > 0.985) return [220, 224, 236, 255];
    return base;
  });
}

function tileOld(r) {
  tileRock(r, 81, [40, 36, 34], [104, 96, 86], { strata: 0.04, crack: 0.3 });
  // rows of chisel marks (Schlaegel und Eisen): short curved strokes, light edge above a groove
  for (let row = 0; row < 8; row++) for (let k = 0; k < 6; k++) {
    const x0 = k * 11 + (row & 1) * 5 + Math.floor(hash(k, row, 82) * 3);
    const y0 = row * 8 + 2 + Math.floor(hash(k, row, 83) * 2);
    for (let i = 0; i < 7; i++) {
      const x = (x0 + i) & 63, y = (y0 + Math.round(Math.sin(i / 6 * Math.PI) * 1.5)) & 63;
      r.set(x, y, scale(r.get(x, y), 1.35));
      r.set(x, (y + 1) & 63, scale(r.get(x, (y + 1) & 63), 0.45));
    }
  }
}

function tileCave(r) {
  tileRock(r, 91, [26, 26, 32], [74, 72, 80], { strata: 0.03, crack: 0.4 });
  // crystal clusters: thin bright shards
  const shards = [[12, 50, 6, -18], [16, 52, -2, -14], [9, 51, -7, -10], [44, 22, 5, -14], [48, 24, -3, -12], [40, 24, -6, -9], [30, 62, 4, -10], [56, 60, -5, -11]];
  for (const [bx, by, dx, dy] of shards) {
    const n = Math.ceil(Math.hypot(dx, dy) * 2);
    for (let i = 0; i <= n; i++) {
      const t = i / n;
      const w = (1 - t) * 2.2 + 0.4;
      const cx = bx + dx * t, cy = by + dy * t;
      for (let j = -3; j <= 3; j++) {
        if (Math.abs(j) > w) continue;
        const x = Math.round(cx + j) & 63, y = Math.round(cy) & 63;
        r.set(x, y, lerp([60, 120, 190], [190, 240, 255], 1 - Math.abs(j) / (w + 0.01) * 0.6 + t * 0.3));
      }
    }
  }
}

function tileWet(r) {
  tileRock(r, 101, [46, 44, 42], [116, 108, 96]);
  r.fill((x, y) => {
    let c = r.get(x, y);
    const streak = vnoise(x * 2, y * 0.25, 16, 102) * 0.7 + vnoise(x, y, 8, 105) * 0.3;
    if (streak > 0.66) c = lerp(c, [140, 78, 34], (streak - 0.66) * 2.5);       // iron ochre
    if (vnoise(x * 2, y * 0.2, 16, 103) > 0.72) c = scale(c, 0.78);              // wet
    if (hash(x, y, 104) > 0.992) c = [190, 200, 210, 255];                       // drops
    return c;
  });
}

function tileGravel(r, seed = 111, base = [72, 62, 52]) {
  r.fill((x, y) => scale(base, 0.75 + fbm(x, y, seed) * 0.5));
  for (let k = 0; k < 140; k++) {
    const cx = hash(k, 1, seed) * 64, cy = hash(k, 2, seed) * 64, rad = 1.2 + hash(k, 3, seed) * 2.4;
    const g = lerp([70, 66, 62], [150, 140, 126], hash(k, 4, seed));
    for (let y = Math.floor(cy - rad - 1); y <= cy + rad + 1; y++) for (let x = Math.floor(cx - rad - 1); x <= cx + rad + 1; x++) {
      const dx = (x + 0.5 - cx) / rad, dy = (y + 0.5 - cy) / rad;
      if (dx * dx + dy * dy > 1) continue;
      r.set(x & 63, y & 63, scale(g, 1.1 - (dx + dy) * 0.25));
    }
  }
}

function tileRails(r) {
  tileGravel(r, 121, [60, 52, 44]);
  for (const s0 of [3, 35]) for (let y = s0; y < s0 + 11; y++) for (let x = 0; x < 64; x++) {
    let c = woodPx(x, y, 'h', 122 + s0, [96, 66, 40]);
    if (y === s0 || y === s0 + 10) c = scale(c, 0.6);
    r.set(x, y, scale(c, 0.85));
  }
  for (const x0 of [14, 46]) for (let y = 0; y < 64; y++) {
    r.set(x0 - 1, y, scale(r.get(x0 - 1, y), 0.5));
    r.set(x0, y, [70, 70, 76, 255]);
    r.set(x0 + 1, y, [190, 192, 200, 255]);
    r.set(x0 + 2, y, [120, 120, 128, 255]);
    r.set(x0 + 3, y, [60, 60, 66, 255]);
    r.set(x0 + 4, y, scale(r.get(x0 + 4, y), 0.55));
  }
  for (const s0 of [3, 35]) for (const x0 of [11, 18, 43, 50]) { r.set(x0, s0 + 5, [150, 150, 156, 255]); r.set(x0, s0 + 6, [80, 80, 84, 255]); }
}

function tileMud(r) {
  r.fill((x, y) => {
    let c = scale([62, 50, 38], 0.7 + fbm(x, y, 131) * 0.6);
    const p = vnoise(x, y, 16, 132) * 0.7 + vnoise(x, y, 8, 133) * 0.3;
    if (p > 0.66) c = lerp([50, 50, 50], [92, 96, 100], (p - 0.66) * 3 + (vnoise(x, y - 2, 4, 134) - 0.5) * 0.4);
    else if (p > 0.63) c = scale(c, 0.7);
    return c;
  });
}

function tilePlanks(r) {
  r.fill((x, y) => {
    const plank = Math.floor(x / 16);
    const lx = x % 16;
    const shift = Math.floor(hash(plank, 0, 141) * 64);
    let c = woodPx(x, (y + shift) & 63, 'v', 142 + plank, [118, 84, 50]);
    c = scale(c, 0.85 + hash(plank, 1, 143) * 0.3);
    if (lx === 0) c = [30, 22, 16, 255];
    if (lx === 15) c = scale(c, 0.7);
    if ((lx === 3 || lx === 12) && ((y + shift) & 63) % 32 === 6) c = [170, 170, 176, 255];   // nails
    return c;
  });
}

function tileCeilRock(r) {
  r.fill((x, y) => scale(rockPx(x, y, 151, [40, 36, 33], [100, 90, 80], { strata: 0.02, crack: 0.5, bump: 1.6 }), 0.9));
}

function tileCeilTimber(r) {
  // boards along v, beams (half width) on all four edges
  r.fill((x, y) => {
    const board = Math.floor(x / 8);
    let c = woodPx(x, (y + board * 13) & 63, 'v', 161 + board, [84, 58, 36]);
    if (x % 8 === 0) c = scale(c, 0.45);
    return scale(c, 0.8 + hash(board, 2, 162) * 0.25);
  });
  for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) {
    const e = Math.min(x, y, 63 - x, 63 - y);
    if (e >= 7) continue;
    const along = x < 7 || x >= 57 ? 'v' : 'h';
    let c = woodPx(x, y, along, 165, [120, 82, 46]);
    if (e === 6) c = scale(c, 0.55);
    r.set(x, y, c);
  }
}

function tileWater(r) {
  r.fill((x, y) => {
    const w = vnoise(x, y * 2, 16, 171) * 0.6 + vnoise(x * 2, y, 8, 172) * 0.4;
    let c = lerp([20, 44, 50], [60, 104, 108], w);
    const ripple = Math.sin((x + vnoise(x, y, 16, 173) * 24) * Math.PI * 2 * 3 / 64 + y * 0.2);
    if (ripple > 0.92) c = lerp(c, [150, 190, 186], 0.6);
    return c;
  });
}

function tileCaveFloor(r) {
  r.fill((x, y) => {
    const v = voronoi(x, y, 5, 181);
    let c = scale([56, 52, 50], 0.7 + hash(v.id, 1, 182) * 0.4 + (fbm(x, y, 183) - 0.5) * 0.5);
    c = scale(c, 0.85 + clamp(1 - v.d1 / 9) * 0.3);
    if (v.d2 - v.d1 < 1.3) c = scale(c, 0.45);
    if (hash(x >> 1, y >> 1, 184) > 0.985) c = [120, 190, 230, 255];          // crystal grains
    return c;
  });
}

function atlas() {
  const cv = new Canvas(256, 256);
  const tiles = [
    (r) => tileRock(r, 1), tileTimber, tileBrick, tileBrittle,
    tileOre, tileOld, tileCave, tileWet,
    (r) => tileGravel(r), tileRails, tileMud, tilePlanks,
    tileCeilRock, tileCeilTimber, tileWater, tileCaveFloor,
  ];
  tiles.forEach((fn, i) => fn(region(cv, (i & 3) * 64, (i >> 2) * 64, 64, 64)));
  return cv;
}

// ---- HUD: portraits, icons, buttons --------------------------------------------------------

function portrait(r, who) {
  const skin = who === 'rieke' ? [214, 160, 124] : who === 'anselm' ? [196, 150, 120] : [190, 136, 100];
  const skin2 = scale(skin, 0.75);
  const soot = [70, 60, 56];
  // background: dark gallery with a warm glow
  r.fill((x, y) => lerp([24, 20, 18], [70, 48, 30], clamp(1 - Math.hypot(x - 20, y - 14) / 30)));
  // shoulders / jacket
  const coat = who === 'rieke' ? [70, 74, 92] : who === 'anselm' ? [40, 42, 46] : [86, 64, 44];
  r.ell(20, 44, 19, 12, (x, y, dx) => scale(coat, 0.85 + dx * 0.2));
  if (who === 'anselm') {                                                   // Steiger's uniform: two rows of buttons
    for (const yy of [34, 37, 40]) { r.set(16, yy, [220, 190, 90]); r.set(24, yy, [220, 190, 90]); }
  }
  if (who === 'rieke') r.ell(20, 33, 8, 3, [190, 50, 40]);                  // red neckerchief
  // neck and face
  r.rect(16, 27, 9, 6, skin2);
  r.ell(20, 20, 9.5, 11, (x, y, dx, dy) => {
    let c = scale(skin, 1.05 - dx * 0.15 - Math.max(0, dy) * 0.1);
    if (hash(x, y, 7) > 0.96) c = lerp(c, soot, 0.4);                          // soot
    return c;
  });
  // eyes, brows, nose, mouth
  const eye = [30, 24, 20];
  r.rect(15, 18, 3, 2, [230, 226, 216]); r.rect(23, 18, 3, 2, [230, 226, 216]);
  r.set(16, 18, eye); r.set(16, 19, eye); r.set(24, 18, eye); r.set(24, 19, eye);
  const brow = who === 'anselm' ? [200, 200, 196] : who === 'rieke' ? [140, 70, 30] : [40, 30, 24];
  r.rect(14, 16, 5, 1, brow); r.rect(22, 16, 5, 1, brow);
  r.rect(20, 19, 1, 5, skin2); r.set(21, 23, skin2);
  if (who === 'jost') {
    // big dark moustache and stubble
    r.rect(14, 25, 13, 2, [44, 32, 24]); r.set(13, 26, [44, 32, 24]); r.set(27, 26, [44, 32, 24]);
    for (let x = 13; x < 28; x++) for (let y = 27; y < 31; y++) if (hash(x, y, 9) > 0.45 && Math.abs(x - 20) < 8 - (y - 27)) r.set(x, y, [70, 52, 40]);
  } else if (who === 'anselm') {
    // grey full beard, little round spectacles
    r.ell(20, 28, 9, 6, (x, y) => (hash(x, y, 11) > 0.3 ? [196, 196, 190] : [150, 150, 146]));
    r.rect(17, 26, 7, 1, [120, 60, 50]);
    for (const cx of [16.5, 24.5]) for (let a = 0; a < 16; a++) r.set(cx + Math.cos(a / 16 * Math.PI * 2) * 2.6, 18.6 + Math.sin(a / 16 * Math.PI * 2) * 2.2, [180, 170, 120]);
    r.rect(19, 18, 3, 1, [180, 170, 120]);
  } else {
    r.rect(17, 26, 7, 1, [150, 70, 60]);
    for (const [x, y] of [[14, 22], [16, 23], [25, 22], [27, 23], [15, 21]]) r.set(x, y, scale(skin, 0.8));   // freckles
  }
  // headgear
  if (who === 'jost') {
    // black felt hat of the miners (Schachthut) with a short brim
    r.ell(20, 10, 11, 6, (x, y, dx) => scale([40, 36, 34], 1 - dx * 0.2));
    r.rect(8, 12, 25, 2, [26, 24, 22]);
  } else if (who === 'anselm') {
    // Steiger's peaked cap with the badge
    r.ell(20, 9, 10.5, 5, [34, 36, 40]);
    r.rect(10, 11, 21, 3, [30, 32, 36]);
    r.rect(12, 14, 17, 1, [18, 18, 20]);
    r.rect(19, 8, 3, 3, [220, 190, 90]);
  } else {
    // headscarf, knotted at the side, red hair at the temples
    r.ell(20, 11, 11, 7, (x, y, dx) => scale([180, 52, 44], 1 - dx * 0.25));
    r.rect(9, 13, 3, 6, [150, 70, 30]); r.rect(29, 13, 3, 6, [150, 70, 30]);
    r.ell(30, 9, 3, 2, [160, 44, 38]);
  }
  // lamp light from the lower left
  for (let y = 0; y < 40; y++) for (let x = 0; x < 40; x++) {
    const c = r.get(x, y);
    if (c) r.set(x, y, scale(c, 1 + clamp(1 - Math.hypot(x - 2, y - 40) / 42) * 0.25));
  }
}

function icons(r, i) {
  const ink = [20, 16, 14];
  switch (i) {
    case 0: // miner's lamp (the body, the flame comes separately)
      r.ell(8, 12, 5, 3.5, [150, 120, 70]);
      r.rect(5, 6, 6, 6, [196, 170, 100]);
      r.rect(6, 6, 4, 5, [250, 236, 170]);
      r.rect(4, 5, 8, 1, [110, 86, 50]);
      r.rect(7, 2, 2, 3, [110, 86, 50]);
      r.set(8, 1, [150, 120, 70]); r.set(9, 1, [150, 120, 70]);
      break;
    case 1: case 2: { // flame, normal and with the blue cap of firedamp
      for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
        const fy = (y + 0.5) / 16;
        const w = 0.1 + Math.sin(Math.min(1, fy * 1.1) * Math.PI * 0.95) * 0.32 * (0.4 + fy * 0.6);
        const fd = Math.abs(x + 0.5 - 8) / 16 / w;
        if (fd >= 1 || fy < 0.04) continue;
        let c = fd > 0.7 ? [200, 90, 20] : fy > 0.55 && fd < 0.45 ? [255, 240, 180] : [250, 170, 50];
        if (i === 2 && fy < 0.55) c = fd > 0.6 ? [40, 90, 220] : [130, 190, 255];
        r.set(x, y, c);
      }
      break;
    }
    case 3: // dynamite: three red sticks with a fuse
      for (const x0 of [3, 7, 11]) r.rect(x0, 6, 3, 9, [190, 40, 30]);
      for (const x0 of [3, 7, 11]) r.rect(x0, 6, 1, 9, [230, 90, 70]);
      r.rect(3, 9, 11, 1, [80, 60, 30]); r.rect(3, 12, 11, 1, [80, 60, 30]);
      r.line(8, 6, 10, 1, [210, 200, 170]);
      r.set(11, 0, [255, 220, 120]); r.set(10, 0, [255, 160, 60]);
      break;
    case 4: // bandage roll
      r.ell(8, 9, 6, 5, (x, y, dx, dy) => (Math.hypot(dx, dy) < 0.35 ? [150, 140, 120] : [232, 226, 210]));
      r.rect(10, 11, 5, 3, [232, 226, 210]);
      r.rect(4, 7, 9, 1, [200, 60, 50]); r.rect(7, 4, 1, 9, [200, 60, 50]);
      break;
    case 5: // smelling salts: small brown bottle with a white label
      r.rect(6, 2, 4, 2, [210, 200, 180]);
      r.rect(5, 4, 6, 11, [110, 60, 24]);
      r.rect(6, 4, 1, 10, [170, 110, 60]);
      r.rect(5, 8, 6, 4, [226, 220, 200]);
      r.rect(6, 9, 4, 1, [60, 50, 40]);
      break;
    case 6: // key
      r.ell(5, 8, 3.5, 3.5, [210, 170, 70]);
      r.ell(5, 8, 1.4, 1.4, ink);
      r.rect(8, 7, 7, 2, [210, 170, 70]);
      r.rect(12, 9, 1, 3, [210, 170, 70]); r.rect(14, 9, 1, 2, [210, 170, 70]);
      r.rect(8, 7, 7, 1, [250, 220, 140]);
      break;
    case 7: // silver ore: a lump with bright crystals
      r.poly([[2, 12], [5, 5], [10, 3], [14, 7], [13, 13], [7, 15]], (x, y) => lerp([90, 90, 100], [170, 170, 186], 1 - (x + y) / 30));
      for (const [x, y] of [[6, 7], [9, 6], [11, 9], [7, 11], [10, 12]]) { r.set(x, y, [250, 252, 255]); r.set(x + 1, y, [200, 210, 230]); }
      break;
    case 8: // a miner (rescued): hat and lamp
      r.ell(8, 11, 5, 4, [86, 64, 44]);
      r.ell(8, 6, 3.5, 3.5, [200, 150, 110]);
      r.rect(4, 3, 9, 2, [40, 36, 34]); r.rect(6, 1, 5, 2, [40, 36, 34]);
      r.set(12, 10, [255, 220, 120]); r.set(12, 11, [250, 170, 50]);
      break;
    case 9: // bread
      r.ell(8, 10, 7, 4.5, (x, y, dx, dy) => scale([190, 130, 60], 1.15 - dy * 0.3 - dx * 0.1));
      for (const x of [5, 8, 11]) r.line(x - 1, 8, x + 1, 11, [130, 80, 30]);
      break;
    default:
  }
}

const BUTTONS = [
  // square, triangle, circle, cross, L2, R2 (12 x 12)
  (r) => { for (let i = 2; i < 10; i++) { r.set(i, 2, [230, 140, 200]); r.set(i, 9, [230, 140, 200]); r.set(2, i, [230, 140, 200]); r.set(9, i, [230, 140, 200]); } },
  (r) => { r.line(6, 2, 2, 9, [90, 220, 180]); r.line(6, 2, 10, 9, [90, 220, 180]); r.line(2, 9, 10, 9, [90, 220, 180]); },
  (r) => { for (let a = 0; a < 40; a++) r.set(6 + Math.cos(a / 40 * Math.PI * 2) * 4, 6 + Math.sin(a / 40 * Math.PI * 2) * 4, [240, 90, 90]); },
  (r) => { r.line(2, 2, 10, 10, [120, 160, 240]); r.line(10, 2, 2, 10, [120, 160, 240]); },
];

function hudTexture() {
  const cv = new Canvas(256, 72);
  ['jost', 'rieke', 'anselm'].forEach((who, i) => portrait(region(cv, i * 40, 0, 40, 40), who));
  for (let i = 0; i < 10; i++) {
    const r = region(cv, i * 16, 40, 16, 16);
    icons(r, i);
    if (i !== 1 && i !== 2) r.outline([16, 12, 10, 255]);
  }
  BUTTONS.forEach((fn, i) => {
    const r = region(cv, 160 + i * 12, 40, 12, 12);
    r.disc(6, 6, 5.8, [30, 30, 34, 255]);
    fn(r);
  });
  // small L2/R2 plates with letters (5x5 pixel font)
  const G = { L: ['#....', '#....', '#....', '#....', '#####'], R: ['####.', '#...#', '####.', '#..#.', '#...#'], 2: ['####.', '....#', '.###.', '#....', '#####'] };
  ['L2', 'R2'].forEach((txt, i) => {
    const r = region(cv, 208 + i * 16, 40, 16, 12);
    r.rect(0, 1, 16, 10, [30, 30, 34, 255]);
    r.rect(0, 1, 16, 1, [80, 80, 90, 255]);
    [...txt].forEach((ch, k) => G[ch].forEach((row, y) => [...row].forEach((p, x) => { if (p === '#') r.set(2 + k * 7 + x, 4 + y, [220, 220, 226, 255]); })));
  });
  return cv;
}

// ---- effects ---------------------------------------------------------------------------------

function fxTexture() {
  const cv = new Canvas(128, 64);
  const put = (x, y, c, k) => {
    k = clamp(k);
    const p = [Math.round(c[0] * k), Math.round(c[1] * k), Math.round(c[2] * k)];
    if (p[0] + p[1] + p[2] >= 12) cv.set(x, y, [p[0], p[1], p[2], 255]);
  };
  for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) {
    const dx = x + 0.5 - 16, dy = y + 0.5 - 16;
    const d = Math.hypot(dx, dy) / 16;
    const a = Math.atan2(dy, dx);
    // 0: soft glow (grey, tinted in the game)
    put(x, y, [255, 255, 255], (1 - d) ** 2 * 1.05);
    // 1: explosion: hot core, ragged rim
    const rim = 0.75 + 0.25 * vnoise(Math.cos(a) * 20 + 32, Math.sin(a) * 20 + 32, 8, 201);
    if (d < rim) {
      const t = d / rim;
      put(32 + x, y, t < 0.35 ? [255, 250, 210] : t < 0.65 ? [255, 180, 70] : [200, 70, 20], 1.1 - t * 0.5);
    }
    // 2: dust puff (grey, lumpy)
    const n = 0.5 + 0.5 * vnoise(x * 2, y * 2, 16, 203);
    put(64 + x, y, [150, 140, 126], Math.max(0, 1 - d * 1.1) ** 1.3 * n);
    // 3: firedamp: a pale yellow-green veil, stretched
    const g = vnoise(x * 2, y * 4, 16, 205) * 0.7 + vnoise(x * 4, y * 4, 8, 206) * 0.3;
    put(96 + x, y, [140, 170, 90], Math.max(0, 1 - Math.hypot(dx / 16, dy / 9)) * g * 0.9);
    // 4: wisp: bright core with rays
    const ray = Math.max(0, Math.cos(a * 4)) ** 8 * Math.max(0, 1 - d);
    put(x, 32 + y, [170, 210, 255], Math.max((1 - d * 1.6) * 1.3, ray));
    // 5: ghost light of the old miners: pale, flickering ring
    put(32 + x, 32 + y, [150, 200, 210], Math.max(0, 1 - Math.abs(d - 0.45) * 3) * (0.6 + 0.4 * vnoise(x, y, 8, 207)) + (1 - d) ** 3 * 0.5);
  }
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = x + 0.5 - 8, dy = y + 0.5 - 8;
    const d = Math.hypot(dx, dy) / 8;
    // 6: spark (four rays)
    const ray = Math.max(0, 1 - Math.abs(dx) / 1.3) * Math.max(0, 1 - Math.abs(dy) / 7.5) + Math.max(0, 1 - Math.abs(dy) / 1.3) * Math.max(0, 1 - Math.abs(dx) / 7.5);
    put(64 + x, 32 + y, [255, 220, 150], Math.max(ray, (1 - d * 2.2) * 1.2));
    // 7: sparkle of silver (thin cross, cool)
    const s = Math.max(0, 1 - Math.abs(dx) / 0.9) * Math.max(0, 1 - Math.abs(dy) / 7) + Math.max(0, 1 - Math.abs(dy) / 0.9) * Math.max(0, 1 - Math.abs(dx) / 7);
    put(80 + x, 32 + y, [230, 240, 255], s);
    // 8: falling stone chip (grey, opaque look)
    if (d < 0.55) put(96 + x, 32 + y, [150, 136, 118], 1 - d * 0.6);
    // 9: drop of water
    if (Math.hypot(dx, (dy - 2) * 0.7) < 3.5 || (dy < 2 && Math.abs(dx) < (dy + 6) * 0.45)) put(112 + x, 32 + y, [120, 170, 200], 0.9);
  }
  return cv;
}

// ---- logo and icon -------------------------------------------------------------------------

// letters 6 x 9, square and heavy like cast iron
const FONT = {
  S: ['.#####', '##...#', '##....', '.####.', '....##', '....##', '#...##', '#####.', '......'],
  C: ['.#####', '##...#', '##....', '##....', '##....', '##....', '##...#', '.#####', '......'],
  H: ['##..##', '##..##', '##..##', '######', '##..##', '##..##', '##..##', '##..##', '......'],
  I: ['######', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..', '######', '......'],
  T: ['######', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..', '......'],
  W: ['##..##', '##..##', '##..##', '##..##', '##.###', '######', '###.##', '##..##', '......'],
  E: ['######', '##....', '##....', '#####.', '##....', '##....', '##....', '######', '......'],
  L: ['##....', '##....', '##....', '##....', '##....', '##....', '##....', '######', '......'],
};

function logo() {
  const s = 3, gap = 3, pad = 6;
  const lines = [['SCHICHT', 0], ['WECHSEL', 22]];
  const mask = new Set();
  lines.forEach(([str, ox], li) => {
    let cx = ox;
    for (const ch of str) {
      FONT[ch].forEach((row, gy) => [...row].forEach((p, gx) => {
        if (p !== '#') return;
        for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${li * 28 + gy * s + j}`);
      }));
      cx += 6 * s + gap;
    }
  });
  const w = 22 + 7 * (6 * s + gap) - gap;
  const h = 28 + 8 * s;
  const cv = new Canvas(Math.min(256, w + pad * 2), h + pad * 2);
  const has = (x, y) => mask.has(`${x},${y}`);
  for (const k of mask) {                    // warm lamp glow behind the letters
    const [x, y] = k.split(',').map(Number);
    for (let dy = -5; dy <= 5; dy++) for (let dx = -5; dx <= 5; dx++) {
      const d = Math.abs(dx) + Math.abs(dy);
      if (d <= 5 && !cv.get(x + pad + dx, y + pad + dy)) cv.set(x + pad + dx, y + pad + dy, d > 3 ? [70, 40, 18, 255] : [140, 84, 30, 255]);
    }
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -1; dy <= 2; dy++) for (let dx = -1; dx <= 2; dx++) cv.set(x + pad + dx, y + pad + dy, [14, 12, 12, 255]);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const ly = y % 28;
    let c = lerp([150, 150, 158], [62, 60, 64], ly / 24);
    if (!has(x, y - 1)) c = [236, 226, 200, 255];                     // lamp light on the top edges
    else if (!has(x - 1, y)) c = lerp(c, [210, 170, 110], 0.5);
    else if (!has(x, y + 1)) c = scale(c, 0.6);
    if (hash(x >> 1, y >> 1, 211) > 0.9) c = scale(c, 0.8);           // cast iron is not smooth
    cv.set(x + pad, y + pad, c);
  }
  return cv;
}

function icon() {
  // Schlaegel und Eisen: hammer (left handle) and pick crossed
  const cv = new Canvas(16, 16);
  const r = region(cv, 0, 0, 16, 16);
  const wood = [150, 100, 50, 255];
  const iron = [170, 174, 186, 255];
  const iron2 = [96, 100, 112, 255];
  r.line(3, 13, 12, 4, wood, 2);
  r.line(12, 13, 3, 4, wood, 2);
  r.poly([[9, 1], [15, 6], [13, 8], [7, 3]], iron);
  r.line(9, 2, 14, 6, iron2);
  r.poly([[1, 4], [4, 1], [7, 4], [4, 7]], iron);
  r.line(1, 4, 4, 7, iron2);
  r.outline([24, 20, 18, 255]);
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/crawl-art.js <vorlagen-ordner>');
  process.exit(1);
}
const out = path.join(dir, 'assets');
fs.mkdirSync(out, { recursive: true });
const files = { 'stollen.png': atlas(), 'hud.png': hudTexture(), 'fx.png': fxTexture(), 'logo.png': logo(), 'icon.png': icon() };
for (const [name, cv] of Object.entries(files)) {
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(`${name}: ${cv.w} x ${cv.h}, ${cv.colours()} Farben`);
}
