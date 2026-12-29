// 2D graphics of the stealth template KATZENSPRUNG (a villa on a lake, autumn 1928):
//   assets/villa.png    256x256 texture atlas (8 bpp), 16 tiles of 64x64 in rows of four:
//                       floors: lawn, gravel, herringbone parquet, red carpet, marble chequers,
//                       old floorboards (they creak), rough planks, water;
//                       walls: hedge, hedge top, garden wall, plastered facade with a stone base,
//                       green damask above panelling, red stripes above panelling, bookshelf,
//                       double door. A wall face is two rows of 1.28 m: the lower half of a
//                       wall texture is the lower part of the wall.
//   assets/hud.png      16x16 icons (pebbles, ether, key, note, loot, eye in three states,
//                       question and exclamation mark, sleep, lockpick, moon, bell, paw, boots)
//                       and 12x12 button symbols (8 bpp, transparent background)
//   assets/fx.png       128x64 (8 bpp, black = transparent, semi-transparent): glow, soft disc,
//                       ring, glint, moon, dust, sleep letter, pebble
//   assets/logo.png     the title in two lines, moonlit silver with a cat on the first line (4 bpp)
//   assets/icon.png     16x16 Memory Card icon: a cat's head in front of the moon (4 bpp)
// The figures and props come from models.js, the levels are text in src/levels.h.
//   node tools/gen-assets/sneak-art.js <template-dir>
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

function woodPx(u, v, seed, base) {
  const g = vnoise(u * 4, v * 0.5, 16, seed) * 0.6 + vnoise(u * 8, v, 8, seed + 3) * 0.4;
  let c = lerp(scale(base, 0.66), scale(base, 1.16), g);
  if (hash(u >> 1, v >> 3, seed + 9) > 0.95) c = scale(c, 0.72);
  return c;
}

// ---- floors ---------------------------------------------------------------------------------

function tileLawn(r) {
  r.fill((x, y) => {
    const n = fbm(x, y, 11);
    let c = lerp([44, 70, 40], [86, 116, 62], n * 1.3 - 0.1);
    const blade = hash(x, y, 12);
    if (blade > 0.86) c = scale(c, 1.22);
    else if (blade < 0.1) c = scale(c, 0.78);
    if (hash(x >> 2, y >> 2, 13) > 0.985) c = [170, 160, 90, 255];            // a few dry leaves
    return c;
  });
}

function tileGravel(r) {
  r.fill((x, y) => {
    const v = voronoi(x, y, 9, 21);
    let c = scale([150, 142, 128], 0.7 + hash(v.id, 3, 22) * 0.45);
    c = scale(c, 0.8 + clamp(1 - v.d1 / 4.5) * 0.35);
    if (v.d2 - v.d1 < 1.1) c = scale(c, 0.55);
    return c;
  });
}

function tileParquet(r) {
  // herringbone: blocks of 32 x 8, turned by 90 degrees in each half
  r.fill((x, y) => {
    const a = (x + y) & 63, b = (x - y + 64) & 63;
    const k = Math.floor(a / 16);
    const horiz = (Math.floor(x / 8) + Math.floor(y / 8)) & 1;
    const u = horiz ? x : y, v = horiz ? y : x;
    const id = Math.floor(u / 32) * 7 + Math.floor(v / 8) * 3 + horiz * 11 + k * 0;
    let c = woodPx(u + id * 13, v, 31 + (id % 5), [140, 92, 52]);
    c = scale(c, 0.86 + hash(id, 1, 32) * 0.26);
    if ((v & 7) === 0 || (u & 31) === 0) c = scale(c, 0.55);
    void b;
    return c;
  });
}

