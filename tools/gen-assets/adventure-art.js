// 2D graphics of the action adventure template WURZELTEMPEL:
//   assets/kacheln.png  256x64 tile atlas for the rooms (8 bpp), 32x32 per tile, the game tints them
//                       with the light of the torches:
//                       row 0: stone floor, cracked floor, mossy floor, floor of the root hall, grass,
//                              grass with flowers, path, floor with a rune ring
//                       row 1: wall top, wall, mossy wall, cliff top, cliff, temple front, pit edge, water
//   assets/fx.png       64x64 grey effects, tinted and added in the game (4 bpp, black = transparent):
//                       glow 32x32 (0,0), spark (32,0), flame (48,0), puff (32,16), ring (48,16),
//                       sword arc 32x32 (0,32), leaf (32,32), drop (48,32), shard (32,48), orb (48,48)
//   assets/hud.png      128x32 symbols of the display (8 bpp): drops of life full/half/empty, small key,
//                       big key, fire rod, seed of life, berry, digits 0-9 and a cross
//   assets/logo.png     the title "WURZELTEMPEL" with roots growing out of the letters (4 bpp)
//   assets/icon.png     16x16 icon of the Memory Card save: a drop with a sprout (4 bpp)
//   node tools/gen-assets/adventure-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, mix, hash, region } = require('./pixel');

const FONT = {
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  M: ['#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'],
  P: ['####.', '#...#', '#...#', '####.', '#....', '#....', '#....'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  Z: ['#####', '....#', '...#.', '..#..', '.#...', '#....', '#####'],
};

const clamp = (v) => Math.max(0, Math.min(255, Math.round(v)));
const shade = (c, k) => [clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k), 255];

// ---- the tile atlas ---------------------------------------------------------------------------

/** One 32x32 tile: fn(x, y) -> colour. */
function tile(cv, n, fn) {
  const ox = (n % 8) * 32;
  const oy = Math.floor(n / 8) * 32;
  for (let y = 0; y < 32; y++) for (let x = 0; x < 32; x++) cv.set(ox + x, oy + y, fn(x, y));
}

/** A slab with mortar on the left and top edge and a soft bevel. */
function slab(x, y, base, seed, { mortar = [70, 66, 60], x0 = 0, y0 = 0, w = 32, h = 32 } = {}) {
  const lx = x - x0;
  const ly = y - y0;
  if (lx === 0 || ly === 0) return [...mortar, 255];
  let k = 0.92 + hash(x, y, seed) * 0.16;
  if (lx === 1 || ly === 1) k *= 1.14;
  if (lx === w - 1 || ly === h - 1) k *= 0.8;
  // big soft blotches
  k *= 0.94 + 0.08 * Math.sin((x + seed) * 0.37) * Math.cos((y - seed) * 0.29);
  return shade(base, k);
}

