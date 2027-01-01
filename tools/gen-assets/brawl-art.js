// 2D graphics of the beat'em up template FAUSTREGEL (Moewenhafen, a North Sea port, summer 1986):
//   assets/hafen.png      256x256 atlas of stage 1 (8 bpp), 64x64 tiles in rows of four:
//                         cobbles, quay planks, harbour water, granite kerb, brick, loft window,
//                         open warehouse gate, posters, graffiti
//   assets/halle.png      stage 2: hall floor tiles (plain, with drain), glazed wall tiles (plain,
//                         with a fish mosaic), arched window, roll shutter, two shop signs,
//                         archway, arch top
//   assets/jahrmarkt.png  stage 3: sawdust, night grass, board fence, prize booth, awning with
//                         bulbs, tent entrance, tent top, shooting gallery, lottery sign
//                         A wall face is two tiles high (2.56 m each), a floor tile is 1.28 m.
//   assets/hud.png        portraits 24x24 (Jule, Ben, the Kraehen, bosses), icons 16x16, "LOS!"
//                         with its arrow, button symbols (8 bpp, transparent background)
//   assets/fx.png         128x64 (8 bpp, black = transparent, semi-transparent): glow, dust, ring,
//                         impact star, crow in two frames (drawn subtractive), shard, sparkle,
//                         dizzy star, drop
//   assets/logo.png       the title, orange and hot in the style of the eighties (4 bpp)
//   assets/icon.png       16x16 Memory Card icon: a fist (4 bpp)
// The figures and props come from models.js, the stages from brawl-stages.js.
//   node tools/gen-assets/brawl-art.js <template-dir>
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

function woodPx(u, v, seed, base) {
  const g = vnoise(u * 4, v * 0.5, 16, seed) * 0.6 + vnoise(u * 8, v, 8, seed + 3) * 0.4;
  let c = lerp(scale(base, 0.66), scale(base, 1.16), g);
  if (hash(u >> 1, v >> 3, seed + 9) > 0.95) c = scale(c, 0.72);
  return c;
}

// a small 4x5 font for writing on signs and posters
const SMALL = {
  A: ['.##.', '#..#', '####', '#..#', '#..#'], B: ['###.', '#..#', '###.', '#..#', '###.'], C: ['.###', '#...', '#...', '#...', '.###'],
  E: ['####', '#...', '###.', '#...', '####'], F: ['####', '#...', '###.', '#...', '#...'], H: ['#..#', '#..#', '####', '#..#', '#..#'],
  I: ['###.', '.#..', '.#..', '.#..', '###.'], K: ['#..#', '#.#.', '##..', '#.#.', '#..#'], L: ['#...', '#...', '#...', '#...', '####'],
  M: ['#..#', '####', '####', '#..#', '#..#'], N: ['#..#', '##.#', '#.##', '#..#', '#..#'], O: ['.##.', '#..#', '#..#', '#..#', '.##.'],
  R: ['###.', '#..#', '###.', '#.#.', '#..#'], S: ['.###', '#...', '.##.', '...#', '###.'], T: ['###.', '.#..', '.#..', '.#..', '.#..'],
  U: ['#..#', '#..#', '#..#', '#..#', '.##.'], X: ['#..#', '.##.', '.##.', '.##.', '#..#'], P: ['###.', '#..#', '###.', '#...', '#...'],
  G: ['.###', '#...', '#.##', '#..#', '.###'], W: ['#..#', '#..#', '####', '####', '#..#'], '1': ['.#..', '##..', '.#..', '.#..', '###.'],
  '9': ['.##.', '#..#', '.###', '...#', '.##.'], '8': ['.##.', '#..#', '.##.', '#..#', '.##.'], '6': ['.##.', '#...', '###.', '#..#', '.##.'],
  '!': ['.#..', '.#..', '.#..', '....', '.#..'], 'Ö': ['#..#', '....', '.##.', '#..#', '.##.'], ' ': ['....', '....', '....', '....', '....'], '-': ['....', '....', '###.', '....', '....'],
};

function write(r, text, x, y, c, k = 1) {
  let cx = x;
  for (const ch of text) {
    const g = SMALL[ch] || SMALL[' '];
    g.forEach((row, gy) => [...row].forEach((p, gx) => { if (p === '#') r.rect(cx + gx * k, y + gy * k, k, k, c); }));
    cx += 5 * k;
  }
}
const textWidth = (text, k = 1) => text.length * 5 * k - k;

// ---- HAFEN ----------------------------------------------------------------------------------

function tileCobble(r) {
  // granite setts in rows along x, a little wet and warm from the evening sky
  r.fill((x, y) => {
    const row = Math.floor(y / 6);
    const off = (row * 5) % 9;
    const col = Math.floor((x + off) / 8);
    const inX = (x + off) % 8, inY = y % 6;
    let c = scale([118, 112, 104], 0.7 + hash(col, row, 11) * 0.4 + (fbm(x, y, 12) - 0.5) * 0.25);
    const bulge = 1 - (Math.abs(inX - 3.5) / 4 + Math.abs(inY - 2.5) / 3) * 0.5;
    c = scale(c, 0.8 + bulge * 0.3);
    if (inX === 0 || inY === 0) c = [40, 36, 34, 255];
    else if (inX === 1 && inY === 1 && hash(col, row, 13) > 0.5) c = lerp(c, [230, 170, 120], 0.4);   // the sky in a wet stone
    return c;
  });
}

function tilePlanks(r) {
  // quay planks along x, weathered grey, tarred gaps, nails where the boards meet
  r.fill((x, y) => {
    const b = Math.floor(y / 8);
    let c = woodPx(x + b * 29, y, 21 + b, [120, 108, 92]);
    c = scale(c, 0.78 + hash(b, 2, 22) * 0.3);
    if ((y & 7) === 0) c = [30, 26, 24, 255];
    const joint = (b * 23 + 7) & 63;
    if (x === joint) c = scale(c, 0.45);
    if ((x === ((joint + 2) & 63) || x === ((joint + 62) & 63)) && ((y & 7) === 2 || (y & 7) === 6)) c = [60, 56, 54, 255];
    return c;
  });
}