function tileCarpet(r) {
  r.fill((x, y) => {
    const fx = Math.abs(((x + 0.5) % 32) - 16) / 16, fy = Math.abs(((y + 0.5) % 32) - 16) / 16;
    let c = [118, 26, 28, 255];
    const d = fx + fy;
    if (Math.abs(d - 0.62) < 0.08) c = [176, 130, 56, 255];                    // gold diamond
    else if (d < 0.3) c = [70, 18, 26, 255];
    else if (Math.abs(Math.max(fx, fy) - 0.92) < 0.05) c = [40, 30, 60, 255];  // dark frame lines
    c = scale(c, 0.88 + hash(x, y, 41) * 0.2);                                 // pile
    return c;
  });
}

function tileMarble(r) {
  r.fill((x, y) => {
    const white = ((x >> 5) + (y >> 5)) & 1;
    const vein = Math.abs(Math.sin((x * 0.7 + y * 0.4 + fbm(x, y, 51) * 22) * 0.35));
    let c = white ? lerp([206, 202, 192], [236, 232, 224], fbm(x, y, 52)) : lerp([30, 34, 40], [58, 62, 70], fbm(x, y, 53));
    if (vein < 0.06) c = white ? scale(c, 0.78) : scale(c, 1.5);
    if ((x & 31) === 0 || (y & 31) === 0) c = scale(c, 0.6);
    return c;
  });
}

function tileBoards(r) {
  // old wide floorboards: four boards, nails, dark gaps, worn in the middle
  r.fill((x, y) => {
    const b = Math.floor(y / 16);
    let c = woodPx(x + b * 23, y, 61 + b, [116, 86, 60]);
    c = scale(c, 0.8 + hash(b, 2, 62) * 0.25 + clamp(1 - Math.abs(x - 32) / 26) * 0.08);
    if ((y & 15) === 0) c = [30, 22, 16, 255];
    const joint = (b * 21 + 9) & 63;
    if (x === joint) c = scale(c, 0.5);
    if ((x === ((joint + 4) & 63) || x === ((joint + 60) & 63)) && ((y & 15) === 4 || (y & 15) === 11)) c = [48, 44, 42, 255];
    return c;
  });
}

function tilePlanks(r) {
  r.fill((x, y) => {
    const b = Math.floor(x / 13);
    let c = woodPx(y + b * 7, x, 71 + b, [104, 80, 58]);
    c = scale(c, 0.76 + hash(b, 5, 72) * 0.3);
    if (x % 13 === 0) c = [26, 20, 16, 255];
    if (hash(x >> 2, y >> 2, 73) > 0.97) c = scale(c, 0.6);
    return c;
  });
}

function tileWater(r) {
  r.fill((x, y) => {
    const w = vnoise(x, y * 2, 16, 81) * 0.6 + vnoise(x * 2, y, 8, 82) * 0.4;
    let c = lerp([16, 30, 52], [44, 74, 104], w);
    const ripple = Math.sin((x + vnoise(x, y, 16, 83) * 24) * Math.PI * 2 * 3 / 64 + y * 0.25);
    if (ripple > 0.93) c = lerp(c, [170, 196, 220], 0.55);
    return c;
  });
}

// ---- walls ----------------------------------------------------------------------------------

function hedgePx(x, y, seed, light) {
  const v = voronoi(x, y, 11, seed);
  let c = scale([40, 74, 42], 0.65 + hash(v.id, 1, seed + 1) * 0.55);
  c = scale(c, 0.7 + clamp(1 - v.d1 / 4) * 0.45 + light);
  if (v.d2 - v.d1 < 0.9) c = scale(c, 0.6);
  return c;
}

function tileHedge(r) {
  r.fill((x, y) => {
    let c = hedgePx(x, y, 91, (1 - y / 64) * 0.25);
    if (y > 58) c = scale(c, 0.6 - (y - 58) * 0.05);                           // shadow at the foot
    return c;
  });
}

function tileHedgeTop(r) {
  r.fill((x, y) => hedgePx(x, y, 95, 0.2 + fbm(x, y, 96) * 0.2));
}