function atlas() {
  const cv = new Canvas(256, 64);
  const STONE = [150, 142, 128];
  // 0 stone floor
  tile(cv, 0, (x, y) => slab(x, y, STONE, 1));
  // 1 cracked floor: two slabs, a crack running through the right one
  const crack = new Set();
  for (let i = 0, cx = 22, cy = 3; i < 26; i++) {
    crack.add(`${cx},${cy}`);
    cy++;
    if (hash(i, 3, 7) < 0.4) cx += hash(i, 5, 7) < 0.5 ? -1 : 1;
  }
  tile(cv, 1, (x, y) => (crack.has(`${x},${y}`) ? [78, 72, 64, 255] : slab(x, y, STONE, 2, { x0: x < 16 ? 0 : 16, w: 16 })));
  // 2 mossy floor: moss creeping along the mortar
  tile(cv, 2, (x, y) => {
    const c = slab(x, y, [140, 136, 120], 3);
    const d = Math.min(x, y, 31 - x + 6, 31 - y + 8);
    if (d < 3 + 4 * hash(x >> 1, y >> 1, 9)) return shade(mix([84, 122, 54], [110, 150, 70], hash(x, y, 4)), 1);
    return c;
  });
  // 3 floor of the root hall: dark reddish stone with root veins
  const veins = new Set();
  for (const [sx, sy, dx] of [[2, 0, 1], [20, 0, -1], [31, 14, -1]]) {
    let x = sx;
    for (let y = sy; y < 32; y++) {
      veins.add(`${x},${y}`);
      veins.add(`${x + 1},${y}`);
      if (hash(x, y, 11) < 0.45) x += dx;
      if (x < 0 || x > 31) break;
    }
  }
  tile(cv, 3, (x, y) => (veins.has(`${x},${y}`) ? shade([104, 62, 36], 0.9 + hash(x, y, 12) * 0.2) : slab(x, y, [118, 100, 92], 5, { mortar: [56, 44, 40] })));
  // 4 grass, 5 grass with flowers
  const grass = (x, y, seed) => {
    const h = hash(x, y, seed);
    const blade = hash(x, y >> 1, seed + 1) < 0.16;
    const base = mix([70, 132, 50], [96, 160, 62], h);
    return blade ? shade(base, 1.22) : shade(base, 0.92 + 0.12 * hash(x >> 2, y >> 2, seed + 2));
  };
  tile(cv, 4, (x, y) => grass(x, y, 20));
  const flowers = [[6, 7, [250, 230, 110]], [22, 5, [250, 250, 240]], [13, 20, [250, 230, 110]], [26, 24, [236, 150, 200]], [4, 27, [250, 250, 240]]];
  tile(cv, 5, (x, y) => {
    for (const [fx, fy, c] of flowers) {
      if (x === fx && y === fy) return [200, 120, 40, 255];
      if (Math.abs(x - fx) + Math.abs(y - fy) === 1) return [...c, 255];
    }
    return grass(x, y, 30);
  });
  // 6 path: dirt with pebbles
  tile(cv, 6, (x, y) => {
    const h = hash(x, y, 40);
    if (hash(x >> 1, y >> 1, 41) > 0.93) return shade([160, 150, 132], 0.9 + h * 0.2);
    return shade(mix([138, 104, 66], [156, 120, 78], hash(x >> 2, y >> 2, 42)), 0.92 + h * 0.14);
  });
  // 7 floor with a rune ring
  tile(cv, 7, (x, y) => {
    const d = Math.hypot(x + 0.5 - 16, y + 0.5 - 16);
    if (Math.abs(d - 11) < 1.2) return [96, 176, 214, 255];
    if (Math.abs(d - 11) < 2) return [70, 112, 140, 255];
    if (d < 3) return [110, 190, 220, 255];
    return slab(x, y, [136, 136, 140], 6);
  });
  // 8 wall top: rough cap with a mossy rim
  tile(cv, 8, (x, y) => {
    const e = Math.min(x, y, 31 - x, 31 - y);
    if (e < 2 && hash(x, y, 50) < 0.7) return shade([92, 128, 62], 0.9 + hash(x, y, 51) * 0.2);
    return shade([126, 120, 110], 0.86 + hash(x >> 1, y >> 1, 52) * 0.24);
  });
  // 9 wall, 10 mossy wall: brick courses, darker towards the floor
  const brick = (x, y, seed) => {
    const row = Math.floor(y / 8);
    const off = row % 2 ? 8 : 0;
    const bx = (x + off) % 16;
    const by = y % 8;
    const fall = 1.06 - (y / 31) * 0.3;
    if (bx === 0 || by === 0) return shade([64, 58, 52], fall);
    let k = 0.9 + hash(Math.floor((x + off) / 16), row, seed) * 0.2 + (hash(x, y, seed + 1) - 0.5) * 0.08;
    if (by === 1) k *= 1.1;
    if (by === 7) k *= 0.86;
    return shade([132, 122, 110], k * fall);
  };
  tile(cv, 9, (x, y) => brick(x, y, 60));
  tile(cv, 10, (x, y) => {
    const hang = 4 + 14 * hash(x >> 1, 0, 61) * (0.5 + 0.5 * Math.sin(x * 0.4));
    if (y < hang) return shade(mix([70, 108, 48], [96, 136, 60], hash(x, y, 62)), 1.05 - y / 60);
    return brick(x, y, 63);
  });
  // 11 cliff top (outdoor walls): grass with a rocky rim
  tile(cv, 11, (x, y) => {
    const e = Math.min(x, y, 31 - x, 31 - y);
    if (e < 2 + 2 * hash(x >> 2, y >> 2, 70)) return shade([128, 118, 104], 0.86 + hash(x, y, 71) * 0.24);
    return grass(x, y, 72);
  });
  // 12 cliff: layers of rock
  tile(cv, 12, (x, y) => {
    const layer = Math.floor((y + 3 * Math.sin(x * 0.3)) / 7);
    const base = layer % 2 ? [122, 108, 92] : [140, 126, 108];
    const crackLine = Math.abs(((y + 3 * Math.sin(x * 0.3)) % 7)) < 0.8;
    return shade(base, (crackLine ? 0.72 : 0.9 + hash(x, y, 80) * 0.18) * (1.05 - y / 90));
  });
  // 13 temple front: big blocks, a carved leaf in the middle
  tile(cv, 13, (x, y) => {
    const by = y % 16;
    const bx = (x + (Math.floor(y / 16) % 2 ? 0 : 16)) % 32;
    if (by === 0 || bx === 0) return [72, 66, 58, 255];
    const lx = Math.abs(x + 0.5 - 16);
    const ly = y + 0.5 - 24;
    if (y >= 17 && y <= 30 && lx < 5 * Math.sin((Math.PI * (y - 17)) / 13) && Math.abs(lx - 0) > 0.5) {
      return lx < 1 ? [86, 112, 66, 255] : shade([120, 150, 86], 0.9 + hash(x, y, 90) * 0.16);
    }
    void ly;
    return shade([150, 140, 122], 0.9 + hash(x >> 1, y >> 1, 91) * 0.16 + (by === 1 ? 0.1 : 0) - (by === 15 ? 0.12 : 0));
  });
  // 14 pit edge: stone that fades into the dark
  tile(cv, 14, (x, y) => {
    const k = Math.max(0, 1 - y / 26);
    if (k <= 0) return [6, 6, 8, 255];
    return shade(brick(x, y, 100), k * k + 0.05);
  });
  // 15 water with ripples of light
  tile(cv, 15, (x, y) => {
    const r = Math.sin(x * 0.45 + Math.sin(y * 0.3) * 2) * Math.sin(y * 0.38 + 1.3);
    const c = mix([44, 98, 168], [76, 150, 210], 0.5 + r * 0.5);
    if (r > 0.86) return [190, 230, 250, 255];
    return c;
  });
  return cv;
}

