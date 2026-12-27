// Pixel art of the mini golf template SOMMERBAHN.
//   node tools/gen-assets/golf-art.js <template-dir>
// writes
//   assets/logo.png    the title "SOMMERBAHN" over a strip of green with ball and flag (4 bpp)
//   assets/icon.png    16x16 icon of the Memory Card save: a ball next to a flag (4 bpp)
//   assets/worte.png   the words that pop up after a stroke (ASS!, BIRDIE!, WASSER! ...), one per
//                      row of 24 pixels; prints the widths for wordW[] in src/main.c (4 bpp)
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, mix } = require('./pixel');

// 5 x 7 capitals
const FONT = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  B: ['####.', '#...#', '#...#', '####.', '#...#', '#...#', '####.'],
  C: ['.###.', '#...#', '#....', '#....', '#....', '#...#', '.###.'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  G: ['.###.', '#...#', '#....', '#.###', '#...#', '#...#', '.###.'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  M: ['#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'],
  N: ['#...#', '##..#', '#.#.#', '#..##', '#...#', '#...#', '#...#'],
  O: ['.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  P: ['####.', '#...#', '#...#', '####.', '#....', '#....', '#....'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  S: ['.####', '#....', '#....', '.###.', '....#', '....#', '####.'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  Y: ['#...#', '#...#', '.#.#.', '..#..', '..#..', '..#..', '..#..'],
  '!': ['#', '#', '#', '#', '#', '.', '#'],
  ' ': ['...', '...', '...', '...', '...', '...', '...'],
};

/** set of "x,y" pixels of a text at scale s, and its width */
function textMask(text, s, gap) {
  const mask = new Set();
  let cx = 0;
  for (const ch of text) {
    const g = FONT[ch];
    if (!g) throw new Error('Zeichen fehlt: ' + ch);
    g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) mask.add(`${cx + gx * s + i},${gy * s + j}`);
    }));
    cx += g[0].length * s + gap;
  }
  return { mask, w: cx - gap, h: 7 * s };
}

const near = (mask, x, y, r) => {
  for (let dy = -r; dy <= r; dy++) for (let dx = -r; dx <= r; dx++) if (Math.abs(dx) + Math.abs(dy) <= r + (r > 1 ? 1 : 0) && mask.has(`${x + dx},${y + dy}`)) return true;
  return false;
};

/** letters with an outline, a drop shadow and a fill from top (a) to bottom (b) in 3 steps */
function drawText(put, m, a, b, hi, outline, shadow) {
  for (let y = -3; y < m.h + 4; y++)
    for (let x = -3; x < m.w + 4; x++) {
      if (m.mask.has(`${x},${y}`)) continue;
      if (near(m.mask, x, y, 1)) put(x, y, outline);
      else if (shadow && (m.mask.has(`${x - 2},${y - 2}`) || near(m.mask, x - 2, y - 2, 1))) put(x, y, shadow);
    }
  for (const k of m.mask) {
    const [x, y] = k.split(',').map(Number);
    let c = mix(a, b, Math.min(2, Math.floor((y / m.h) * 3)) / 2);
    if (!m.mask.has(`${x},${y - 1}`) || (!m.mask.has(`${x - 1},${y}`) && y < m.h / 2)) c = hi;
    put(x, y, c);
  }
}

// ---- the words ---------------------------------------------------------------------------------

// same order as W_ASS ... W_SIEGER in src/main.c; true = good news (gold), false = blue
const WORDS = [
  ['ASS!', true], ['EAGLE!', true], ['BIRDIE!', true], ['PAR', true], ['BOGEY', false], ['EINGELOCHT', false],
  ['WASSER!', false], ['AUS!', false], ['NEUER REKORD', true], ['SIEGER!', true],
];
const WORD_H = 24;