function tileGardenWall(r) {
  // rough stones in courses, a coping on top
  r.fill((x, y) => {
    if (y < 6) return scale([150, 146, 136], y === 5 ? 0.6 : 0.95 + hash(x >> 2, 0, 101) * 0.1);
    const row = Math.floor((y - 6) / 11);
    const off = (row & 1) * 9;
    const col = Math.floor((x + off) / 18);
    const inX = (x + off) % 18, inY = (y - 6) % 11;
    let c = scale([126, 116, 100], 0.72 + hash(col, row, 102) * 0.4 + (fbm(x, y, 103) - 0.5) * 0.4);
    if (inX === 0 || inY === 0) c = [44, 40, 36, 255];
    if (hash(x >> 1, y >> 1, 104) > 0.93 && y > 40) c = lerp(c, [70, 96, 50], 0.6); // moss near the ground
    return c;
  });
}

function tileFacade(r) {
  // plaster above, a sandstone base of square blocks in the lower half
  r.fill((x, y) => {
    if (y < 34) {
      let c = lerp([196, 186, 166], [222, 214, 196], fbm(x, y, 111));
      if (y === 33) c = [120, 110, 96, 255];
      return c;
    }
    const col = Math.floor(x / 32), row = Math.floor((y - 34) / 15);
    let c = scale([168, 140, 104], 0.8 + hash(col, row, 112) * 0.25 + (fbm(x, y, 113) - 0.5) * 0.3);
    if (x % 32 === 0 || (y - 34) % 15 === 0) c = [92, 78, 60, 255];
    return c;
  });
}

function wainscot(x, y, wood) {
  // panelling below 30: frame and an inset panel
  if (y < 30) return null;
  if (y < 33) return scale(wood, 1.15);
  if (y > 60) return scale(wood, 0.6);
  const px = x % 32;
  const inset = px > 4 && px < 28 && y > 37 && y < 56;
  let c = woodPx(x, y, 121, wood);
  if (inset) c = scale(c, 0.85);
  if ((px === 4 || px === 28) && y > 37 && y < 56) c = scale(c, 0.55);
  if ((y === 37 || y === 56) && px > 4 && px < 28) c = scale(c, 1.25);
  return c;
}

function tileWallGreen(r) {
  r.fill((x, y) => {
    const w = wainscot(x, y, [104, 70, 40]);
    if (w) return w;
    const fx = Math.abs(((x + 0.5) % 16) - 8) / 8, fy = Math.abs(((y + 0.5) % 16) - 8) / 8;
    let c = [52, 86, 64, 255];
    const d = Math.hypot(fx, fy * 1.4);
    if (Math.abs(d - 0.55) < 0.12) c = [82, 124, 92, 255];                     // damask ornament
    if (d < 0.18) c = [96, 140, 104, 255];
    if (y > 27) c = [150, 120, 70, 255];                                       // dado rail
    return scale(c, 0.92 + hash(x, y, 131) * 0.12);
  });
}

function tileWallRed(r) {
  r.fill((x, y) => {
    const w = wainscot(x, y, [86, 56, 36]);
    if (w) return w;
    const s = x % 16;
    let c = s < 2 ? [176, 140, 70, 255] : s < 9 ? [124, 34, 40, 255] : [104, 26, 34, 255];
    if (y > 27) c = [170, 136, 70, 255];
    return scale(c, 0.92 + hash(x, y, 141) * 0.12);
  });
}