// ---- effects -------------------------------------------------------------------------------------

function fx() {
  const cv = new Canvas(64, 64);
  const grey = (x, y, v) => {
    const g = Math.round(Math.max(0, Math.min(1, v)) * 15) * 17;
    if (g > 0) cv.set(x, y, [g, g, g, 255]);
  };
  const cell = (ox, oy, n, fn) => {
    for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) grey(ox + x, oy + y, fn(x + 0.5, y + 0.5, n));
  };
  // glow
  cell(0, 0, 32, (x, y) => (1 - Math.hypot(x - 16, y - 16) / 16) ** 1.8);
  // spark: a four-pointed star
  cell(32, 0, 16, (x, y) => {
    const dx = Math.abs(x - 8);
    const dy = Math.abs(y - 8);
    const star = Math.max(Math.max(0, 1 - dx / 1.6) * Math.max(0, 1 - dy / 8), Math.max(0, 1 - dy / 1.6) * Math.max(0, 1 - dx / 8));
    return Math.max(star, (1 - Math.hypot(dx, dy) / 5) * 0.9);
  });
  // flame: a drop shape, tip at the top
  cell(48, 0, 16, (x, y) => {
    const t = y / 16;
    const half = 6.5 * Math.sin(Math.PI * Math.min(1, t ** 0.75)) * (t > 0.85 ? ((1 - t) / 0.15) * 0.6 + 0.4 : 1);
    const dx = Math.abs(x - 8);
    if (dx > half) return 0;
    return 0.35 + (1 - dx / (half + 0.01)) * 0.55 * Math.min(1, t * 1.6);
  });
  // puff: a soft lumpy cloud
  cell(32, 16, 16, (x, y) => {
    let v = 0;
    for (const [cx, cy, r] of [[6, 9, 4.5], [10, 8, 4.5], [8, 5.5, 3.8]]) v = Math.max(v, 1 - Math.hypot(x - cx, y - cy) / r);
    return v * 0.9;
  });
  // ring
  cell(48, 16, 16, (x, y) => 1 - Math.abs(Math.hypot(x - 8, y - 8) - 6) / 1.6);
  // sword arc: a crescent, bright at the outer edge, fading towards the start (left)
  cell(0, 32, 32, (x, y) => {
    const d = Math.hypot(x - 16, y - 30);
    const a = Math.atan2(30 - y, x - 16); // 0 right .. pi left
    if (a < 0.15 || a > Math.PI - 0.15) return 0;
    const band = 1 - Math.abs(d - 22) / 6;
    if (band <= 0) return 0;
    const along = 1 - a / Math.PI;
    return band * (0.25 + 0.75 * along) * (d > 22 ? 1 : 0.75);
  });
  // leaf
  cell(32, 32, 16, (x, y) => {
    const u = (x - 8) * 0.7 + (y - 8) * 0.7;
    const v = -(x - 8) * 0.7 + (y - 8) * 0.7;
    const w = 3.2 * Math.cos((u / 7) * (Math.PI / 2));
    if (Math.abs(u) > 7 || Math.abs(v) > w) return 0;
    return Math.abs(v) < 0.6 ? 0.55 : 0.9;
  });
  // drop
  cell(48, 32, 16, (x, y) => {
    const t = y / 16;
    const half = t < 0.55 ? 4.5 * Math.sqrt(t / 0.55) * 0.75 : 4.5 * Math.sqrt(Math.max(0, 1 - ((t - 0.55) / 0.45) ** 2));
    const dx = Math.abs(x - 8);
    if (dx > half || y < 1) return 0;
    return 0.5 + 0.5 * (1 - dx / (half + 0.01)) - (x < 7 && y > 9 && y < 12 ? -0.3 : 0);
  });
  // shard: a sharp triangle
  cell(32, 48, 16, (x, y) => {
    const ok = y > 3 && y < 14 && Math.abs(x - 8) < (14 - y) * 0.45;
    return ok ? 0.6 + 0.4 * (x < 8 ? 1 : 0.5) : 0;
  });
  // orb: a ball with a light spot (seeds, sparks of the wisps)
  cell(48, 48, 16, (x, y) => {
    const d = Math.hypot(x - 8, y - 8);
    if (d > 6.5) return 0;
    return 0.45 + 0.55 * (1 - Math.hypot(x - 6, y - 6) / 7);
  });
  return cv;
}

