// 2D graphics of the skateboard template BRETTSPIEL (summer 1989 in Kesselheim):
//   assets/atlas.png   256x256 (8 bpp), 64x64 cells in rows of four, one per material in the order
//                      of MATS in skate-parks.js: concrete, ramp plywood, pool tiles, pool floor with
//                      a lane line, white tiles, asphalt, lawn, planks, gravel, cobbles, brick,
//                      plaster, sheet metal, graffiti, half-timbering, deck slabs. A cell covers
//                      2 x 2 m; on walls v = 0 is the top of a 2 m row.
//   assets/font.png    128x72 (4 bpp): the proportional font of quest-font.js (16 glyphs of 8x12)
//   assets/hud.png     256x96 (8 bpp, transparent): the letters B R E T, the sticker, the shower
//                      tap, a goal marker, the balance bar and its needle, the three skaters' faces
//   assets/fx.png      64x32 (8 bpp, black = transparent, semi-transparent): spark, dust, drop
//   assets/logo.png    the title, assets/icon.png the Memory Card icon (16x16, 4 bpp)
//   src/skatefont.h    the widths of the font's glyphs for the C code
//   node tools/gen-assets/skate-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, hash, mix, region } = require('./pixel');
const FONT = require('./quest-font');
// the colon sits on the baseline here and keeps a free column on its left (the clock at 2x)
const G = Object.assign({}, FONT.G, { ':': { w: 2, rows: ['..', '..', '..', '.#', '..', '..', '..', '.#', '..', '..'] } });

const clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v));
const scale = (c, k) => [0, 1, 2].map((i) => clamp(Math.round(c[i] * k), 0, 255)).concat(255);
const lerp = (a, b, t) => mix(a, b, clamp(t));

// ---- tiling noise (period 64) -------------------------------------------------------------------

function vnoise(x, y, cell, seed, period = 64) {
  const P = Math.max(1, Math.round(period / cell));
  const gx = Math.floor(x / cell), gy = Math.floor(y / cell);
  const fx = x / cell - gx, fy = y / cell - gy;
  const h = (i, j) => hash(((i % P) + P) % P, ((j % P) + P) % P, seed);
  const sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
  const a = h(gx, gy), b = h(gx + 1, gy), c = h(gx, gy + 1), d = h(gx + 1, gy + 1);
  return a + (b - a) * sx + (c - a) * sy + (a - b - c + d) * sx * sy;
}
function fbm(x, y, seed, oct = [[16, 0.5], [8, 0.27], [4, 0.15], [2, 0.08]]) {
  let s = 0;
  oct.forEach(([cell, w], k) => { s += vnoise(x, y, cell, seed + k * 31) * w; });
  return s;
}
const grain = (x, y, seed, k) => 1 + (hash(x, y, seed) - 0.5) * k;
function worley(x, y, cell, seed) {
  const P = 64 / cell, gx = Math.floor(x / cell), gy = Math.floor(y / cell);
  let d1 = 1e9, d2 = 1e9, id = 0;
  for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
    const cx = gx + i, cy = gy + j, wx = ((cx % P) + P) % P, wy = ((cy % P) + P) % P;
    const px = (cx + 0.15 + hash(wx, wy, seed) * 0.7) * cell, py = (cy + 0.15 + hash(wx, wy, seed + 1) * 0.7) * cell;
    const d = Math.hypot(x + 0.5 - px, y + 0.5 - py);
    if (d < d1) { d2 = d1; d1 = d; id = wx * 97 + wy; } else if (d < d2) d2 = d;
  }
  return { d1, gap: d2 - d1, id };
}

// ---- atlas --------------------------------------------------------------------------------------

/** square tiles of size s with grout; f(tile id) gives the tile colour */
function tiles(x, y, s, grout, f, seed) {
  const tx = Math.floor(x / s), ty = Math.floor(y / s);
  if (x % s === 0 || y % s === 0) return scale(grout, grain(x, y, seed, 0.2));
  const c = f(tx, ty);
  const lx = x % s, ly = y % s;
  let k = grain(x, y, seed + 1, 0.08) * (0.96 + fbm(x, y, seed + 2) * 0.08);
  if (lx === 1 || ly === 1) k *= 1.06;                                     // glazed edge catches the light
  if (lx === s - 1 || ly === s - 1) k *= 0.9;
  return scale(c, k);
}