function tileBooks(r) {
  // four shelves of book spines in a dark wooden case
  const COL = [[120, 36, 30], [40, 60, 100], [50, 84, 50], [140, 110, 60], [90, 50, 80], [150, 140, 120], [70, 40, 24]];
  r.fill((x, y) => {
    if (x < 3 || x > 60 || y < 2) return scale([70, 44, 26], x < 1 || x > 62 ? 0.6 : 1);
    const shelf = Math.floor((y - 2) / 15.5), inY = (y - 2) - shelf * 15.5;
    if (inY < 2) return [92, 60, 34, 255];
    let bx = 3, k = 0;
    while (bx <= x) { bx += 3 + Math.floor(hash(k, shelf, 151) * 4); k++; }
    const h = 9 + Math.floor(hash(k, shelf, 152) * 5);
    if (inY < 15.5 - h) return [20, 14, 10, 255];
    let c = scale(COL[Math.floor(hash(k, shelf, 153) * COL.length)], 0.75 + hash(k, shelf, 154) * 0.4);
    if (x === bx - 1) c = scale(c, 0.5);
    if (Math.abs(inY - (15.5 - h + 3)) < 0.6) c = [200, 170, 90, 255];       // gilt band
    return c;
  });
}

function tileDoor(r) {
  // a tall double door with a frame and brass handles (for the exits)
  r.fill((x, y) => {
    if (x < 4 || x > 59 || y < 3) return scale([86, 60, 36], x < 2 || x > 61 || y < 1 ? 0.6 : 1);
    if (x === 31 || x === 32) return [30, 20, 12, 255];
    const lx = x < 32 ? x - 4 : x - 33;
    let c = woodPx(lx, y, 161, [120, 78, 42]);
    const inset = (lx > 4 && lx < 22) && ((y > 7 && y < 30) || (y > 35 && y < 60));
    if (inset) c = scale(c, 0.82);
    if ((lx === 4 || lx === 22) && ((y > 7 && y < 30) || (y > 35 && y < 60))) c = scale(c, 0.5);
    if ((x === 28 || x === 35) && y > 31 && y < 36) c = [220, 180, 80, 255];   // handles
    return c;
  });
}

function atlas() {
  const cv = new Canvas(256, 256);
  const tiles = [
    tileLawn, tileGravel, tileParquet, tileCarpet,
    tileMarble, tileBoards, tilePlanks, tileWater,
    tileHedge, tileHedgeTop, tileGardenWall, tileFacade,
    tileWallGreen, tileWallRed, tileBooks, tileDoor,
  ];
  tiles.forEach((fn, i) => fn(region(cv, (i & 3) * 64, (i >> 2) * 64, 64, 64)));
  return cv;
}

// ---- HUD ------------------------------------------------------------------------------------