function tileWater(r) {
  // dark harbour water, long ripples along x that catch the orange of the sunset
  r.fill((x, y) => {
    const w = vnoise(x, y * 2, 16, 31) * 0.6 + vnoise(x, y * 2, 8, 32) * 0.4;
    let c = lerp([14, 34, 44], [34, 62, 72], w);
    // broken streaks along x: bright ones catch the sunset, dark ones are the troughs
    const row = y;
    const xs = (x + Math.floor(hash(row, 0, 36) * 64)) & 63;
    const seg = xs >> 3, inSeg = xs & 7;
    if (hash(seg, row, 37) > 0.85 && inSeg < 2 + hash(seg, row, 38) * 6) c = lerp(c, [236, 140, 90], 0.3 + hash(seg, row, 39) * 0.4);
    else if (hash(seg, row, 40) > 0.84 && inSeg < 5) c = scale(c, 0.7);
    return c;
  });
}

function tileKerb(r) {
  // large granite blocks: the edge of the quay and the wet wall down to the water
  r.fill((x, y) => {
    const col = Math.floor(x / 21);
    let c = scale([150, 146, 140], 0.74 + hash(col, Math.floor(y / 32), 41) * 0.3 + (fbm(x, y, 42) - 0.5) * 0.35);
    if (x % 21 === 0 || y % 32 === 0) c = [54, 52, 50, 255];
    if (y > 32) c = lerp(c, [40, 58, 50], clamp((y - 32) / 28));                // wet and green near the water
    if (y > 32 && hash(x, y >> 1, 43) > 0.9) c = lerp(c, [70, 100, 60], 0.5);
    return c;
  });
}

function brickPx(x, y, seed, base = [138, 64, 44]) {
  const row = Math.floor(y / 4);
  const off = (row & 1) * 4;
  const col = Math.floor((x + off) / 8);
  let c = scale(base, 0.72 + hash(col, row, seed) * 0.42 + (fbm(x, y, seed + 1) - 0.5) * 0.3);
  if ((x + off) % 8 === 0 || y % 4 === 0) c = [70, 60, 54, 255];
  return c;
}

function tileBrick(r) {
  r.fill((x, y) => {
    if (y >= 56) return scale([70, 66, 64], (y === 56 ? 1.3 : 0.9) + hash(x >> 2, 0, 51) * 0.15);   // tarred plinth
    let c = brickPx(x, y, 52);
    if (y > 48) c = scale(c, 0.8);                                               // splashes of dirt
    return c;
  });
}

function tileLoft(r) {
  // the loft door under the hoist beam: green shutters, a dark opening
  r.fill((x, y) => {
    let c = brickPx(x, y, 61);
    if (y < 6) c = scale([96, 80, 64], 0.9 + hash(x >> 3, 0, 62) * 0.2);      // cornice
    if (x >= 20 && x < 44 && y >= 18 && y < 58) {
      const lx = x - 20;
      c = y === 18 || lx === 0 || lx === 23 ? [120, 100, 80, 255] : lerp([18, 16, 18], [36, 30, 30], (y - 18) / 40);
      if (lx === 11 || lx === 12) c = [60, 50, 42, 255];
    }
    if (((x >= 10 && x < 20) || (x >= 44 && x < 54)) && y >= 20 && y < 56) {
      const lx = x < 20 ? x - 10 : x - 44;
      c = scale([46, 86, 58], 0.8 + hash(lx, y >> 2, 63) * 0.3);
      if ((y - 20) % 6 === 0) c = [28, 50, 34, 255];
      if (lx === 0 || lx === 9) c = [24, 40, 28, 255];
    }
    if (y >= 10 && y < 14 && x >= 28 && x < 64) c = woodPx(x, y, 64, [92, 66, 44]);   // hoist beam
    if (x === 60 && y >= 14 && y < 30) c = [50, 50, 54, 255];
    if (y >= 30 && y < 33 && x >= 58 && x < 63) c = [90, 88, 86, 255];
    return c;
  });
}

function tileGate(r) {
  // the open warehouse gate: dark inside, the doors folded back, a lamp above
  r.fill((x, y) => {
    let c = brickPx(x, y, 71);
    if (x >= 8 && x < 56 && y >= 6) {
      const d = Math.min(x - 8, 55 - x) / 24;
      c = lerp([10, 9, 10], [30, 24, 22], d * 0.4 + (y - 6) / 58 * 0.6);
      if (y > 54) c = lerp(c, [50, 44, 40], 0.5);                               // the floor inside
      if (x < 14 || x >= 50) c = woodPx(x, y, 72, [110, 66, 40]);                // folded doors
      if ((x === 14 || x === 49) && y > 6) c = [30, 20, 14, 255];
    }
    if (y < 6 && x >= 6 && x < 58) c = scale([72, 66, 60], 0.9 + hash(x >> 2, 1, 73) * 0.2);   // steel lintel
    if (y >= 1 && y < 4 && x >= 28 && x < 36) c = [250, 220, 150, 255];
    return c;
  });
}

function tilePoster(r) {
  r.fill((x, y) => brickPx(x, y, 81));
  // a yellow fair poster with a ferris wheel, and a red boxing poster, both a bit torn
  r.rect(4, 8, 28, 40, [236, 196, 60]);
  for (let a = 0; a < 48; a++) r.set(18 + Math.cos(a / 48 * Math.PI * 2) * 8, 24 + Math.sin(a / 48 * Math.PI * 2) * 8, [170, 60, 40]);
  for (let a = 0; a < 8; a++) r.line(18, 24, 18 + Math.cos(a / 8 * Math.PI * 2) * 8, 24 + Math.sin(a / 8 * Math.PI * 2) * 8, [170, 60, 40]);
  r.line(18, 24, 13, 36, [120, 50, 40]); r.line(18, 24, 23, 36, [120, 50, 40]);
  write(r, 'SOMMER', 5, 38, [120, 30, 30]);
  write(r, 'FEST', 9, 43 - 1, [40, 40, 110]);
  r.poly([[24, 48], [32, 48], [32, 42]], brickPx(30, 46, 81));                 // torn corner
  r.rect(36, 14, 24, 34, [200, 40, 36]);
  r.rect(36, 14, 24, 8, [24, 22, 24]);
  write(r, 'BOXEN', 36, 16, [240, 230, 210]);
  r.ell(43, 32, 3.5, 4.5, [230, 180, 140]); r.ell(53, 32, 3.5, 4.5, [230, 180, 140]);
  r.rect(39, 37, 8, 7, [40, 40, 44]); r.rect(49, 37, 8, 7, [240, 240, 236]);
  write(r, '6 8', 41, 43 - 1, [250, 230, 100]);
  for (let i = 0; i < 20; i++) r.set(4 + Math.floor(hash(i, 1, 82) * 56), 8 + Math.floor(hash(i, 2, 82) * 40), [200, 190, 170]);
}