const TEX = {
  beton(x, y) {
    let c = scale([152, 150, 144], (0.88 + fbm(x, y, 3) * 0.24) * grain(x, y, 4, 0.16));
    if (hash(x, y, 5) > 0.986) c = scale(c, 0.8);
    if (x === 0 || y === 0) c = scale(c, 0.62);                            // joint every 2 m
    if (x === 1 || y === 1) c = scale(c, 1.08);
    const w = worley(x, y, 32, 6);                                         // faint stains
    if (w.d1 < 6 && hash(w.id, 1, 7) > 0.6) c = scale(c, 0.93);
    return c;
  },
  rampe(x, y) {
    // birch plywood sheets (1 m here), screws along the seams, worn where the wheels run
    let c = lerp([196, 164, 118], [170, 136, 94], fbm(x * 0.4, y * 3, 11) * 1.2);
    c = scale(c, grain(x, y, 12, 0.1));
    if (y % 32 === 0) c = scale(c, 0.6);
    if (x === 0) c = scale(c, 0.7);
    if ((y % 32 === 3 || y % 32 === 29) && x % 8 === 4) c = [110, 104, 98, 255];
    if (x > 18 && x < 46) c = scale(c, 0.95 + fbm(x, y, 13) * 0.05);
    return c;
  },
  fliese(x, y) {
    return tiles(x, y, 8, [116, 150, 160], (i, j) => lerp([150, 204, 222], [132, 190, 212], hash(i, j, 21)), 22);
  },
  bahn(x, y) {
    const lane = x >= 24 && x < 40;
    return tiles(x, y, 8, [116, 150, 160], (i, j) => lane ? lerp([36, 70, 138], [44, 80, 150], hash(i, j, 23)) : lerp([150, 204, 222], [132, 190, 212], hash(i, j, 24)), 25);
  },
  weiss(x, y) {
    let c = tiles(x, y, 16, [180, 182, 178], (i, j) => lerp([232, 232, 226], [216, 218, 212], hash(i, j, 31)), 32);
    if (y > 44) c = scale(c, 1 - (y - 44) / 80 * (0.7 + fbm(x, y, 33) * 0.6));   // grime at the foot
    return c;
  },
  asphalt(x, y) {
    let c = scale([86, 86, 90], (0.86 + fbm(x, y, 41) * 0.28) * grain(x, y, 42, 0.26));
    if (hash(x, y, 43) > 0.982) c = [138, 136, 132, 255];
    return c;
  },
  rasen(x, y) {
    let c = lerp([70, 120, 44], [112, 162, 64], fbm(x, y, 51));
    c = scale(c, grain(x, y, 52, 0.3));
    if (hash(x, y, 53) > 0.9) c = scale(c, 1.2);
    if (hash(x, y, 54) > 0.993) c = [236, 230, 120, 255];                  // a dandelion
    return c;
  },
  holz(x, y) {
    const p = Math.floor(y / 8), ly = y % 8;
    const base = lerp([166, 116, 70], [186, 136, 84], hash(p, 0, 61));
    let c = scale(base, 0.86 + fbm(x * 0.25 + p * 13, ly * 2.5, 62) * 0.3);
    c = scale(c, grain(x, y, 63, 0.1));
    if (ly === 0) c = scale(c, 0.45);
    if (ly === 1) c = scale(c, 1.1);
    if ((x + p * 23) % 32 === 6 && (ly === 3 || ly === 5)) c = [80, 70, 62, 255];   // nails
    return c;
  },
  schotter(x, y) {
    const w = worley(x, y, 4, 71);
    let c = lerp([118, 108, 94], [170, 160, 142], hash(w.id, 0, 72));
    if (w.gap < 0.7) c = [82, 74, 64, 255];
    return scale(c, grain(x, y, 73, 0.18));
  },
  pflaster(x, y) {
    const w = worley(x, y, 8, 81);
    let c = lerp([126, 116, 104], [164, 150, 132], hash(w.id, 0, 82));
    c = scale(c, (1.06 - w.d1 / 14) * grain(x, y, 83, 0.12));
    if (w.gap < 1.1) c = [70, 64, 58, 255];
    return c;
  },
  ziegel(x, y) {
    const row = Math.floor(y / 4), off = (row % 2) * 6, bx = Math.floor((x + off) / 12);
    if (y % 4 === 0 || (x + off) % 12 === 0) return scale([176, 166, 150], grain(x, y, 91, 0.2));
    const c = lerp([150, 68, 50], [176, 92, 64], hash(bx, row, 92));
    return scale(c, (0.9 + fbm(x, y, 93) * 0.2) * grain(x, y, 94, 0.1) * (y > 52 ? 0.86 : 1));
  },
  putz(x, y) {
    let c = scale([212, 198, 168], (0.92 + fbm(x, y, 101) * 0.16) * grain(x, y, 102, 0.12));
    if (y >= 54) c = scale([150, 146, 138], grain(x, y, 103, 0.2));        // plinth
    if (y === 53) c = scale(c, 0.7);
    if (y < 54 && y > 38) c = scale(c, 1 - (y - 38) / 100 * fbm(x, y, 104) * 2);
    return c;
  },
  blech(x, y) {
    let c = scale([150, 158, 166], (0.9 + vnoise(x, y * 8, 8, 111) * 0.18));
    if (x % 8 === 0) c = scale(c, 0.78);                                   // ribs
    if (x % 8 === 1) c = scale(c, 1.12);
    if (hash(x, y, 112) > 0.99) c = [120, 96, 78, 255];                    // rust specks
    return c;
  },
  graffiti(x, y) {
    let c = scale([150, 148, 142], (0.9 + fbm(x, y, 121) * 0.2) * grain(x, y, 122, 0.14));
    // three blobs with outlines and highlights, drips below
    const blobs = [[16, 26, 13, 9, [240, 120, 30]], [38, 22, 14, 10, [40, 170, 170]], [50, 38, 11, 9, [200, 50, 140]]];
    for (const [bx, by, rx, ry, col] of blobs) {
      const d = Math.hypot((x - bx) / rx, (y - by) / ry) + (fbm(x, y, 123 + bx) - 0.5) * 0.35;
      if (d < 1) c = d < 0.82 ? scale(col, 0.9 + (y < by - ry * 0.3 ? 0.25 : 0)) : [24, 22, 26, 255];
      if (d >= 1 && d < 1.2) c = [240, 240, 232, 255];
      if (Math.abs(x - bx - 3) < 1 && y > by + ry * 0.8 && y < by + ry + 6 + hash(bx, 0, 124) * 8) c = scale(col, 0.8);
    }
    if (y > 50 && y < 56 && x > 6 && x < 58 && (x * 3 + y) % 7 < 3 && hash(x, y, 125) > 0.3) c = [30, 30, 36, 255];   // a tag
    return c;
  },
  fachwerk(x, y) {
    let c = scale([228, 220, 198], (0.94 + fbm(x, y, 131) * 0.1) * grain(x, y, 132, 0.08));
    const beam = [86, 54, 34];
    const on = x < 4 || x > 59 || (y > 29 && y < 35) || y < 3 || (Math.abs((x - 4) - (y - 35) * 56 / 28) < 2.6 && y > 34);
    if (on) c = scale(beam, (0.85 + fbm(x * 0.3, y, 133) * 0.3) * grain(x, y, 134, 0.1));
    return c;
  },
  platte(x, y) {
    return tiles(x, y, 16, [112, 108, 100], (i, j) => lerp([178, 172, 160], [196, 188, 172], hash(i, j, 141)), 142);
  },
};
const MATS = ['beton', 'rampe', 'fliese', 'bahn', 'weiss', 'asphalt', 'rasen', 'holz', 'schotter', 'pflaster',
  'ziegel', 'putz', 'blech', 'graffiti', 'fachwerk', 'platte'];