// ---- display symbols ---------------------------------------------------------------------------

const DIGITS = {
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
  x: ['.....', '.....', '#...#', '.#.#.', '..#..', '.#.#.', '#...#'],
};

const K = [20, 16, 22, 255];
const HUD_ART = {
  // drops of life 12x14: full, half (left side filled), empty
  drop: [
    '.....kk.....',
    '....kwbk....',
    '....kwbk....',
    '...kwbbbk...',
    '...kwbbbk...',
    '..kwwbbbbk..',
    '..kwbbbbbk..',
    '.kwbbbbbbbk.',
    '.kwbbbbbbdk.',
    '.kbbbbbbbdk.',
    '.kbbbbbbddk.',
    '..kbbbbddk..',
    '...kkddkk...',
    '.....kk.....',
  ],
  key: [
    '..kkkk....',
    '.kyyyyk...',
    'kyk..kyk..',
    'kyk..kyk..',
    '.kyyyyk...',
    '..kyyk....',
    '..kyyk....',
    '..kyyk....',
    '..kyykkk..',
    '..kyyyyyk.',
    '..kyykkk..',
    '..kyyyyk..',
    '..kyykk...',
    '...kk.....',
  ],
  bigkey: [
    '....kkkk......',
    '...kGggGk.....',
    '..kGgllgGk....',
    '..kgllllgk....',
    '..kGgllgGk....',
    '...kGggGk.....',
    '....kggk......',
    '....kggk......',
    '....kggkkkk...',
    '....kgggggGk..',
    '....kggkkkk...',
    '....kggggGk...',
    '....kggkkk....',
    '.....kk.......',
  ],
  rod: [
    '..........kk..',
    '.........krrk.',
    '........kroork',
    '........krrrk.',
    '.......kwkkk..',
    '......kwwk....',
    '.....kwwk.....',
    '....kwwk......',
    '...kyyk.......',
    '..kwwk........',
    '.kwwk.........',
    'kwwk..........',
    'kkk...........',
    '..............',
  ],
  seed: [
    '..kk......kk..',
    '.kllk....kllk.',
    '.kllLk..kLllk.',
    '..kLLLkkLLLk..',
    '....kkeekk....',
    '....keeeek....',
    '...keEeeeek...',
    '...keEEeeek...',
    '...keeeeeek...',
    '....keeeek....',
    '....keeeek....',
    '.....keek.....',
    '......kk......',
    '..............',
  ],
  berry: [
    '.......kk.....',
    '......kllk....',
    '.....kllk.....',
    '...kkkkkkk....',
    '..krwrk.krk...',
    '.krwrrkkrrrk..',
    '.krrrrkrwrrk..',
    '.krrrdkrrrrk..',
    '..kddkkrrrdk..',
    '...kkrwrkdk...',
    '....krrrrk....',
    '....krrrdk....',
    '.....kddk.....',
    '......kk......',
  ],
};
const HUD_COLORS = {
  k: K, w: [236, 250, 255, 255], b: [70, 150, 236, 255], d: [36, 84, 170, 255], y: [236, 230, 210, 255],
  G: [170, 120, 30, 255], g: [246, 200, 70, 255], l: [110, 200, 80, 255], L: [60, 140, 50, 255],
  r: [230, 60, 70, 255], o: [255, 200, 90, 255], e: [110, 220, 140, 255], E: [220, 255, 220, 255],
};