function tileGraffiti(r) {
  r.fill((x, y) => {
    let c = brickPx(x, y, 91);
    if (y >= 56) c = scale([70, 66, 64], 0.9 + hash(x >> 2, 0, 92) * 0.15);
    return c;
  });
  // the gang's sign: a black crow with spread wings, the name sprayed in red below
  const ink = [20, 18, 22];
  r.poly([[32, 16], [46, 10], [58, 14], [44, 20], [38, 26]], ink);
  r.poly([[32, 16], [18, 10], [6, 14], [20, 20], [26, 26]], ink);
  r.ell(32, 24, 6, 7, ink);
  r.ell(32, 15, 4, 4, ink);
  r.poly([[35, 14], [41, 16], [35, 17]], [200, 160, 40]);
  r.poly([[28, 30], [32, 38], [36, 30]], ink);
  r.set(33, 14, [240, 60, 40]);
  write(r, 'KRAEHEN', 14, 44, [210, 40, 36], 1);
  for (let i = 0; i < 24; i++) r.set(12 + Math.floor(hash(i, 3, 93) * 42), 44 + Math.floor(hash(i, 4, 93) * 10), [170, 30, 30]);
}

// ---- HALLE ----------------------------------------------------------------------------------

function hallFloorPx(x, y) {
  // terracotta and cream tiles in a diagonal chequer, worn paths
  const a = Math.floor((x + y) / 11), b = Math.floor((x - y + 64) / 11);
  const cream = (a + b) & 1;
  let c = cream ? lerp([196, 176, 140], [214, 198, 166], fbm(x, y, 101)) : lerp([140, 64, 42], [164, 82, 54], fbm(x, y, 102));
  if ((x + y) % 11 === 0 || (x - y + 64) % 11 === 0) c = [70, 60, 52, 255];
  c = scale(c, 0.86 + (fbm(x, y, 103) - 0.5) * 0.35);
  return c;
}

function tileHallFloor(r) { r.fill(hallFloorPx); }

function tileHallDrain(r) {
  r.fill((x, y) => {
    const dx = Math.abs(x - 31.5), dy = Math.abs(y - 31.5);
    if (dx < 10 && dy < 10) return (x + y) % 3 === 0 || dx > 8.5 || dy > 8.5 ? [60, 60, 64, 255] : [16, 16, 18, 255];
    return hallFloorPx(x, y);
  });
}

function hallWallPx(x, y, seed) {
  // white glazed tiles above, a green band, dark green tiles at the foot
  if (y >= 50) return scale([30, 74, 56], 0.84 + hash(x >> 3, y >> 3, seed) * 0.2 + ((x & 7) === 0 || (y & 7) === 2 ? -0.35 : 0));
  if (y >= 18 && y < 22) return scale([40, 110, 80], 0.9 + hash(x >> 2, 0, seed + 1) * 0.15);
  let c = lerp([206, 208, 200], [230, 232, 224], hash(x >> 3, y >> 3, seed + 2));
  if ((x & 7) === 0 || (y & 7) === 0) c = [150, 150, 142, 255];
  else if ((x & 7) === 1 && (y & 7) === 1) c = [250, 250, 246, 255];            // glaze
  c = scale(c, 0.86 + (fbm(x, y, seed + 3) - 0.5) * 0.25 - (y > 40 ? 0.08 : 0));
  return c;
}

function tileHallWall(r) { r.fill((x, y) => hallWallPx(x, y, 111)); }

function tileHallWall2(r) {
  r.fill((x, y) => hallWallPx(x, y, 121));
  // a blue fish in mosaic on the white tiles
  r.ell(30, 34, 11, 6, (x, y) => (((x + y) & 1) ? [40, 80, 160] : [60, 110, 190]));
  r.poly([[40, 34], [50, 27], [50, 41]], [40, 80, 160]);
  r.disc(24, 32, 1.4, [240, 240, 240]);
  r.set(24, 32, [10, 10, 20]);
  for (let i = 0; i < 4; i++) r.line(30 + i * 3, 29, 28 + i * 3, 39, [90, 140, 210]);
}

function tileHallWindow(r) {
  // a tall arched window in a brick arch: night glass, cast-iron bars, a glimpse of the moon
  r.fill((x, y) => {
    let c = brickPx(x, y, 131, [120, 70, 56]);
    const dx = x + 0.5 - 32, top = 22;
    const inArch = (y >= top && Math.abs(dx) < 20) || (y < top && Math.hypot(dx, y - top) < 20);
    const inFrame = (y >= top && Math.abs(dx) < 23) || (y < top && Math.hypot(dx, y - top) < 23);
    if (inFrame && !inArch) c = scale([180, 170, 150], 0.9 + hash(x, y >> 2, 132) * 0.15);
    if (inArch) {
      c = lerp([24, 30, 64], [50, 50, 96], (64 - y) / 64 * 0.6 + vnoise(x, y, 16, 133) * 0.3);
      if (Math.hypot(x - 40, y - 14) < 4) c = [220, 220, 200, 255];
      if (x === 32 || x === 31 || Math.abs(dx) === 10.5 || y === 34 || y === 50) c = [26, 34, 30, 255];
      if (y < top && Math.abs(Math.hypot(dx, y - top) - 10) < 0.8) c = [26, 34, 30, 255];
    }
    if (y >= 62) c = scale([150, 140, 124], 1);
    return c;
  });
}

function tileShutter(r) {
  // a roll shutter, pulled up a third: the dark shop behind it
  r.fill((x, y) => {
    if (x < 4 || x > 59) return hallWallPx(x, y, 141);
    if (y < 4) return [60, 66, 70, 255];
    if (y < 26) {
      const s = (y - 4) % 4;
      let c = scale([140, 146, 150], 0.8 + (s === 0 ? -0.3 : s === 1 ? 0.2 : 0) + hash(x >> 2, y >> 2, 142) * 0.1);
      if (hash(x >> 1, y >> 1, 143) > 0.93) c = lerp(c, [140, 80, 40], 0.6);      // rust
      if (y === 25) c = [40, 44, 46, 255];
      return c;
    }
    let c = lerp([8, 8, 10], [26, 22, 20], (y - 26) / 38);
    if (y > 44 && y < 48) c = [60, 50, 40, 255];                                   // the counter inside
    if (y > 38 && y < 44 && (x % 9) < 5) c = scale([120, 90, 60], 0.35);           // crates in the dark
    return c;
  });
}