function atlas() {
  const cv = new Canvas(256, 256);
  MATS.forEach((name, i) => region(cv, (i & 3) * 64, (i >> 2) * 64, 64, 64).fill((x, y) => TEX[name](x, y)));
  return cv;
}

/** the mean colour of every cell (printed for matAvg[] in the C code) */
function averages(cv) {
  return MATS.map((_, i) => {
    const s = [0, 0, 0];
    for (let y = 0; y < 64; y++) for (let x = 0; x < 64; x++) {
      const c = cv.get((i & 3) * 64 + x, (i >> 2) * 64 + y);
      for (let k = 0; k < 3; k++) s[k] += c[k];
    }
    return s.map((v) => Math.round(v / 4096));
  });
}

// ---- font ---------------------------------------------------------------------------------------

function font() {
  const cv = new Canvas(128, 72);
  const ink = [248, 248, 248, 255], shadow = [20, 20, 30, 255];
  FONT.CODES.forEach((ch, i) => {
    const g = G[ch];
    if (!g) return;
    const ox = (i & 15) * 8, oy = (i >> 4) * 12;
    const on = (x, y) => g.rows[y] && g.rows[y][x] === '#';
    for (let y = 0; y < 11; y++) for (let x = 0; x < 8; x++) {
      if (on(x, y)) cv.set(ox + x, oy + y, ink);
      else if (on(x - 1, y - 1) || on(x - 1, y) || on(x, y - 1)) cv.set(ox + x, oy + y, shadow);
    }
  });
  return cv;
}