function iconPx(r, i) {
  const ink = [18, 16, 20];
  switch (i) {
    case 0: // pebbles in a small pouch
      r.ell(8, 10, 6, 5, (x, y, dx, dy) => scale([120, 96, 70], 1.1 - dy * 0.25));
      r.rect(5, 4, 6, 2, [90, 70, 50]);
      for (const [x, y] of [[5, 2], [8, 1], [11, 3]]) r.ell(x, y + 1, 1.8, 1.5, [190, 186, 176]);
      break;
    case 1: // ether: brown bottle with a cloth
      r.rect(6, 1, 4, 3, [230, 226, 214]);
      r.rect(5, 4, 6, 11, [90, 56, 30]);
      r.rect(6, 5, 1, 9, [150, 100, 60]);
      r.rect(5, 8, 6, 4, [236, 232, 220]);
      r.rect(6, 9, 4, 1, [60, 70, 140]);
      break;
    case 2: // key
      r.ell(4.5, 8, 3.5, 3.5, [214, 176, 80]);
      r.ell(4.5, 8, 1.4, 1.4, ink);
      r.rect(8, 7, 7, 2, [214, 176, 80]);
      r.rect(12, 9, 1, 3, [214, 176, 80]); r.rect(14, 9, 1, 2, [214, 176, 80]);
      r.rect(8, 7, 7, 1, [250, 226, 150]);
      break;
    case 3: // note
      r.poly([[3, 2], [12, 1], [13, 14], [4, 15]], [232, 226, 204]);
      for (const y of [5, 8, 11]) r.line(5, y, 11, y - 0.5, [90, 90, 110]);
      break;
    case 4: // loot: a gold coin with a little gem
      r.disc(8, 9, 6, (x, y) => lerp([250, 220, 120], [170, 120, 40], (x + y) / 26));
      r.disc(8, 9, 4, [210, 160, 60]);
      r.rect(7, 6, 2, 6, [250, 220, 120]);
      r.disc(12, 3, 2.2, [120, 220, 255]);
      break;
    case 5: case 6: case 7: { // eye: seen easily, half, hidden
      const open = i === 5 ? 1 : i === 6 ? 0.55 : 0.12;
      r.ell(8, 8, 7, 4.6 * open + 0.6, (x, y, dx, dy) => (Math.hypot(dx * 1.7, dy) < 0.6 ? (i === 5 ? [250, 220, 90] : [170, 150, 80]) : [220, 220, 214]));
      if (open > 0.3) { r.disc(8, 8, 1.4 * open + 0.4, ink); }
      r.line(1, 8, 4, 8 - 4 * open, [40, 36, 40]); r.line(15, 8, 12, 8 - 4 * open, [40, 36, 40]);
      break;
    }
    case 8: // question mark
      r.art(['..####..', '.##..##.', '.....##.', '....##..', '...##...', '...##...', '........', '...##...'], { '#': [250, 220, 60] }, 4, 3);
      break;
    case 9: // exclamation mark
      r.art(['...##...', '...##...', '...##...', '...##...', '...##...', '........', '...##...'], { '#': [255, 70, 50] }, 4, 4);
      r.rect(7, 4, 2, 5, [255, 120, 90]);
      break;
    case 10: // sleep
      r.art(['######', '....##', '...##.', '..##..', '.##...', '######'], { '#': [170, 200, 255] }, 2, 2);
      r.art(['####', '..#.', '.#..', '####'], { '#': [130, 160, 230] }, 10, 9);
      break;
    case 11: // lockpick
      r.line(2, 13, 11, 4, [200, 204, 214], 2);
      r.line(11, 4, 14, 4, [200, 204, 214]);
      r.line(14, 4, 14, 6, [200, 204, 214]);
      r.ell(3, 12, 2.5, 2.5, [130, 90, 50]);
      break;
    case 12: // moon
      for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
        if (Math.hypot(x + 0.5 - 8, y + 0.5 - 8) < 6.5 && Math.hypot(x + 0.5 - 11.5, y + 0.5 - 5.5) > 5.2) r.set(x, y, [236, 232, 200]);
      }
      break;
    case 13: // bell
      r.poly([[8, 2], [12, 6], [13, 12], [3, 12], [4, 6]], (x, y) => lerp([250, 210, 90], [170, 110, 30], (x - 3) / 10));
      r.rect(2, 12, 12, 2, [200, 150, 50]);
      r.disc(8, 14.5, 1.5, [120, 80, 30]);
      break;
    case 14: // paw (sneaking)
      r.ell(8, 10.5, 4, 3.4, [210, 206, 220]);
      for (const [x, y] of [[3.5, 6], [6.5, 3.8], [9.5, 3.8], [12.5, 6]]) r.ell(x, y, 1.6, 1.9, [210, 206, 220]);
      break;
    case 15: // boots (running)
      r.rect(3, 3, 4, 8, [120, 80, 50]); r.rect(3, 10, 7, 3, [120, 80, 50]);
      r.rect(9, 1, 4, 8, [150, 100, 60]); r.rect(9, 8, 6, 3, [150, 100, 60]);
      for (const x of [11, 13, 15]) r.line(x - 13, 14, x - 11, 15, [200, 200, 200]);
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

function hudTexture() {
  const cv = new Canvas(256, 32);
  for (let i = 0; i < 16; i++) {
    const r = region(cv, i * 16, 0, 16, 16);
    iconPx(r, i);
    if (i !== 8 && i !== 9 && i !== 10) r.outline([14, 12, 16, 255]);
    else r.outline([20, 16, 10, 255]);
  }
  BUTTONS.forEach((fn, i) => {
    const r = region(cv, i * 12, 16, 12, 12);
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
    put(x, y, [255, 255, 255], (1 - d) ** 2 * 1.05);                         // glow
    put(32 + x, y, [255, 255, 255], d < 0.8 ? 1 : (1 - d) * 5);              // soft disc
    put(64 + x, y, [255, 255, 255], Math.max(0, 1 - Math.abs(d - 0.8) * 7)); // ring
    put(x, 32 + y, [236, 232, 206], d < 0.86 ? 0.9 + 0.1 * vnoise(x * 2, y * 2, 8, 201) - (fbm(x * 2, y * 2, 202) > 0.62 ? 0.18 : 0) : (1 - d) * 4);
    const n = 0.5 + 0.5 * vnoise(x * 2, y * 2, 16, 203);
    put(32 + x, 32 + y, [150, 146, 140], Math.max(0, 1 - d * 1.1) ** 1.3 * n); // dust
  }
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = x + 0.5 - 8, dy = y + 0.5 - 8;
    const d = Math.hypot(dx, dy) / 8;
    const s = Math.max(0, 1 - Math.abs(dx) / 0.9) * Math.max(0, 1 - Math.abs(dy) / 7) + Math.max(0, 1 - Math.abs(dy) / 0.9) * Math.max(0, 1 - Math.abs(dx) / 7);
    put(96 + x, y, [255, 240, 200], Math.max(s, (1 - d * 2.4) * 1.2));       // glint
    if (d < 0.6) put(112 + x, y, [190, 186, 176], 1 - d * 0.5);              // pebble
  }
  const Z = ['########', '########', '.....###', '....###.', '...###..', '..###...', '.###....', '########', '########'];
  Z.forEach((row, y) => [...row].forEach((p, x) => { if (p === '#') put(64 + 4 + x, 32 + 3 + y, [190, 210, 255], 1); }));
  return cv;
}

// ---- logo and icon --------------------------------------------------------------------------

const FONT = {
  K: ['##..##', '##.##.', '####..', '###...', '####..', '##.##.', '##..##', '##..##'],
  A: ['.####.', '##..##', '##..##', '######', '##..##', '##..##', '##..##', '##..##'],
  T: ['######', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..'],
  Z: ['######', '....##', '...##.', '..##..', '.##...', '##....', '##....', '######'],
  E: ['######', '##....', '##....', '#####.', '##....', '##....', '##....', '######'],
  N: ['##..##', '###.##', '######', '##.###', '##..##', '##..##', '##..##', '##..##'],
  S: ['.#####', '##...#', '##....', '.####.', '....##', '....##', '#...##', '#####.'],
  P: ['#####.', '##..##', '##..##', '#####.', '##....', '##....', '##....', '##....'],
  R: ['#####.', '##..##', '##..##', '#####.', '####..', '##.##.', '##..##', '##..##'],
  U: ['##..##', '##..##', '##..##', '##..##', '##..##', '##..##', '##..##', '.####.'],
  G: ['.#####', '##....', '##....', '##.###', '##..##', '##..##', '##..##', '.####.'],
};

function logo() {
  const s = 3, gap = 3, pad = 6, top = 16;
  const lines = [['KATZEN', 0], ['SPRUNG', 21]];
  const mask = new Set();
  lines.forEach(([str, ox], li) => {
    let cx = ox;
    for (const ch of str) {
      FONT[ch].forEach((row, gy) => [...row].forEach((p, gx) => {
        if (p !== '#') return;
        for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${top + li * 28 + gy * s + j}`);
      }));
      cx += 6 * s + gap;
    }
  });
  const w = 21 + 6 * (6 * s + gap) - gap;
  const h = top + 28 + 8 * s;
  const cv = new Canvas(w + pad * 2, h + pad * 2);
  const has = (x, y) => mask.has(`${x},${y}`);
  const blue = [30, 40, 70, 255];
  for (const k of mask) {                    // a soft blue night halo behind the letters
    const [x, y] = k.split(',').map(Number);
    for (let dy = -4; dy <= 4; dy++) for (let dx = -4; dx <= 4; dx++) {
      const d = Math.abs(dx) + Math.abs(dy);
      if (d <= 4 && !cv.get(x + pad + dx, y + pad + dy)) cv.set(x + pad + dx, y + pad + dy, d > 2 ? blue : [50, 64, 104, 255]);
    }
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -1; dy <= 2; dy++) for (let dx = -1; dx <= 2; dx++) cv.set(x + pad + dx, y + pad + dy, [10, 10, 16, 255]);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const ly = (y - top) % 28;
    let c = lerp([214, 220, 236], [86, 94, 120], ly / 24);
    if (!has(x, y - 1)) c = [250, 250, 236, 255];                     // moonlight on the top edges
    else if (!has(x + 1, y)) c = lerp(c, [170, 190, 230], 0.5);
    else if (!has(x, y + 1)) c = scale(c, 0.6);
    cv.set(x + pad, y + pad, c);
  }
  // the cat sits on the "Z" of the first line, its tail hangs down over the "E"
  const r = region(cv, 0, 0, cv.w, cv.h);
  const cx = pad + 3 * (6 * s + gap) + 9, base = pad + top;
  const cat = [14, 12, 18, 255];
  r.ell(cx, base - 6, 6, 6.5, cat);                                   // body
  r.ell(cx + 3, base - 14, 3.8, 3.6, cat);                            // head
  r.poly([[cx + 0.5, base - 16], [cx + 1.2, base - 21], [cx + 3, base - 17]], cat);
  r.poly([[cx + 4, base - 17], [cx + 6, base - 21], [cx + 6.6, base - 15]], cat);
  r.line(cx - 5, base - 2, cx - 10, base - 6, cat, 2);                // the tail curls up behind
  r.line(cx - 10, base - 6, cx - 9, base - 12, cat, 2);
  r.set(cx + 4, base - 15, [250, 230, 90, 255]); r.set(cx + 6, base - 15, [250, 230, 90, 255]);
  // a thin crescent moon on the right
  for (let y = 0; y < 22; y++) for (let x = 0; x < 22; x++) {
    const d1 = Math.hypot(x - 11, y - 11), d2 = Math.hypot(x - 15, y - 8);
    if (d1 < 9.5 && d2 > 8.5) cv.set(cv.w - pad - 24 + x, pad - 4 + y > 0 ? pad - 4 + y : 0, [240, 236, 200, 255]);
  }
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  const r = region(cv, 0, 0, 16, 16);
  r.disc(8, 8, 7.5, [40, 56, 100, 255]);
  r.disc(10, 6, 4.5, [236, 232, 196, 255]);
  const cat = [12, 12, 18, 255];
  r.ell(7, 10.5, 4.6, 4, cat);
  r.poly([[3, 9], [3.5, 3.5], [6.5, 7]], cat);
  r.poly([[8, 7], [10.5, 3.5], [11.2, 9]], cat);
  r.set(5, 10, [250, 220, 80, 255]); r.set(9, 10, [250, 220, 80, 255]);
  r.outline([8, 8, 12, 255]);
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/sneak-art.js <vorlagen-ordner>');
  process.exit(1);
}
const out = path.join(dir, 'assets');
fs.mkdirSync(out, { recursive: true });
const files = { 'villa.png': atlas(), 'hud.png': hudTexture(), 'fx.png': fxTexture(), 'logo.png': logo(), 'icon.png': icon() };
for (const [name, cv] of Object.entries(files)) {
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(`${name}: ${cv.w} x ${cv.h}, ${cv.colours()} Farben`);
}