function sign(r, text, bg, fg, seed) {
  r.fill((x, y) => hallWallPx(x, y + 22, seed));                                  // the wall goes on upwards
  r.rect(6, 18, 52, 18, scale(bg, 0.6));
  r.rect(7, 19, 50, 16, bg);
  const w = textWidth(text, 2);
  write(r, text, Math.round(32 - w / 2), 22, fg, 2);
  r.rect(7, 19, 50, 1, scale(bg, 1.3));
  for (const x of [12, 52]) r.rect(x, 12, 1, 6, [50, 50, 54]);
}

// ---- JAHRMARKT ------------------------------------------------------------------------------

function tileSawdust(r) {
  r.fill((x, y) => {
    const n = fbm(x, y, 201);
    let c = lerp([40, 50, 34], [76, 80, 50], n * 1.2);
    if (n > 0.55) c = lerp(c, [150, 120, 72], (n - 0.55) * 3);                    // sawdust
    const h = hash(x, y, 202);
    if (h > 0.96) c = [196, 170, 96, 255];                                         // straw
    else if (h < 0.05) c = scale(c, 0.7);
    return c;
  });
}

function tileGrass(r) {
  r.fill((x, y) => {
    let c = lerp([20, 36, 30], [38, 58, 40], fbm(x, y, 211));
    const blade = hash(x, y, 212);
    if (blade > 0.88) c = scale(c, 1.3);
    else if (blade < 0.1) c = scale(c, 0.75);
    return c;
  });
}

function tileFence(r) {
  // a board fence, painted long ago, with posts and a string of bulbs along the top
  r.fill((x, y) => {
    const b = Math.floor(x / 8);
    const col = [[200, 190, 160], [176, 60, 50], [60, 90, 140]][b % 3];
    let c = woodPx(y, x, 221 + b, col);
    c = scale(c, 0.84 + hash(b, 0, 222) * 0.2);
    if (x % 8 === 0) c = [36, 30, 26, 255];
    if (x % 32 < 3) c = woodPx(y, x, 223, [90, 70, 50]);
    if (y < 4) c = scale([80, 62, 46], 0.9);
    if (y > 58) c = scale(c, 0.6);
    return c;
  });
  for (let x = 4; x < 64; x += 8) { r.disc(x, 6.5, 1.6, [255, 220, 140]); r.set(x, 5, [255, 250, 220]); }
}

function tileBooth(r) {
  // a prize booth: warm light inside, teddies on the shelves, a painted counter
  r.fill((x, y) => {
    if (x < 3 || x > 60) return woodPx(y, x, 231, [150, 40, 40]);
    if (y < 40) {
      let c = lerp([220, 170, 90], [150, 90, 50], y / 40);
      if (y === 14 || y === 28) c = [90, 56, 30, 255];
      return c;
    }
    let c = ((x >> 3) & 1) ? [60, 110, 170, 255] : [230, 200, 80, 255];
    c = scale(c, 0.8 + hash(x >> 3, 0, 232) * 0.15 - (y > 58 ? 0.3 : 0));
    if (y === 40 || y === 41) c = [240, 230, 210, 255];
    return c;
  });
  const bear = [[10, [170, 110, 60]], [22, [240, 240, 236]], [34, [220, 120, 160]], [46, [120, 80, 50]]];
  for (const [x, c] of bear) for (const y of [8, 22]) {
    r.ell(x + 3, y + 2, 4, 4, scale(c, 0.95));
    r.disc(x + 3, y - 3, 3, c);
    r.disc(x + 1, y - 5.5, 1.2, c); r.disc(x + 5, y - 5.5, 1.2, c);
    r.set(x + 2, y - 3, [20, 16, 16]); r.set(x + 4, y - 3, [20, 16, 16]);
  }
  for (const x of [8, 20, 32, 44, 56]) r.rect(x, 36, 3, 4, [230, 60, 60]);        // lottery tickets on the counter
}

function awning(r, text, bg) {
  // the upper part of a booth: a sign with bulbs, and below it the striped awning with scallops
  r.fill((x, y) => {
    if (y < 34) {
      let c = scale(bg, 0.9 + (fbm(x, y, 241) - 0.5) * 0.2);
      if (y < 3 || y > 30 || x < 2 || x > 61) c = [40, 30, 40, 255];
      return c;
    }
    const stripe = ((x >> 3) & 1) ? [236, 232, 220] : [200, 40, 44];
    const sc = 56 + Math.round(Math.sin(((x & 7) + 0.5) / 8 * Math.PI) * 6);
    if (y > sc) return [0, 0, 0, 0];
    return scale(stripe, 0.8 + (y - 34) / 60);
  });
  const w = textWidth(text, 2);
  write(r, text, Math.round(32 - w / 2), 11, [255, 244, 200], 2);
  for (let x = 4; x < 62; x += 6) { r.disc(x, 4.5, 1.4, [255, 230, 150]); r.disc(x, 29.5, 1.4, [255, 230, 150]); }
  // below the scallops: the booth's lit back wall (these pixels are not transparent in the atlas)
  for (let y = 34; y < 64; y++) for (let x = 0; x < 64; x++) if (!r.get(x, y)) r.set(x, y, lerp([220, 170, 90], [240, 200, 120], (y - 50) / 14));
}

function tileTent(r) {
  // striped canvas with a dark opening between two flaps tied back
  r.fill((x, y) => {
    const stripe = ((x >> 3) & 1) ? [120, 50, 130] : [230, 190, 70];
    let c = scale(stripe, 0.75 + vnoise(x, y, 8, 251) * 0.25);
    const half = 4 + (y / 64) * 16;
    if (Math.abs(x + 0.5 - 32) < half && y > 4) c = lerp([8, 6, 10], [24, 16, 20], y / 64);
    if (Math.abs(Math.abs(x + 0.5 - 32) - half) < 1.2 && y > 4) c = scale(stripe, 0.5);
    if (y > 60) c = scale(c, 0.6);
    return c;
  });
  r.rect(8, 34, 4, 3, [200, 160, 60]); r.rect(52, 34, 4, 3, [200, 160, 60]);
}