function fontHeader() {
  const w = FONT.CODES.map((ch) => (G[ch] ? G[ch].w : 0));
  const rows = [];
  for (let i = 0; i < 96; i += 16) rows.push('    ' + w.slice(i, i + 16).join(', ') + ',');
  return `/* generated by tools/gen-assets/skate-art.js - widths of the glyphs 32..127 in font.png */\n` +
    `#ifndef SKATEFONT_H\n#define SKATEFONT_H\nstatic const unsigned char fontW[96] = {\n${rows.join('\n')}\n};\n#endif\n`;
}

// ---- HUD ----------------------------------------------------------------------------------------

const OUT = [24, 20, 28, 255];
// chunky 6x8 capitals (logo and the letters to collect)
const BIG = {
  B: ['#####.', '######', '##..##', '#####.', '######', '##..##', '######', '#####.'],
  R: ['#####.', '######', '##..##', '######', '#####.', '##.##.', '##..##', '##..##'],
  E: ['######', '######', '##....', '#####.', '#####.', '##....', '######', '######'],
  T: ['######', '######', '..##..', '..##..', '..##..', '..##..', '..##..', '..##..'],
  S: ['.#####', '######', '##....', '#####.', '.#####', '....##', '######', '#####.'],
  P: ['#####.', '######', '##..##', '######', '#####.', '##....', '##....', '##....'],
  I: ['######', '######', '..##..', '..##..', '..##..', '..##..', '######', '######'],
  L: ['##....', '##....', '##....', '##....', '##....', '##....', '######', '######'],
};

/** a big letter of BIG at pixel size s with outline and a light top */
function bigLetter(r, ch, x, y, s, top, bottom) {
  const rows = BIG[ch];
  const on = (gx, gy) => rows[gy] && rows[gy][gx] === '#';
  for (let gy = 0; gy < 8; gy++) for (let gx = 0; gx < 6; gx++) {
    if (!on(gx, gy)) continue;
    for (let j = -1; j <= s; j++) for (let k = -1; k <= s; k++) r.set(x + gx * s + k, y + gy * s + j, OUT);
  }
  for (let gy = 0; gy < 8; gy++) for (let gx = 0; gx < 6; gx++) {
    if (!on(gx, gy)) continue;
    const c = lerp(top, bottom, gy / 7);
    for (let j = 0; j < s; j++) for (let k = 0; k < s; k++) {
      let cc = c;
      if (!on(gx, gy - 1) && j === 0) cc = [255, 255, 240, 255];
      r.set(x + gx * s + k, y + gy * s + j, cc);
    }
  }
}