function hud() {
  const cv = new Canvas(128, 32);
  const R = region(cv, 0, 0, 128, 32);
  // drops: full at 0, half at 12, empty at 24
  R.art(HUD_ART.drop, HUD_COLORS, 0, 0);
  R.art(HUD_ART.drop.map((row) => [...row].map((c, x) => (x >= 6 && 'wbd'.includes(c) ? 'e' : c)).join('')), { ...HUD_COLORS, e: [40, 44, 64, 255] }, 12, 0);
  R.art(HUD_ART.drop.map((row) => row.replace(/[wbd]/g, 'e')), { ...HUD_COLORS, e: [40, 44, 64, 255] }, 24, 0);
  R.art(HUD_ART.key, HUD_COLORS, 36, 0);
  R.art(HUD_ART.bigkey, HUD_COLORS, 46, 0);
  R.art(HUD_ART.rod, HUD_COLORS, 60, 0);
  R.art(HUD_ART.seed, HUD_COLORS, 74, 0);
  R.art(HUD_ART.berry, HUD_COLORS, 88, 0);
  // digits 6x8 with an outline at y = 16: 0-9 and the cross
  '0123456789x'.split('').forEach((ch, i) => {
    const g = DIGITS[ch];
    const ox = i * 7;
    const oy = 17;
    const on = (x, y) => g[y] && g[y][x] === '#';
    for (let y = -1; y <= 7; y++) for (let x = -1; x <= 5; x++) {
      if (on(x, y)) continue;
      let near = false;
      for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) if (on(x + dx, y + dy)) near = true;
      if (near) cv.set(ox + 1 + x, oy + y, K);
    }
    for (let y = 0; y < 7; y++) for (let x = 0; x < 5; x++) if (on(x, y)) cv.set(ox + 1 + x, oy + y, y < 3 ? [255, 255, 255, 255] : [210, 220, 236, 255]);
  });
  return cv;
}