function tileTentTop(r) {
  r.fill((x, y) => {
    const lean = (x - 32) * (1 - y / 64) * 0.6;
    const stripe = (((x - lean) >> 3) & 1) ? [120, 50, 130] : [230, 190, 70];
    let c = scale(stripe, 0.7 + vnoise(x, y, 8, 261) * 0.25 + y / 250);
    const sc = 52 + Math.round(Math.sin(((x & 7) + 0.5) / 8 * Math.PI) * 5);
    if (y > sc - 3 && y <= sc) c = [210, 40, 50, 255];
    if (y > sc) c = scale([120, 50, 130], 0.6);
    return c;
  });
  // a string of pennants across
  for (let x = 0; x < 64; x += 8) r.poly([[x, 10], [x + 6, 10], [x + 3, 17]], [[250, 80, 60], [80, 180, 240], [250, 230, 90]][(x >> 3) % 3]);
  r.line(0, 10, 64, 10, [40, 30, 30]);
}

function tileGallery(r) {
  // a shooting gallery: rows of round targets and tin cans, lit from above
  r.fill((x, y) => {
    if (x < 3 || x > 60) return woodPx(y, x, 271, [60, 110, 60]);
    if (y < 40) return lerp([60, 40, 60], [110, 70, 80], y / 40);
    let c = ((x >> 2) & 1) ? [230, 60, 50, 255] : [240, 236, 220, 255];
    if (y === 40) c = [240, 230, 210, 255];
    return scale(c, y > 58 ? 0.6 : 0.9);
  });
  for (let i = 0; i < 5; i++) {
    const x = 9 + i * 11.5;
    r.disc(x, 11, 4.5, [240, 236, 220]); r.disc(x, 11, 3, [220, 40, 40]); r.disc(x, 11, 1.4, [240, 236, 220]);
  }
  for (let i = 0; i < 7; i++) {
    const x = 8 + i * 8;
    r.rect(x, 26, 5, 8, [190, 196, 204]); r.rect(x, 28, 5, 3, [[200, 50, 50], [60, 100, 200], [240, 200, 60]][i % 3]);
  }
  r.rect(4, 34, 56, 2, [80, 56, 40]);
}

// ---- atlases ----------------------------------------------------------------------------------

function atlasOf(tiles) {
  const cv = new Canvas(256, 256);
  tiles.forEach((fn, i) => fn(region(cv, (i & 3) * 64, (i >> 2) * 64, 64, 64)));
  // fill unused tiles with a neutral grey, so the palette has no holes
  for (let i = tiles.length; i < 16; i++) region(cv, (i & 3) * 64, (i >> 2) * 64, 64, 64).fill(() => [90, 90, 90, 255]);
  return cv;
}

const hafen = () => atlasOf([tileCobble, tilePlanks, tileWater, tileKerb, tileBrick, tileLoft, tileGate, tilePoster, tileGraffiti]);
const halle = () => atlasOf([tileHallFloor, tileHallDrain, tileHallWall, tileHallWall2, tileHallWindow, tileShutter,
  (r) => sign(r, 'FISCH', [30, 60, 140], [240, 240, 230], 151), (r) => sign(r, 'OBST', [40, 110, 50], [250, 240, 200], 152),
  tileArch, tileArchTop]);
const jahrmarkt = () => atlasOf([tileSawdust, tileGrass, tileFence, tileBooth, (r) => awning(r, 'LOSE', [40, 90, 170]),
  tileTent, tileTentTop, tileGallery, (r) => awning(r, 'PENG!', [150, 40, 110])]);

function tileArch(r) {
  // a dark archway through the wall (enemies come out of it)
  r.fill((x, y) => {
    let c = hallWallPx(x, y, 161);
    const dx = x + 0.5 - 32;
    const inside = (y >= 20 && Math.abs(dx) < 22) || (y < 20 && Math.hypot(dx, y - 20) < 22);
    const frame = (y >= 20 && Math.abs(dx) < 26) || (y < 20 && Math.hypot(dx, y - 20) < 26);
    if (frame && !inside) c = scale([170, 160, 140], 0.85 + hash(Math.floor(Math.atan2(y - 20, dx) * 5), 0, 162) * 0.2);
    if (inside) c = lerp([6, 6, 8], [22, 20, 22], clamp(y / 64) * 0.7 + (1 - Math.abs(dx) / 22) * 0.2);
    return c;
  });
}

function tileArchTop(r) {
  r.fill((x, y) => {
    let c = brickPx(x, y, 171, [120, 70, 56]);
    if (y > 44) c = hallWallPx(x, y - 44, 172);
    if (Math.abs(x + 0.5 - 32) < 6 && y > 48) c = scale([190, 180, 160], 0.9 + hash(x, y, 173) * 0.1);   // keystone
    if (y < 8) c = scale([60, 64, 66], 0.9);                                       // iron beam
    return c;
  });
  r.disc(32, 30, 4, [255, 224, 160]);                                             // a small lamp over the arch
  r.rect(31, 20, 2, 7, [40, 40, 44]);
}

// ---- HUD ------------------------------------------------------------------------------------

const SKIN = [230, 180, 140];
const PORTRAITS = [
  { name: 'jule', skin: SKIN, hair: [184, 74, 34], style: 'ponytail', band: [245, 245, 240], top: [76, 112, 180], inner: [210, 40, 36] },
  { name: 'ben', skin: [204, 152, 118], hair: [26, 20, 18], style: 'flat', top: [142, 148, 154], brow: true },
  { name: 'kraehe', skin: SKIN, hair: [50, 40, 34], style: 'spiky', top: [36, 36, 40], inner: [220, 220, 214] },
  { name: 'kraehe2', skin: [200, 148, 112], hair: [204, 36, 26], style: 'mohawk', top: [92, 56, 36], glasses: true },
  { name: 'spatz', skin: SKIN, hair: [100, 70, 40], style: 'cap', cap: [184, 36, 30], top: [220, 178, 46] },
  { name: 'elster', skin: [226, 180, 154], hair: [16, 16, 20], style: 'big', streak: true, top: [26, 26, 30], inner: [236, 236, 240], lips: true },
  { name: 'raufbold', skin: [204, 148, 112], hair: [46, 30, 20], style: 'bald', beard: true, top: [72, 98, 144], inner: [224, 220, 204], wide: true },
  { name: 'hinnerk', skin: [210, 144, 108], hair: [128, 108, 86], style: 'hardhat', hat: [245, 204, 36], stache: true, top: [230, 118, 30], wide: true },
  { name: 'pit', skin: SKIN, hair: [236, 204, 112], style: 'mullet', glasses: true, top: [200, 36, 36], stripe: [240, 240, 236] },
  { name: 'pat', skin: SKIN, hair: [236, 204, 112], style: 'mullet', glasses: true, top: [40, 66, 184], stripe: [240, 240, 236] },
  { name: 'rabe', skin: [214, 174, 148], hair: [20, 20, 26], style: 'slick', top: [22, 22, 28], scarf: [240, 240, 236], thin: true },
];