function face(r, ox, skin, hair, draw) {
  r.ell(ox + 16, 18, 10, 12, skin);
  draw(r, ox);
  r.rect(ox + 11, 17, 3, 3, [30, 26, 30, 255]);
  r.rect(ox + 19, 17, 3, 3, [30, 26, 30, 255]);
  r.set(ox + 12, 17, [240, 240, 240, 255]); r.set(ox + 20, 17, [240, 240, 240, 255]);
  r.rect(ox + 13, 25, 7, 1, [150, 70, 60, 255]);
  r.set(ox + 16, 21, scale(skin, 0.8)); r.set(ox + 16, 22, scale(skin, 0.8));
}

function hud() {
  const cv = new Canvas(256, 96);
  // letters to collect: B R E T, yellow to orange, 32x32 each
  ['B', 'R', 'E', 'T'].forEach((ch, i) => bigLetter(region(cv, i * 32, 0, 32, 32), ch, 4, 1, 4, [255, 236, 90], [240, 120, 30]));
  // the sticker: a round sticker with a board on it
  {
    const s = region(cv, 128, 0, 32, 32);
    s.disc(16, 16, 14.5, OUT);
    s.disc(16, 16, 13, [236, 60, 70, 255]);
    s.disc(16, 16, 10, [250, 230, 80, 255]);
    s.poly([[6, 19], [24, 9], [27, 12], [9, 22]], [60, 40, 30, 255]);
    s.disc(10, 23, 2, OUT); s.disc(24, 14, 2, OUT);
    s.line(5, 5, 9, 9, [255, 255, 255, 255], 2);
  }
  // the shower tap: a blue valve wheel with a drop
  {
    const s = region(cv, 160, 0, 32, 32);
    s.disc(16, 13, 11, OUT);
    s.disc(16, 13, 9.5, [70, 140, 230, 255]);
    s.disc(16, 13, 5, [30, 60, 120, 255]);
    s.rect(14, 3, 4, 20, [200, 220, 250, 255]);
    s.rect(6, 11, 20, 4, [200, 220, 250, 255]);
    s.disc(16, 13, 3, [240, 240, 250, 255]);
    s.ell(16, 27, 3.5, 4, OUT);
    s.ell(16, 27, 2.5, 3, [120, 200, 255, 255]);
    s.poly([[16, 21], [13.6, 26], [18.4, 26]], [120, 200, 255, 255]);
  }
  // a parcel (GÜTERBAHNHOF): brown cardboard with tape
  {
    const s = region(cv, 224, 0, 32, 32);
    s.poly([[2.5, 10.5], [11.5, 3.5], [29.5, 3.5], [29.5, 21.5], [20.5, 29.5], [2.5, 29.5]], OUT);
    s.poly([[4, 12], [20, 12], [20, 28], [4, 28]], [196, 144, 84, 255]);
    s.poly([[4, 12], [12, 5], [28, 5], [20, 12]], [226, 182, 116, 255]);
    s.poly([[20, 12], [28, 5], [28, 21], [20, 28]], [150, 104, 58, 255]);
    s.rect(11, 12, 2, 16, [240, 226, 180, 255]);
    s.poly([[11, 12], [13, 12], [21, 5], [19, 5]], [250, 240, 200, 255]);
    s.rect(6, 21, 6, 4, [250, 250, 244, 255]);
  }
  // a pigeon (MARKTPLATZ), looking to the right
  {
    const s = region(cv, 96, 32, 32, 32);
    s.ell(15, 19, 11, 8, OUT); s.disc(24, 11, 5.2, OUT); s.poly([[5, 15], [0, 13], [0, 23], [7, 23]], OUT);
    s.poly([[5, 17], [1, 15], [1.5, 21], [6, 21]], [96, 98, 112, 255]);
    s.ell(15, 19, 9.5, 6.5, [156, 158, 170, 255]);
    s.ell(22, 15.5, 4, 3.5, [96, 150, 130, 255]);
    s.disc(24, 11, 3.8, [124, 128, 146, 255]);
    s.ell(13, 18, 6.5, 3.5, [116, 118, 132, 255]);
    s.line(9, 19, 17, 19, [72, 72, 84, 255], 1);
    s.poly([[27, 10], [30.5, 11.5], [27, 12.6]], [232, 184, 70, 255]);
    s.set(25, 10, [240, 100, 40, 255]);
    s.line(14, 25, 13, 29, [224, 110, 90, 255], 1); s.line(18, 25, 19, 29, [224, 110, 90, 255], 1);
  }
  // goal marker: a downward arrow
  {
    const s = region(cv, 192, 0, 32, 32);
    s.poly([[8, 4], [24, 4], [24, 14], [29, 14], [16, 29], [3, 14], [8, 14]], OUT);
    s.poly([[10, 6], [22, 6], [22, 16], [25, 16], [16, 26], [7, 16], [10, 16]], [120, 240, 110, 255]);
  }
  // balance bar 64x8: red at both ends, green in the middle; the needle 6x12 beside it
  {
    const s = region(cv, 0, 32, 80, 16);
    for (let x = 0; x < 64; x++) {
      const t = Math.abs(x - 31.5) / 32;
      const c = t < 0.35 ? [80, 210, 90, 255] : t < 0.7 ? [240, 210, 60, 255] : [230, 60, 50, 255];
      for (let y = 1; y < 7; y++) s.set(x, y, scale(c, y === 1 ? 1.2 : y === 6 ? 0.7 : 1));
      s.set(x, 0, OUT); s.set(x, 7, OUT);
    }
    for (let y = 0; y < 8; y++) { s.set(0, y, OUT); s.set(63, y, OUT); }
    s.poly([[66, 0], [72, 0], [70, 10], [68, 10]], OUT);
    s.poly([[67, 1], [71, 1], [69.6, 9], [68.4, 9]], [255, 255, 255, 255]);
  }
  // faces of the skaters, 32x32 each, in the third row
  const skin = [236, 190, 150, 255];
  const fr = region(cv, 0, 64, 256, 32);
  face(fr, 0, skin, null, (q, ox) => {                                       // NELE: brown ponytail, red cap backwards
    q.ell(ox + 16, 12, 11, 7, [110, 66, 40, 255]);
    q.ell(ox + 27, 18, 3, 8, [110, 66, 40, 255]);
    q.rect(ox + 6, 7, 20, 5, [210, 40, 40, 255]);
    q.rect(ox + 20, 5, 8, 3, [210, 40, 40, 255]);
  });
  face(fr, 32, skin, null, (q, ox) => {                                      // KALLE: blond mullet, headband
    q.ell(ox + 16, 10, 11, 6, [236, 206, 110, 255]);
    q.rect(ox + 5, 12, 4, 16, [236, 206, 110, 255]);
    q.rect(ox + 23, 12, 4, 16, [236, 206, 110, 255]);
    q.rect(ox + 6, 11, 20, 3, [40, 180, 200, 255]);
  });
  face(fr, 64, [226, 170, 130, 255], null, (q, ox) => {                     // HORST: bald, moustache, whistle
    q.ell(ox + 16, 8, 8, 3, [240, 200, 170, 255]);
    q.rect(ox + 5, 14, 3, 6, [120, 110, 100, 255]);
    q.rect(ox + 24, 14, 3, 6, [120, 110, 100, 255]);
    q.rect(ox + 11, 23, 11, 2, [110, 96, 86, 255]);
    q.line(ox + 20, 28, ox + 28, 31, [240, 220, 40, 255], 1);
  });
  for (let i = 0; i < 3; i++) region(cv, i * 32, 64, 32, 32).outline(OUT);
  return cv;
}

