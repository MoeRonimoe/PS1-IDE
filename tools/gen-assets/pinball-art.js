// Pictures of the pinball template UHRWERK (the playfield comes from pinball-table.js).
//   node tools/gen-assets/pinball-art.js <template-dir>
// writes
//   assets/logo.png    the title "UHRWERK" in brass over a gear, with a clock face (4 bpp)
//   assets/icon.png    16x16 icon of the Memory Card save: a little clock (4 bpp)
//   assets/glow.png    32x32 soft light for the lamps (drawn additively, 4 bpp)
//   assets/ziffern.png the digits of the score display as orange dots (0-9 and the point, 4 bpp)
//   assets/worte.png   big dot-matrix words (JACKPOT!, MITTERNACHT ...) packed into rows of 24 pixels;
//                      prints the table wordUV[] for src/main.c (4 bpp)

'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, mix } = require('./pixel');

// 5 x 7 font
const FONT = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  B: ['####.', '#...#', '#...#', '####.', '#...#', '#...#', '####.'],
  C: ['.###.', '#...#', '#....', '#....', '#....', '#...#', '.###.'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  G: ['.###.', '#...#', '#....', '#.###', '#...#', '#...#', '.###.'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  J: ['..###', '...#.', '...#.', '...#.', '#..#.', '#..#.', '.##..'],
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
  X: ['#...#', '#...#', '.#.#.', '..#..', '.#.#.', '#...#', '#...#'],
  Z: ['#####', '....#', '...#.', '..#..', '.#...', '#....', '#####'],
  0: ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
  1: ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '.###.'],
  2: ['.###.', '#...#', '....#', '...#.', '..#..', '.#...', '#####'],
  3: ['####.', '....#', '....#', '.###.', '....#', '....#', '####.'],
  4: ['...#.', '..##.', '.#.#.', '#..#.', '#####', '...#.', '...#.'],
  5: ['#####', '#....', '####.', '....#', '....#', '#...#', '.###.'],
  6: ['..##.', '.#...', '#....', '####.', '#...#', '#...#', '.###.'],
  7: ['#####', '....#', '...#.', '..#..', '.#...', '.#...', '.#...'],
  8: ['.###.', '#...#', '#...#', '.###.', '#...#', '#...#', '.###.'],
  9: ['.###.', '#...#', '#...#', '.####', '....#', '...#.', '.##..'],
  '!': ['#', '#', '#', '#', '#', '.', '#'],
  '+': ['.....', '..#..', '..#..', '#####', '..#..', '..#..', '.....'],
  '.': ['.', '.', '.', '.', '.', '.', '#'],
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

// ---- the dot-matrix display ------------------------------------------------------------------

const DOT_ON = [255, 150, 40, 255];
const DOT_HI = [255, 214, 140, 255];
const DOT_OFF = [70, 32, 12, 255];

/** a character as dots: every font pixel is a 2x2 dot with a gap (pitch 3) */
function dotGlyph(cv, ch, ox, oy, on = DOT_ON, hi = DOT_HI, off = null) {
  const g = FONT[ch];
  for (let gy = 0; gy < 7; gy++)
    for (let gx = 0; gx < g[0].length; gx++) {
      const lit = g[gy][gx] === '#';
      if (!lit && !off) continue;
      const c = lit ? on : off;
      cv.set(ox + gx * 3, oy + gy * 3, lit ? hi : c);
      cv.set(ox + gx * 3 + 1, oy + gy * 3, c);
      cv.set(ox + gx * 3, oy + gy * 3 + 1, c);
      cv.set(ox + gx * 3 + 1, oy + gy * 3 + 1, c);
    }
}

// digits 0-9 and the point, each in a cell of 16 x 21 (the point is narrow: 4 wide)
function ziffern() {
  const cv = new Canvas(176, 21);
  for (let d = 0; d <= 9; d++) dotGlyph(cv, String(d), d * 16, 0, DOT_ON, DOT_HI, DOT_OFF);
  dotGlyph(cv, '.', 160, 0);
  return cv;
}

// same order as W_JACKPOT ... in src/main.c
const WORDS = ['JACKPOT!', 'MITTERNACHT', 'EXTRABALL', 'SKILL SHOT', 'KUCKUCK!', 'GERETTET', 'TILT', 'SPIELENDE', 'BONUS', 'NEUER REKORD', 'UHR +1', 'RAMPE', 'ZEIT!', 'NOCHMAL'];
const WORD_H = 24;

// the words are packed into rows of at most 256 pixels (longest first, each into the first row it
// fits), so that the whole picture stays inside one texture page (256 x 256)
function worte() {
  const list = WORDS.map((t, i) => {
    const w = [...t].reduce((n, ch) => n + FONT[ch][0].length * 3 + 3, -3) + 4;
    return { t, i, w };
  });
  const rows = [];
  for (const l of [...list].sort((a, b) => b.w - a.w)) {
    let r = rows.find((row) => row.used + l.w <= 256);
    if (!r) rows.push((r = { used: 0 }));
    l.u = r.used;
    l.row = rows.indexOf(r);
    r.used += Math.ceil(l.w / 4) * 4;
  }
  if (rows.length * WORD_H > 256) throw new Error('worte.png: zu viele Woerter fuer eine Texture Page');
  const W = Math.ceil(Math.max(...rows.map((r) => r.used)) / 4) * 4;
  const cv = new Canvas(W, WORD_H * rows.length);
  for (const l of list) {
    let x = l.u + 2;
    for (const ch of l.t) {
      dotGlyph(cv, ch, x, l.row * WORD_H + 2);
      x += FONT[ch][0].length * 3 + 3;
    }
  }
  console.log('wordUV[][3] = { ' + list.map((l) => `{ ${l.u}, ${l.row * WORD_H}, ${l.w} }`).join(', ') + ' }');
  return cv;
}


// ---- logo, icon, glow --------------------------------------------------------------------------

function logo() {
  const m = textMask('UHRWERK', 4, 4);
  const cv = new Canvas(Math.ceil((m.w + 20) / 4) * 4, m.h + 40);
  const ox = 10;
  const oy = 18;
  const put = (x, y, c) => cv.set(x + ox, y + oy, c);
  // a gear behind the letters and a clock face in the middle
  const cx = m.w / 2;
  const cy = m.h / 2;
  for (let y = -oy; y < cv.h - oy; y++)
    for (let x = -ox; x < cv.w - ox; x++) {
      const dx = (x - cx) / 1.0;
      const dy = (y - cy) * 2.0;
      const d = Math.hypot(dx, dy);
      const a = Math.atan2(dy, dx);
      const tooth = Math.cos(a * 14) > 0.25 ? 7 : 0;
      if (d < 74 + tooth && d > 56) put(x, y, d > 70 + tooth - 2 ? [90, 60, 22, 255] : [150, 104, 40, 255]);
      if (d <= 56 && d > 50) put(x, y, [60, 40, 16, 255]);
    }
  drawText(put, m, [255, 226, 128], [214, 140, 44], [255, 250, 220, 255], [40, 22, 8, 255], [16, 10, 4, 255]);
  return cv;
}

function icon() {
  const cv = new Canvas(16, 16);
  for (let y = 0; y < 16; y++)
    for (let x = 0; x < 16; x++) {
      const d = Math.hypot(x - 7.5, y - 7.5);
      if (d < 7.6) cv.set(x, y, d > 6.2 ? [200, 150, 60, 255] : [238, 228, 196, 255]);
    }
  for (let k = 0; k < 12; k += 3) {
    const a = (k / 12) * Math.PI * 2;
    cv.set(Math.round(7.5 + Math.sin(a) * 4.8), Math.round(7.5 - Math.cos(a) * 4.8), [60, 40, 20, 255]);
  }
  for (let i = 0; i <= 4; i++) cv.set(8, 8 - i, [30, 20, 14, 255]);
  for (let i = 0; i <= 3; i++) cv.set(8 + i, 8, [180, 30, 24, 255]);
  return cv;
}

function glow() {
  const cv = new Canvas(32, 32);
  for (let y = 0; y < 32; y++)
    for (let x = 0; x < 32; x++) {
      const d = Math.hypot(x - 15.5, y - 15.5) / 16;
      const v = Math.max(0, 1 - d);
      const k = Math.round(255 * v * v);
      cv.set(x, y, [k, k, k, 255]);
    }
  return cv;
}

const dir = process.argv[2];
if (!dir) {
  console.error('Aufruf: node tools/gen-assets/pinball-art.js <Vorlagen-Ordner>');
  process.exit(1);
}
const assets = path.join(dir, 'assets');
fs.mkdirSync(assets, { recursive: true });
for (const [name, make] of [['logo', logo], ['icon', icon], ['glow', glow], ['ziffern', ziffern], ['worte', worte]]) {
  const cv = make();
  fs.writeFileSync(path.join(assets, name + '.png'), cv.png());
  console.log(`${name}.png ${cv.w}x${cv.h}, ${cv.colours()} Farben`);
}