function portrait(r, p) {
  const ink = [16, 14, 18];
  const w = p.wide ? 10 : 8.5;
  // shoulders and the collar
  r.ell(12, 25, w + 2, 7, p.top);
  if (p.inner) r.poly([[9, 19], [15, 19], [12, 24]], p.inner);
  if (p.stripe) { r.line(4, 21, 7, 24, p.stripe); r.line(20, 21, 17, 24, p.stripe); }
  if (p.scarf) { r.poly([[8, 18], [16, 18], [14, 24], [12, 21], [10, 24]], p.scarf); }
  // neck and head
  r.rect(10, 15, 5, 5, scale(p.skin, 0.85));
  const hw = p.thin ? 5.2 : p.wide ? 6.6 : 5.8;
  r.ell(12, 11, hw, 6.8, (x, y, dx) => scale(p.skin, 1.05 - dx * 0.12));
  // hair
  const h = p.hair;
  switch (p.style) {
    case 'ponytail':
      r.ell(12, 6.5, 6.2, 3.6, h); r.rect(6, 6, 2, 6, h);
      r.ell(19.5, 9, 2.4, 5, scale(h, 0.9));
      r.rect(6, 7, 12, 1, p.band);
      break;
    case 'flat': r.rect(6, 3, 12, 4, h); r.rect(6, 6, 1, 3, h); r.rect(17, 6, 1, 3, h); break;
    case 'spiky':
      for (let i = 0; i < 5; i++) r.poly([[6 + i * 2.6, 7], [7.3 + i * 2.6, 1], [8.6 + i * 2.6, 7]], h);
      r.rect(6, 5, 12, 2, h);
      break;
    case 'mohawk': r.rect(10.5, 0, 3, 7, h); r.rect(11, 0, 2, 1, scale(h, 1.3)); break;
    case 'cap':
      r.ell(12, 6, 6.4, 3.4, p.cap); r.rect(4, 6, 4, 2, scale(p.cap, 0.75));
      r.rect(6, 8, 1, 3, h); r.rect(17, 8, 1, 3, h);
      break;
    case 'big':
      r.ell(12, 8, 9, 7.5, h);
      r.ell(12, 12, 5.4, 6, (x, y, dx) => scale(p.skin, 1.05 - dx * 0.12));
      if (p.streak) r.line(15, 2, 17, 9, [230, 230, 236], 2);
      break;
    case 'hardhat':
      r.ell(12, 6, 7.4, 4.2, p.hat); r.rect(3, 7, 18, 2, scale(p.hat, 0.8));
      r.rect(6, 9, 1, 3, h); r.rect(17, 9, 1, 3, h);
      break;
    case 'mullet':
      r.ell(12, 6, 6.2, 3.4, h); r.rect(5.5, 6, 2, 8, h); r.rect(16.5, 6, 2, 8, h);
      r.rect(17, 12, 3, 6, scale(h, 0.9)); r.rect(4, 12, 3, 6, scale(h, 0.9));
      break;
    case 'slick': r.ell(12, 6, 6, 3.2, h); r.line(7, 5, 17, 4, scale(h, 1.8)); r.rect(6, 6, 1, 4, h); break;
    default: r.ell(12, 5.5, 5, 2, scale(p.skin, 1.12));                          // bald: a shine
  }
  // face
  if (p.glasses) { r.rect(7, 10, 4, 2, ink); r.rect(13, 10, 4, 2, ink); r.rect(11, 10, 2, 1, ink); r.set(8, 10, [120, 140, 170]); r.set(14, 10, [120, 140, 170]); }
  else { r.set(9, 11, ink); r.set(15, 11, ink); r.line(8, 9, 10, 9, p.brow ? ink : scale(p.hair, 0.8)); r.line(14, 9, 16, 9, p.brow ? ink : scale(p.hair, 0.8)); }
  r.set(12, 13, scale(p.skin, 0.75));
  if (p.stache) r.rect(9, 14, 7, 2, p.hair);
  if (p.beard) r.ell(12, 16, 5, 3.4, p.hair);
  r.line(10, 15.5, 14, 15.5, p.lips ? [180, 40, 60] : scale(p.skin, 0.6));
  r.outline([14, 12, 16, 255]);
}