// ---- effects ------------------------------------------------------------------------------------

function fx() {
  const cv = new Canvas(64, 32);
  const grey = (x, y, v, tint = [1, 1, 1]) => {
    const g = Math.round(clamp(v) * 15) * 17;
    if (g > 0) cv.set(x, y, [Math.round(g * tint[0]), Math.round(g * tint[1]), Math.round(g * tint[2]), 255]);
  };
  const each = (ox, oy, n, f, tint) => { for (let y = 0; y < n; y++) for (let x = 0; x < n; x++) grey(ox + x, oy + y, f(x + 0.5, y + 0.5), tint); };
  each(0, 0, 16, (x, y) => (1 - Math.hypot(x - 8, y - 8) / 8) ** 1.5 * (Math.abs(x - 8) < 1.2 || Math.abs(y - 8) < 1.2 ? 1.4 : 0.8), [1, 0.85, 0.5]);   // spark
  each(16, 0, 16, (x, y) => (1 - Math.hypot(x - 8, y - 8) / 8) * (0.6 + fbm(x * 2, y * 2, 201) * 0.6), [0.9, 0.85, 0.75]);                              // dust
  each(32, 0, 16, (x, y) => (1 - Math.hypot((x - 8) * 1.4, y - 9) / 7) ** 0.8, [0.6, 0.8, 1]);                                                           // drop
  each(48, 0, 16, (x, y) => (1 - Math.hypot(x - 8, y - 8) / 8) ** 2, [1, 1, 1]);                                                                         // glow
  return cv;
}

