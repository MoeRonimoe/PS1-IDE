// 2D graphics of the tower defense template KERNWACHT:
//   assets/logo.png     the title "KERNWACHT" in steel with a glowing cyan outline (4 bpp)
//   assets/icon.png     16x16 icon of the Memory Card save (the core crystal, 4 bpp)
//   assets/puff.png     16x16 cloud for smoke and dust, tinted in the game (4 bpp)
//   assets/glow.png     16x16 soft light spot, drawn additively (laser, explosions, core)
//   assets/ziffern.png  digits 0-9, "+" and "-" (8x10 each): row 0 money (gold), row 1 damage (red)
//   assets/symbole.png  16x16 symbols (8 bpp): laser, mortar, cryo, tesla, star, empty star,
//                       coin, core, beetle
// The 3D models come from tools/gen-assets/models.js (sockel, laser_1, krabbler, ...).
//   node tools/gen-assets/defense-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, hash, mix } = require('./pixel');

const FONT = {
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  C: ['.###.', '#...#', '#....', '#....', '#....', '#...#', '.###.'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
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
  '+': ['.....', '..#..', '..#..', '#####', '..#..', '..#..', '.....'],
  '-': ['.....', '.....', '.....', '#####', '.....', '.....', '.....'],
};

/** Pixels of a text (s x s per font pixel), as a Set of "x,y". */
function textMask(str, s, gap) {
  const mask = new Set();
  let cx = 0;
  for (const ch of str) {
    const g = FONT[ch];
    g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${gy * s + j}`);
    }));
    cx += g[0].length * s + gap;
  }
  return { mask, w: cx - gap, h: 7 * s };
}

function logo() {
  // steel letters, bright on top, a dark blue line and a cyan glow around them
  const { mask, w, h } = textMask('KERNWACHT', 3, 5);
  const pad = 4;
  const cv = new Canvas(w + pad * 2, h + pad * 2);
  const has = (x, y) => mask.has(`${x},${y}`);
  const glowOuter = [20, 96, 120, 255];
  const glowInner = [60, 200, 230, 255];
  const line = [16, 26, 44, 255];
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -3; dy <= 3; dy++) for (let dx = -3; dx <= 3; dx++) {
      const d = Math.abs(dx) + Math.abs(dy);
      if (d <= 3) cv.set(x + pad + dx, y + pad + dy, glowOuter);
    }
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.abs(dx) + Math.abs(dy) <= 2) cv.set(x + pad + dx, y + pad + dy, glowInner);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) cv.set(x + pad + dx, y + pad + dy, line);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const f = y / (h - 1);
    let c = mix([226, 232, 240], [96, 104, 120], Math.round(f * 3) / 3);
    if (!has(x, y - 1)) c = [255, 255, 255, 255];
    else if (!has(x, y + 1)) c = mix(c, [50, 56, 70], 0.5);
    if (y === Math.floor(h * 0.5) && hash(x, y, 5) > 0.4) c = mix(c, [150, 240, 255], 0.5);
    cv.set(x + pad, y + pad, c);
  }
  return cv;
}

/** the core crystal: a diamond with a light and a dark half */
function crystal(cv, ox, oy, s, light, dark, edge) {
  const cx = ox + 7.5;
  const cy = oy + 7.5;
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const dx = (x + ox + 0.5 - cx) / (s * 0.62);
    const dy = (y + oy + 0.5 - cy) / s;
    const d = Math.abs(dx) + Math.abs(dy);
    if (d > 1) continue;
    let c = dx < 0 ? light : dark;
    if (d > 0.8) c = edge;
    else if (dy < -0.2 && dx < 0 && dx > -0.3) c = [255, 255, 255, 255];
    cv.set(ox + x, oy + y, c);
  }
}

function icon() {
  const cv = new Canvas(16, 16);
  for (let y = 11; y < 16; y++) for (let x = 2; x < 14; x++) if (Math.abs(x - 7.5) + (y - 11) * 0.6 < 6.5) cv.set(x, y, y === 11 ? [120, 124, 136, 255] : [60, 64, 76, 255]);
  crystal(cv, 0, -2, 7, [140, 240, 255, 255], [40, 150, 210, 255], [20, 80, 130, 255]);
  return cv;
}

function puff() {
  const cv = new Canvas(16, 16);
  const blobs = [[7, 8, 5.2], [10.5, 7, 4], [5, 10, 3.6], [9.5, 10.5, 3.8]];
  for (let y = 0; y < 16; y++) {
    for (let x = 0; x < 16; x++) {
      let d = 0;
      for (const [bx, by, r] of blobs) d = Math.max(d, 1 - Math.hypot(x + 0.5 - bx, y + 0.5 - by) / r);
      if (d <= 0) continue;
      const light = Math.max(0, Math.min(1, 0.25 + d * 0.9 + (14 - x - y) / 28));
      const v = Math.round(light * 4) / 4;
      const g = Math.round(120 + 135 * v);
      cv.set(x, y, [g, g, g, 255]);
    }
  }
  return cv;
}

function glow() {
  // 15 grey levels (4 bpp keeps them), black = transparent
  const cv = new Canvas(16, 16);
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const d = Math.hypot(x - 7.5, y - 7.5) / 8;
    const v = Math.max(0, 1 - d);
    const k = Math.round(v * v * 14);
    if (k > 0) cv.set(x, y, [k * 17 + 17, k * 17 + 17, k * 17 + 17, 255]);
  }
  return cv;
}

function ziffern() {
  const cv = new Canvas(96, 20);
  const rows = [
    { top: [255, 246, 160], bottom: [240, 170, 30], line: [70, 36, 8, 255] },
    { top: [255, 190, 170], bottom: [230, 50, 40], line: [60, 8, 8, 255] },
  ];
  const chars = '0123456789+-';
  rows.forEach((row, r) => {
    [...chars].forEach((ch, i) => {
      const g = FONT[ch];
      const ox = i * 8 + 1;
      const oy = r * 10 + 1;
      const on = (x, y) => y >= 0 && y < 7 && x >= 0 && x < 5 && g[y][x] === '#';
      for (let y = -1; y <= 7; y++) for (let x = -1; x <= 5; x++) {
        if (on(x, y)) continue;
        let near = false;
        for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) if (on(x + dx, y + dy)) near = true;
        if (near) cv.set(ox + x, oy + y, row.line);
      }
      for (let y = 0; y < 7; y++) for (let x = 0; x < 5; x++) if (on(x, y)) cv.set(ox + x, oy + y, mix(row.top, row.bottom, Math.round((y / 6) * 3) / 3));
    });
  });
  return cv;
}

/** 16x16 symbols in one row; every one gets a dark outline */
function symbole() {
  const N = 9;
  const cv = new Canvas(16 * N, 16);
  const draw = [];
  const px = (i, x, y, c) => draw.push([i, x, y, c]);
  const disc = (i, cx, cy, r, c) => { for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) if (Math.hypot(x + 0.5 - cx, y + 0.5 - cy) <= r) px(i, x, y, c); };
  const rect = (i, x0, y0, w, h, c) => { for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) px(i, x, y, c); };
  const poly = (i, pts, c) => {
    for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
      let inside = false;
      for (let a = 0, b = pts.length - 1; a < pts.length; b = a++) {
        const [xa, ya] = pts[a];
        const [xb, yb] = pts[b];
        if ((ya > y + 0.5) !== (yb > y + 0.5) && x + 0.5 < ((xb - xa) * (y + 0.5 - ya)) / (yb - ya) + xa) inside = !inside;
      }
      if (inside) px(i, x, y, c);
    }
  };
  const W = [236, 238, 242, 255];
  const G = [150, 154, 162, 255];
  const R = [230, 50, 36, 255];
  // 0 laser: white turret, a red beam to the upper right
  rect(0, 2, 9, 8, 5, G);
  rect(0, 3, 7, 6, 3, W);
  poly(0, [[7, 7], [13, 2], [14, 3], [9, 9]], [70, 72, 80, 255]);
  rect(0, 13, 1, 2, 2, R);
  px(0, 15, 0, [255, 180, 160, 255]);
  // 1 mortar: olive body, a steep tube, a shell above
  poly(1, [[2, 14], [3, 9], [11, 9], [12, 14]], [110, 124, 70, 255]);
  poly(1, [[4, 10], [7, 3], [10, 4], [8, 10]], [96, 96, 104, 255]);
  rect(1, 7, 3, 3, 1, [30, 30, 30, 255]);
  disc(1, 12.5, 2.5, 1.6, [255, 170, 60, 255]);
  // 2 cryo: a snowflake
  const ice = [150, 230, 255, 255];
  for (let k = 0; k < 4; k++) {
    const a = (k * Math.PI) / 4;
    for (let t = -6; t <= 6; t += 0.25) px(2, Math.round(7.5 + Math.cos(a) * t - 0.5), Math.round(7.5 + Math.sin(a) * t - 0.5), ice);
  }
  disc(2, 8, 8, 2, [230, 250, 255, 255]);
  // 3 tesla: a lightning bolt
  poly(3, [[9, 1], [3, 9], [7, 9], [5, 15], [13, 6], [9, 6], [11, 1]], [200, 220, 255, 255]);
  poly(3, [[9, 2], [5, 8], [8, 8], [7, 12], [11, 7], [8, 7], [10, 2]], [255, 255, 255, 255]);
  // 4/5 star full, star empty
  const star = [];
  for (let k = 0; k < 10; k++) {
    const a = -Math.PI / 2 + (k * Math.PI) / 5;
    const r = k % 2 ? 3.2 : 7.2;
    star.push([8 + Math.cos(a) * r, 8.3 + Math.sin(a) * r]);
  }
  poly(4, star, [255, 210, 50, 255]);
  poly(4, star.map(([x, y]) => [8 + (x - 8) * 0.5 - 1, 8 + (y - 8) * 0.5 - 1]), [255, 245, 170, 255]);
  poly(5, star, [60, 62, 76, 255]);
  // 6 coin
  disc(6, 8, 8, 6.5, [230, 170, 40, 255]);
  disc(6, 8, 8, 5, [255, 214, 80, 255]);
  rect(6, 7, 4, 2, 8, [200, 140, 30, 255]);
  // 7 core crystal
  crystal({ set: (x, y, c) => px(7, x, y, c) }, 0, 0, 7, [140, 240, 255, 255], [40, 150, 210, 255], [20, 90, 140, 255]);
  // 8 beetle seen from above
  const shell = [200, 110, 50, 255];
  for (const [x0, y0, x1, y1] of [[3, 5, 1, 3], [3, 8, 1, 8], [3, 11, 1, 13], [12, 5, 14, 3], [12, 8, 14, 8], [12, 11, 14, 13]]) {
    for (let t = 0; t <= 1; t += 0.2) px(8, Math.round(x0 + (x1 - x0) * t), Math.round(y0 + (y1 - y0) * t), [60, 50, 46, 255]);
  }
  disc(8, 8, 9, 5, shell);
  rect(8, 7.5, 5, 1, 9, [140, 70, 30, 255]);
  rect(8, 6, 2, 4, 3, [90, 60, 50, 255]);
  px(8, 6, 2, [255, 220, 60, 255]);
  px(8, 9, 2, [255, 220, 60, 255]);

  for (const [i, x, y, c] of draw) if (x >= 0 && y >= 0 && x < 16 && y < 16) cv.set(i * 16 + x, y, c);
  // outline: dark pixels around everything that is drawn
  const line = [14, 16, 22, 255];
  const solid = new Set();
  for (let y = 0; y < 16; y++) for (let x = 0; x < cv.w; x++) if (cv.get(x, y)) solid.add(x + ',' + y);
  for (let y = 0; y < 16; y++) for (let x = 0; x < cv.w; x++) {
    if (solid.has(x + ',' + y)) continue;
    const cell = Math.floor(x / 16);
    let near = false;
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
      const nx = x + dx;
      if (Math.floor(nx / 16) === cell && solid.has(nx + ',' + (y + dy))) near = true;
    }
    if (near) cv.set(x, y, line);
  }
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/defense-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['logo', logo], ['icon', icon], ['puff', puff], ['glow', glow], ['ziffern', ziffern], ['symbole', symbole]]) {
  const cv = fn();
  fs.writeFileSync(path.join(assets, name + '.png'), cv.png());
  console.log(`${name}.png ${cv.w}x${cv.h}, ${cv.colours()} Farben`);
}