function iconPx(r, i) {
  const ink = [18, 16, 20];
  switch (i) {
    case 0: // apple
      r.disc(8, 9.5, 5.6, (x, y) => lerp([236, 60, 50], [150, 20, 24], (x + y - 6) / 18));
      r.line(8, 4, 9, 1, [90, 60, 30]); r.ell(11, 3, 2.4, 1.2, [80, 160, 60]); r.set(6, 7, [255, 180, 170]);
      break;
    case 1: // fish roll
      r.ell(8, 10, 7, 3.4, [216, 160, 90]); r.ell(8, 8.5, 6.6, 2, [236, 190, 120]);
      r.rect(2, 9, 12, 2, [110, 160, 70]); r.rect(3, 8, 10, 1, [230, 226, 210]);
      break;
    case 2: // sausage in a roll with mustard
      r.ell(8, 10, 7, 3, [220, 166, 96]); r.ell(8, 8, 7.4, 1.8, [160, 70, 40]); r.line(3, 7.5, 13, 7.5, [240, 200, 40]);
      break;
    case 3: // coins
      for (const [x, y] of [[5, 11], [10, 11], [7.5, 7]]) { r.disc(x, y, 3.6, [240, 200, 80]); r.disc(x, y, 2.2, [200, 150, 40]); r.set(x - 1, y - 1, [255, 240, 170]); }
      break;
    case 4: // lucky pig
      r.ell(8, 9, 6, 4.6, [250, 170, 190]); r.ell(13, 9, 2, 2, [240, 140, 160]); r.set(13, 9, [120, 50, 70]);
      r.poly([[5, 5], [6, 2], [8, 5]], [240, 150, 170]); r.set(10, 7, ink); r.rect(4, 13, 2, 2, [230, 140, 160]); r.rect(10, 13, 2, 2, [230, 140, 160]);
      break;
    case 5: // heart (a life)
      r.disc(5, 6, 3.4, [230, 40, 50]); r.disc(11, 6, 3.4, [230, 40, 50]); r.poly([[1.8, 7], [14.2, 7], [8, 14]], [230, 40, 50]); r.set(4, 4, [255, 170, 170]);
      break;
    case 6: // fist
      r.rect(3, 5, 10, 8, SKIN); for (const x of [3, 5.5, 8, 10.5]) r.line(x, 5, x, 8, scale(SKIN, 0.7));
      r.rect(2, 8, 3, 4, scale(SKIN, 0.9)); r.rect(4, 13, 8, 2, [200, 50, 40]);
      break;
    case 7: // star
      r.poly([[8, 1], [10, 6], [15, 6], [11, 9], [12.5, 15], [8, 11.5], [3.5, 15], [5, 9], [1, 6], [6, 6]], [250, 220, 70]);
      break;
    case 8: // crow
      { const cr = [70, 70, 96]; r.poly([[8, 7], [15, 3], [12, 8], [8, 11]], cr); r.poly([[8, 7], [1, 3], [4, 8], [8, 11]], cr); r.ell(8, 9, 2.5, 3, cr); r.set(8, 8, [230, 60, 40]); }
      break;
    case 9: // bottle
      r.rect(7, 1, 2, 4, [40, 120, 60]); r.rect(5, 5, 6, 10, [40, 120, 60]); r.rect(6, 6, 1, 7, [140, 220, 150]); r.rect(5, 8, 6, 3, [230, 220, 190]);
      break;
    case 10: // the door arrow (where enemies come from)
      r.poly([[2, 6], [9, 6], [9, 2], [15, 8], [9, 14], [9, 10], [2, 10]], [250, 210, 60]);
      break;
    case 11: // a clock (time bonus)
      r.disc(8, 8, 6.5, [240, 240, 230]); r.line(8, 8, 8, 3.5, ink); r.line(8, 8, 11, 9, ink);
      break;
    default:
  }
}

const BUTTONS = [
  (r) => { for (let i = 2; i < 10; i++) { r.set(i, 2, [230, 140, 200]); r.set(i, 9, [230, 140, 200]); r.set(2, i, [230, 140, 200]); r.set(9, i, [230, 140, 200]); } },
  (r) => { r.line(6, 2, 2, 9, [90, 220, 180]); r.line(6, 2, 10, 9, [90, 220, 180]); r.line(2, 9, 10, 9, [90, 220, 180]); },
  (r) => { for (let a = 0; a < 40; a++) r.set(6 + Math.cos(a / 40 * Math.PI * 2) * 4, 6 + Math.sin(a / 40 * Math.PI * 2) * 4, [240, 90, 90]); },
  (r) => { r.line(2, 2, 10, 10, [120, 160, 240]); r.line(10, 2, 2, 10, [120, 160, 240]); },
];

// big letters for "LOS!" (the camera goes on)
const BIG = {
  L: ['##....', '##....', '##....', '##....', '##....', '##....', '######', '######'],
  O: ['.####.', '######', '##..##', '##..##', '##..##', '##..##', '######', '.####.'],
  S: ['.#####', '######', '##....', '#####.', '.#####', '....##', '######', '#####.'],
  '!': ['..##..', '..##..', '..##..', '..##..', '..##..', '......', '..##..', '..##..'],
};

function hudTexture() {
  const cv = new Canvas(256, 64);
  PORTRAITS.forEach((p, i) => portrait(region(cv, i < 10 ? i * 24 : 0, i < 10 ? 0 : 24, 24, 24), p));
  for (let i = 0; i < 12; i++) {
    const r = region(cv, 24 + i * 16, 24, 16, 16);
    iconPx(r, i);
    r.outline([14, 12, 16, 255]);
  }
  // "LOS!" with a dark outline, and an arrow
  const lr = region(cv, 0, 40, 64, 24);
  let cx = 4;
  for (const ch of 'LOS!') {
    BIG[ch].forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p === '#') lr.rect(cx + gx * 2, 4 + gy * 2, 2, 2, lerp([255, 240, 120], [240, 120, 30], gy / 8));
    }));
    cx += ch === '!' ? 10 : 14;
  }
  lr.outline([30, 10, 10, 255]);
  lr.outline([30, 10, 10, 255]);
  const ar = region(cv, 64, 40, 24, 24);
  ar.poly([[2, 8], [12, 8], [12, 2], [22, 12], [12, 22], [12, 16], [2, 16]], (x, y) => lerp([255, 236, 110], [240, 110, 30], y / 22));
  ar.outline([30, 10, 10, 255]);
  BUTTONS.forEach((fn, i) => {
    const r = region(cv, 88 + i * 12, 40, 12, 12);
    r.disc(6, 6, 5.8, [30, 30, 34, 255]);
    fn(r);
  });
  return cv;
}