// ---- logo and icon ------------------------------------------------------------------------------

function logo() {
  const word = 'BRETTSPIEL', s = 3, gap = 2;
  const w = word.length * (6 * s + gap) + 16, h = 8 * s + 30;
  const cv = new Canvas(Math.min(256, w), h);
  const r = region(cv, 0, 0, cv.w, cv.h);
  // a deck under the letters: black grip tape, wheels peeking out
  r.poly([[6, h - 18], [cv.w - 14, h - 24], [cv.w - 6, h - 19], [cv.w - 12, h - 12], [10, h - 6], [3, h - 11]], OUT);
  r.poly([[8, h - 16], [cv.w - 14, h - 22], [cv.w - 9, h - 19], [cv.w - 13, h - 14], [10, h - 8], [5, h - 11]], [236, 80, 40, 255]);
  r.line(12, h - 11, cv.w - 16, h - 18, [250, 200, 60, 255], 2);
  for (const x of [22, cv.w - 30]) { r.disc(x, h - 4 - (x > 100 ? 5 : 0), 3.5, OUT); r.disc(x, h - 4 - (x > 100 ? 5 : 0), 2.2, [240, 236, 220, 255]); }
  [...word].forEach((ch, i) => {
    const lift = Math.round(Math.sin(i * 0.9) * 2);
    bigLetter(r, ch, 8 + i * (6 * s + gap), 4 + lift, s, i < 5 ? [255, 244, 120] : [140, 230, 255], i < 5 ? [246, 130, 30] : [40, 120, 220]);
  });
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  const r = region(cv, 0, 0, 16, 16);
  r.poly([[1, 11], [12, 2], [15, 4], [4, 14]], [236, 80, 40, 255]);
  r.line(3, 11, 12, 4, [250, 200, 60, 255], 1);
  r.disc(4, 14, 1.6, [240, 236, 220, 255]);
  r.disc(14, 6, 1.6, [240, 236, 220, 255]);
  r.outline([16, 14, 18, 255]);
  return cv;
}

// ---- main ---------------------------------------------------------------------------------------

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/skate-art.js <vorlagen-ordner>');
  process.exit(1);
}
const out = path.join(dir, 'assets');
fs.mkdirSync(out, { recursive: true });
const at = atlas();
const files = { 'atlas.png': at, 'font.png': font(), 'hud.png': hud(), 'fx.png': fx(), 'logo.png': logo(), 'icon.png': icon() };
for (const [name, cv] of Object.entries(files)) {
  fs.writeFileSync(path.join(out, name), cv.png());
  console.log(path.join(out, name), `${cv.w}x${cv.h}`, `${cv.colours()} Farben`);
}
fs.mkdirSync(path.join(dir, 'src'), { recursive: true });
fs.writeFileSync(path.join(dir, 'src', 'skatefont.h'), fontHeader());
console.log('matAvg:', averages(at).map((c) => `{ ${c.join(', ')} }`).join(', '));