// ---- title and save icon ---------------------------------------------------------------------

function logo() {
  const text = 'WURZELTEMPEL';
  const s = 3;
  const gap = 3;
  const mask = new Set();
  let cx = 0;
  for (const ch of text) {
    const g = FONT[ch];
    g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${gy * s + j}`);
    }));
    cx += g[0].length * s + gap;
  }
  const w = cx - gap;
  const h = 7 * s;
  const cv = new Canvas(w + 8, h + 18);
  const put = (x, y, c) => cv.set(x + 4, y + 3, c);
  const dark = [26, 16, 10, 255];
  const bark = [92, 56, 30, 255];
  // roots growing down from some letters
  const roots = [];
  for (let i = 0; i < 9; i++) {
    let x = Math.round(8 + (i / 8) * (w - 16) + (hash(i, 1, 3) - 0.5) * 8);
    let y = h - 1;
    const len = 6 + Math.round(hash(i, 2, 3) * 9);
    const pts = [];
    for (let k = 0; k < len; k++) {
      pts.push([x, y]);
      y++;
      if (hash(i, k, 5) < 0.35) x += hash(i, k, 6) < 0.5 ? -1 : 1;
    }
    roots.push(pts);
  }
  for (const pts of roots) for (const [x, y] of pts) for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) put(x + dx, y + dy, dark);
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -2; dy <= 3; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.abs(dx) + Math.abs(Math.min(dy, 2)) <= 3) put(x + dx, y + dy, dark);
  }
  for (const pts of roots) pts.forEach(([x, y], k) => put(x, y, k < 2 ? [120, 80, 40, 255] : bark));
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const f = y / (h - 1);
    let c = mix([214, 236, 120], [70, 140, 60], Math.round(f * 4) / 4);
    if (!mask.has(`${x},${y - 1}`)) c = [250, 255, 200, 255];
    else if (!mask.has(`${x},${y + 1}`)) c = [44, 96, 44, 255];
    put(x, y, c);
  }
  // leaves on two roots
  for (const i of [2, 6]) {
    const [x, y] = roots[i][Math.min(roots[i].length - 1, 4)];
    for (const [dx, dy] of [[1, 0], [2, 0], [2, -1], [3, -1], [1, 1]]) put(x + dx, y + dy, [110, 190, 70, 255]);
  }
  return cv;
}

function icon() {
  // a water drop with a sprout on top
  const cv = new Canvas(16, 16);
  for (let y = 4; y < 16; y++) for (let x = 0; x < 16; x++) {
    const t = (y - 4) / 11;
    const half = t < 0.4 ? 5.5 * Math.sqrt(t / 0.4) * 0.7 : 5.5 * Math.sqrt(Math.max(0, 1 - ((t - 0.4) / 0.6) ** 2));
    const dx = Math.abs(x + 0.5 - 8);
    if (dx <= half && y < 15) cv.set(x, y, x < 7 && y > 8 && y < 12 ? [220, 246, 255, 255] : dx > half - 1.2 ? [40, 92, 180, 255] : [80, 160, 236, 255]);
  }
  for (const [x, y] of [[8, 3], [8, 2], [9, 1], [10, 1], [11, 0], [7, 1], [6, 0], [5, 0]]) cv.set(x, y, [110, 200, 80, 255]);
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/adventure-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, make] of [['kacheln', atlas], ['fx', fx], ['hud', hud], ['logo', logo], ['icon', icon]]) {
  const cv = make();
  fs.writeFileSync(path.join(assets, name + '.png'), cv.png());
  console.log(`${name}.png ${cv.w}x${cv.h}, ${cv.colours()} Farben`);
}