function words() {
  const S = 3;
  const list = WORDS.map(([t, good]) => ({ t, good, m: textMask(t, S - (t.length > 10 ? 1 : 0), t.length > 10 ? 3 : 3) }));
  const W = Math.max(...list.map((l) => l.m.w + 6));
  const cv = new Canvas(Math.ceil(W / 4) * 4, WORD_H * list.length);
  const outline = [28, 22, 40, 255];
  const shadow = [10, 8, 16, 255];
  const widths = [];
  list.forEach((l, i) => {
    const oy = i * WORD_H + Math.floor((WORD_H - l.m.h - 3) / 2) + 1;
    const put = (x, y, c) => cv.set(x + 2, y + oy, c);
    if (l.good) drawText(put, l.m, [255, 226, 80], [238, 128, 24], [255, 250, 210, 255], outline, shadow);
    else drawText(put, l.m, [150, 206, 255], [52, 104, 210], [230, 244, 255, 255], outline, shadow);
    widths.push(l.m.w + 6);
  });
  console.log('wordW[] = { ' + widths.join(', ') + ' }');
  return cv;
}

// ---- logo and icon -----------------------------------------------------------------------------

function logo() {
  const m = textMask('SOMMERBAHN', 4, 4);
  const cv = new Canvas(m.w + 16, m.h + 32);
  const put = (x, y, c) => cv.set(x + 6, y + 4, c);
  // a strip of putting green under the letters, with the hole, the flag and the ball
  const gy = m.h + 13;
  for (let y = 0; y < 14; y++)
    for (let x = -4; x < m.w + 6; x++) {
      const edge = Math.abs(x - m.w / 2) / (m.w / 2 + 6);
      if (y < 1 + edge * edge * 8 || y > 13 - edge * edge * 7) continue;
      const stripe = Math.floor((x + y * 2) / 14) % 2;
      put(x, gy + y, stripe ? [70, 160, 70, 255] : [86, 178, 80, 255]);
    }
  const hx = Math.round(m.w * 0.8);
  for (let x = -3; x <= 3; x++) put(hx + x, gy + 7, [18, 30, 18, 255]);
  for (let x = -2; x <= 2; x++) put(hx + x, gy + 8, [18, 30, 18, 255]);
  for (let y = -9; y <= 7; y++) put(hx, gy + y, [240, 240, 236, 255]);
  for (let y = 0; y < 6; y++) for (let x = 1; x <= 10 - y * 1.6; x++) put(hx + x, gy - 9 + y, y < 3 ? [236, 50, 36, 255] : [196, 30, 24, 255]);
  const bx = Math.round(m.w * 0.6);
  for (let y = -3; y <= 3; y++) for (let x = -3; x <= 3; x++) if (x * x + y * y <= 10) put(bx + x, gy + 6 + y, x + y < -1 ? [255, 255, 255, 255] : [214, 214, 220, 255]);

  drawText(put, m, [255, 234, 92], [244, 136, 32], [255, 252, 220, 255], [24, 60, 30, 255], [12, 30, 16, 255]);
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const d = Math.hypot(x - 7.5, (y - 11) * 2);
    if (y >= 8 && d < 8.5) cv.set(x, y, d > 7 ? [40, 110, 46, 255] : [76, 170, 72, 255]);
  }
  for (let y = 1; y < 12; y++) cv.set(10, y, [240, 240, 236, 255]);
  for (let y = 1; y < 5; y++) for (let x = 11; x < 16 - y; x++) cv.set(x, y, [230, 46, 34, 255]);
  for (let x = 9; x <= 11; x++) cv.set(x, 12, [20, 34, 20, 255]);
  for (let y = 8; y < 13; y++) for (let x = 2; x < 7; x++) {
    const d = Math.hypot(x - 4, y - 10);
    if (d < 2.6) cv.set(x, y, d < 1.4 && x <= 4 && y <= 10 ? [255, 255, 255, 255] : [210, 210, 216, 255]);
  }
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/golf-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, make] of [['logo', logo], ['icon', icon], ['worte', words]]) {
  const cv = make();
  fs.writeFileSync(path.join(assets, name + '.png'), cv.png());
  console.log(`${name}.png ${cv.w}x${cv.h}, ${cv.colours()} Farben`);
}