// ---- effects --------------------------------------------------------------------------------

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
    put(x, y, [255, 255, 255], (1 - d) ** 2 * 1.05);                                             // glow
    const n = 0.55 + 0.45 * vnoise(x * 2, y * 2, 16, 301);
    put(32 + x, y, [170, 160, 146], Math.max(0, 1 - d * 1.05) ** 1.2 * n);                        // dust
    put(64 + x, y, [255, 255, 255], Math.max(0, 1 - Math.abs(d - 0.8) * 7));                     // ring
    const spikes = 0.55 + 0.45 * Math.abs(Math.cos(a * 4)) ** 3 + (Math.abs(Math.cos(a * 4 + 0.4)) ** 8) * 0.2;
    put(96 + x, y, d < spikes * 0.55 ? [255, 250, 220] : [255, 200, 80], d < spikes ? (d < spikes * 0.55 ? 1 : 1 - (d - spikes * 0.55) / (spikes * 0.45) * 0.6) : 0);   // impact star
  }
  // a crow in two frames: bright, so that subtractive drawing makes a dark silhouette
  const crow = (ox, up) => {
    const r = region(cv, ox, 32, 32, 32);
    const c = [200, 200, 200];
    r.ell(16, 18, 5, 3.4, c);
    r.disc(22, 16, 2.6, c);
    r.poly([[24, 15.5], [28, 16.5], [24, 17.5]], [160, 150, 120]);
    r.poly([[11, 18], [6, 16], [3, 20], [10, 20]], c);
    if (up) { r.poly([[13, 17], [8, 4], [12, 6], [18, 16]], c); r.poly([[15, 16], [20, 3], [22, 7], [19, 17]], c); }
    else { r.poly([[13, 19], [6, 29], [11, 28], [18, 20]], c); r.poly([[15, 19], [19, 30], [22, 27], [19, 19]], c); }
  };
  crow(0, true);
  crow(32, false);
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = x + 0.5 - 8, dy = y + 0.5 - 8;
    const d = Math.hypot(dx, dy) / 8;
    if (Math.abs(dx * 0.8 + dy * 0.4) < 2.2 - Math.abs(dy) * 0.2 && Math.abs(dy) < 6) put(64 + x, 32 + y, [200, 240, 210], 0.9);   // shard
    const s = Math.max(0, 1 - Math.abs(dx) / 0.9) * Math.max(0, 1 - Math.abs(dy) / 7) + Math.max(0, 1 - Math.abs(dy) / 0.9) * Math.max(0, 1 - Math.abs(dx) / 7);
    put(80 + x, 32 + y, [255, 240, 200], Math.max(s, (1 - d * 2.4) * 1.2));                      // sparkle
    const a = Math.atan2(dy, dx);
    const star = 0.5 + 0.5 * Math.abs(Math.cos(a * 2.5));
    put(96 + x, 32 + y, [255, 230, 80], d < star * 0.95 ? 1 : 0);                                // dizzy star
    const drop = dy > -6 && Math.hypot(dx, dy - 2) < 4 - Math.max(0, -dy) * 0.0 || (dy < 2 && Math.abs(dx) < (dy + 6) / 2.2 && dy > -6);
    put(112 + x, 32 + y, [160, 200, 255], drop ? 0.9 : 0);                                       // drop
    put(64 + x, 48 + y, [255, 220, 150], (1 - d) ** 1.5 * 1.2);                                  // small bulb glow
  }
  return cv;
}

// ---- logo and icon --------------------------------------------------------------------------

const FONT = {
  F: ['######', '######', '##....', '#####.', '#####.', '##....', '##....', '##....'],
  A: ['.####.', '######', '##..##', '##..##', '######', '######', '##..##', '##..##'],
  U: ['##..##', '##..##', '##..##', '##..##', '##..##', '##..##', '######', '.####.'],
  S: ['.#####', '######', '##....', '#####.', '.#####', '....##', '######', '#####.'],
  T: ['######', '######', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..'],
  R: ['#####.', '######', '##..##', '#####.', '####..', '##.##.', '##..##', '##..##'],
  E: ['######', '######', '##....', '#####.', '#####.', '##....', '######', '######'],
  G: ['.#####', '######', '##....', '##.###', '##.###', '##..##', '######', '.####.'],
  L: ['##....', '##....', '##....', '##....', '##....', '##....', '######', '######'],
};

function logo() {
  const s = 3, gap = 3, pad = 6, top = 4;
  const str = 'FAUSTREGEL';
  const mask = new Set();
  let cx = 0;
  [...str].forEach((ch, i) => {
    const slant = 0;
    FONT[ch].forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let k = 0; k < s; k++) mask.add(`${cx + gx * s + k + Math.round((7 - gy) * 0.8) + slant},${top + gy * s + j}`);
    }));
    cx += 6 * s + gap;
    void i;
  });
  const w = cx - gap + 8;
  const h = top + 8 * s + 14;
  const cv = new Canvas(w + pad * 2, h + pad * 2);
  const has = (x, y) => mask.has(`${x},${y}`);
  // a purple shadow down and right, a black outline, then hot letters with a yellow top
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let d = 1; d <= 4; d++) cv.set(x + pad + d, y + pad + d, [70, 30, 110, 255]);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.abs(dx) + Math.abs(dy) <= 3) cv.set(x + pad + dx, y + pad + dy, [16, 8, 12, 255]);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const ly = (y - top) / (8 * s);
    const q = Math.floor(ly * 8) / 7;                                              // eight bands (the logo has 16 colours)
    let c = q < 0.5 ? lerp([255, 236, 96], [250, 150, 40], q * 2) : lerp([240, 100, 30], [180, 30, 30], (q - 0.5) * 2);
    if (!has(x, y - 1)) c = [255, 252, 210, 255];
    else if (!has(x, y + 1)) c = scale(c, 0.65);
    cv.set(x + pad, y + pad, c);
  }
  // the subtitle in small letters, centred
  const r = region(cv, 0, 0, cv.w, cv.h);
  const sub = 'MÖWENHAFEN 1986';
  const sw = textWidth(sub, 1);
  const sx = Math.round(cv.w / 2 - sw / 2), sy = top + 8 * s + pad + 7;
  r.rect(sx - 4, sy - 2, sw + 8, 9, [16, 8, 12, 255]);
  write(r, sub, sx, sy, [120, 220, 240, 255]);
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  const r = region(cv, 0, 0, 16, 16);
  r.disc(8, 8, 7.5, [200, 40, 36, 255]);
  r.rect(4, 5, 8, 6, [236, 186, 146, 255]);
  for (const x of [4, 6, 8, 10]) r.line(x, 5, x, 7, [190, 140, 110, 255]);
  r.rect(3, 7, 2, 3, [220, 170, 130, 255]);
  r.rect(5, 11, 6, 2, [250, 240, 230, 255]);
  r.outline([20, 8, 10, 255]);
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/brawl-art.js <vorlagen-ordner>');
  process.exit(1);
}
const out = path.join(dir, 'assets');
fs.mkdirSync(out, { recursive: true });
const files = {
  'hafen.png': hafen(), 'halle.png': halle(), 'jahrmarkt.png': jahrmarkt(),
  'hud.png': hudTexture(), 'fx.png': fxTexture(), 'logo.png': logo(), 'icon.png': icon(),
};
for (const [name, cv] of Object.entries(files)) {
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(`${name}: ${cv.w} x ${cv.h}, ${cv.colours()} Farben`);
}
