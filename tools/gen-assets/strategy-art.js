// 2D graphics of the strategy template ZINNFELD:
//   assets/logo.png     the title "ZINNFELD" in tin with a blue outline (4 bpp)
//   assets/icon.png     16x16 icon of the Memory Card save (a blue banner, 4 bpp)
//   assets/puff.png     16x16 cloud for smoke and dust, tinted in the game (4 bpp)
//   assets/ziffern.png  digits 0-9 and "+" (8x10 each): row 0 damage (yellow), row 1 healing (green)
// The 3D figures and the scenery come from tools/gen-assets/models.js (fussvolk_b, ...).
//   node tools/gen-assets/strategy-art.js <template-dir>
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, hash, mix } = require('./pixel');

const FONT = {
  Z: ['#####', '....#', '...#.', '..#..', '.#...', '#....', '#####'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  F: ['#####', '#....', '#....', '####.', '#....', '#....', '#....'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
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
  // tin letters: light at the top, darker below, a highlight line, dark blue outline and a drop shadow
  const { mask, w, h } = textMask('ZINNFELD', 3, 3);
  const cv = new Canvas(w + 6, h + 7);
  const has = (x, y) => mask.has(`${x},${y}`);
  const shadow = [20, 24, 40, 255];
  const outline = [26, 40, 92, 255];
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -1; dy <= 3; dy++) for (let dx = -1; dx <= 3; dx++) cv.set(x + 2 + dx, y + 2 + dy, shadow);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) if (Math.abs(dx) + Math.abs(dy) <= 3) cv.set(x + 2 + dx, y + 2 + dy, outline);
  }
  for (const k of mask) {
    const [x, y] = k.split(',').map(Number);
    const f = y / (h - 1);
    let c = mix([236, 240, 246], [132, 140, 158], Math.round(f * 4) / 4);
    if (!has(x, y - 1)) c = [255, 255, 255, 255];                 // top edge catches the light
    else if (!has(x, y + 1)) c = mix(c, [80, 86, 104], 0.5);       // lower edge in shadow
    if (y === Math.floor(h * 0.45) && hash(x, y, 3) > 0.3) c = mix(c, [255, 255, 255], 0.5);
    cv.set(x + 2, y + 2, c);
  }
  return cv;
}

function icon() {
  // a blue banner on a pole over a little green hill
  const cv = new Canvas(16, 16);
  const pole = [120, 80, 40, 255];
  const blue = [40, 80, 200, 255];
  const light = [150, 190, 250, 255];
  const green = [70, 140, 60, 255];
  const dark = [40, 90, 40, 255];
  for (let x = 0; x < 16; x++) for (let y = 12; y < 16; y++) if ((x - 8) ** 2 / 64 + (y - 16) ** 2 / 16 <= 1) cv.set(x, y, y === 12 || (x - 8) ** 2 / 49 + (y - 16) ** 2 / 9 > 1 ? green : dark);
  for (let y = 1; y < 14; y++) cv.set(4, y, pole);
  cv.set(4, 0, [240, 200, 60, 255]);
  for (let y = 2; y < 9; y++) {
    const wave = Math.round(Math.sin(y * 0.9) * 0.6);
    for (let x = 5; x < 14; x++) cv.set(x, y + (x > 9 ? wave : 0), y < 5 ? blue : light);
  }
  return cv;
}

function puff() {
  // soft cloud: a few greys, brighter at the top left; the game tints it (smoke, dust, ball)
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

function ziffern() {
  // 11 glyphs (0-9, +) of 8x10 in two rows; 1 pixel dark outline so they stay readable
  const cv = new Canvas(88, 20);
  const rows = [
    { top: [255, 250, 170], bottom: [255, 170, 40], line: [70, 30, 10, 255] },
    { top: [210, 255, 190], bottom: [70, 200, 80], line: [10, 50, 20, 255] },
  ];
  const chars = '0123456789+';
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

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/strategy-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, fn] of [['logo', logo], ['icon', icon], ['puff', puff], ['ziffern', ziffern]]) {
  const cv = fn();
  fs.writeFileSync(path.join(assets, name + '.png'), cv.png());
  console.log(`${name}.png ${cv.w}x${cv.h}, ${cv.colours()} Farben`);
}
